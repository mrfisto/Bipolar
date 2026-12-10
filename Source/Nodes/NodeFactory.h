#pragma once
// Creates nodes from the type id stored in patch files, and lists the nodes the user can add.
#include "Nodes/Utility/UtilityNodes.h"
#include "Nodes/Zone1/CleanDINode.h"

namespace bp
{

struct NodeTypeInfo { const char* typeId; const char* name; const char* category; };

inline const std::vector<NodeTypeInfo>& availableNodeTypes()
{
    // graph_in / graph_out are fixed parts of every patch and are not listed.
    static const std::vector<NodeTypeInfo> types {
        { "splitter", "Splitter / Crossover", "Utility" },
        { "mixer",    "Mixer",                "Utility" },
        { "gain_vca", "Gain / VCA",           "Utility" },
        { "feedback", "Feedback",             "Utility" },
        { "clean_di", "Clean DI & Phase",     "Bridge & Foundation" },
    };
    return types;
}

inline NodePtr createNode (const juce::String& typeId)
{
    if (typeId == "graph_in")  return std::make_shared<GraphInputNode>();
    if (typeId == "graph_out") return std::make_shared<GraphOutputNode>();
    if (typeId == "splitter")  return std::make_shared<SplitterNode>();
    if (typeId == "mixer")     return std::make_shared<MixerNode>();
    if (typeId == "gain_vca")  return std::make_shared<GainVCANode>();
    if (typeId == "feedback")  return std::make_shared<FeedbackNode>();
    if (typeId == "clean_di")  return std::make_shared<CleanDINode>();
    return nullptr;
}

} // namespace bp
