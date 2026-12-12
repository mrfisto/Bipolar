#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/AudioGraph.h"
#include "Engine/PatchModel.h"
#include "Engine/GlobalStages.h"

class BipolarProcessor : public juce::AudioProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::Timer
{
public:
    BipolarProcessor();
    ~BipolarProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Message-thread housekeeping (called by the timer; the offline test calls it directly):
    // frees old execution plans, reports latency changes to the host, applies scene changes.
    void runMessageThreadTasks();

    static constexpr int numMacros = 16;
    juce::AudioProcessorValueTreeState apvts;
    bp::AudioGraph engine;
    bp::PatchModel patch { engine };
    bp::AutoMonoInput autoMono;
    bp::InputStage inputStage;
    bp::OutputStage outputStage;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float value) override;
    void timerCallback() override { runMessageThreadTasks(); }

    std::atomic<float>* pInGain = nullptr;
    std::atomic<float>* pGateThr = nullptr;
    std::atomic<float>* pGateHold = nullptr;
    std::atomic<float>* pGateRel = nullptr;
    std::atomic<float>* pOutLevel = nullptr;
    std::atomic<float>* pSlam = nullptr;
    std::atomic<float>* pTunerOn = nullptr;

    std::atomic<int> requestedScene { 0 };
    int appliedScene = 0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BipolarProcessor)
};
