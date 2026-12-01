#include "Controls.h"
#include "BinaryData.h"

using namespace juce;

// =====================================================================================
//  Fonts
// =====================================================================================
namespace Theme
{
    static Typeface::Ptr boldFace()
    {
        static Typeface::Ptr t = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
        return t;
    }
    static Typeface::Ptr mediumFace()
    {
        static Typeface::Ptr t = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
        return t;
    }
    Font title (float size)  { return Font (boldFace()).withHeight (size); }
    Font medium (float size) { return Font (mediumFace()).withHeight (size); }
    Font body (float size, bool bold) { return Font (size, bold ? Font::bold : Font::plain); }
}

// =====================================================================================
//  DragControl
// =====================================================================================
DragControl::DragControl (ParamBinding b, String l, bool d) : binding (std::move (b)), label (std::move (l)), dark (d)
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void DragControl::mouseDown (const MouseEvent& e)
{
    if (! binding.valid()) return;
    binding.begin();
    startNorm = binding.norm();
    startPos = e.position;
}

void DragControl::mouseDrag (const MouseEvent& e)
{
    if (! binding.valid()) return;
    float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    float delta = 0;
    if (axis == Axis::vertical)        delta = (startPos.y - e.position.y) / sensitivity;
    else if (axis == Axis::horizontal) delta = (e.position.x - startPos.x) / sensitivity;
    binding.setNorm (jlimit (0.0f, 1.0f, startNorm + delta * fine));
    repaint();
    if (onChange) onChange();
}

void DragControl::mouseDoubleClick (const MouseEvent&)
{
    if (! binding.valid()) return;
    binding.reset();
    repaint();
    if (onChange) onChange();
}

void DragControl::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    if (! binding.valid()) return;
    binding.setNorm (jlimit (0.0f, 1.0f, binding.norm() + w.deltaY * 0.08f));
    repaint();
    if (onChange) onChange();
}

// =====================================================================================
//  Knob
// =====================================================================================
Knob::Knob (ParamBinding b, String l, int size, bool d, bool r) : DragControl (std::move (b), std::move (l), d), knobSize (size), ring (r)
{
    setSize (jmax (size + 8, 92), size + 44);
}

void Knob::drawKnob (Graphics& g, Rectangle<float> r, float norm, bool dark, bool ring)
{
    const float angle = MathConstants<float>::pi * (-0.75f + 1.5f * norm);
    if (ring)
    {
        auto rr = r.expanded (0);
        Path bgArc, valArc;
        float th = jmax (3.0f, r.getWidth() * 0.035f);
        bgArc.addCentredArc (rr.getCentreX(), rr.getCentreY(), rr.getWidth() / 2 - th / 2, rr.getHeight() / 2 - th / 2, 0,
                             -MathConstants<float>::pi * 0.75f, MathConstants<float>::pi * 0.75f, true);
        valArc.addCentredArc (rr.getCentreX(), rr.getCentreY(), rr.getWidth() / 2 - th / 2, rr.getHeight() / 2 - th / 2, 0,
                              -MathConstants<float>::pi * 0.75f, angle, true);
        g.setColour (dark ? Theme::dark3 : Theme::border);
        g.strokePath (bgArc, PathStrokeType (th, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Theme::accent);
        g.strokePath (valArc, PathStrokeType (th, PathStrokeType::curved, PathStrokeType::rounded));
        r = r.reduced (th * 2.2f);
    }
    if (! dark)
    {
        g.setColour (Theme::border2);
        g.fillEllipse (r.translated (0, 3));
    }
    ColourGradient grad (dark ? Colour (0xFF5A5A5A) : Theme::knobHi, r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.3f,
                         dark ? Theme::dark2 : Theme::dark, r.getRight(), r.getBottom(), true);
    g.setGradientFill (grad);
    g.fillEllipse (r);
    if (dark) { g.setColour (Colour (0xFF0E0E0E)); g.drawEllipse (r.translated (0, 1.5f), 1.0f); }

    const float cx = r.getCentreX(), cy = r.getCentreY(), rad = r.getWidth() / 2;
    const float inner = rad * 0.18f, outer = rad * 0.86f;
    Line<float> ln (cx + std::sin (angle) * inner, cy - std::cos (angle) * inner, cx + std::sin (angle) * outer, cy - std::cos (angle) * outer);
    g.setColour (Theme::accent);
    g.drawLine (ln, jmax (2.5f, rad * 0.09f));
}

void Knob::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto b = getLocalBounds().toFloat();
    auto kr = Rectangle<float> ((float) knobSize, (float) knobSize).withCentre ({ b.getCentreX(), 4.0f + knobSize / 2.0f });
    drawKnob (g, kr, binding.norm(), dark, ring);
    g.setColour (labelColour());
    g.setFont (Theme::body (10.5f));
    g.drawText (label, Rectangle<float> (0, kr.getBottom() + 8, b.getWidth(), 13), Justification::centred);
    g.setColour (valueColour());
    g.setFont (Theme::body (13.0f, true));
    g.drawText (binding.text(), Rectangle<float> (0, kr.getBottom() + 22, b.getWidth(), 16), Justification::centred);
}

