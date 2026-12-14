#pragma once
// Patch model (message thread only): nodes with their position on the canvas, audio & CV cables,
// 8 scenes, and the patch file format. Every change is validated and published to the AudioGraph.
#include "AudioGraph.h"
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <map>

namespace bp
{

class PatchModel : public juce::ChangeBroadcaster
{
public:
    static constexpr int numScenes = 8;
    static constexpr int inputId = 1, outputId = 2;

    struct NodeEntry { int id; NodePtr node; float x = 0, y = 0; };

    explicit PatchModel (AudioGraph& engine);

    // Audio settings: called from prepareToPlay. Re-publishes the graph.
    void setAudioSettings (double sampleRate, int maxBlock);

    // Editing. Each returns an empty string on success or a message for the user.
    int addNode (const juce::String& typeId, float x, float y);          // returns the new id, -1 on failure
    juce::String removeNode (int id);
    juce::String connect (const Cable& c);
    juce::String disconnect (const Cable& c);
    void moveNode (int id, float x, float y);
    void setParam (int nodeId, const juce::String& paramId, float value);
    void setBypass (int nodeId, bool bypassed);
    juce::String loadNodeFile (int nodeId, int slot, const juce::File& file);   // e.g. an IR
    void clearNodeFile (int nodeId, int slot);

    // Where a saved file (an IR) is looked for by name when its saved path does not exist,
    // e.g. a patch made on another computer. Default: Documents/Bipolar/IR (sub-folders included).
    static juce::File defaultFileFolder();
    void setFileSearchFolder (const juce::File& folder) { fileSearchFolder = folder; }
    juce::File resolveSavedFile (const juce::String& savedPath) const;   // {} when not found

    // Scenes: a snapshot of every node's parameters and bypass.
    void storeScene (int index);
    bool recallScene (int index);   // false if the scene is empty
    bool isSceneStored (int index) const { return scenes[(size_t) index].stored; }
    int getCurrentScene() const { return currentScene; }

    // Patch file (ValueTree <Patch version="1">), human-readable as XML.
    juce::ValueTree toValueTree() const;
    juce::String fromValueTree (const juce::ValueTree& v);   // replaces the whole patch
    void loadDefault();   // genre-oriented starting rig (never an empty patch)
    void loadMinimal();   // Input -> Clean DI -> Output (tests, troubleshooting)

    const std::vector<NodeEntry>& getNodes() const { return nodes; }
    const std::vector<Cable>& getCables() const { return cables; }
    NodeEntry* findNode (int id);
    juce::String name { "Init" };

private:
    juce::File fileSearchFolder { defaultFileFolder() };
    juce::String publish();               // validates the current graph and sends it to the engine
    juce::String tryCables (std::vector<Cable> candidate);
    GraphDesc describe (const std::vector<Cable>& cs) const;
    void clear();

    struct NodeState { bool bypass = false; std::map<juce::String, float> params; };
    struct Scene { bool stored = false; std::map<int, NodeState> nodes; };

    AudioGraph& graph;
    std::vector<NodeEntry> nodes;
    std::vector<Cable> cables;
    std::array<Scene, numScenes> scenes;
    int currentScene = 0;
    int nextId = 3;
    double sampleRate = 0.0;
    int maxBlock = 0;
};

} // namespace bp
