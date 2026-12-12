#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout BipolarProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (const char* id, const char* name, float mn, float mx, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (mn, mx, 0.1f), def,
                                                      AudioParameterFloatAttributes().withLabel ("dB"));
    };
    l.add (db ("inGain", "Input Gain", -24.0f, 24.0f, 0.0f));
    l.add (db ("gateThr", "Gate Threshold", -96.0f, -20.0f, -96.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gateHold", 1 }, "Gate Hold", NormalisableRange<float> (0.0f, 500.0f, 1.0f), 40.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gateRel", 1 }, "Gate Release", NormalisableRange<float> (5.0f, 1000.0f, 1.0f, 0.5f), 120.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (db ("outLevel", "Output Level", -60.0f, 12.0f, 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "slam", 1 }, "Slam", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "tunerOn", 1 }, "Tuner", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene",
                                                   StringArray { "1", "2", "3", "4", "5", "6", "7", "8" }, 0));
    for (int i = 1; i <= numMacros; ++i)
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "macro" + String (i), 1 }, "Macro " + String (i),
                                                      NormalisableRange<float> (0.0f, 1.0f), 0.0f));
    return l;
}

BipolarProcessor::BipolarProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Globals", createLayout())
{
    pInGain = apvts.getRawParameterValue ("inGain");
    pGateThr = apvts.getRawParameterValue ("gateThr");
    pGateHold = apvts.getRawParameterValue ("gateHold");
    pGateRel = apvts.getRawParameterValue ("gateRel");
    pOutLevel = apvts.getRawParameterValue ("outLevel");
    pSlam = apvts.getRawParameterValue ("slam");
    pTunerOn = apvts.getRawParameterValue ("tunerOn");
    apvts.addParameterListener ("scene", this);
    startTimerHz (30);
}

BipolarProcessor::~BipolarProcessor()
{
    stopTimer();
    apvts.removeParameterListener ("scene", this);
}

bool BipolarProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void BipolarProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (32, samplesPerBlock);
    autoMono.prepare (sampleRate);
    inputStage.prepare (sampleRate);
    outputStage.prepare (sampleRate);
    patch.setAudioSettings (sampleRate, maxBlock);
    setLatencySamples (engine.getLatencySamples());
}

void BipolarProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    if (numIn == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);   // mono bass in -> both sides
    if (numIn == 0) buffer.clear();

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    if (numIn >= 2) autoMono.process (L, R, n);                 // bass on one input only -> both sides

    inputStage.process (L, R, n, pInGain->load(), pGateThr->load(), pGateHold->load(), pGateRel->load(), pTunerOn->load() > 0.5f);
    for (int off = 0; off < n; off += maxBlock)
        engine.process (L + off, R + off, juce::jmin (maxBlock, n - off));
    outputStage.process (L, R, n, pOutLevel->load(), pSlam->load());
}

void BipolarProcessor::parameterChanged (const juce::String& id, float value)
{
    if (id == "scene") requestedScene.store (juce::jlimit (0, bp::PatchModel::numScenes - 1, juce::roundToInt (value)));
}

void BipolarProcessor::runMessageThreadTasks()
{
    engine.freeRetiredPlans();
    if (engine.getLatencySamples() != getLatencySamples()) setLatencySamples (engine.getLatencySamples());
    const int s = requestedScene.load();
    if (s != appliedScene)
    {
        appliedScene = s;
        patch.recallScene (s);
    }
}

void BipolarProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("BipolarState");
    state.setProperty ("version", 1, nullptr);
    state.appendChild (apvts.copyState(), nullptr);
    state.appendChild (patch.toValueTree(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void BipolarProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType ("BipolarState")) return;
    // Restore the patch first (with its scenes), then the globals, so the scene parameter
    // does not recall over the restored values.
    if (auto p = state.getChildWithName ("Patch"); p.isValid()) patch.fromValueTree (p);
    if (auto g = state.getChildWithName (apvts.state.getType()); g.isValid())
    {
        apvts.replaceState (g);
        appliedScene = requestedScene.load();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BipolarProcessor(); }