// =====================================================================================
//  Faders
// =====================================================================================
VFader::VFader (ParamBinding b, String l, bool d) : DragControl (std::move (b), std::move (l), d) {}

void VFader::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto b = getLocalBounds().toFloat();
    g.setColour (labelColour()); g.setFont (Theme::body (10.5f));
    g.drawText (label, b.removeFromTop (16), Justification::centred);
    g.setColour (valueColour()); g.setFont (Theme::body (14.0f, true));
    g.drawText (binding.text(), b.removeFromBottom (20), Justification::centred);
    b.removeFromTop (12); b.removeFromBottom (14);
    auto track = Rectangle<float> (12, b.getHeight()).withCentre (b.getCentre());
    sensitivity = jmax (60.0f, track.getHeight());
    g.setColour (dark ? Theme::dark3 : Theme::border); g.fillRoundedRectangle (track, 6);
    float n = binding.norm();
    auto fill = track.withTop (track.getBottom() - track.getHeight() * n);
    g.setColour (Theme::accent); g.fillRoundedRectangle (fill, 6);
    auto thumb = Rectangle<float> (44, 20).withCentre ({ track.getCentreX(), fill.getY() });
    if (! dark) { g.setColour (Theme::border2); g.fillRoundedRectangle (thumb.translated (0, 2), 4); }
    g.setColour (dark ? Theme::cream : Theme::dark); g.fillRoundedRectangle (thumb, 4);
    g.setColour (Theme::accent); g.fillRect (Rectangle<float> (26, 2).withCentre (thumb.getCentre()));
}

HFader::HFader (ParamBinding b, String l, bool d, String lt, String rt) : DragControl (std::move (b), std::move (l), d), leftText (lt), rightText (rt)
{
    axis = Axis::horizontal;
    setMouseCursor (MouseCursor::LeftRightResizeCursor);
}

