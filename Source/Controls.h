#pragma once
#include "PluginProcessor.h"

// =====================================================================================
//  Look: grey + cream panels, dark knobs, one accent colour (pink).
// =====================================================================================
namespace Theme
{
    const juce::Colour bg      { 0xFFDCD9D2 };
    const juce::Colour panel   { 0xFFF2F0EA };
    const juce::Colour border  { 0xFFC9C5BC };
    const juce::Colour border2 { 0xFFB8B4AB };
    const juce::Colour dark0   { 0xFF0E0E0E };
    const juce::Colour dark    { 0xFF1C1C1C };
    const juce::Colour dark2   { 0xFF2A2A2A };
    const juce::Colour dark3   { 0xFF3A3A3A };
    const juce::Colour knobHi  { 0xFF4A4A4A };
    const juce::Colour text    { 0xFF1C1C1C };
    const juce::Colour muted   { 0xFF55524C };
    const juce::Colour muted2  { 0xFF7A776F };
    const juce::Colour faint   { 0xFF8C887F };
    const juce::Colour light   { 0xFFA8A59D };
    const juce::Colour cream   { 0xFFF2F0EA };
    const juce::Colour green   { 0xFF3BB273 };
    const juce::Colour orange  { 0xFFFF6A1A };
    const juce::Colour red     { 0xFFE5484D };
    const juce::Colour accent  { 0xFFFF3D9A };

    juce::Font title (float size);          // Space Grotesk Bold
    juce::Font medium (float size);         // Space Grotesk Medium
    juce::Font body (float size, bool bold = false);
}

// A link between a control and one parameter of one slot.
struct ParamBinding
{
    QuickkProcessor* proc = nullptr;
    std::shared_ptr<Slot> slot;
    int index = 0;

    bool valid() const { return proc != nullptr && slot != nullptr; }
    const ParamSpec& spec() const { return slot->info().params[(size_t) index]; }
    float get() const { return slot->get (index); }
    void set (float v) const { const auto& s = spec(); slot->set (index, juce::jlimit (s.min, s.max, v)); }
    float norm() const { return spec().toNorm (get()); }
    void setNorm (float n) const { set (spec().fromNorm (n)); }
    juce::String text() const { return spec().format (get()); }
    void begin() const { if (proc) proc->pushUndo(); }
    void reset() const { begin(); set (spec().def); }
};

// Base for all drag controls: vertical/horizontal drag changes the normalised value.
class DragControl : public juce::Component
{
public:
    DragControl (ParamBinding b, juce::String label, bool darkPanel);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    ParamBinding binding;
    juce::String label;
    bool dark;
    std::function<void()> onChange;
protected:
    enum class Axis { vertical, horizontal, both };
    Axis axis = Axis::vertical;
    float startNorm = 0;
    juce::Point<float> startPos;
    float sensitivity = 200.0f;
    juce::Colour labelColour() const { return dark ? Theme::light : Theme::muted; }
    juce::Colour valueColour() const { return dark ? Theme::cream : Theme::text; }
};

class Knob : public DragControl
{
public:
    Knob (ParamBinding b, juce::String label, int knobSize, bool darkPanel, bool ring = false);
    void paint (juce::Graphics&) override;
    int knobSize;
    bool ring;     // coloured ring around the knob
    static void drawKnob (juce::Graphics&, juce::Rectangle<float> r, float norm, bool dark, bool ring);
};

class VFader : public DragControl
{
public:
    VFader (ParamBinding b, juce::String label, bool darkPanel);
    void paint (juce::Graphics&) override;
};

class HFader : public DragControl
{
public:
    HFader (ParamBinding b, juce::String label, bool darkPanel, juce::String leftText = {}, juce::String rightText = {});
    void paint (juce::Graphics&) override;
    juce::String leftText, rightText;
    bool bigBox = false;          // big dark box style (Noise Gate)
    bool negativeDisplay = false; // show the value as "-x dB"
};

class PillFader : public DragControl
{
public:
    PillFader (ParamBinding b, juce::String label, bool darkPanel);
    void paint (juce::Graphics&) override;
};

class XYPad : public juce::Component
{
public:
    XYPad (ParamBinding x, ParamBinding y, juce::String label, bool darkPanel);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    ParamBinding bx, by;
    juce::String label;
    bool dark;
private:
    juce::Rectangle<float> padArea() const;
    void setFrom (juce::Point<float>);
};

// Small value box you drag up/down (EQ mix/output, bus send).
class ValueBox : public DragControl
{
public:
    ValueBox (ParamBinding b, juce::String label, bool darkPanel);
    void paint (juce::Graphics&) override;
};

// Row of pill buttons for a choice parameter.
class Pills : public juce::Component
{
public:
    Pills (ParamBinding b, bool darkPanel, float buttonHeight = 28.0f, bool square = false);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int preferredWidth() const;
    ParamBinding binding;
    bool dark, square;
    float h;
    std::function<void()> onChange;
private:
    std::vector<juce::Rectangle<float>> boxes() const;
};

// Simple flat button with text, drawn in the QUICKK style.
class FlatButton : public juce::Component
{
public:
    enum class Style { header, headerAccent, outline, dashed, darkPill, accentPill };
    FlatButton (juce::String text, Style s) : txt (text), style (s) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (isEnabled() && contains (e.getPosition()) && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::String txt;
    Style style;
    bool active = false;
    float fontSize = 12.0f;
    std::function<void()> onClick;
};
