#pragma once
#include "ModuleViews.h"

class QuickkEditor;

// Everything is laid out on a fixed 1200 x 720 canvas, then scaled to the window size.
class QuickkRoot : public juce::Component
{
public:
    explicit QuickkRoot (QuickkEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    QuickkEditor& ed;
};

class QuickkEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit QuickkEditor (QuickkProcessor&);
    ~QuickkEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xFFDCD9D2)); }

    void refreshFromProcessor (bool force);
    void paintRoot (juce::Graphics&);

    QuickkProcessor& proc;

private:
    void timerCallback() override;
    void rebuildChips();
    void rebuildBus();
    void rebuildModuleView();
    void showAddMenu (bool bus);
    void showPresetMenu();
    void savePreset();
    void select (int slotId);
    void layoutChips();
    juce::String chipName (const std::shared_ptr<Slot>& s, bool bus) const;

    QuickkRoot root { *this };

    // header
    FlatButton prevBtn { "<", FlatButton::Style::header }, nextBtn { ">", FlatButton::Style::header };
    FlatButton saveBtn { "SAVE", FlatButton::Style::header };
    FlatButton undoBtn { "UNDO", FlatButton::Style::header }, redoBtn { "REDO", FlatButton::Style::header };
    FlatButton bypassBtn { "BYPASS", FlatButton::Style::headerAccent };
    juce::Rectangle<int> presetBox;
    class PresetClick;
    std::unique_ptr<juce::Component> presetClick;

    // insert chips
    class Chip;
    std::vector<std::unique_ptr<Chip>> chips;
    FlatButton addInsertBtn { "+ ADD", FlatButton::Style::dashed };
    juce::Rectangle<int> chipArea;

    // body
    std::unique_ptr<ModuleView> moduleView;
    std::unique_ptr<EmptyView> emptyView;
    juce::Rectangle<int> moduleArea, inMeter, outMeter, busArea, spectrumArea;

    class BusRow;
    std::vector<std::unique_ptr<BusRow>> busRows;
    FlatButton addBusBtn { "+ ADD TO BUS", FlatButton::Style::accentPill };
    class ParamDrag;
    std::unique_ptr<ParamDrag> returnBox, outputKnob;

    // live values
    int lastVersion = -1, lastSelected = -2, lastPreset = -1;
    std::vector<float> spectrum = std::vector<float> (80, 0.0f);
    std::vector<float> fftData;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> ring = std::vector<float> (2048, 0.0f);
    int ringPos = 0;
    float inShown = 0, outShown = 0;

    friend class QuickkRoot;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuickkEditor)
};
