#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "KalimbaEngine.h"

class KalimbaAudioProcessor final : public juce::AudioProcessor
{
public:
    KalimbaAudioProcessor();
    ~KalimbaAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kalimba Engine"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- shared with the editor ----
    juce::AudioProcessorValueTreeState apvts;

    void setTine (int note, float amount, juce::uint32 seed);   // message thread
    float tineAmount (int note) const { return tineAmt[(size_t) (note & 127)].load(); }
    juce::uint32 tineSeed (int note) const { return tineSeedV[(size_t) (note & 127)].load(); }
    void uiNote (int note, float velocity, bool on);            // notes played on the on-screen tines
    void panic() { panicFlag.store (true); }

    bool noteIsHeld (int note) const { return held[(size_t) (note & 127)].load() != 0; }
    void readScope (float* dest, int count) const;              // most recent output, decimated
    int stateGeneration() const { return stateGen.load(); }
    std::atomic<int> uiBase { 48 };                             // lowest note on the editor's ring of tines
    std::atomic<int> uiPreset { 0 };                            // which factory preset the editor last loaded (-1 = none)
    std::atomic<int> uiLink { 1 };                              // 1 = a pull changes that note in every octave

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi (const juce::MidiMessage&);

    kal::Engine engine;
    std::array<std::atomic<float>*, kal::kNumParams> raw {};
    std::array<std::atomic<float>, 128> tineAmt;
    std::array<std::atomic<juce::uint32>, 128> tineSeedV;
    std::atomic<bool> tinesDirty { true }, panicFlag { false };
    std::array<std::atomic<juce::uint8>, 128> held;
    std::array<bool, 128> keyDown {}, sustained {};
    bool pedal = false;

    juce::MidiMessageCollector uiMidi;
    juce::MidiBuffer uiBuffer;

    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scope;
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int> stateGen { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KalimbaAudioProcessor)
};
