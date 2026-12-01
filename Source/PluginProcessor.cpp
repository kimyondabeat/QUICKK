#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

// =====================================================================================
QuickkProcessor::QuickkProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "QUICKK", createLayout())
{
    pInput  = apvts.getRawParameterValue ("input");
    pOutput = apvts.getRawParameterValue ("output");
    pReturn = apvts.getRawParameterValue ("return");
    pBypass = apvts.getRawParameterValue ("bypass");

    auto c = std::make_shared<ChainState>();
    buildDefaultChain (*c);
    std::atomic_store (&chain, c);
    scanUserPresets();
    startTimerHz (2);
}

QuickkProcessor::~QuickkProcessor() { stopTimer(); }

AudioProcessorValueTreeState::ParameterLayout QuickkProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 },  "Input",  NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "return", 1 }, "Bus Return", NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterBool>  (ParameterID { "bypass", 1 }, "Master Bypass", false));
    return l;
}

bool QuickkProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo());
}

// =====================================================================================
//  chain management
// =====================================================================================
std::shared_ptr<Slot> QuickkProcessor::makeSlot (ModType t, int id)
{
    if (id < 0) id = nextId++;
    else nextId = std::max (nextId, id + 1);
    auto s = std::make_shared<Slot> (t, id);
    if (s->dsp) s->dsp->prepare (currentSR);
    return s;
}

void QuickkProcessor::buildDefaultChain (ChainState& c)
{
    c.inserts.clear(); c.bus.clear();
    for (int t = 0; t < kNumInsertTypes; ++t)
    {
        auto s = makeSlot ((ModType) t);
        s->on = ! ((ModType) t == ModType::Gate || (ModType) t == ModType::Exciter);
        c.inserts.push_back (s);
    }
    for (int t = 0; t < kNumBusTypes; ++t)
    {
        auto s = makeSlot ((ModType) (kNumInsertTypes + t));
        s->on = t < 4;
        c.bus.push_back (s);
    }
    if (! c.inserts.empty()) selectedSlotId = c.inserts[3]->id;   // Compressor
}

void QuickkProcessor::swapChain (std::shared_ptr<ChainState> next)
{
    const ScopedLock sl (structureLock);
    auto old = std::atomic_exchange (&chain, next);
    graveyard.push_back (old);     // freed later on the message thread, never on the audio thread
    ++chainVersion;
}

void QuickkProcessor::timerCallback()
{
    const ScopedLock sl (structureLock);
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [] (const std::shared_ptr<ChainState>& c) { return c.use_count() <= 1; }),
                     graveyard.end());
}

std::shared_ptr<Slot> QuickkProcessor::addSlot (ModType t)
{
    auto cur = getChain();
    auto next = std::make_shared<ChainState> (*cur);
    auto s = makeSlot (t);
    (isBusType (t) ? next->bus : next->inserts).push_back (s);
    swapChain (next);
    return s;
}

void QuickkProcessor::removeSlot (int slotId)
{
    auto cur = getChain();
    auto next = std::make_shared<ChainState> (*cur);
    auto pred = [slotId] (const std::shared_ptr<Slot>& s) { return s->id == slotId; };
    next->inserts.erase (std::remove_if (next->inserts.begin(), next->inserts.end(), pred), next->inserts.end());
    next->bus.erase (std::remove_if (next->bus.begin(), next->bus.end(), pred), next->bus.end());
    swapChain (next);
}

std::shared_ptr<Slot> QuickkProcessor::findSlot (int slotId) const
{
    auto c = getChain();
    for (auto& s : c->inserts) if (s->id == slotId) return s;
    for (auto& s : c->bus) if (s->id == slotId) return s;
    return nullptr;
}

// =====================================================================================
//  audio
// =====================================================================================
void QuickkProcessor::prepareToPlay (double sampleRate, int)
{
    currentSR = sampleRate;
    work.setSize (2, kMaxBlock);
    busTmp.setSize (2, kMaxBlock);
    busSum.setSize (2, kMaxBlock);
    auto c = getChain();
    for (auto& s : c->inserts) if (s->dsp) s->dsp->prepare (sampleRate);
    for (auto& s : c->bus)     if (s->dsp) s->dsp->prepare (sampleRate);
    setLatencySamples (0);
}

void QuickkProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int total = buffer.getNumSamples();
    for (int ch = numIn; ch < numOut; ++ch) buffer.clear (ch, 0, total);
    if (total == 0 || work.getNumSamples() < kMaxBlock) return;

    if (pBypass->load() > 0.5f)
    {
        if (numIn == 1 && numOut == 2) buffer.copyFrom (1, 0, buffer, 0, 0, total);
        return;
    }

    ProcessInfo info;
    info.sampleRate = currentSR;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) info.bpm = *bpm;

    auto c = std::atomic_load (&chain);
    const float inG = qdsp::dbToGain (pInput->load());
    const float outG = qdsp::dbToGain (pOutput->load());
    const float retG = qdsp::dbToGain (pReturn->load());
    float inPk = 0, outPk = 0;

    for (int start = 0; start < total; start += kMaxBlock)
    {
        const int n = std::min (kMaxBlock, total - start);
        for (int ch = 0; ch < 2; ++ch)
            work.copyFrom (ch, 0, buffer, std::min (ch, numIn - 1), start, n);
        work.applyGain (0, n, inG);
        inPk = std::max (inPk, work.getMagnitude (0, n));

        for (auto& s : c->inserts)
            if (s->on.load() && s->dsp) s->dsp->process (work, n, *s, info);

        bool anyBus = false;
        for (auto& s : c->bus)
        {
            if (! s->on.load() || ! s->dsp) continue;
            if (! anyBus) { busSum.clear (0, n); anyBus = true; }
            const float send = s->get (P::send) <= -59.9f ? 0.0f : qdsp::dbToGain (s->get (P::send));
            for (int ch = 0; ch < 2; ++ch) { busTmp.copyFrom (ch, 0, work, ch, 0, n); busTmp.applyGain (ch, 0, n, send); }
            s->dsp->process (busTmp, n, *s, info);
            for (int ch = 0; ch < 2; ++ch) busSum.addFrom (ch, 0, busTmp, ch, 0, n);
        }
        if (anyBus)
            for (int ch = 0; ch < 2; ++ch) work.addFrom (ch, 0, busSum, ch, 0, n, retG);

        work.applyGain (0, n, outG);
        // safety: never send NaN / huge values to the host
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = work.getWritePointer (ch);
            for (int i = 0; i < n; ++i) if (! std::isfinite (d[i])) d[i] = 0.0f; else d[i] = jlimit (-4.0f, 4.0f, d[i]);
        }
        outPk = std::max (outPk, work.getMagnitude (0, n));

        if (numOut == 1)
        {
            buffer.copyFrom (0, start, work, 0, 0, n); buffer.applyGain (0, start, n, 0.5f);
            buffer.addFrom (0, start, work, 1, 0, n, 0.5f);
        }
        else
            for (int ch = 0; ch < 2; ++ch) buffer.copyFrom (ch, start, work, ch, 0, n);

        // analyser (mono)
        int s1, n1, s2, n2;
        analyserFifo.prepareToWrite (n, s1, n1, s2, n2);
        const float* l = work.getReadPointer (0); const float* r = work.getReadPointer (1);
        for (int i = 0; i < n1; ++i) analyserData[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
        for (int i = 0; i < n2; ++i) analyserData[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
        analyserFifo.finishedWrite (n1 + n2);
    }
    inLevel.store (std::max (inPk, inLevel.load() * 0.9f));
    outLevel.store (std::max (outPk, outLevel.load() * 0.9f));
}

// =====================================================================================
//  state
// =====================================================================================
static const char* typeKey (ModType t)
{
    static const char* keys[] = { "pitch", "gate", "eq", "comp", "comp2", "deess", "sat", "exciter", "limiter",
                                  "reverb", "delay", "doubler", "oktav", "chorus", "flanger", "phaser", "filter" };
    return keys[(int) t];
}

static int typeFromKey (const String& k)
{
    for (int i = 0; i < (int) ModType::NumTypes; ++i) if (k == typeKey ((ModType) i)) return i;
    return -1;
}

std::unique_ptr<XmlElement> QuickkProcessor::stateToXml (bool includeEditorState) const
{
    auto x = std::make_unique<XmlElement> ("QUICKK");
    x->setAttribute ("version", 1);
    x->setAttribute ("input", (double) pInput->load());
    x->setAttribute ("output", (double) pOutput->load());
    x->setAttribute ("return", (double) pReturn->load());
    if (includeEditorState)
    {
        x->setAttribute ("preset", currentPreset);
        x->setAttribute ("selected", selectedSlotId);
        x->setAttribute ("bypass", pBypass->load() > 0.5f);
    }
    auto c = getChain();
    auto addSlots = [&] (const std::vector<std::shared_ptr<Slot>>& v, const char* tag)
    {
        for (auto& s : v)
        {
            auto* e = x->createNewChildElement (tag);
            e->setAttribute ("type", typeKey (s->type));
            e->setAttribute ("id", s->id);
            e->setAttribute ("on", s->on.load());
            const auto& inf = s->info();
            for (size_t i = 0; i < inf.params.size(); ++i)
                e->setAttribute ("p" + String ((int) i), (double) s->get ((int) i));
        }
    };
    addSlots (c->inserts, "INSERT");
    addSlots (c->bus, "BUS");
    return x;
}

