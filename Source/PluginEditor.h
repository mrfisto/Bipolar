#pragma once
#include "PluginProcessor.h"

// Temporary editor: global controls only. The node canvas is the next step of milestone 1.
class BipolarEditor : public juce::AudioProcessorEditor
{
public:
    explicit BipolarEditor (BipolarProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::GenericAudioProcessorEditor generic;
};
