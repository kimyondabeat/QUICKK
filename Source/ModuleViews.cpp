#include "ModuleViews.h"

using namespace juce;

// =====================================================================================
//  Base
// =====================================================================================
ModuleView::ModuleView (QuickkProcessor& p, std::shared_ptr<Slot> s) : proc (p), slot (std::move (s)), dark (isBusType (slot->type))
{
    onButton.style = dark ? FlatButton::Style::accentPill : FlatButton::Style::darkPill;
    onButton.fontSize = 11;
    onButton.onClick = [this]
    {
        proc.pushUndo();
        slot->on = ! slot->on.load();
        repaint();
    };
    addAndMakeVisible (onButton);
    if (dark)
    {
        sendBox = std::make_unique<ValueBox> (ParamBinding { &proc, slot, P::send }, "SEND", true);
        addAndMakeVisible (*sendBox);
    }
}

Knob* ModuleView::addKnob (int param, int size, String label, bool ring)
{
    auto b = bind (param);
    if (label.isEmpty()) label = b.spec().label;
    return own (std::make_unique<Knob> (b, label, size, dark, ring));
}

String ModuleView::whereText() const
{
    auto c = proc.getChain();
    const auto& v = dark ? c->bus : c->inserts;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i] == slot)
            return String (dark ? "FX BUS " : "INSERT ") + String ((int) i + 1) + " / " + String ((int) v.size());
    return {};
}

void ModuleView::resized()
{
    auto r = getLocalBounds().reduced (22, 18);
    auto head = r.removeFromTop (30);
    onButton.setBounds (head.removeFromRight (52).withSizeKeepingCentre (52, 26));
    if (sendBox) { head.removeFromRight (10); sendBox->setBounds (head.removeFromRight (110).withSizeKeepingCentre (110, 26)); }
    r.removeFromTop (14);
    bodyArea = r;
    layoutBody (r);
}

void ModuleView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    if (dark)
    {
        g.setColour (Theme::dark); g.fillRoundedRectangle (b, 10);
    }
    else
    {
        g.setColour (Theme::panel); g.fillRoundedRectangle (b, 10);
        g.setColour (Theme::border); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    }
    // accent line at the bottom
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (b, 10); g.reduceClipRegion (clip);
        g.setColour (Theme::accent); g.fillRect (b.withTop (b.getBottom() - 3));
    }
    onButton.txt = slot->on.load() ? "ON" : "OFF";
    onButton.active = slot->on.load();

    auto head = getLocalBounds().reduced (22, 18).removeFromTop (30).toFloat();
    float x = head.getX();
    if (showTitle)
    {
        auto f = Theme::title (22.0f);
        g.setColour (dark ? Theme::cream : Theme::text); g.setFont (f);
        String name = slot->info().name;
        // number duplicates ("Comp 2" style for a second copy)
        auto c = proc.getChain();
        const auto& v = dark ? c->bus : c->inserts;
        int count = 0, idx = 0;
        for (auto& o : v) if (o->type == slot->type) { ++count; if (o == slot) idx = count; }
        if (count > 1) name << " " << idx;
        g.drawText (name, head.withX (x), Justification::centredLeft);
        x += f.getStringWidthFloat (name) + 12;
    }
    g.setColour (dark ? Theme::light : Theme::muted2); g.setFont (Theme::body (11.0f));
    g.drawText (whereText(), head.withX (x), Justification::centredLeft);
    paintBody (g);
}

void EmptyView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1);
    Path p; p.addRoundedRectangle (b, 10);
    Path d; float dl[] = { 6, 5 }; PathStrokeType (2.0f).createDashedStroke (d, p, dl, 2);
    g.setColour (Theme::border2); g.fillPath (d);
    g.setColour (Theme::text); g.setFont (Theme::title (22.0f));
    g.drawText ("Empty chain", getLocalBounds().withSizeKeepingCentre (400, 30).translated (0, -20), Justification::centred);
    g.setColour (Theme::muted); g.setFont (Theme::body (13.0f));
    g.drawText ("Press + ADD to build your own vocal chain.", getLocalBounds().withSizeKeepingCentre (400, 20).translated (0, 10), Justification::centred);
}

namespace
{
    // dark display box helper
    void displayBox (Graphics& g, Rectangle<float> r, const String& label, const String& readout)
    {
        g.setColour (Theme::dark0); g.fillRoundedRectangle (r, 8);
        g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
        if (label.isNotEmpty()) g.drawText (label, r.reduced (12, 8), Justification::topLeft);
        g.setColour (Theme::accent); g.setFont (Theme::body (15.0f, true));
        if (readout.isNotEmpty()) g.drawText (readout, r.reduced (12, 6), Justification::topRight);
    }

