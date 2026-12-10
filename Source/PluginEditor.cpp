#include "PluginEditor.h"

BipolarEditor::BipolarEditor (BipolarProcessor& p) : juce::AudioProcessorEditor (p), generic (p)
{
    addAndMakeVisible (generic);
    setSize (520, 560);
}

void BipolarEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff15171c)); }
void BipolarEditor::resized() { generic.setBounds (getLocalBounds()); }

juce::AudioProcessorEditor* BipolarProcessor::createEditor() { return new BipolarEditor (*this); }
