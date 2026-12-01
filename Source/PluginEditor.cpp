#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1200, H = 720;
    constexpr int headerH = 60, chipsH = 61;

    String busDetail (const Slot& s)
    {
        const auto& p = s.info().params;
        auto f = [&] (int i) { return p[(size_t) i].format (s.get (i)); };
        switch (s.type)
        {
            case ModType::Reverb:  return f (P::mode).toLowerCase().substring (0, 1).toUpperCase() + f (P::mode).toLowerCase().substring (1) + " - " + f (P::rvDecay);
            case ModType::Delay:   return f (P::mode) + " - " + (s.get (P::dlStereo) < 0.5f ? "Ping Pong" : "Stereo");
            case ModType::Doubler: return "Width " + f (P::dbWidth) + " - " + f (P::dbDetune);
            case ModType::Oktav:   return s.get (P::mode) < 0.5f ? "High +12 - in key" : s.get (P::mode) < 1.5f ? "Low -12 - in key" : "High +12 - Low -12 - in key";
            case ModType::Chorus:  return "Rate " + f (P::chRate) + " - Depth " + f (P::chDepth);
            case ModType::Flanger: return "Rate " + f (P::flRate) + " - Fdbk " + f (P::flFeedback);
            case ModType::Phaser:  return f (P::mode).toLowerCase() + " - Rate " + f (P::phRate);
            case ModType::Filter:  return f (P::mode).toLowerCase() + " - " + f (P::fiCutoff);
            default:               return {};
        }
    }

    void meter (Graphics& g, Rectangle<float> r, float level)
    {
        g.setColour (Theme::dark); g.fillRoundedRectangle (r, 4);
        auto in = r.reduced (3);
        const float db = Decibels::gainToDecibels (level, -60.0f);
        const float n = jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = in.withWidth ((in.getWidth() - 4) / 2).translated (ch * (in.getWidth() / 2 + 2), 0);
            auto lit = bar.withTop (bar.getBottom() - bar.getHeight() * n * (ch == 0 ? 1.0f : 0.97f));
            ColourGradient grad (Theme::green, 0, bar.getBottom(), Theme::red, 0, bar.getY(), false);
            grad.addColour (0.65, Theme::green); grad.addColour (0.85, Theme::orange);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (lit, 2);
        }
    }
}

// =====================================================================================
//  Small components
// =====================================================================================
class QuickkEditor::PresetClick : public Component
{
public:
    explicit PresetClick (QuickkEditor& e) : ed (e) { setMouseCursor (MouseCursor::PointingHandCursor); }
    void mouseUp (const MouseEvent&) override { ed.showPresetMenu(); }
    QuickkEditor& ed;
};

class QuickkEditor::Chip : public Component
{
public:
    Chip (QuickkEditor& e, std::shared_ptr<Slot> s, String n) : ed (e), slot (std::move (s)), name (std::move (n))
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
        setSize ((int) Theme::body (12.0f, true).getStringWidthFloat (name) + 48, 36);
    }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const bool sel = ed.proc.selectedSlotId == slot->id, on = slot->on.load();
        if (sel) { g.setColour (Theme::accent); g.fillRoundedRectangle (b, 6); }
        else { g.setColour (Theme::panel); g.fillRoundedRectangle (b, 6); g.setColour (Theme::border); g.drawRoundedRectangle (b.reduced (0.5f), 6, 1); }
        g.setColour (! on ? Theme::border : sel ? Theme::dark : Theme::accent);
        g.fillEllipse (Rectangle<float> (6, 6).withCentre ({ 13.0f, b.getCentreY() }));
        g.setColour (sel ? Theme::dark : on ? Theme::text : Theme::faint);
        g.setFont (Theme::body (12.0f, sel));
        g.drawText (name, b.withTrimmedLeft (22).withTrimmedRight (20), Justification::centredLeft);
        g.setColour (sel ? Theme::dark : Theme::faint);
        g.setFont (Theme::body (14.0f));
        g.drawText (CharPointer_UTF8 ("\xc3\x97"), b.removeFromRight (22), Justification::centred);
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (! contains (e.getPosition())) return;
        if (e.x > getWidth() - 22)
        {
            ed.proc.pushUndo();
            ed.proc.removeSlot (slot->id);   // the editor rebuilds on its next timer tick
        }
        else ed.select (slot->id);
    }
    QuickkEditor& ed; std::shared_ptr<Slot> slot; String name;
};