    String noteName (int midi)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return n[((midi % 12) + 12) % 12];
    }

    void layoutRow (std::vector<Component*> comps, Rectangle<int> row)
    {
        if (comps.empty()) return;
        int total = 0; for (auto* c : comps) total += c->getWidth();
        int gap = jmax (0, (row.getWidth() - total) / (int) comps.size());
        int x = row.getX() + gap / 2;
        for (auto* c : comps) { c->setTopLeftPosition (x, row.getBottom() - c->getHeight()); x += c->getWidth() + gap; }
    }

    // =================================================================================
    //  Pitch correction
    // =================================================================================
    class NoteDisplay : public Component
    {
    public:
        explicit NoteDisplay (std::shared_ptr<Slot> s) : slot (std::move (s)) {}
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (Theme::dark0); g.fillRoundedRectangle (b, 8);
            b = b.reduced (22, 16);
            const float midi = slot->meter[0].load();
            const int key = roundToInt (slot->get (P::pKey));
            const bool minor = slot->get (P::pScale) > 0.5f;
            const int target = roundToInt (slot->meter[2].load());
            const bool voiced = midi > 0;

            auto left = b.removeFromLeft (150);
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            g.drawText ("NOTE", left.removeFromTop (14), Justification::centred);
            g.setColour (Theme::accent); g.setFont (Theme::title (62.0f));
            g.drawText (voiced ? noteName (target) : String ("-"), left.removeFromTop (70), Justification::centred);
            g.setColour (Theme::light); g.setFont (Theme::body (11.0f));
            if (voiced)
            {
                int c = roundToInt ((midi - (float) target) * 100.0f);
                g.drawText ("in " + String (c > 0 ? "+" : "") + String (c) + " ct  ->  out 0 ct", left.removeFromTop (16), Justification::centred);
            }
            b.removeFromLeft (24);

            static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 }, minorS[7] = { 0, 2, 3, 5, 7, 8, 10 };
            bool inScale[12] = {};
            for (int k = 0; k < 7; ++k) inScale[((minor ? minorS[k] : major[k]) + key) % 12] = true;
            auto cells = b.removeFromTop (34);
            const float cw = (cells.getWidth() - 11 * 4) / 12.0f;
            for (int i = 0; i < 12; ++i)
            {
                auto r = Rectangle<float> (cells.getX() + i * (cw + 4), cells.getY(), cw, 34);
                const bool now = voiced && ((target % 12) + 12) % 12 == i;
                g.setColour (now ? Theme::accent : inScale[i] ? Theme::dark3 : Theme::dark);
                g.fillRoundedRectangle (r, 5);
                if (! now && ! inScale[i]) { g.setColour (Theme::dark2); g.drawRoundedRectangle (r, 5, 1); }
                g.setColour (now ? Theme::dark : inScale[i] ? Theme::cream : Theme::muted);
                g.setFont (Theme::body (11.0f, true));
                g.drawText (noteName (i), r, Justification::centred);
            }
            b.removeFromTop (16);
            auto bar = b.removeFromTop (16);
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            g.drawText ("-50", bar.removeFromLeft (30), Justification::centredLeft);
            g.drawText ("+50", bar.removeFromRight (30), Justification::centredRight);
            auto tr = bar.withSizeKeepingCentre (bar.getWidth(), 8);
            g.setColour (Theme::dark2); g.fillRoundedRectangle (tr, 4);
            g.setColour (Theme::dark3); g.fillRect (Rectangle<float> (2, 16).withCentre (tr.getCentre()));
            if (voiced)
            {
                float c = jlimit (-50.0f, 50.0f, (midi - (float) target) * 100.0f);
                g.setColour (Theme::accent);
                g.fillEllipse (Rectangle<float> (14, 14).withCentre ({ tr.getCentreX() + c / 50.0f * tr.getWidth() / 2, tr.getCentreY() }));
            }
            b.removeFromTop (10);
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            g.drawText ("SCALE  " + noteName (key) + (minor ? " MINOR" : " MAJOR") + "  -  notes outside the scale are skipped",
                        b.removeFromTop (14), Justification::centredLeft);
        }
        std::shared_ptr<Slot> slot;
    };

    class PitchView : public ModuleView
    {
    public:
        PitchView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            scale = own (std::make_unique<Pills> (bind (P::pScale), false));
            keys = own (std::make_unique<Pills> (bind (P::pKey), false, 26.0f, true));
            notes = own (std::make_unique<NoteDisplay> (slot));
            k1 = addKnob (P::pSpeed, 88); k2 = addKnob (P::pTune, 88); k3 = addKnob (P::pFlow, 88);
            scale->onChange = keys->onChange = [this] { notes->repaint(); };
        }
        void layoutBody (Rectangle<int> r) override
        {
            scale->setBounds (r.removeFromTop (28).withWidth (scale->preferredWidth()));
            r.removeFromTop (12);
            auto kr = r.removeFromTop (26);
            keys->setBounds (kr.withTrimmedLeft (40).withWidth (keys->preferredWidth()));
            keyLabel = kr.removeFromLeft (40);
            r.removeFromTop (12);
            notes->setBounds (r.removeFromTop (150));
            r.removeFromTop (8);
            layoutRow ({ k1, k2, k3 }, r);
        }
        void paintBody (Graphics& g) override
        {
            g.setColour (Theme::muted); g.setFont (Theme::body (10.0f));
            g.drawText ("KEY", keyLabel, Justification::centredLeft);
        }
        void tick() override { notes->repaint(); }
        Pills *scale, *keys; NoteDisplay* notes; Knob *k1, *k2, *k3; Rectangle<int> keyLabel;
    };

    // =================================================================================
    //  Noise gate
    // =================================================================================
    class GateView : public ModuleView
    {
    public:
        GateView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            showTitle = false;
            slider = own (std::make_unique<HFader> (bind (P::gReduction), "NOISE REDUCTION", false, "0 dB - OFF", "-20 dB - MAX"));
            slider->bigBox = true; slider->negativeDisplay = true;
            fade = addKnob (P::gFade, 76); att = addKnob (P::gAttack, 76);
        }
        void layoutBody (Rectangle<int> r) override
        {
            slider->setBounds (r.removeFromTop (150));
            r.removeFromTop (20);
            layoutRow ({ fade, att }, r.removeFromTop (130).withSizeKeepingCentre (400, 130));
            grArea = r.removeFromTop (40);
        }
        void paintBody (Graphics& g) override
        {
            float gr = slot->meter[0].load();
            g.setColour (Theme::muted); g.setFont (Theme::body (11.0f));
            g.drawText ("NOISE REMOVED NOW: " + String (gr, 1) + " dB", grArea, Justification::centred);
        }
        void tick() override { repaint (grArea); }
        HFader* slider; Knob *fade, *att; Rectangle<int> grArea;
    };

    // =================================================================================
    //  EQ
    // =================================================================================
    class EqGraph : public Component
    {
    public:
        EqGraph (QuickkProcessor& p, std::shared_ptr<Slot> s) : proc (p), slot (std::move (s)) {}
        std::function<void (int)> onSelect;
        int selected = 4;

        float xForFreq (float f) const { auto r = plot(); return r.getX() + r.getWidth() * (std::log (f / 20.0f) / std::log (1000.0f)); }
        float freqForX (float x) const { auto r = plot(); return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
        float yForDb (float db) const { auto r = plot(); return r.getCentreY() - db / 18.0f * r.getHeight() * 0.5f; }
        float dbForY (float y) const { auto r = plot(); return (r.getCentreY() - y) / (r.getHeight() * 0.5f) * 18.0f; }
        Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (26, 14).withTrimmedRight (14); }

        Point<float> nodePos (int b) const
        {
            const int base = b * P::kBandStride;
            const int shape = roundToInt (slot->get (base + P::bShape));
            float f = slot->get (base + P::bFreq);
            float y = (shape == P::shLowCut || shape == P::shHighCut || shape == P::shNotch) ? yForDb (0) : yForDb (jlimit (-18.0f, 18.0f, slot->get (base + P::bGain)));
            return { xForFreq (f), y };
        }

        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (Theme::dark0); g.fillRoundedRectangle (b, 8);
            auto r = plot();
            g.setColour (Colour (0xFF1E1E1E));
            for (float f : { 100.0f, 1000.0f, 10000.0f }) g.drawVerticalLine ((int) xForFreq (f), r.getY(), r.getBottom());
            g.setColour (Colour (0xFF2E2E2E)); g.drawHorizontalLine ((int) yForDb (0), r.getX(), r.getRight());
            g.setColour (Theme::muted2); g.setFont (Theme::body (9.0f));
            for (auto [f, t] : std::initializer_list<std::pair<float, const char*>> { { 20, "20" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                                                       { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } })
                g.drawText (t, Rectangle<float> (xForFreq (f) - 15, b.getY() + 2, 30, 12), Justification::centred);
            for (int db : { 12, 6, 0, -6, -12 })
                g.drawText (String (db > 0 ? "+" : "") + String (db), Rectangle<float> (b.getX() + 2, yForDb ((float) db) - 6, 22, 12), Justification::centred);

            // total response
            const double sr = proc.getCurrentSampleRate() > 0 ? proc.getCurrentSampleRate() : 48000.0;
            Path curve, fill;
            const int N = 220;
            for (int i = 0; i <= N; ++i)
            {
                float x = r.getX() + r.getWidth() * i / (float) N;
                double f = freqForX (x), db = 0;
                for (int bnd = 0; bnd < 8; ++bnd) db += eqBandResponseDb (*slot, bnd, f, sr);
                float y = jlimit (r.getY() - 10, r.getBottom() + 10, yForDb ((float) db));
                if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, yForDb (0)); fill.lineTo (x, y); }
                else { curve.lineTo (x, y); fill.lineTo (x, y); }
            }
            fill.lineTo (r.getRight(), yForDb (0)); fill.closeSubPath();
            g.setColour (Theme::accent.withAlpha (0.12f)); g.fillPath (fill);
            g.setColour (Theme::accent); g.strokePath (curve, PathStrokeType (2.5f));

            static const char* labels[8] = { "LC", "1", "2", "3", "4", "5", "6", "HC" };
            for (int bnd = 0; bnd < 8; ++bnd)
            {
                auto p = nodePos (bnd);
                const bool on = slot->get (bnd * P::kBandStride + P::bOn) > 0.5f;
                auto nr = Rectangle<float> (26, 26).withCentre (p);
                if (bnd == selected)
                {
                    g.setColour (Colours::white.withAlpha (0.12f)); g.fillEllipse (nr.expanded (5));
                    g.setColour (Theme::accent); g.fillEllipse (nr);
                    g.setColour (Theme::dark);
                }
                else
                {
                    g.setColour (Theme::dark0); g.fillEllipse (nr);
                    g.setColour (on ? Theme::light : Theme::dark3); g.drawEllipse (nr.reduced (1), 2);
                    g.setColour (on ? Theme::cream : Theme::muted);
                }
                g.setFont (Theme::body (10.0f, true));
                g.drawText (labels[bnd], nr, Justification::centred);
            }
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            static const char* names[8] = { "LOW CUT", "MUD", "BODY", "BOX", "PRESENCE", "HARSH", "AIR", "HIGH CUT" };
            const int base = selected * P::kBandStride;
            g.drawText ("BAND " + String (labels[selected]) + " - " + names[selected] + " - " + getInfo (ModType::EQ).params[(size_t) base].format (slot->get (base))
                            + "   (drag points, wheel = width, double-click = on/off, right-click = shape)",
                        b.reduced (28, 8), Justification::bottomLeft);
        }

        int hit (Point<float> p) const
        {
            int best = -1; float bd = 18;
            for (int b = 0; b < 8; ++b) { float d = nodePos (b).getDistanceFrom (p); if (d < bd) { bd = d; best = b; } }
            return best;
        }
        void mouseDown (const MouseEvent& e) override
        {
            dragBand = hit (e.position);
            if (dragBand < 0) return;
            proc.pushUndo();
            selected = dragBand;
            if (onSelect) onSelect (dragBand);
            if (e.mods.isPopupMenu())
            {
                PopupMenu m;
                const auto& sp = getInfo (ModType::EQ).params[(size_t) (dragBand * P::kBandStride + P::bShape)];
                const int cur = roundToInt (slot->get (dragBand * P::kBandStride + P::bShape));
                for (int i = 0; i < (int) sp.choices.size(); ++i) m.addItem (i + 1, sp.choices[(size_t) i], true, i == cur);
                const int band = dragBand;
                m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, band] (int r)
                {
                    if (r > 0) { slot->set (band * P::kBandStride + P::bShape, (float) (r - 1)); if (onSelect) onSelect (band); repaint(); }
                });
                dragBand = -1;
            }
            repaint();
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (dragBand < 0) return;
            const int base = dragBand * P::kBandStride;
            slot->set (base + P::bFreq, jlimit (20.0f, 20000.0f, freqForX (e.position.x)));
            const int shape = roundToInt (slot->get (base + P::bShape));
            if (shape != P::shLowCut && shape != P::shHighCut && shape != P::shNotch)
                slot->set (base + P::bGain, jlimit (-24.0f, 24.0f, dbForY (e.position.y)));
            if (onSelect) onSelect (dragBand);
            repaint();
        }
        void mouseUp (const MouseEvent&) override { dragBand = -1; }
        void mouseDoubleClick (const MouseEvent& e) override
        {
            int b = hit (e.position);
            if (b < 0) return;
            const int idx = b * P::kBandStride + P::bOn;
            slot->set (idx, slot->get (idx) > 0.5f ? 0.0f : 1.0f);
            repaint();
        }
        void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
        {
            const int idx = selected * P::kBandStride + P::bQ;
            const auto& sp = getInfo (ModType::EQ).params[(size_t) idx];
            slot->set (idx, sp.fromNorm (jlimit (0.0f, 1.0f, sp.toNorm (slot->get (idx)) + w.deltaY * 0.1f)));
            if (onSelect) onSelect (selected);
            repaint();
        }
        QuickkProcessor& proc; std::shared_ptr<Slot> slot; int dragBand = -1;
    };

    class EqView : public ModuleView
    {
    public:
        EqView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            showTitle = true;
            graph = own (std::make_unique<EqGraph> (p, slot));
            graph->onSelect = [this] (int b) { if (b != band) selectBand (b); else refreshKnobs(); };
            static const char* labels[8] = { "LC", "1", "2", "3", "4", "5", "6", "HC" };
            for (int i = 0; i < 8; ++i)
            {
                auto* t = own (std::make_unique<FlatButton> (labels[i], FlatButton::Style::outline));
                t->onClick = [this, i] { selectBand (i); };
                tabs.push_back (t);
            }
            mix = own (std::make_unique<ValueBox> (bind (P::eqMix), "MIX", false));
            out = own (std::make_unique<ValueBox> (bind (P::eqOut), "OUTPUT", false));
            listen = own (std::make_unique<FlatButton> ("LISTEN", FlatButton::Style::outline));
            listen->onClick = [this]
            {
                const bool isOn = roundToInt (slot->get (P::eqListen)) == band;
                slot->set (P::eqListen, isOn ? -1.0f : (float) band);
                refreshKnobs();
            };
            static const char* st[3] = { "STEREO", "CENTER", "SIDES" };
            for (int i = 0; i < 3; ++i)
            {
                auto* bt = own (std::make_unique<FlatButton> (st[i], FlatButton::Style::outline));
                bt->fontSize = 9.5f;
                bt->onClick = [this, i] { proc.pushUndo(); slot->set (band * P::kBandStride + P::bStereo, (float) i); refreshKnobs(); };
                stereo.push_back (bt);
            }
            selectBand (4);
        }

        void selectBand (int b)
        {
            band = b;
            graph->selected = b;
            for (auto* k : knobs) { removeChildComponent (k); }
            owned.erase (std::remove_if (owned.begin(), owned.end(), [this] (auto& c) { return std::find (knobs.begin(), knobs.end(), c.get()) != knobs.end(); }), owned.end());
            knobs.clear();
            const int base = b * P::kBandStride;
            knobs.push_back (addKnob (base + P::bFreq, 54, "FREQ", true));
            knobs.push_back (addKnob (base + P::bGain, 54, "GAIN", true));
            knobs.push_back (addKnob (base + P::bQ, 54, "WIDTH", true));
            knobs.push_back (addKnob (base + P::bDyn, 54, "AUTO", true));
            knobs.push_back (addKnob (base + P::bThr, 74, "TRIGGER", true));
            knobs.push_back (addKnob (base + P::bSpeed, 54, "SPEED", true));
            for (auto* k : knobs) static_cast<Knob*> (k)->onChange = [this] { graph->repaint(); };
            if (! bodyArea.isEmpty()) layoutBody (bodyArea);
            refreshKnobs();
        }
        void refreshKnobs()
        {
            for (int i = 0; i < 8; ++i) tabs[(size_t) i]->active = i == band;
            listen->active = roundToInt (slot->get (P::eqListen)) == band;
            const int st = roundToInt (slot->get (band * P::kBandStride + P::bStereo));
            for (int i = 0; i < 3; ++i) stereo[(size_t) i]->active = i == st;
            for (auto* k : knobs) k->repaint();
            repaint();
        }
        void layoutBody (Rectangle<int> r) override
        {
            graph->setBounds (r.removeFromTop (210));
            r.removeFromTop (10);
            auto row = r.removeFromTop (28);
            for (auto* t : tabs) { t->setBounds (row.removeFromLeft (40)); row.removeFromLeft (6); }
            out->setBounds (row.removeFromRight (130));
            row.removeFromRight (10);
            mix->setBounds (row.removeFromRight (100));
            r.removeFromTop (12);
            auto left = r.removeFromLeft (92);
            listen->setBounds (left.removeFromTop (28));
            left.removeFromTop (6);
            for (auto* s : stereo) { s->setBounds (left.removeFromTop (22)); left.removeFromTop (4); }
            std::vector<Component*> ks (knobs.begin(), knobs.end());
            for (auto* k : ks) k->setSize (k->getWidth() - 4, k->getHeight());
            layoutRow (ks, r);
        }
        void tick() override {}
        EqGraph* graph; std::vector<FlatButton*> tabs, stereo; ValueBox *mix, *out; FlatButton* listen;
        std::vector<Component*> knobs; int band = 4;
    };

    // =================================================================================
    //  Compressor
    // =================================================================================
    class CompView : public ModuleView
    {
    public:
        CompView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            thr = own (std::make_unique<VFader> (bind (P::cThr), "THRESHOLD", false));
            gain = own (std::make_unique<VFader> (bind (P::cGain), "GAIN", false));
            ratio = addKnob (P::cRatio, 124, "RATIO", true);
            att = own (std::make_unique<HFader> (bind (P::cAttack), "ATTACK", false));
            rel = own (std::make_unique<HFader> (bind (P::cRelease), "RELEASE", false));
        }
        void layoutBody (Rectangle<int> r) override
        {
            grArea = r.removeFromTop (20);
            r.removeFromTop (10);
            auto row = r.withSizeKeepingCentre (r.getWidth(), jmin (r.getHeight(), 320));
            thr->setBounds (row.removeFromLeft (90));
            gain->setBounds (row.removeFromRight (90));
            row.reduce (20, 0);
            auto mid = row.removeFromLeft (row.getWidth() / 2);
            ratio->setCentrePosition (mid.getCentreX(), mid.getCentreY());
            auto right = row.withSizeKeepingCentre (row.getWidth(), 170);
            att->setBounds (right.removeFromTop (60));
            right.removeFromTop (40);
            rel->setBounds (right.removeFromTop (60));
        }
        void paintBody (Graphics& g) override
        {
            g.setColour (Theme::muted); g.setFont (Theme::body (11.0f));
            g.drawText ("GAIN REDUCTION  " + String (-slot->meter[0].load(), 1) + " dB", grArea, Justification::centredRight);
        }
        void tick() override { repaint (grArea); }
        VFader *thr, *gain; Knob* ratio; HFader *att, *rel; Rectangle<int> grArea;
    };

    // =================================================================================
    //  Comp 2 (LED arc)
    // =================================================================================
    class LedArc : public Component
    {
    public:
        explicit LedArc (std::shared_ptr<Slot> s) : slot (std::move (s)) {}
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            ColourGradient bg (Theme::dark2, b.getCentreX(), b.getBottom(), Theme::dark0, b.getCentreX(), b.getY() - 40, true);
            g.setGradientFill (bg); g.fillRoundedRectangle (b, 10);
            const float gr = slot->meter[0].load();
            const float level = jlimit (0.0f, 1.0f, (qdsp::gainToDb (slot->meter[1].load()) + 40.0f) / 40.0f);
            shown = shown * 0.7f + level * 0.3f;
            grShown = grShown * 0.7f + gr * 0.3f;
            const float cx = b.getCentreX(), cy = b.getBottom() - 12;
            const float r1 = jmin (b.getHeight() - 52, b.getWidth() * 0.3f), r2 = r1 + 20;
            const int N = 28;
            for (int i = 0; i < N; ++i)
            {
                float a0 = MathConstants<float>::pi * (-0.75f + 1.5f * i / N), a1 = MathConstants<float>::pi * (-0.75f + 1.5f * (i + 0.8f) / N);
                Path seg;
                seg.addCentredArc (cx, cy, r2, r2, 0, a0, a1, true);
                seg.addCentredArc (cx, cy, r1, r1, 0, a1, a0, false);
                seg.closeSubPath();
                const bool lit = (float) i / N < shown;
                g.setColour (lit ? Theme::accent.withAlpha (0.35f + 0.65f * (float) i / N) : Theme::dark2);
                g.fillPath (seg);
            }
            // gain-reduction arc
            Path grArc, grBg;
            const float r3 = r1 - 18;
            grBg.addCentredArc (cx, cy, r3, r3, 0, -MathConstants<float>::pi * 0.75f, MathConstants<float>::pi * 0.75f, true);
            g.setColour (Theme::dark2); g.strokePath (grBg, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            const float grN = jlimit (0.0f, 1.0f, grShown / 20.0f);
            if (grN > 0.002f)
            {
                grArc.addCentredArc (cx, cy, r3, r3, 0, -MathConstants<float>::pi * 0.75f, -MathConstants<float>::pi * 0.75f + MathConstants<float>::pi * 1.5f * grN, true);
                g.setColour (Theme::cream); g.strokePath (grArc, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            const float na = MathConstants<float>::pi * (-0.75f + 1.5f * shown);
            g.setColour (Theme::cream);
            g.drawLine (cx, cy, cx + std::sin (na) * (r1 - 8), cy - std::cos (na) * (r1 - 8), 3.0f);
            g.setColour (Theme::accent); g.fillEllipse (Rectangle<float> (12, 12).withCentre ({ cx + std::sin (na) * (r2 - 10), cy - std::cos (na) * (r2 - 10) }));
            g.setColour (Theme::dark); g.fillEllipse (Rectangle<float> (30, 30).withCentre ({ cx, cy }));
            g.setColour (Theme::accent); g.drawEllipse (Rectangle<float> (30, 30).withCentre ({ cx, cy }), 2);
            g.setColour (Theme::light); g.setFont (Theme::title (13.0f));
            g.drawText ("LEVEL", Rectangle<float> (cx - 60, cy - 44, 120, 16), Justification::centred);
        }
        std::shared_ptr<Slot> slot; float shown = 0, grShown = 0;
    };

    class Comp2View : public ModuleView
    {
    public:
        Comp2View (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            arc = own (std::make_unique<LedArc> (slot));
            k1 = addKnob (P::oPeak, 92); k2 = addKnob (P::oGain, 92); k3 = addKnob (P::oMix, 58);
        }
        void layoutBody (Rectangle<int> r) override
        {
            arc->setBounds (r.removeFromTop (190));
            r.removeFromTop (16);
            layoutRow ({ k1, k2, k3 }, r.removeFromTop (140).withSizeKeepingCentre (520, 140));
        }
        void tick() override { arc->repaint(); }
        LedArc* arc; Knob *k1, *k2, *k3;
    };

    // =================================================================================
    //  De-esser
    // =================================================================================
    class DeEssDisplay : public Component
    {
    public:
        explicit DeEssDisplay (std::shared_ptr<Slot> s) : slot (std::move (s)) { hist.assign (120, 0.0f); }
        void push() { hist.erase (hist.begin()); hist.push_back (slot->meter[0].load()); repaint(); }
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const float red = hist.back();
            displayBox (g, b, "S REDUCTION (DETECTION " + getInfo (ModType::DeEss).params[P::dHp].format (slot->get (P::dHp)) + " - "
                                  + getInfo (ModType::DeEss).params[P::dLp].format (slot->get (P::dLp)) + ")",
                        String (-red, 1) + " dB");
            auto r = b.reduced (14, 28);
            const float w = r.getWidth() / (float) hist.size();
            for (size_t i = 0; i < hist.size(); ++i)
            {
                float h = jlimit (0.0f, 1.0f, hist[i] / 20.0f) * r.getHeight();
                g.setColour (Theme::accent.withAlpha (0.4f + 0.6f * (float) i / (float) hist.size()));
                g.fillRoundedRectangle (Rectangle<float> (r.getX() + i * w + 1, r.getY(), jmax (1.0f, w - 2), jmax (2.0f, h)), 1.5f);
            }
        }
        std::shared_ptr<Slot> slot; std::vector<float> hist;
    };

    class DeEssView : public ModuleView
    {
    public:
        DeEssView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            disp = own (std::make_unique<DeEssDisplay> (slot));
            thr = own (std::make_unique<VFader> (bind (P::dThr), "THRESHOLD", false));
            cut = own (std::make_unique<HFader> (bind (P::dRange), "S-CUT", false, "0 dB", "-20 dB"));
            hp = addKnob (P::dHp, 66); lp = addKnob (P::dLp, 66);
        }
        void layoutBody (Rectangle<int> r) override
        {
            disp->setBounds (r.removeFromTop (140));
            r.removeFromTop (14);
            auto row = r.removeFromTop (230);
            thr->setBounds (row.removeFromLeft (90));
            row.removeFromLeft (20);
            auto knobsR = row.removeFromRight (220);
            layoutRow ({ hp, lp }, knobsR.withSizeKeepingCentre (220, hp->getHeight()));
            cut->setBounds (row.withSizeKeepingCentre (row.getWidth() - 20, 80));
        }
        void tick() override { disp->push(); }
        DeEssDisplay* disp; VFader* thr; HFader* cut; Knob *hp, *lp;
    };

    // =================================================================================
    //  Saturation (harmonics) and Exciter (air hills)
    // =================================================================================
    class SatDisplay : public Component
    {
    public:
        explicit SatDisplay (std::shared_ptr<Slot> s) : slot (std::move (s)) {}
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            displayBox (g, b, "HARMONICS ADDED", "HEAT " + String (roundToInt (slot->get (P::sHeat))) + "%");
            const float heat = slot->get (P::sHeat) / 100.0f;
            const int mode = roundToInt (slot->get (P::sMode));
            auto r = b.reduced (60, 30).withTrimmedTop (6);
            const int N = 8;
            const float w = r.getWidth() / N;
            g.setColour (Colour (0xFF3A3A3A)); g.drawHorizontalLine ((int) r.getBottom(), r.getX() - 20, r.getRight() + 20);
            for (int i = 0; i < N; ++i)
            {
                float h;
                if (i == 0) h = 1.0f;
                else
                {
                    const bool even = (i % 2) == 1;      // 2nd, 4th... harmonic
                    float base = std::pow (0.62f, (float) i);
                    float weight = mode == 1 ? (even ? 1.3f : 0.6f) : mode == 0 ? (even ? 0.5f : 1.2f) : 0.9f;
                    h = jlimit (0.02f, 0.9f, base * weight * (0.15f + 1.6f * heat));
                }
                auto bar = Rectangle<float> (r.getX() + i * w + w * 0.25f, r.getBottom() - h * r.getHeight(), w * 0.5f, h * r.getHeight());
                g.setColour (Theme::accent.withAlpha (0.12f)); g.fillRoundedRectangle (bar, 6);
                g.setColour (Theme::accent); g.drawRoundedRectangle (bar, 6, 2.5f);
            }
        }
        std::shared_ptr<Slot> slot;
    };

    class SatView : public ModuleView
    {
    public:
        SatView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            mode = own (std::make_unique<Pills> (bind (P::sMode), false));
            disp = own (std::make_unique<SatDisplay> (slot));
            mode->onChange = [this] { disp->repaint(); };
            k1 = addKnob (P::sHeat, 72); k2 = addKnob (P::sColor, 60); k3 = addKnob (P::sBlend, 60);
            for (auto* k : { k1, k2, k3 }) k->onChange = [this] { disp->repaint(); };
        }
        void layoutBody (Rectangle<int> r) override
        {
            mode->setBounds (r.removeFromTop (28).withWidth (mode->preferredWidth()));
            r.removeFromTop (14);
            disp->setBounds (r.removeFromTop (160));
            r.removeFromTop (14);
            layoutRow ({ k1, k2, k3 }, r.removeFromTop (130).withSizeKeepingCentre (480, 130));
        }
        Pills* mode; SatDisplay* disp; Knob *k1, *k2, *k3;
    };

    class AirDisplay : public Component
    {
    public:
        explicit AirDisplay (std::shared_ptr<Slot> s) : slot (std::move (s)) {}
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            displayBox (g, b, "MID AIR  -  HIGH AIR", "MID " + String (roundToInt (slot->get (P::xMid))) + "  -  HIGH " + String (roundToInt (slot->get (P::xHigh))));
            auto r = b.reduced (30, 28);
            g.setColour (Colour (0xFF3A3A3A)); g.drawHorizontalLine ((int) r.getBottom(), r.getX(), r.getRight());
            auto hill = [&] (float centre, float width, float height)
            {
                Path p;
                for (int i = 0; i <= 60; ++i)
                {
                    float x = centre - width + 2 * width * i / 60.0f;
                    float y = r.getBottom() - height * std::exp (-std::pow ((x - centre) / (width / 2.2f), 2.0f));
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                Path f (p); f.lineTo (centre + width, r.getBottom()); f.lineTo (centre - width, r.getBottom()); f.closeSubPath();
                g.setColour (Theme::accent.withAlpha (0.14f)); g.fillPath (f);
                g.setColour (Theme::accent); g.strokePath (p, PathStrokeType (3.0f));
            };
            const float mid = slot->get (P::xMid) / 100.0f, high = slot->get (P::xHigh) / 100.0f;
            hill (r.getX() + r.getWidth() * 0.56f, r.getWidth() * 0.19f, 4 + mid * r.getHeight() * 0.75f);
            hill (r.getX() + r.getWidth() * 0.80f, r.getWidth() * 0.17f, 4 + high * r.getHeight() * 0.98f);
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            g.drawText ("MID AIR", Rectangle<float> (r.getX() + r.getWidth() * 0.56f - 40, r.getBottom() + 2, 80, 14), Justification::centred);
            g.drawText ("HIGH AIR", Rectangle<float> (r.getX() + r.getWidth() * 0.80f - 40, r.getBottom() + 2, 80, 14), Justification::centred);
        }
        std::shared_ptr<Slot> slot;
    };

    class ExciterView : public ModuleView
    {
    public:
        ExciterView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            disp = own (std::make_unique<AirDisplay> (slot));
            k1 = addKnob (P::xMid, 72); k2 = addKnob (P::xHigh, 72); k3 = addKnob (P::xTrim, 58);
            for (auto* k : { k1, k2, k3 }) k->onChange = [this] { disp->repaint(); };
        }
        void layoutBody (Rectangle<int> r) override
        {
            disp->setBounds (r.removeFromTop (180));
            r.removeFromTop (20);
            layoutRow ({ k1, k2, k3 }, r.removeFromTop (130).withSizeKeepingCentre (480, 130));
        }
        AirDisplay* disp; Knob *k1, *k2, *k3;
    };

    // =================================================================================
    //  Limiter
    // =================================================================================
    class LimiterDisplay : public Component
    {
    public:
        LimiterDisplay (QuickkProcessor& p, std::shared_ptr<Slot> s) : proc (p), slot (std::move (s)) { in.assign (160, 0.0f); out.assign (160, 0.0f); }
        void push()
        {
            in.erase (in.begin()); in.push_back (slot->meter[1].load());
            out.erase (out.begin()); out.push_back (slot->meter[2].load());
            repaint();
        }
        float yFor (float amp, bool top) const
        {
            auto r = getLocalBounds().toFloat().reduced (0, 12);
            float h = jlimit (0.0f, 1.25f, amp) / 1.25f * r.getHeight() * 0.5f;
            return top ? r.getCentreY() - h : r.getCentreY() + h;
        }
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (Theme::dark0); g.fillRoundedRectangle (b, 10);
            const float ceil = qdsp::dbToGain (slot->get (P::lCeiling));
            const float w = b.getWidth() / (float) in.size();
            Path ghostTop, ghostBot, fill;
            for (size_t i = 0; i < in.size(); ++i)
            {
                float x = b.getX() + i * w;
                if (i == 0) { ghostTop.startNewSubPath (x, yFor (in[i], true)); ghostBot.startNewSubPath (x, yFor (in[i], false)); }
                else { ghostTop.lineTo (x, yFor (in[i], true)); ghostBot.lineTo (x, yFor (in[i], false)); }
            }
            for (size_t i = 0; i < out.size(); ++i)
            {
                float x = b.getX() + i * w;
                if (i == 0) fill.startNewSubPath (x, yFor (out[i], true)); else fill.lineTo (x, yFor (out[i], true));
            }
            for (int i = (int) out.size() - 1; i >= 0; --i) fill.lineTo (b.getX() + i * w, yFor (out[(size_t) i], false));
            fill.closeSubPath();
            float dl[] = { 3, 4 };
            Path d1, d2;
            PathStrokeType (1.5f).createDashedStroke (d1, ghostTop, dl, 2); PathStrokeType (1.5f).createDashedStroke (d2, ghostBot, dl, 2);
            g.setColour (Colour (0xFF5A5852)); g.fillPath (d1); g.fillPath (d2);
            g.setColour (Theme::accent.withAlpha (0.85f)); g.fillPath (fill);
            g.setColour (Theme::cream);
            ceilY = yFor (ceil, true);
            g.drawHorizontalLine ((int) ceilY, b.getX(), b.getRight());
            g.drawHorizontalLine ((int) yFor (ceil, false), b.getX(), b.getRight());
            auto tag = Rectangle<float> (150, 22).withRightX (b.getRight() - 12).withY (ceilY - 11);
            g.fillRoundedRectangle (tag, 11);
            g.setColour (Theme::dark); g.setFont (Theme::body (11.0f, true));
            g.drawText ("CEILING " + String (slot->get (P::lCeiling), 1) + " dB  (drag)", tag, Justification::centred);
            g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
            g.drawText ("DASHED = PEAKS CAUGHT BY THE LIMITER", b.reduced (12, 8), Justification::bottomLeft);
        }
        void mouseDown (const MouseEvent&) override { proc.pushUndo(); }
        void mouseDrag (const MouseEvent& e) override
        {
            auto r = getLocalBounds().toFloat().reduced (0, 12);
            float amp = jlimit (0.0f, 1.25f, (r.getCentreY() - e.position.y) / (r.getHeight() * 0.5f) * 1.25f);
            slot->set (P::lCeiling, jlimit (-12.0f, 0.0f, qdsp::gainToDb (amp)));
            repaint();
        }
        QuickkProcessor& proc; std::shared_ptr<Slot> slot; std::vector<float> in, out; float ceilY = 0;
    };

    class LimiterView : public ModuleView
    {
    public:
        LimiterView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            disp = own (std::make_unique<LimiterDisplay> (p, slot));
            disp->setMouseCursor (MouseCursor::UpDownResizeCursor);
            gain = own (std::make_unique<PillFader> (bind (P::lGain), "GAIN", false));
            xy = own (std::make_unique<XYPad> (bind (P::lAttack), bind (P::lRelease), "ATTACK <->  -  RELEASE (up/down)", false));
        }
        void layoutBody (Rectangle<int> r) override
        {
            disp->setBounds (r.removeFromTop (180));
            r.removeFromTop (18);
            auto row = r.removeFromTop (190);
            gain->setBounds (row.removeFromLeft (90));
            row.removeFromLeft (22);
            xy->setBounds (row);
        }
        void tick() override { disp->push(); }
        LimiterDisplay* disp; PillFader* gain; XYPad* xy;
    };

    // =================================================================================
    //  FX bus modules (one layout for all)
    // =================================================================================
    class BusDisplay : public Component
    {
    public:
        explicit BusDisplay (std::shared_ptr<Slot> s) : slot (std::move (s)) {}
        float phase = 0;
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const auto& inf = slot->info();
            String readout;
            switch (slot->type)
            {
                case ModType::Reverb:  readout = inf.params[P::rvDecay].format (slot->get (P::rvDecay)); break;
                case ModType::Delay:   readout = inf.params[P::mode].format (slot->get (P::mode)); break;
                case ModType::Doubler: readout = inf.params[P::dbWidth].format (slot->get (P::dbWidth)); break;
                case ModType::Oktav:   readout = "+12 / -12"; break;
                case ModType::Filter:  readout = inf.params[P::fiCutoff].format (slot->get (P::fiCutoff)); break;
                default:               readout = inf.params[2].format (slot->get (2)); break;
            }
            static const char* views[] = { "DECAY TAIL", "ECHO TAPS", "STEREO SPREAD", "VOICES (IN KEY)", "LFO", "COMB FILTER", "NOTCHES", "FILTER CURVE" };
            displayBox (g, b, views[(int) slot->type - kNumInsertTypes], readout);
            auto r = b.reduced (16, 30).withTrimmedTop (4);
            Path p;
            const int N = 160;
            auto at = [&] (int i, float y01) { float x = r.getX() + r.getWidth() * i / (float) N; float y = r.getY() + r.getHeight() * (1 - y01); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); };
            switch (slot->type)
            {
                case ModType::Reverb:
                {
                    float decay = slot->get (P::rvDecay);
                    for (int i = 0; i <= N; ++i) { float t = i / (float) N; at (i, 0.92f * std::exp (-t * 6.0f / jmax (0.3f, decay * 0.6f))); }
                    break;
                }
                case ModType::Delay:
                {
                    float fb = slot->get (P::dlFeedback) / 100.0f;
                    float h = 0.92f;
                    for (int k = 0; k < 6; ++k)
                    {
                        float x = r.getX() + r.getWidth() * (0.06f + k * 0.17f);
                        g.setColour (Theme::accent.withAlpha (k == 0 ? 1.0f : 0.85f));
                        g.drawLine (x, r.getBottom(), x, r.getBottom() - h * r.getHeight(), 3.0f);
                        h *= jmax (0.05f, fb);
                    }
                    g.setColour (Theme::dark3); g.drawHorizontalLine ((int) r.getBottom(), r.getX(), r.getRight());
                    return;
                }
                case ModType::Oktav:
                {
                    for (float y : { 0.15f, 0.5f, 0.85f })
                    {
                        g.setColour (y == 0.5f ? Theme::dark3 : Theme::accent);
                        g.drawLine (r.getX(), r.getY() + r.getHeight() * y, r.getRight(), r.getY() + r.getHeight() * y, y == 0.5f ? 2.0f : 3.0f);
                    }
                    g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
                    g.drawText ("HIGH +12", r.withHeight (14).translated (0, r.getHeight() * 0.15f - 18), Justification::centredLeft);
                    g.drawText ("YOUR VOICE", r.withHeight (14).translated (0, r.getHeight() * 0.5f - 18), Justification::centredLeft);
                    g.drawText ("LOW -12", r.withHeight (14).translated (0, r.getHeight() * 0.85f - 18), Justification::centredLeft);
                    return;
                }
                case ModType::Filter:
                {
                    const int type = roundToInt (slot->get (P::mode));
                    const float fc = std::log (slot->get (P::fiCutoff) / 20.0f) / std::log (1000.0f);
                    const float res = slot->get (P::fiRes) / 100.0f;
                    for (int i = 0; i <= N; ++i)
                    {
                        float x = i / (float) N, d = (x - fc) * 6.0f, y;
                        float bump = res * 0.25f * std::exp (-d * d * 4);
                        if (type == 0) y = (x < fc ? 0.6f : 0.6f - (x - fc) * 2.2f) + bump;
                        else if (type == 1) y = (x > fc ? 0.6f : 0.6f - (fc - x) * 2.2f) + bump;
                        else if (type == 2) y = 0.6f - std::abs (x - fc) * 2.2f + bump;
                        else y = 0.6f - 0.55f * std::exp (-d * d * 3);
                        at (i, jlimit (0.02f, 0.98f, y));
                    }
                    break;
                }
                default:
                {
                    // moving LFO style waves for doubler / chorus / flanger / phaser
                    const float rate = slot->type == ModType::Doubler ? 0.3f : slot->get (2);
                    for (int i = 0; i <= N; ++i)
                    {
                        float t = i / (float) N;
                        float y = 0.5f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * (1.5f + rate) + phase));
                        if (slot->type == ModType::Flanger) y = 0.5f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * 9 + phase)) * (0.5f + 0.5f * std::sin (MathConstants<float>::twoPi * (t + phase)));
                        if (slot->type == ModType::Phaser) y = 0.75f - 0.55f * std::pow (std::abs (std::sin (MathConstants<float>::twoPi * (t * 2.5f + phase))), 6.0f);
                        at (i, y);
                    }
                    break;
                }
            }
            g.setColour (Theme::accent); g.strokePath (p, PathStrokeType (2.5f));
        }
        std::shared_ptr<Slot> slot;
    };

    class BusView : public ModuleView
    {
    public:
        BusView (QuickkProcessor& p, std::shared_ptr<Slot> s) : ModuleView (p, s)
        {
            disp = own (std::make_unique<BusDisplay> (slot));
            const auto& inf = slot->info();
            for (int i = 1; i < (int) inf.params.size(); ++i)
            {
                if (inf.params[(size_t) i].isChoice())
                {
                    auto* pl = own (std::make_unique<Pills> (bind (i), true));
                    pl->onChange = [this] { disp->repaint(); };
                    pills.push_back (pl);
                }
                else
                {
                    auto* k = addKnob (i, 58);
                    k->onChange = [this] { disp->repaint(); };
                    knobs.push_back (k);
                }
            }
        }
        void layoutBody (Rectangle<int> r) override
        {
            auto row = r.removeFromTop (28);
            for (auto* pl : pills) { pl->setBounds (row.removeFromLeft (pl->preferredWidth())); row.removeFromLeft (14); }
            r.removeFromTop (14);
            disp->setBounds (r.removeFromTop (170));
            r.removeFromTop (16);
            std::vector<Component*> ks (knobs.begin(), knobs.end());
            for (auto* k : ks) k->setSize (96, k->getHeight());
            layoutRow (ks, r.removeFromTop (110));
        }
        void tick() override
        {
            if (slot->type == ModType::Chorus || slot->type == ModType::Flanger || slot->type == ModType::Phaser || slot->type == ModType::Doubler)
            {
                disp->phase += 0.004f * (slot->type == ModType::Doubler ? 0.3f : jmax (0.1f, slot->get (2)));
                if (disp->phase > 1) disp->phase -= 1;
                disp->repaint();
            }
        }
        BusDisplay* disp; std::vector<Pills*> pills; std::vector<Knob*> knobs;
    };
}

std::unique_ptr<ModuleView> createModuleView (QuickkProcessor& p, std::shared_ptr<Slot> s)
{
    switch (s->type)
    {
        case ModType::Pitch:   return std::make_unique<PitchView> (p, s);
        case ModType::Gate:    return std::make_unique<GateView> (p, s);
        case ModType::EQ:      return std::make_unique<EqView> (p, s);
        case ModType::Comp:    return std::make_unique<CompView> (p, s);
        case ModType::Comp2:   return std::make_unique<Comp2View> (p, s);
        case ModType::DeEss:   return std::make_unique<DeEssView> (p, s);
        case ModType::Sat:     return std::make_unique<SatView> (p, s);
        case ModType::Exciter: return std::make_unique<ExciterView> (p, s);
        case ModType::Limiter: return std::make_unique<LimiterView> (p, s);
        default:               return std::make_unique<BusView> (p, s);
    }
}
