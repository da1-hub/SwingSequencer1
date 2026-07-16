#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class SwingSequencerEditor : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    explicit SwingSequencerEditor (SwingSequencerProcessor&);
    ~SwingSequencerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SwingSequencerProcessor& processor;
    std::unique_ptr<juce::WebBrowserComponent> webBrowser;

    // Last transport state sent to UI — avoid spamming identical messages
    bool     lastIsPlaying   = false;
    uint64_t lastInputMaskLo = 0;
    uint64_t lastInputMaskHi = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwingSequencerEditor)
};