// drag box for a global (APVTS) parameter
class QuickkEditor::ParamDrag : public Component
{
public:
    ParamDrag (QuickkEditor& e, const String& id, bool knobStyle) : ed (e), param (e.proc.apvts.getParameter (id)), knob (knobStyle)
    {
        setMouseCursor (MouseCursor::UpDownResizeCursor);
    }
    void paint (Graphics& g) override
    {
        if (param == nullptr) return;
        const float n = param->getValue();
        const float v = param->convertFrom0to1 (n);
        String t = v <= -59.9f ? String ("-inf") : (v > 0.04f ? "+" : "") + String (v, 1) + " dB";
        if (knob)
        {
            Knob::drawKnob (g, Rectangle<float> (40, 40).withCentre ({ getWidth() / 2.0f, 22.0f }), n, false, false);
            g.setColour (Theme::muted); g.setFont (Theme::body (10.0f));
            g.drawText ("GAIN", Rectangle<float> (0, 46, (float) getWidth(), 12), Justification::centred);
            g.setColour (Theme::text); g.setFont (Theme::body (10.0f, true));
            g.drawText (t, Rectangle<float> (0, 58, (float) getWidth(), 12), Justification::centred);
        }
        else
        {
            g.setColour (Theme::accent); g.setFont (Theme::body (10.0f, true));
            g.drawText ("RETURN " + t, getLocalBounds(), Justification::centredRight);
        }
    }
    void mouseDown (const MouseEvent&) override { start = param->getValue(); param->beginChangeGesture(); }
    void mouseDrag (const MouseEvent& e) override { param->setValueNotifyingHost (jlimit (0.0f, 1.0f, start - e.getDistanceFromDragStartY() / 200.0f)); repaint(); }
    void mouseUp (const MouseEvent&) override { param->endChangeGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { param->setValueNotifyingHost (param->getDefaultValue()); repaint(); }
    QuickkEditor& ed; RangedAudioParameter* param; bool knob; float start = 0;
};

class QuickkEditor::BusRow : public Component
{
public:
    BusRow (QuickkEditor& e, std::shared_ptr<Slot> s, String n) : ed (e), slot (std::move (s)), name (std::move (n))
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
    }
    Rectangle<float> knobR() const { return { 8, (getHeight() - 28) / 2.0f, 28, 28 }; }
    Rectangle<float> onR() const { return { (float) getWidth() - 70, (getHeight() - 20) / 2.0f, 40, 20 }; }
    Rectangle<float> xR() const { return { (float) getWidth() - 24, 0, 24, (float) getHeight() }; }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const bool sel = ed.proc.selectedSlotId == slot->id, on = slot->on.load();
        g.setColour (sel ? Theme::dark3 : Theme::dark2); g.fillRoundedRectangle (b, 8);
        g.setColour (sel ? Theme::accent : Theme::dark3); g.drawRoundedRectangle (b.reduced (0.5f), 8, 1);
        const float alpha = on || sel ? 1.0f : 0.55f;
        const auto& sp = slot->info().params[P::send];
        Knob::drawKnob (g, knobR(), on ? sp.toNorm (slot->get (P::send)) : 0.0f, true, false);
        g.setColour (Theme::cream.withAlpha (alpha)); g.setFont (Theme::body (13.0f, true));
        g.drawText (name, b.withTrimmedLeft (46).withTrimmedRight (74).withHeight (b.getHeight() * 0.55f), Justification::bottomLeft);
        g.setColour (Theme::light.withAlpha (alpha)); g.setFont (Theme::body (10.0f));
        g.drawText (busDetail (*slot), b.withTrimmedLeft (46).withTrimmedRight (74).withTrimmedTop (b.getHeight() * 0.55f), Justification::topLeft);
        g.setColour (on ? Theme::accent : Theme::dark3); g.fillRoundedRectangle (onR(), 10);
        g.setColour (on ? Theme::dark : Theme::light); g.setFont (Theme::body (9.0f, true));
        g.drawText (on ? "ON" : "OFF", onR(), Justification::centred);
        g.setColour (Theme::light); g.setFont (Theme::body (14.0f));
        g.drawText (CharPointer_UTF8 ("\xc3\x97"), xR(), Justification::centred);
    }
    void mouseDown (const MouseEvent& e) override
    {
        dragging = knobR().expanded (4).contains (e.position);
        if (dragging) { ed.proc.pushUndo(); start = slot->info().params[P::send].toNorm (slot->get (P::send)); }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! dragging) return;
        const auto& sp = slot->info().params[P::send];
        slot->set (P::send, sp.fromNorm (jlimit (0.0f, 1.0f, start - e.getDistanceFromDragStartY() / 150.0f)));
        repaint();
        if (ed.moduleView && ed.moduleView->slot == slot) ed.moduleView->repaint();
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (dragging || ! contains (e.getPosition())) { dragging = false; return; }
        if (xR().contains (e.position))
        {
            ed.proc.pushUndo(); ed.proc.removeSlot (slot->id); return;
        }
        if (onR().contains (e.position))
        {
            ed.proc.pushUndo(); slot->on = ! slot->on.load(); repaint();
            if (ed.moduleView && ed.moduleView->slot == slot) ed.moduleView->repaint();
            return;
        }
        ed.select (slot->id);
    }
    QuickkEditor& ed; std::shared_ptr<Slot> slot; String name; bool dragging = false; float start = 0;
};

