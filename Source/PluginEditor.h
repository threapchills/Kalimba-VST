#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

// The editor is the same page as the browser prototype, shown in a web view.
// The page asks C++ for everything through a handful of native functions; C++ pushes changes back as events.
class KalimbaAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KalimbaAudioProcessorEditor (KalimbaAudioProcessor&);
    ~KalimbaAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Completion = juce::WebBrowserComponent::NativeFunctionCompletion;
    juce::WebBrowserComponent::Options makeOptions();
    std::optional<juce::WebBrowserComponent::Resource> provide (const juce::String& path);
    juce::var snapshot() const;
    void timerCallback() override;
    void returnFocusToHost();

    KalimbaAudioProcessor& proc;
    std::array<float, kal::kNumParams> lastSent {};
    std::array<bool, kal::kNumParams> inGesture {};
    juce::BigInteger lastHeld;
    int lastStateGen = 0;
    bool pageReady = false;
    std::unique_ptr<juce::WebBrowserComponent> web;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KalimbaAudioProcessorEditor)
};