void HFader::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto b = getLocalBounds().toFloat();
    String value = negativeDisplay ? (binding.get() <= 0.05f ? String ("0 dB") : "-" + String (binding.get(), 1) + " dB") : binding.text();
    if (bigBox)
    {
        g.setColour (Theme::dark0); g.fillRoundedRectangle (b, 8);
        b = b.reduced (26, 20);
        auto top = b.removeFromTop (34);
        g.setColour (Theme::light); g.setFont (Theme::body (11.0f)); g.drawText (label, top, Justification::centredLeft);
        g.setColour (Theme::accent); g.setFont (Theme::title (28.0f)); g.drawText (value, top, Justification::centredRight);
        auto foot = b.removeFromBottom (14);
        g.setColour (Theme::light); g.setFont (Theme::body (10.0f));
        g.drawText (leftText, foot, Justification::centredLeft); g.drawText (rightText, foot, Justification::centredRight);
        auto track = Rectangle<float> (b.getWidth(), 14).withCentre (b.getCentre());
        sensitivity = track.getWidth();
        g.setColour (Theme::dark2); g.fillRoundedRectangle (track, 7);
        float n = binding.norm();
        g.setColour (Theme::accent); g.fillRoundedRectangle (track.withWidth (track.getWidth() * n), 7);
        auto thumb = Rectangle<float> (30, 30).withCentre ({ track.getX() + track.getWidth() * n, track.getCentreY() });
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (thumb.translated (0, 2));
        g.setColour (Theme::cream); g.fillEllipse (thumb);
        return;
    }
    auto top = b.removeFromTop (18);
    g.setColour (labelColour()); g.setFont (Theme::body (10.5f)); g.drawText (label, top, Justification::centredLeft);
    g.setColour (valueColour()); g.setFont (Theme::body (14.0f, true)); g.drawText (value, top, Justification::centredRight);
    if (leftText.isNotEmpty())
    {
        auto foot = b.removeFromBottom (14);
        g.setColour (Theme::muted2); g.setFont (Theme::body (10.0f));
        g.drawText (leftText, foot, Justification::centredLeft); g.drawText (rightText, foot, Justification::centredRight);
    }
    auto track = Rectangle<float> (b.getWidth() - 20, 12).withCentre (b.getCentre());
    sensitivity = track.getWidth();
    g.setColour (dark ? Theme::dark3 : Theme::border); g.fillRoundedRectangle (track, 6);
    float n = binding.norm();
    g.setColour (Theme::accent); g.fillRoundedRectangle (track.withWidth (track.getWidth() * n), 6);
    auto thumb = Rectangle<float> (20, 36).withCentre ({ track.getX() + track.getWidth() * n, track.getCentreY() });
    if (! dark) { g.setColour (Theme::border2); g.fillRoundedRectangle (thumb.translated (0, 2), 4); }
    g.setColour (dark ? Theme::cream : Theme::dark); g.fillRoundedRectangle (thumb, 4);
    g.setColour (Theme::accent); g.fillRect (Rectangle<float> (2, 20).withCentre (thumb.getCentre()));
}

PillFader::PillFader (ParamBinding b, String l, bool d) : DragControl (std::move (b), std::move (l), d) {}

void PillFader::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto b = getLocalBounds().toFloat();
    g.setColour (labelColour()); g.setFont (Theme::body (10.5f));
    g.drawText (label, b.removeFromTop (16), Justification::centred);
    g.setColour (valueColour()); g.setFont (Theme::body (14.0f, true));
    g.drawText (binding.text(), b.removeFromBottom (20), Justification::centred);
    b.removeFromTop (4); b.removeFromBottom (4);
    auto pill = Rectangle<float> (44, b.getHeight()).withCentre (b.getCentre());
    sensitivity = pill.getHeight();
    g.setColour (Theme::dark); g.fillRoundedRectangle (pill, 22);
    float n = binding.norm();
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (pill, 22); g.reduceClipRegion (clip);
        g.setColour (Theme::accent);
        g.fillRect (pill.withTop (pill.getBottom() - pill.getHeight() * n));
    }
    float y = pill.getBottom() - pill.getHeight() * n;
    auto thumb = Rectangle<float> (pill.getWidth() - 12, 32).withCentre ({ pill.getCentreX(), jlimit (pill.getY() + 22, pill.getBottom() - 22, y) });
    g.setColour (Theme::cream); g.fillRoundedRectangle (thumb, 16);
}

// =====================================================================================
//  XY pad
// =====================================================================================
XYPad::XYPad (ParamBinding x, ParamBinding y, String l, bool d) : bx (std::move (x)), by (std::move (y)), label (std::move (l)), dark (d)
{
    setMouseCursor (MouseCursor::CrosshairCursor);
}

Rectangle<float> XYPad::padArea() const { return getLocalBounds().toFloat().withTrimmedTop (22); }

