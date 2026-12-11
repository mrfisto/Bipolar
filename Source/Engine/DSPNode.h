#pragma once
// Uniform interface of every node in the graph.
// Audio ports are stereo, CV ports are mono (unipolar 0..1 or bipolar -1..+1, audio rate).
// Rules (CLAUDE.md): no allocation and no locks in process(); everything sized in prepare().
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <memory>
#include <vector>

namespace bp
{

struct StereoIn  { const float* l = nullptr; const float* r = nullptr; };
struct StereoOut { float* l = nullptr; float* r = nullptr; };

struct ProcessIO
{
    int numSamples = 0;
    const StereoIn* audioIn = nullptr;   // getNumAudioIns() entries (silence if unconnected)
    StereoOut* audioOut = nullptr;       // getNumAudioOuts() entries
    const float* const* cvIn = nullptr;  // getNumCVIns() entries (zeros if unconnected)
    float* const* cvOut = nullptr;       // getNumCVOuts() entries
};

// A node parameter. Written by the message thread (UI, scenes, patch load), read by the audio thread.
struct NodeParam
{
    NodeParam (juce::String i, juce::String n, float mn, float mx, float d, juce::String u = {}, bool isToggle = false)
        : id (std::move (i)), name (std::move (n)), minValue (mn), maxValue (mx), defaultValue (d), unit (std::move (u)), toggle (isToggle), value (d) {}

    const juce::String id, name;
    const float minValue, maxValue, defaultValue;
    const juce::String unit;
    const bool toggle;
    std::atomic<float> value;

    // UI hints, set once when the node is built (message thread).
    juce::StringArray choices;     // non-empty: integer parameter shown as a menu (index = value)
    float skewCentre = 0.0f;       // > 0: knob centre value (e.g. frequencies feel logarithmic)

    float get() const { return value.load (std::memory_order_relaxed); }
    void set (float v) { value.store (juce::jlimit (minValue, maxValue, v), std::memory_order_relaxed); }
};

class DSPNode
{
public:
    virtual ~DSPNode() = default;

    virtual juce::String getTypeId() const = 0;        // stable id used in patch files
    virtual juce::String getDisplayName() const = 0;

    virtual int getNumAudioIns() const  { return 1; }
    virtual int getNumAudioOuts() const { return 1; }
    virtual int getNumCVIns() const     { return 0; }
    virtual int getNumCVOuts() const    { return 0; }
    virtual juce::String getAudioInName (int i) const  { return getNumAudioIns() > 1 ? "In " + juce::String (i + 1) : "In"; }
    virtual juce::String getAudioOutName (int i) const { return getNumAudioOuts() > 1 ? "Out " + juce::String (i + 1) : "Out"; }
    virtual juce::String getCVInName (int i) const     { return "CV " + juce::String (i + 1); }
    virtual juce::String getCVOutName (int i) const    { return "CV " + juce::String (i + 1); }

    virtual void prepare (double sampleRate, int maxBlockSize) = 0;

    // Called by the engine (message thread) before a node enters a plan: prepares it only if the
    // audio settings changed, so editing cables does not reset delays, reverbs...
    void prepareIfNeeded (double sampleRate, int maxBlockSize)
    {
        if (juce::exactlyEqual (sampleRate, preparedRate) && maxBlockSize <= preparedBlock) return;
        prepare (sampleRate, maxBlockSize);
        reset();
        preparedRate = sampleRate; preparedBlock = maxBlockSize;
    }
    void forcePrepare (double sampleRate, int maxBlockSize) { preparedRate = 0; prepareIfNeeded (sampleRate, maxBlockSize); }
    virtual void reset() = 0;
    virtual void process (const ProcessIO& io) = 0;

    // Latency this node adds (oversampling, lookahead...). The engine aligns parallel branches with it.
    virtual int getLatencySamples() const { return 0; }

    // Feedback node only: process() outputs the stored signal, capture() stores the new input at the end of the block.
    virtual bool isFeedback() const { return false; }
    virtual void capture (const StereoIn&, int) {}

    // File slots (e.g. the IRs of the amp/cab node). Message thread only. loadFile() reads and
    // prepares the file off the audio thread and hands it over without blocking; it returns an
    // empty string on success or a message for the user. The path is remembered for the patch.
    virtual int getNumFileSlots() const { return 0; }
    virtual juce::String getFileSlotName (int) const { return {}; }
    virtual juce::String loadFile (int, const juce::File&) { return "This node has no file slots"; }
    virtual void clearFile (int) {}
    juce::String getFilePath (int slot) const { return slot >= 0 && slot < filePaths.size() ? filePaths[slot] : juce::String(); }
    // Keeps a path that could not be loaded (file missing), so saving the patch does not lose it.
    void rememberFilePath (int slot, const juce::String& path)
    {
        while (filePaths.size() <= slot) filePaths.add ({});
        filePaths.set (slot, path);
    }

    std::vector<std::unique_ptr<NodeParam>>& getParams() { return params; }
    NodeParam* findParam (const juce::String& id)
    {
        for (auto& p : params) if (p->id == id) return p.get();
        return nullptr;
    }

    // Bypass: the engine crossfades (linear, ~10 ms) and then stops processing the node.
    std::atomic<bool> bypassed { false };
    float bypassMix = 1.0f; // 1 = active, 0 = fully bypassed (audio thread only)

    // Level meter for the UI (peak of the first audio output, or of the first CV output).
    std::atomic<float> meter { 0.0f };

protected:
    NodeParam& addParam (juce::String id, juce::String name, float mn, float mx, float def, juce::String unit = {}, bool toggle = false)
    {
        params.push_back (std::make_unique<NodeParam> (std::move (id), std::move (name), mn, mx, def, std::move (unit), toggle));
        return *params.back();
    }

    std::vector<std::unique_ptr<NodeParam>> params;
    juce::StringArray filePaths;

private:
    double preparedRate = 0.0;
    int preparedBlock = 0;
};

using NodePtr = std::shared_ptr<DSPNode>;

} // namespace bp
