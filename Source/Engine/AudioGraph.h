#pragma once
// Lock-free graph engine.
// The message thread describes the graph (nodes + cables), validates it and builds an immutable
// ExecutionPlan (order, buffers, latency-compensation delays), then publishes it with an atomic
// pointer. The audio thread picks it up at the next block, fades the output out and in (~8 ms each
// way) around the switch, and never allocates or locks. Old plans are freed on the message thread.
#include "DSPNode.h"
#include "../DSP/Basics.h"
#include <atomic>

namespace bp
{

struct Cable
{
    int srcNode = -1, srcPort = 0, dstNode = -1, dstPort = 0;
    bool cv = false;
    bool operator== (const Cable& o) const { return srcNode == o.srcNode && srcPort == o.srcPort && dstNode == o.dstNode && dstPort == o.dstPort && cv == o.cv; }
};

struct GraphDesc
{
    struct Entry { int id; NodePtr node; };
    std::vector<Entry> nodes;
    std::vector<Cable> cables;
    int inputNodeId = -1, outputNodeId = -1;
};

class ExecutionPlan
{
public:
    struct Source { int buffer; int delay; int delayLine; }; // delayLine -1 = none
    struct InPort { std::vector<Source> sources; int buffer; };
    struct Step
    {
        NodePtr node;
        std::vector<InPort> audioIns, cvIns;
        std::vector<int> audioOuts, cvOuts;                  // buffer indices
        std::vector<StereoIn> ioAudioIn;  std::vector<StereoOut> ioAudioOut;
        std::vector<const float*> ioCvIn; std::vector<float*> ioCvOut;
    };

    std::vector<Step> steps;
    std::vector<int> feedbackSteps;          // steps whose inputs are captured at the end of the block
    std::vector<juce::AudioBuffer<float>> buffers; // stereo (2 ch) for audio, 1 ch used for CV
    std::vector<StereoDelay> delays;
    int inputBuffer = -1, outputBuffer = -1;  // buffers feeding / fed by the graph endpoints
    int totalLatency = 0;
    int maxBlock = 0;
    float fadeStep = 0.01f, bypassStep = 0.01f;
};

class AudioGraph
{
public:
    // Message thread. Returns an empty string on success, or the reason the graph is refused.
    static juce::String validate (const GraphDesc& g);
    juce::String publish (const GraphDesc& g, double sampleRate, int maxBlock);
    void freeRetiredPlans();                  // message thread, e.g. from a timer
    int getLatencySamples() const { return latency.load(); }

    // Audio thread. In-place on L/R, n <= maxBlock.
    void process (float* L, float* R, int n);

private:
    std::unique_ptr<ExecutionPlan> build (const GraphDesc& g, double sampleRate, int maxBlock) const;
    static void runPlan (ExecutionPlan& p, const float* inL, const float* inR, int n);

    std::atomic<ExecutionPlan*> pending { nullptr }, active { nullptr }, seen { nullptr };
    std::vector<std::unique_ptr<ExecutionPlan>> owned; // message thread only
    std::atomic<int> latency { 0 };

    float fadeGain = 0.0f; // audio thread only
};

} // namespace bp
