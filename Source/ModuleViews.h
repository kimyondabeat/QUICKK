#pragma once
#include "Controls.h"

// The big editor panel in the middle of QUICKK, one kind per module.
class ModuleView : public juce::Component
{
public:
    ModuleView (QuickkProcessor& p, std::shared_ptr<Slot> s);
    void paint (juce::Graphics&) override;
    void resized() override;
    virtual void layoutBody (juce::Rectangle<int> body) = 0;
    virtual void paintBody (juce::Graphics&) {}
    virtual void tick() {}                // ~30 times per second

    QuickkProcessor& proc;
    std::shared_ptr<Slot> slot;
    bool dark;
    bool showTitle = true;

protected:
    ParamBinding bind (int i) const { return { &proc, slot, i }; }
    Knob* addKnob (int param, int size, juce::String label = {}, bool ring = false);
    std::vector<std::unique_ptr<juce::Component>> owned;
    template <typename T> T* own (std::unique_ptr<T> c) { auto* r = c.get(); addAndMakeVisible (*r); owned.push_back (std::move (c)); return r; }
    juce::Rectangle<int> bodyArea;

private:
    FlatButton onButton { "ON", FlatButton::Style::darkPill };
    std::unique_ptr<ValueBox> sendBox;
    juce::String whereText() const;
};

std::unique_ptr<ModuleView> createModuleView (QuickkProcessor& p, std::shared_ptr<Slot> s);

// Shown when the insert chain is empty.
class EmptyView : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void resized() override { addButton.setBounds (getLocalBounds().withSizeKeepingCentre (170, 40).translated (0, 46)); }
    FlatButton addButton { "+ ADD EFFECT", FlatButton::Style::darkPill };
    EmptyView() { addButton.active = true; addButton.fontSize = 13; addAndMakeVisible (addButton); }
};