// =====================================================================================
//  Editor
// =====================================================================================
void QuickkRoot::paint (Graphics& g) { ed.paintRoot (g); }

QuickkEditor::QuickkEditor (QuickkProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    addAndMakeVisible (root);
    root.setSize (W, H);

    for (auto* b : { &prevBtn, &nextBtn, &saveBtn, &undoBtn, &redoBtn, &bypassBtn })
    {
        root.addAndMakeVisible (*b);
        b->fontSize = 11;
    }
    prevBtn.fontSize = nextBtn.fontSize = 14;
    prevBtn.onClick = [this] { proc.loadPreset (proc.currentPreset - 1); refreshFromProcessor (true); };
    nextBtn.onClick = [this] { proc.loadPreset (proc.currentPreset + 1); refreshFromProcessor (true); };
    saveBtn.onClick = [this] { savePreset(); };
    undoBtn.onClick = [this] { if (proc.undo()) refreshFromProcessor (true); };
    redoBtn.onClick = [this] { if (proc.redo()) refreshFromProcessor (true); };
    bypassBtn.onClick = [this]
    {
        if (auto* b = proc.apvts.getParameter ("bypass")) b->setValueNotifyingHost (b->getValue() > 0.5f ? 0.0f : 1.0f);
    };

    presetClick = std::make_unique<PresetClick> (*this);
    root.addAndMakeVisible (*presetClick);

    addInsertBtn.onClick = [this] { showAddMenu (false); };
    root.addAndMakeVisible (addInsertBtn);
    addBusBtn.active = true;
    addBusBtn.fontSize = 11;
    addBusBtn.onClick = [this] { showAddMenu (true); };
    root.addAndMakeVisible (addBusBtn);

    returnBox = std::make_unique<ParamDrag> (*this, "return", false);
    outputKnob = std::make_unique<ParamDrag> (*this, "output", true);
    root.addAndMakeVisible (*returnBox);
    root.addAndMakeVisible (*outputKnob);

    fft = std::make_unique<juce::dsp::FFT> (11);
    fftData.assign (4096, 0.0f);

    // fixed layout
    auto r = Rectangle<int> (0, 0, W, H);
    auto head = r.removeFromTop (headerH);
    {
        auto c = head.withSizeKeepingCentre (560, 32).translated (-20, 0);
        prevBtn.setBounds (c.removeFromLeft (32)); c.removeFromLeft (8);
        presetBox = c.removeFromLeft (260); c.removeFromLeft (8);
        nextBtn.setBounds (c.removeFromLeft (32)); c.removeFromLeft (8);
        saveBtn.setBounds (c.removeFromLeft (56)); c.removeFromLeft (16);
        undoBtn.setBounds (c.removeFromLeft (60)); c.removeFromLeft (8);
        redoBtn.setBounds (c.removeFromLeft (60));
        presetClick->setBounds (presetBox);
        bypassBtn.setBounds (head.removeFromRight (20 + 90).withTrimmedRight (20).withSizeKeepingCentre (90, 32));
    }
    auto strip = r.removeFromTop (chipsH).reduced (20, 12);
    addInsertBtn.setBounds (strip.removeFromRight (84));
    strip.removeFromRight (10);
    strip.removeFromLeft (64);
    chipArea = strip;

    spectrumArea = r.removeFromBottom (74).reduced (20, 0).withTrimmedBottom (14);
    auto body = r.reduced (20, 16);
    inMeter = body.removeFromLeft (40); body.removeFromLeft (14);
    outMeter = body.removeFromRight (56); body.removeFromRight (14);
    busArea = body.removeFromRight (270); body.removeFromRight (14);
    moduleArea = body;
    returnBox->setBounds (busArea.getRight() - 110, busArea.getY() + 12, 98, 20);
    addBusBtn.setBounds (busArea.getX() + 12, busArea.getBottom() - 12 - 32, busArea.getWidth() - 24, 32);
    outputKnob->setBounds (outMeter.getX(), outMeter.getBottom() - 72, outMeter.getWidth(), 72);

    setResizable (true, true);
    setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setSize (W, H);

    refreshFromProcessor (true);
    startTimerHz (30);
}

