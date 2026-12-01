#pragma once
#include "Modules.h"

struct ChainState
{
    std::vector<std::shared_ptr<Slot>> inserts, bus;
};

// Helper used by the factory presets.
struct PresetBuilder
{
    ChainState& chain;
    Slot* find (ModType t) const;
    void set (ModType t, int param, float value);
    void on (ModType t, bool isOn);
};

struct FactoryPreset
{
    const char* name;
    std::function<void (PresetBuilder&)> build;
};
const std::vector<FactoryPreset>& factoryPresets();

class QuickkProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    QuickkProcessor();
    ~QuickkProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "QUICKK"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---------------------------------------------------------------- global parameters
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---------------------------------------------------------------- chain (message thread)
    std::shared_ptr<ChainState> getChain() const { return std::atomic_load (&chain); }
    std::shared_ptr<Slot> addSlot (ModType t);          // goes to inserts or bus depending on type
    void removeSlot (int slotId);
    std::shared_ptr<Slot> findSlot (int slotId) const;
    std::atomic<int> chainVersion { 0 };                  // bumps when the structure changes
    int selectedSlotId = -1;                              // editor state, saved with the session

    // ---------------------------------------------------------------- presets
    juce::StringArray getPresetNames() const;
    juce::String getPresetTag (int index) const;
    void loadPreset (int index);
    bool saveUserPreset (const juce::String& name);
    int currentPreset = 0;
    static juce::File getUserPresetFolder();

    // ---------------------------------------------------------------- undo / redo
    void pushUndo();       // call BEFORE a change
    bool undo();
    bool redo();

    // ---------------------------------------------------------------- meters / analyser
    std::atomic<float> inLevel { 0 }, outLevel { 0 };
    juce::AbstractFifo analyserFifo { 8192 };
    std::vector<float> analyserData = std::vector<float> (8192, 0.0f);
    double getCurrentSampleRate() const { return currentSR; }

    // state as XML text (used by presets and undo)
    std::unique_ptr<juce::XmlElement> stateToXml (bool includeEditorState) const;
    void stateFromXml (const juce::XmlElement&);
    void buildDefaultChain (ChainState& c);

private:
    void timerCallback() override;
    void swapChain (std::shared_ptr<ChainState> next);
    std::shared_ptr<Slot> makeSlot (ModType t, int id = -1);
    juce::String stateString() const;

    std::shared_ptr<ChainState> chain;
    std::vector<std::shared_ptr<ChainState>> graveyard;
    juce::CriticalSection structureLock;
    int nextId = 1;
    double currentSR = 44100.0;

    juce::AudioBuffer<float> work, busIn, busTmp, busSum;
    std::vector<juce::String> undoStack, redoStack;
    juce::StringArray userPresetNames;
    void scanUserPresets();

    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pReturn = nullptr;
    std::atomic<float>* pBypass = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuickkProcessor)
};
