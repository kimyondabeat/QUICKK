// Offline tests for QUICKK (Linux / Mac dev only).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <juce_events/juce_events.h>
#include <iostream>

using namespace juce;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::cout << "FAIL: " << msg << std::endl; ++failures; } else std::cout << "ok   " << msg << std::endl; } while (0)

static void fillVoice (AudioBuffer<float>& b, double sr, double freq, int offset, float level = 0.3f)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        double t = (double) (offset + i) / sr;
        float v = 0;
        for (int h = 1; h <= 6; ++h) v += (float) (std::sin (2 * MathConstants<double>::pi * freq * h * t) / h);
        v *= level * 0.6f;
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
}

static float runSeconds (QuickkProcessor& p, double seconds, double freq, float level, float* outPeak = nullptr, std::vector<float>* capture = nullptr)
{
    const double sr = 48000; const int bs = 480;
    MidiBuffer midi; AudioBuffer<float> b (2, bs);
    float pk = 0; bool finite = true;
    for (int k = 0; k < (int) (seconds * sr / bs); ++k)
    {
        fillVoice (b, sr, freq, k * bs, level);
        p.processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < bs; ++i)
            {
                float v = b.getSample (ch, i);
                if (! std::isfinite (v)) finite = false;
                pk = std::max (pk, std::abs (v));
            }
        if (capture) for (int i = 0; i < bs; ++i) capture->push_back (b.getSample (0, i));
    }
    if (outPeak) *outPeak = pk;
    return finite ? 1.0f : 0.0f;
}