QuickkEditor::~QuickkEditor() { stopTimer(); }

void QuickkEditor::resized()
{
    root.setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H));
}

String QuickkEditor::chipName (const std::shared_ptr<Slot>& s, bool bus) const
{
    auto c = proc.getChain();
    const auto& v = bus ? c->bus : c->inserts;
    int count = 0, idx = 0;
    for (auto& o : v) if (o->type == s->type) { ++count; if (o == s) idx = count; }
    String n = bus ? s->info().name : s->info().shortName;
    if (count > 1) n << " " << idx;
    return n;
}

void QuickkEditor::select (int slotId)
{
    proc.selectedSlotId = slotId;
    rebuildModuleView();
    for (auto& c : chips) c->repaint();
    for (auto& b : busRows) b->repaint();
}

void QuickkEditor::refreshFromProcessor (bool force)
{
    const int v = proc.chainVersion.load();
    if (! force && v == lastVersion && lastSelected == proc.selectedSlotId) return;
    lastVersion = v;
    // make sure the selection still exists
    if (proc.findSlot (proc.selectedSlotId) == nullptr)
    {
        auto c = proc.getChain();
        proc.selectedSlotId = ! c->inserts.empty() ? c->inserts.front()->id : ! c->bus.empty() ? c->bus.front()->id : -1;
    }
    rebuildChips();
    rebuildBus();
    rebuildModuleView();
    root.repaint();
}

void QuickkEditor::rebuildChips()
{
    chips.clear();
    auto c = proc.getChain();
    for (auto& s : c->inserts)
    {
        auto ch = std::make_unique<Chip> (*this, s, chipName (s, false));
        root.addAndMakeVisible (*ch);
        chips.push_back (std::move (ch));
    }
    layoutChips();
}

void QuickkEditor::layoutChips()
{
    int total = 0;
    for (auto& c : chips) total += c->getWidth() + 6;
    const float squeeze = total > chipArea.getWidth() ? (float) chipArea.getWidth() / (float) total : 1.0f;
    int x = chipArea.getX();
    for (auto& c : chips)
    {
        int w = (int) (c->getWidth() * squeeze);
        c->setBounds (x, chipArea.getY(), w, 36);
        x += w + (int) (6 * squeeze);
    }
}

void QuickkEditor::rebuildBus()
{
    busRows.clear();
    auto c = proc.getChain();
    auto area = busArea.reduced (12).withTrimmedTop (30).withTrimmedBottom (44);
    const int nb = jmax (1, (int) c->bus.size());
    const int rowH = jlimit (28, 46, (area.getHeight() - 6 * (nb - 1)) / nb);
    for (auto& s : c->bus)
    {
        auto row = std::make_unique<BusRow> (*this, s, chipName (s, true));
        row->setBounds (area.removeFromTop (rowH));
        area.removeFromTop (6);
        root.addAndMakeVisible (*row);
        busRows.push_back (std::move (row));
    }
}

void QuickkEditor::rebuildModuleView()
{
    lastSelected = proc.selectedSlotId;
    moduleView.reset();
    emptyView.reset();
    if (auto s = proc.findSlot (proc.selectedSlotId))
    {
        moduleView = createModuleView (proc, s);
        moduleView->setBounds (moduleArea);
        root.addAndMakeVisible (*moduleView);
    }
    else
    {
        emptyView = std::make_unique<EmptyView>();
        emptyView->addButton.onClick = [this] { showAddMenu (false); };
        emptyView->setBounds (moduleArea);
        root.addAndMakeVisible (*emptyView);
    }
}