void QuickkProcessor::stateFromXml (const XmlElement& x)
{
    if (! x.hasTagName ("QUICKK")) return;
    auto setP = [this] (const char* id, double v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
    };
    setP ("input", x.getDoubleAttribute ("input", 0.0));
    setP ("output", x.getDoubleAttribute ("output", 0.0));
    setP ("return", x.getDoubleAttribute ("return", 0.0));
    if (x.hasAttribute ("bypass")) setP ("bypass", x.getBoolAttribute ("bypass") ? 1.0 : 0.0);
    if (x.hasAttribute ("preset")) currentPreset = x.getIntAttribute ("preset");

    auto next = std::make_shared<ChainState>();
    for (auto* e : x.getChildIterator())
    {
        const int t = typeFromKey (e->getStringAttribute ("type"));
        if (t < 0) continue;
        auto s = makeSlot ((ModType) t, e->getIntAttribute ("id", -1));
        s->on = e->getBoolAttribute ("on", true);
        const auto& inf = s->info();
        for (size_t i = 0; i < inf.params.size(); ++i)
        {
            auto key = "p" + String ((int) i);
            if (e->hasAttribute (key)) s->set ((int) i, (float) e->getDoubleAttribute (key));
        }
        (isBusType ((ModType) t) ? next->bus : next->inserts).push_back (s);
    }
    if (x.hasAttribute ("selected")) selectedSlotId = x.getIntAttribute ("selected");
    swapChain (next);
}

String QuickkProcessor::stateString() const { return stateToXml (false)->toString(); }

void QuickkProcessor::getStateInformation (MemoryBlock& dest)
{
    auto x = stateToXml (true);
    copyXmlToBinary (*x, dest);
}

void QuickkProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size)) stateFromXml (*x);
}

// =====================================================================================
//  undo / redo
// =====================================================================================
void QuickkProcessor::pushUndo()
{
    auto cur = stateString();
    if (! undoStack.empty() && undoStack.back() == cur) return;
    undoStack.push_back (cur);
    if (undoStack.size() > 60) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

bool QuickkProcessor::undo()
{
    auto cur = stateString();
    while (! undoStack.empty() && undoStack.back() == cur) undoStack.pop_back();
    if (undoStack.empty()) return false;
    redoStack.push_back (cur);
    auto prev = undoStack.back(); undoStack.pop_back();
    if (auto x = parseXML (prev)) { const int sel = selectedSlotId; stateFromXml (*x); selectedSlotId = sel; }
    return true;
}

bool QuickkProcessor::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back (stateString());
    auto nxt = redoStack.back(); redoStack.pop_back();
    if (auto x = parseXML (nxt)) { const int sel = selectedSlotId; stateFromXml (*x); selectedSlotId = sel; }
    return true;
}

// =====================================================================================
//  presets
// =====================================================================================
File QuickkProcessor::getUserPresetFolder()
{
    return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("QUICKK Presets");
}

void QuickkProcessor::scanUserPresets()
{
    userPresetNames.clear();
    for (auto& f : getUserPresetFolder().findChildFiles (File::findFiles, false, "*.qkpreset"))
        userPresetNames.add (f.getFileNameWithoutExtension());
    userPresetNames.sortNatural();
}

StringArray QuickkProcessor::getPresetNames() const
{
    StringArray names { "Default", "Empty" };
    for (auto& p : factoryPresets()) names.add (p.name);
    names.addArray (userPresetNames);
    return names;
}

String QuickkProcessor::getPresetTag (int index) const
{
    if (index == 0) return "ALL ON";
    if (index == 1) return "BUILD YOUR OWN";
    if (index < 2 + (int) factoryPresets().size()) return "FACTORY";
    return "USER";
}

void QuickkProcessor::loadPreset (int index)
{
    auto names = getPresetNames();
    if (names.isEmpty()) return;
    index = (index % names.size() + names.size()) % names.size();
    pushUndo();
    currentPreset = index;
    const int numFactory = (int) factoryPresets().size();

    if (index >= 2 + numFactory)
    {
        auto f = getUserPresetFolder().getChildFile (names[index] + ".qkpreset");
        if (auto x = parseXML (f)) { stateFromXml (*x); currentPreset = index; }
        auto c = getChain();
        selectedSlotId = ! c->inserts.empty() ? c->inserts.front()->id : -1;
        return;
    }

    for (const char* id : { "input", "output", "return" })
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue());

    auto next = std::make_shared<ChainState>();
    if (index == 1)
    {
        selectedSlotId = -1;
    }
    else
    {
        buildDefaultChain (*next);
        if (index >= 2)
        {
            PresetBuilder b { *next };
            factoryPresets()[(size_t) (index - 2)].build (b);
        }
    }
    swapChain (next);
}

bool QuickkProcessor::saveUserPreset (const String& rawName)
{
    auto name = File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    auto folder = getUserPresetFolder();
    folder.createDirectory();
    auto x = stateToXml (false);
    if (! x->writeTo (folder.getChildFile (name + ".qkpreset"))) return false;
    scanUserPresets();
    currentPreset = getPresetNames().indexOf (name);
    return true;
}

// =====================================================================================
Slot* PresetBuilder::find (ModType t) const
{
    for (auto& s : chain.inserts) if (s->type == t) return s.get();
    for (auto& s : chain.bus) if (s->type == t) return s.get();
    return nullptr;
}
void PresetBuilder::set (ModType t, int param, float value) { if (auto* s = find (t)) s->set (param, value); }
void PresetBuilder::on (ModType t, bool isOn) { if (auto* s = find (t)) s->on = isOn; }

AudioProcessorEditor* QuickkProcessor::createEditor() { return new QuickkEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QuickkProcessor(); }
