#pragma once
// Creates nodes from the type id stored in patch files, and lists the nodes the user can add.
#include "Nodes/Utility/UtilityNodes.h"
#include "Nodes/Zone1/CleanDINode.h"
#include "Nodes/Zone1/CompressorNode.h"
#include "Nodes/Zone1/DualAmpNode.h"
#include "Nodes/Zone1/BassEQNode.h"
#include "Nodes/Zone2/AlphaOmegaNode.h"
#include "Nodes/Zone2/TribandDriveNode.h"
#include "Nodes/Zone2/SupaFuzzNode.h"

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
        { "clean_di", "Clean DI & Phase",     "Utility" },
        { "compressor", "Compressor",         "Dynamics" },
        { "alpha_omega", "Alpha-Omega",       "Drive" },
        { "triband_drive", "Triband Drive",   "Drive" },
        { "supa_fuzz", "Supa Fuzz",           "Drive" },
        { "dual_amp", "Amp + Cab",            "Amp & Cab" },
        { "bass_eq", "5-Band EQ",             "EQ & Filter" },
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
    if (typeId == "compressor") return std::make_shared<CompressorNode>();
    if (typeId == "alpha_omega") return std::make_shared<AlphaOmegaNode>();
    if (typeId == "triband_drive") return std::make_shared<TribandDriveNode>();
    if (typeId == "supa_fuzz") return std::make_shared<SupaFuzzNode>();
    if (typeId == "dual_amp")  return std::make_shared<DualAmpNode>();
    if (typeId == "bass_eq")   return std::make_shared<BassEQNode>();
    return nullptr;
}

} // namespace bp
