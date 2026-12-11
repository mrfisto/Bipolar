#pragma once
#include "PluginProcessor.h"
#include "UI/GraphCanvas.h"
#include "UI/Theme.h"

// Top bar: Global Input (gain, gate, tuner), Global Output (Slam, level), scenes, patch file.
class GlobalBar : public juce::Component
{
public:
    explicit GlobalBar (BipolarProcessor&, bp::GraphCanvas&);
    ~GlobalBar() override;
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    void addKnob (Knob&, const juce::String& paramId, const juce::String& name);
    void selectScene (int i);
    void savePatch();
    void openPatch();

    BipolarProcessor& proc;
    bp::GraphCanvas& canvas;
    Knob inGain, gateThr, gateHold, gateRel, slam, outLevel;
    juce::TextButton scenes[bp::PatchModel::numScenes];
    juce::TextButton storeScene { "Store scene" }, newPatch { "New" }, openBtn { "Open" }, saveBtn { "Save" };
    juce::Label patchName;
    juce::TextButton tunerButton { "ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tunerAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String tunerNote, tunerHz;
    float tunerCents = 0.0f;
    bool tunerValid = false;
    juce::Rectangle<int> inputArea, tunerArea, outputArea, sceneArea, patchArea;
};

class BipolarEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BipolarEditor (BipolarProcessor&);
    ~BipolarEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    bp::GraphCanvas& getCanvas() { return canvas; }

private:
    void timerCallback() override { canvas.tick(); bar.tick(); }
    bp::theme::LookAndFeel lnf;
    bp::GraphCanvas canvas;
    GlobalBar bar;
    juce::TooltipWindow tooltips { this, 600 };
};