static double estimateFreq (const std::vector<float>& x, double sr)
{
    // normalised autocorrelation, lags for 120..400 Hz, first strong peak
    const int minLag = (int) (sr / 400), maxLag = (int) (sr / 120), n = (int) x.size() - maxLag - 1;
    std::vector<double> r ((size_t) maxLag + 2, 0.0);
    double e0 = 0; for (int i = 0; i < n; ++i) e0 += (double) x[(size_t) i] * x[(size_t) i];
    for (int lag = minLag; lag <= maxLag + 1; ++lag)
    {
        double acc = 0, e1 = 0;
        for (int i = 0; i < n; ++i) { acc += (double) x[(size_t) i] * x[(size_t) (i + lag)]; e1 += (double) x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
        r[(size_t) lag] = acc / std::sqrt (e0 * e1 + 1e-12);
    }
    int best = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) if (r[(size_t) lag] > r[(size_t) best]) best = lag;
    double a = r[(size_t) best - 1], b = r[(size_t) best], c = r[(size_t) best + 1];
    double shift = (a - c) / (2 * (a - 2 * b + c) + 1e-12);
    return sr / ((double) best + juce::jlimit (-1.0, 1.0, shift));
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    QuickkProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 480);
    p.prepareToPlay (48000, 480);

    // 1. Default preset
    {
        float pk = 0;
        CHECK (runSeconds (p, 2.0, 220, 0.3f, &pk) > 0, "default chain output is finite");
        CHECK (pk > 0.01f && pk <= 1.0f, "default chain output level ok (peak " + String (pk, 3).toStdString() + ")");
        CHECK (p.getChain()->inserts.size() == 9 && p.getChain()->bus.size() == 8, "default chain has 9 inserts + 8 bus effects");
    }
    // 2. every preset
    auto names = p.getPresetNames();
    for (int i = 0; i < names.size(); ++i)
    {
        p.loadPreset (i);
        float pk = 0;
        bool ok = runSeconds (p, 1.0, 196, 0.3f, &pk) > 0;
        CHECK (ok && pk < 1.5f, "preset " + names[i].toStdString() + " (peak " + String (pk, 3).toStdString() + ")");
    }
    // 3. each module alone, all on
    for (int t = 0; t < (int) ModType::NumTypes; ++t)
    {
        p.loadPreset (1);   // Empty
        CHECK (p.getChain()->inserts.empty() && p.getChain()->bus.empty(), String ("empty preset before ") + getInfo ((ModType) t).name);
        auto s = p.addSlot ((ModType) t);
        s->on = true;
        float pk = 0;
        bool ok = runSeconds (p, 1.0, 330, 0.4f, &pk) > 0;
        CHECK (ok && pk < 2.0f && pk > 0.001f, String ("module ") + getInfo ((ModType) t).name + " (peak " + String (pk, 3) + ")");
    }
    // 4. two compressors + remove
    {
        p.loadPreset (1);
        auto a = p.addSlot (ModType::Comp), b = p.addSlot (ModType::Comp);
        CHECK (p.getChain()->inserts.size() == 2 && a->id != b->id, "two compressors can live in the chain");
        p.removeSlot (a->id);
        CHECK (p.getChain()->inserts.size() == 1 && p.getChain()->inserts[0]->id == b->id, "remove one compressor");
    }
    // 5. limiter ceiling
    {
        p.loadPreset (1);
        auto l = p.addSlot (ModType::Limiter);
        l->set (P::lGain, 12); l->set (P::lCeiling, -3);
        float pk = 0; runSeconds (p, 1.0, 110, 0.9f, &pk);
        CHECK (pk <= qdsp::dbToGain (-3.0f) + 1.0e-4f, "limiter keeps the ceiling (peak " + String (Decibels::gainToDecibels (pk), 2).toStdString() + " dB)");
    }
    // 6. pitch correction pulls 226 Hz to A3 (220 Hz) in C major
    {
        p.loadPreset (1);
        auto s = p.addSlot (ModType::Pitch);
        s->set (P::pKey, 0); s->set (P::pScale, 0); s->set (P::pSpeed, 0); s->set (P::pTune, 100); s->set (P::pFlow, 0);
        std::vector<float> out;
        runSeconds (p, 2.0, 226, 0.4f, nullptr, &out);
        std::vector<float> tail (out.end() - 48000, out.end());
        double f = estimateFreq (tail, 48000);
        CHECK (std::abs (f - 220.0) < 2.5, "pitch correction 226 Hz -> " + String (f, 1).toStdString() + " Hz (target 220)");
        CHECK (std::abs (s->meter[2].load() - 57.0f) < 0.1f, "pitch display target note is A3");
        // TUNE 0 leaves it alone
        s->set (P::pTune, 0);
        out.clear(); runSeconds (p, 2.0, 226, 0.4f, nullptr, &out);
        std::vector<float> tail2 (out.end() - 48000, out.end());
        double f2 = estimateFreq (tail2, 48000);
        CHECK (std::abs (f2 - 226.0) < 2.5, "TUNE 0% leaves the voice at " + String (f2, 1).toStdString() + " Hz");
    }
    // 7. state round trip + undo/redo
    {
        p.loadPreset (4);
        auto x1 = p.stateToXml (false)->toString();
        MemoryBlock mb; p.getStateInformation (mb);
        p.loadPreset (1);
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        auto x2 = p.stateToXml (false)->toString();
        CHECK (x1 == x2, "save / restore session state");

        p.pushUndo();
        auto c = p.getChain()->inserts[3];
        float before = c->get (P::cThr);
        c->set (P::cThr, -40);
        CHECK (p.undo(), "undo works");
        CHECK (std::abs (p.getChain()->inserts[3]->get (P::cThr) - before) < 1e-4f, "undo restores the threshold");
        CHECK (p.redo(), "redo works");
        CHECK (std::abs (p.getChain()->inserts[3]->get (P::cThr) + 40) < 1e-4f, "redo brings back -40 dB");
    }
    // 8. the editor opens and paints every module page
    {
        p.loadPreset (0);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        CHECK (ed != nullptr && ed->getWidth() == 1200 && ed->getHeight() == 720, "editor opens at 1200x720");
        auto all = p.getChain();
        std::vector<std::shared_ptr<Slot>> slots (all->inserts.begin(), all->inserts.end());
        slots.insert (slots.end(), all->bus.begin(), all->bus.end());
        int i = 0;
        for (auto& s : slots)
        {
            p.selectedSlotId = s->id;
            if (auto* qe = dynamic_cast<QuickkEditor*> (ed.get())) qe->refreshFromProcessor (true);
            Image img (Image::RGB, 1200, 720, true);
            Graphics g (img);
            ed->paintEntireComponent (g, false);
            img.convertedToFormat (Image::RGB);
            if (true)
            {
                File f ("/tmp/quickk_" + String (i) + ".png");
                f.deleteFile(); FileOutputStream os (f); PNGImageFormat png; png.writeImageToStream (img, os);
            }
            ++i;
        }
        CHECK (i == 17, "painted 17 module pages");
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED") << " (" << failures << " failures)" << std::endl;
    return failures == 0 ? 0 : 1;
}