void XYPad::paint (Graphics& g)
{
    if (! bx.valid() || ! by.valid()) return;
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop (22);
    g.setColour (dark ? Theme::light : Theme::muted); g.setFont (Theme::body (10.5f));
    g.drawText (label, top, Justification::centredLeft);
    g.setColour (dark ? Theme::cream : Theme::text); g.setFont (Theme::body (12.0f, true));
    g.drawText (bx.text() + "  -  " + by.text(), top, Justification::centredRight);
    auto pad = padArea();
    g.setColour (Theme::dark); g.fillRoundedRectangle (pad, 10);
    g.setColour (Theme::dark2);
    for (int i = 1; i < 8; ++i) { float x = pad.getX() + pad.getWidth() * i / 8.0f; g.drawVerticalLine ((int) x, pad.getY() + 2, pad.getBottom() - 2); }
    for (int i = 1; i < 4; ++i) { float y = pad.getY() + pad.getHeight() * i / 4.0f; g.drawHorizontalLine ((int) y, pad.getX() + 2, pad.getRight() - 2); }
    float px = pad.getX() + pad.getWidth() * bx.norm();
    float py = pad.getBottom() - pad.getHeight() * by.norm();
    g.setColour (Theme::accent.withAlpha (0.5f));
    g.drawVerticalLine ((int) px, pad.getY(), pad.getBottom());
    g.drawHorizontalLine ((int) py, pad.getX(), pad.getRight());
    g.setColour (Colours::white.withAlpha (0.1f)); g.fillEllipse (Rectangle<float> (46, 46).withCentre ({ px, py }));
    g.setColour (Theme::accent); g.fillEllipse (Rectangle<float> (30, 30).withCentre ({ px, py }));
    g.setColour (Theme::muted2); g.setFont (Theme::body (9.5f));
    g.drawText ("ATTACK: FAST", pad.reduced (10, 6), Justification::bottomLeft);
    g.drawText ("SLOW", pad.reduced (10, 6), Justification::bottomRight);
    g.drawText ("RELEASE: LONG", pad.reduced (10, 6), Justification::topLeft);
}

void XYPad::setFrom (Point<float> p)
{
    auto pad = padArea();
    bx.setNorm (jlimit (0.0f, 1.0f, (p.x - pad.getX()) / pad.getWidth()));
    by.setNorm (jlimit (0.0f, 1.0f, (pad.getBottom() - p.y) / pad.getHeight()));
    repaint();
}

void XYPad::mouseDown (const MouseEvent& e) { if (bx.valid()) { bx.begin(); setFrom (e.position); } }
void XYPad::mouseDrag (const MouseEvent& e) { if (bx.valid()) setFrom (e.position); }
void XYPad::mouseDoubleClick (const MouseEvent&) { if (bx.valid()) { bx.reset(); by.set (by.spec().def); repaint(); } }

// =====================================================================================
//  ValueBox
// =====================================================================================
ValueBox::ValueBox (ParamBinding b, String l, bool d) : DragControl (std::move (b), std::move (l), d) { sensitivity = 150; }

void ValueBox::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto b = getLocalBounds().toFloat();
    if (label.isNotEmpty())
    {
        g.setColour (labelColour()); g.setFont (Theme::body (10.0f));
        auto lw = Theme::body (10.0f).getStringWidthFloat (label) + 8;
        g.drawText (label, b.removeFromLeft (lw), Justification::centredLeft);
    }
    g.setColour (dark ? Theme::dark2 : Theme::dark); g.fillRoundedRectangle (b, 5);
    g.setColour (dark ? Theme::accent : Theme::cream); g.setFont (Theme::body (12.0f, true));
    g.drawText (binding.text(), b, Justification::centred);
}

// =====================================================================================
//  Pills
// =====================================================================================
Pills::Pills (ParamBinding b, bool d, float bh, bool sq) : binding (std::move (b)), dark (d), square (sq), h (bh)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