void QuickkEditor::showAddMenu (bool bus)
{
    PopupMenu m;
    const int first = bus ? kNumInsertTypes : 0, count = bus ? kNumBusTypes : kNumInsertTypes;
    for (int i = 0; i < count; ++i) m.addItem (first + i + 1, getInfo ((ModType) (first + i)).name);
    Component* target = bus ? static_cast<Component*> (&addBusBtn) : static_cast<Component*> (&addInsertBtn);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [this] (int r)
    {
        if (r <= 0) return;
        proc.pushUndo();
        auto s = proc.addSlot ((ModType) (r - 1));
        proc.selectedSlotId = s->id;
        refreshFromProcessor (true);
    });
}

void QuickkEditor::showPresetMenu()
{
    PopupMenu m;
    auto names = proc.getPresetNames();
    const int numFactory = (int) factoryPresets().size();
    for (int i = 0; i < names.size(); ++i)
    {
        if (i == 2 || i == 2 + numFactory) m.addSeparator();
        if (i == 2) m.addSectionHeader ("FACTORY");
        if (i == 2 + numFactory) m.addSectionHeader ("MY PRESETS");
        m.addItem (i + 1, names[i], true, i == proc.currentPreset);
    }
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (presetClick.get()), [this] (int r)
    {
        if (r > 0) { proc.loadPreset (r - 1); refreshFromProcessor (true); }
    });
}

void QuickkEditor::savePreset()
{
    auto* w = new AlertWindow ("Save preset", "Give your preset a name:", MessageBoxIconType::NoIcon, this);
    auto names = proc.getPresetNames();
    w->addTextEditor ("name", proc.currentPreset >= 2 + (int) factoryPresets().size() ? names[proc.currentPreset] : String ("My Vocal"));
    w->addButton ("SAVE", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("CANCEL", 0, KeyPress (KeyPress::escapeKey));
    SafePointer<QuickkEditor> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result == 1 && safe != nullptr)
        {
            if (! safe->proc.saveUserPreset (w->getTextEditorContents ("name")))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "QUICKK", "Could not save the preset.");
            safe->root.repaint();
        }
    }), true);
}

void QuickkEditor::timerCallback()
{
    refreshFromProcessor (false);
    if (moduleView) moduleView->tick();

    // analyser
    int s1, n1, s2, n2;
    const int ready = proc.analyserFifo.getNumReady();
    proc.analyserFifo.prepareToRead (ready, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { ring[(size_t) ringPos] = proc.analyserData[(size_t) (s1 + i)]; ringPos = (ringPos + 1) % 2048; }
    for (int i = 0; i < n2; ++i) { ring[(size_t) ringPos] = proc.analyserData[(size_t) (s2 + i)]; ringPos = (ringPos + 1) % 2048; }
    proc.analyserFifo.finishedRead (n1 + n2);
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    for (int i = 0; i < 2048; ++i)
    {
        float w = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / 2047.0f);
        fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % 2048)] * w;
    }
    fft->performFrequencyOnlyForwardTransform (fftData.data());
    const double sr = proc.getCurrentSampleRate() > 0 ? proc.getCurrentSampleRate() : 48000.0;
    for (size_t b = 0; b < spectrum.size(); ++b)
    {
        double f0 = 30.0 * std::pow (16000.0 / 30.0, b / (double) spectrum.size());
        double f1 = 30.0 * std::pow (16000.0 / 30.0, (b + 1) / (double) spectrum.size());
        int i0 = jlimit (1, 1023, (int) (f0 / sr * 2048)), i1 = jlimit (i0 + 1, 1024, (int) (f1 / sr * 2048) + 1);
        float m = 0; for (int i = i0; i < i1; ++i) m = jmax (m, fftData[(size_t) i]);
        float db = Decibels::gainToDecibels (m / 512.0f, -90.0f);
        float v = jlimit (0.0f, 1.0f, (db + 80.0f) / 70.0f);
        spectrum[b] = jmax (v, spectrum[b] * 0.85f);
    }
    inShown = jmax (proc.inLevel.load(), inShown * 0.88f);
    outShown = jmax (proc.outLevel.load(), outShown * 0.88f);
    root.repaint (spectrumArea);
    root.repaint (inMeter); root.repaint (outMeter.withHeight (outMeter.getHeight() - 70));

    const bool byp = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    if (bypassBtn.active != byp) { bypassBtn.active = byp; bypassBtn.txt = byp ? "BYPASSED" : "BYPASS"; bypassBtn.repaint(); }
    if (lastPreset != proc.currentPreset) { lastPreset = proc.currentPreset; root.repaint (presetBox); }
}

void QuickkEditor::paintRoot (Graphics& g)
{
    g.fillAll (Theme::bg);
    // header
    g.setColour (Theme::dark); g.fillRect (0, 0, W, headerH);
    {
        auto f = Theme::title (26.0f);
        g.setFont (f);
        g.setColour (Theme::cream); g.drawText ("QUICK", 20, 0, 200, headerH, Justification::centredLeft);
        float w = f.getStringWidthFloat ("QUICK");
        g.setColour (Theme::accent); g.drawText ("K", 20 + (int) w, 0, 40, headerH, Justification::centredLeft);
        g.setColour (Theme::light); g.setFont (Theme::body (10.5f));
        g.drawText ("VOCAL STUDIO", 20 + (int) w + 26, 4, 120, headerH, Justification::centredLeft);
        g.drawText ("kimyondabeat", W - 250, 0, 120, headerH, Justification::centredRight);
    }
    {
        auto pb = presetBox.toFloat();
        g.setColour (Theme::dark0); g.fillRoundedRectangle (pb, 4);
        g.setColour (Theme::dark3); g.drawRoundedRectangle (pb, 4, 1);
        auto names = proc.getPresetNames();
        g.setColour (Theme::accent); g.setFont (Theme::medium (14.0f));
        g.drawText (names[jlimit (0, names.size() - 1, proc.currentPreset)], pb.reduced (12, 0), Justification::centredLeft);
        g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
        g.drawText (proc.getPresetTag (proc.currentPreset), pb.reduced (12, 0), Justification::centredRight);
    }
    // chip strip
    g.setColour (Theme::border); g.drawHorizontalLine (headerH + chipsH - 1, 0, (float) W);
    g.setColour (Theme::muted); g.setFont (Theme::body (10.0f));
    g.drawText ("INSERTS", 20, headerH, 60, chipsH, Justification::centredLeft);
    if (chips.empty())
    {
        g.setColour (Theme::muted2); g.setFont (Theme::body (12.0f));
        g.drawText ("Empty - add an effect with + ADD", chipArea, Justification::centredLeft);
    }

    // meters
    g.setColour (Theme::muted); g.setFont (Theme::body (10.0f));
    g.drawText ("IN", inMeter.withHeight (14), Justification::centred);
    auto im = inMeter.withTrimmedTop (22).withTrimmedBottom (24).withSizeKeepingCentre (26, inMeter.getHeight() - 46).toFloat();
    meter (g, im, inShown);
    g.setColour (Theme::text); g.setFont (Theme::body (11.0f));
    g.drawText (String (Decibels::gainToDecibels (inShown, -60.0f), 1), inMeter.withTop (inMeter.getBottom() - 18), Justification::centred);

    g.setColour (Theme::muted); g.setFont (Theme::body (10.0f));
    g.drawText ("OUT", outMeter.withHeight (14), Justification::centred);
    auto om = outMeter.withTrimmedTop (22).withTrimmedBottom (100).withSizeKeepingCentre (26, outMeter.getHeight() - 122).toFloat();
    meter (g, om, outShown);
    g.setColour (Theme::text); g.setFont (Theme::body (11.0f));
    g.drawText (String (Decibels::gainToDecibels (outShown, -60.0f), 1), outMeter.getX(), (int) om.getBottom() + 4, outMeter.getWidth(), 16, Justification::centred);

    // bus panel
    g.setColour (Theme::dark); g.fillRoundedRectangle (busArea.toFloat(), 10);
    g.setColour (Theme::cream); g.setFont (Theme::title (16.0f));
    g.drawText ("FX BUS", busArea.getX() + 12, busArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
    g.drawText ("click to edit", busArea.getX() + 84, busArea.getY() + 10, 80, 22, Justification::centredLeft);
    if (busRows.empty())
        g.drawText ("No bus effects yet.", busArea.reduced (16).withTrimmedTop (36).withHeight (20), Justification::centredLeft);

    // spectrum
    g.setColour (Theme::dark); g.fillRoundedRectangle (spectrumArea.toFloat(), 6);
    auto sa = spectrumArea.toFloat().reduced (12, 8);
    const float bw = sa.getWidth() / (float) spectrum.size();
    for (size_t b = 0; b < spectrum.size(); ++b)
    {
        float h = jmax (3.0f, spectrum[b] * sa.getHeight());
        g.setColour (b % 9 == 0 ? Theme::accent : Colour (0xFF5A5852));
        g.fillRoundedRectangle (sa.getX() + b * bw + 1.5f, sa.getBottom() - h, jmax (1.0f, bw - 3), h, 2);
    }
}