int Pills::preferredWidth() const
{
    if (! binding.valid()) return 0;
    float w = 0;
    for (auto* c : binding.spec().choices)
        w += square ? 34.0f + 4.0f : Theme::body (12.0f).getStringWidthFloat (c) + 28.0f + 6.0f;
    return (int) w;
}

std::vector<Rectangle<float>> Pills::boxes() const
{
    std::vector<Rectangle<float>> v;
    if (! binding.valid()) return v;
    float x = 0;
    for (auto* c : binding.spec().choices)
    {
        float w = square ? 34.0f : Theme::body (12.0f).getStringWidthFloat (c) + 28.0f;
        v.push_back ({ x, 0, w, h });
        x += w + (square ? 4.0f : 6.0f);
    }
    return v;
}

void Pills::paint (Graphics& g)
{
    if (! binding.valid()) return;
    auto bx = boxes();
    const int cur = roundToInt (binding.get());
    for (size_t i = 0; i < bx.size(); ++i)
    {
        auto r = bx[i];
        const bool sel = (int) i == cur;
        float rad = square ? 5.0f : h / 2;
        if (sel)
        {
            g.setColour (dark ? Theme::accent : Theme::dark); g.fillRoundedRectangle (r, rad);
            g.setColour (dark ? Theme::dark : Theme::accent);
        }
        else
        {
            g.setColour (dark ? Theme::dark3 : Theme::border2); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            g.setColour (dark ? Colour (0xFFD6D3CC) : Colour (0xFF3A3834));
        }
        g.setFont (Theme::body (square ? 11.0f : 12.0f, sel));
        g.drawText (binding.spec().choices[i], r, Justification::centred);
    }
}

void Pills::mouseDown (const MouseEvent& e)
{
    auto bx = boxes();
    for (size_t i = 0; i < bx.size(); ++i)
        if (bx[i].contains (e.position))
        {
            binding.begin();
            binding.set ((float) i);
            repaint();
            if (onChange) onChange();
        }
}

// =====================================================================================
//  FlatButton
// =====================================================================================
void FlatButton::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver();
    switch (style)
    {
        case Style::header:
            g.setColour (active ? Theme::accent : (over ? Theme::dark3 : Theme::dark2)); g.fillRoundedRectangle (b, 4);
            g.setColour (Theme::dark3); g.drawRoundedRectangle (b, 4, 1);
            g.setColour (active ? Theme::dark : Theme::cream); break;
        case Style::headerAccent:
            g.setColour (active ? Theme::cream : Theme::accent.withAlpha (over ? 0.85f : 1.0f)); g.fillRoundedRectangle (b, 4);
            g.setColour (Theme::dark); break;
        case Style::outline:
            g.setColour (active ? Theme::dark : Colours::transparentBlack); g.fillRoundedRectangle (b, 5);
            g.setColour (Theme::border2); g.drawRoundedRectangle (b, 5, 1);
            g.setColour (active ? Theme::accent : Colour (0xFF3A3834)); break;
        case Style::dashed:
        {
            Path p; p.addRoundedRectangle (b, 6);
            Path d; float dl[] = { 4, 3 }; PathStrokeType (1.0f).createDashedStroke (d, p, dl, 2);
            g.setColour (over ? Theme::accent : Theme::muted); g.fillPath (d);
            g.setColour (over ? Theme::accent : Theme::text); break;
        }
        case Style::darkPill:
            g.setColour (active ? Theme::dark : Theme::border); g.fillRoundedRectangle (b, b.getHeight() / 2);
            g.setColour (active ? Theme::accent : Theme::muted); break;
        case Style::accentPill:
            g.setColour (active ? Theme::accent : Theme::dark3); g.fillRoundedRectangle (b, b.getHeight() / 2);
            g.setColour (active ? Theme::dark : Theme::light); break;
    }
    g.setFont (Theme::body (fontSize, true));
    g.drawText (txt, getLocalBounds(), Justification::centred);
}
