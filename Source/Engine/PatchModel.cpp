#include "PatchModel.h"
#include "Nodes/NodeFactory.h"

namespace bp
{

PatchModel::PatchModel (AudioGraph& engine) : graph (engine) { loadDefault(); }

void PatchModel::setAudioSettings (double sr, int block)
{
    sampleRate = sr; maxBlock = block;
    publish();
}

PatchModel::NodeEntry* PatchModel::findNode (int id)
{
    for (auto& e : nodes) if (e.id == id) return &e;
    return nullptr;
}

GraphDesc PatchModel::describe (const std::vector<Cable>& cs) const
{
    GraphDesc g;
    for (auto& e : nodes) g.nodes.push_back ({ e.id, e.node });
    g.cables = cs;
    g.inputNodeId = inputId; g.outputNodeId = outputId;
    return g;
}

juce::String PatchModel::publish()
{
    if (sampleRate <= 0.0 || maxBlock <= 0) return AudioGraph::validate (describe (cables));
    return graph.publish (describe (cables), sampleRate, maxBlock);
}

juce::String PatchModel::tryCables (std::vector<Cable> candidate)
{
    if (auto err = AudioGraph::validate (describe (candidate)); err.isNotEmpty()) return err;
    cables = std::move (candidate);
    auto err = publish();
    sendChangeMessage();
    return err;
}

int PatchModel::addNode (const juce::String& typeId, float x, float y)
{
    if (typeId == "graph_in" || typeId == "graph_out") return -1;
    auto node = createNode (typeId);
    if (node == nullptr) return -1;
    const int id = nextId++;
    nodes.push_back ({ id, node, x, y });
    publish();
    sendChangeMessage();
    return id;
}

juce::String PatchModel::removeNode (int id)
{
    if (id == inputId || id == outputId) return "The input and output cannot be deleted";
    auto it = std::find_if (nodes.begin(), nodes.end(), [id] (auto& e) { return e.id == id; });
    if (it == nodes.end()) return "Node not found";

    // Reconnect around the removed node: every audio source feeding its first input goes to every
    // destination of its first output (usability rule: deleting a node keeps the chain playing).
    std::vector<Cable> keep, ins, outs;
    for (auto& c : cables)
    {
        if (c.dstNode == id) { if (! c.cv && c.dstPort == 0) ins.push_back (c); }
        else if (c.srcNode == id) { if (! c.cv && c.srcPort == 0) outs.push_back (c); }
        else keep.push_back (c);
    }
    nodes.erase (it);
    for (auto& i : ins)
        for (auto& o : outs)
        {
            Cable c { i.srcNode, i.srcPort, o.dstNode, o.dstPort, false };
            if (std::find (keep.begin(), keep.end(), c) == keep.end()) keep.push_back (c);
        }
    if (AudioGraph::validate (describe (keep)).isNotEmpty())   // reconnection not possible: just drop
        keep.erase (std::remove_if (keep.begin(), keep.end(), [&] (const Cable& c)
                    { return std::any_of (ins.begin(), ins.end(), [&] (auto& i) { return i.srcNode == c.srcNode && i.srcPort == c.srcPort; })
                          && std::any_of (outs.begin(), outs.end(), [&] (auto& o) { return o.dstNode == c.dstNode && o.dstPort == c.dstPort; }); }),
                    keep.end());
    cables = keep;
    for (auto& s : scenes) s.nodes.erase (id);
    auto err = publish();
    sendChangeMessage();
    return err;
}

juce::String PatchModel::connect (const Cable& c)
{
    auto cs = cables;
    if (std::find (cs.begin(), cs.end(), c) != cs.end()) return "This cable already exists";
    cs.push_back (c);
    return tryCables (std::move (cs));
}

juce::String PatchModel::disconnect (const Cable& c)
{
    auto cs = cables;
    auto it = std::find (cs.begin(), cs.end(), c);
    if (it == cs.end()) return "Cable not found";
    cs.erase (it);
    return tryCables (std::move (cs));
}

void PatchModel::moveNode (int id, float x, float y)
{
    if (auto* e = findNode (id)) { e->x = x; e->y = y; }
}

void PatchModel::setParam (int nodeId, const juce::String& paramId, float value)
{
    if (auto* e = findNode (nodeId))
        if (auto* p = e->node->findParam (paramId)) p->set (value);
}

juce::File PatchModel::defaultFileFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Bipolar").getChildFile ("IR");
}

juce::File PatchModel::resolveSavedFile (const juce::String& savedPath) const
{
    if (savedPath.isEmpty()) return {};
    if (juce::File::isAbsolutePath (savedPath))
    {
        const juce::File f (savedPath);
        if (f.existsAsFile()) return f;
    }
    // The path may come from macOS or Windows: take the name after either separator.
    const auto name = savedPath.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
    if (name.isEmpty() || ! fileSearchFolder.isDirectory()) return {};
    for (const auto& entry : juce::RangedDirectoryIterator (fileSearchFolder, true, "*", juce::File::findFiles))
        if (entry.getFile().getFileName().equalsIgnoreCase (name))
            return entry.getFile();
    return {};
}

juce::String PatchModel::loadNodeFile (int nodeId, int slot, const juce::File& file)
{
    auto* e = findNode (nodeId);
    if (e == nullptr) return "Node not found";
    return e->node->loadFile (slot, file);
}

void PatchModel::clearNodeFile (int nodeId, int slot)
{
    if (auto* e = findNode (nodeId)) e->node->clearFile (slot);
}

void PatchModel::setBypass (int nodeId, bool b)
{
    if (auto* e = findNode (nodeId)) e->node->bypassed.store (b);
}

void PatchModel::storeScene (int index)
{
    if (index < 0 || index >= numScenes) return;
    auto& s = scenes[(size_t) index];
    s.stored = true;
    s.nodes.clear();
    for (auto& e : nodes)
    {
        NodeState st;
        st.bypass = e.node->bypassed.load();
        for (auto& p : e.node->getParams()) st.params[p->id] = p->get();
        s.nodes[e.id] = std::move (st);
    }
    currentScene = index;
}

bool PatchModel::recallScene (int index)
{
    if (index < 0 || index >= numScenes) return false;
    auto& s = scenes[(size_t) index];
    currentScene = index;
    if (! s.stored) return false;
    for (auto& e : nodes)
    {
        auto it = s.nodes.find (e.id);
        if (it == s.nodes.end()) continue;   // node added after the scene was stored: left as it is
        e.node->bypassed.store (it->second.bypass);
        for (auto& [pid, v] : it->second.params)
            if (auto* p = e.node->findParam (pid)) p->set (v);
    }
    sendChangeMessage();
    return true;
}

juce::ValueTree PatchModel::toValueTree() const
{
    juce::ValueTree root ("Patch");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("name", name, nullptr);
    root.setProperty ("currentScene", currentScene, nullptr);

    juce::ValueTree ns ("Nodes");
    for (auto& e : nodes)
    {
        juce::ValueTree n ("Node");
        n.setProperty ("id", e.id, nullptr);
        n.setProperty ("type", e.node->getTypeId(), nullptr);
        n.setProperty ("x", e.x, nullptr);
        n.setProperty ("y", e.y, nullptr);
        n.setProperty ("bypass", e.node->bypassed.load(), nullptr);
        for (auto& p : e.node->getParams())
        {
            juce::ValueTree pv ("Param");
            pv.setProperty ("id", p->id, nullptr);
            pv.setProperty ("value", p->get(), nullptr);
            n.appendChild (pv, nullptr);
        }
        for (int slot = 0; slot < e.node->getNumFileSlots(); ++slot)
            if (auto path = e.node->getFilePath (slot); path.isNotEmpty())
            {
                juce::ValueTree fv ("File");
                fv.setProperty ("slot", slot, nullptr);
                fv.setProperty ("path", path, nullptr);
                n.appendChild (fv, nullptr);
            }
        ns.appendChild (n, nullptr);
    }
    root.appendChild (ns, nullptr);

    juce::ValueTree cs ("Cables");
    for (auto& c : cables)
    {
        juce::ValueTree cv ("Cable");
        cv.setProperty ("type", c.cv ? "cv" : "audio", nullptr);
        cv.setProperty ("src", c.srcNode, nullptr);
        cv.setProperty ("srcPort", c.srcPort, nullptr);
        cv.setProperty ("dst", c.dstNode, nullptr);
        cv.setProperty ("dstPort", c.dstPort, nullptr);
        cs.appendChild (cv, nullptr);
    }
    root.appendChild (cs, nullptr);

    juce::ValueTree ss ("Scenes");
    for (int i = 0; i < numScenes; ++i)
    {
        auto& s = scenes[(size_t) i];
        if (! s.stored) continue;
        juce::ValueTree sv ("Scene");
        sv.setProperty ("index", i, nullptr);
        for (auto& [id, st] : s.nodes)
        {
            juce::ValueTree nv ("NodeState");
            nv.setProperty ("id", id, nullptr);
            nv.setProperty ("bypass", st.bypass, nullptr);
            for (auto& [pid, v] : st.params)
            {
                juce::ValueTree pv ("Param");
                pv.setProperty ("id", pid, nullptr);
                pv.setProperty ("value", v, nullptr);
                nv.appendChild (pv, nullptr);
            }
            sv.appendChild (nv, nullptr);
        }
        ss.appendChild (sv, nullptr);
    }
    root.appendChild (ss, nullptr);
    return root;
}

void PatchModel::clear()
{
    nodes.clear(); cables.clear();
    for (auto& s : scenes) s = {};
    currentScene = 0; nextId = 3;
    nodes.push_back ({ inputId, createNode ("graph_in"), 40, 200 });
    nodes.push_back ({ outputId, createNode ("graph_out"), 700, 200 });
}

juce::String PatchModel::fromValueTree (const juce::ValueTree& v)
{
    if (! v.hasType ("Patch")) return "This file is not a Bipolar patch";
    if ((int) v.getProperty ("version", 0) > 1) return "Patch created with a newer version of Bipolar";

    // Build the new patch aside, so a broken file leaves the current patch untouched.
    std::vector<NodeEntry> newNodes;
    int maxId = 2;
    bool hasIn = false, hasOut = false;
    for (auto n : v.getChildWithName ("Nodes"))
    {
        const juce::String type = n["type"].toString();
        auto node = createNode (type);
        if (node == nullptr) return "Unknown node type: " + type;
        const int id = n["id"];
        if (type == "graph_in") { if (id != inputId) return "Invalid input node id"; hasIn = true; }
        if (type == "graph_out") { if (id != outputId) return "Invalid output node id"; hasOut = true; }
        node->bypassed.store ((bool) n["bypass"]);
        for (auto p : n)
            if (p.hasType ("Param"))
                if (auto* np = node->findParam (p["id"].toString())) np->set ((float) p["value"]);
        for (auto f : n)
            if (f.hasType ("File"))
            {
                const int slot = f["slot"];
                const juce::String path = f["path"].toString();
                // The saved path first, then a file with the same name in the IR folder (another
                // computer). A file not found keeps its path (the patch can be fixed later); the cab
                // falls back to built-in.
                const juce::File file = resolveSavedFile (path);
                if (! file.existsAsFile() || node->loadFile (slot, file).isNotEmpty())
                    node->rememberFilePath (slot, path);
            }
        newNodes.push_back ({ id, node, (float) n["x"], (float) n["y"] });
        maxId = juce::jmax (maxId, id);
    }
    if (! hasIn || ! hasOut) return "The patch has no input or output node";

    std::vector<Cable> newCables;
    for (auto c : v.getChildWithName ("Cables"))
        newCables.push_back ({ (int) c["src"], (int) c["srcPort"], (int) c["dst"], (int) c["dstPort"], c["type"].toString() == "cv" });

    auto oldNodes = std::move (nodes);
    nodes = std::move (newNodes);
    if (auto err = AudioGraph::validate (describe (newCables)); err.isNotEmpty())
    {
        nodes = std::move (oldNodes);
        return "Invalid patch: " + err;
    }

    cables = std::move (newCables);
    for (auto& s : scenes) s = {};
    for (auto sv : v.getChildWithName ("Scenes"))
    {
        const int i = sv["index"];
        if (i < 0 || i >= numScenes) continue;
        auto& s = scenes[(size_t) i];
        s.stored = true;
        for (auto nv : sv)
        {
            NodeState st;
            st.bypass = nv["bypass"];
            for (auto pv : nv) st.params[pv["id"].toString()] = (float) pv["value"];
            s.nodes[(int) nv["id"]] = std::move (st);
        }
    }
    name = v.getProperty ("name", "Patch").toString();
    currentScene = juce::jlimit (0, numScenes - 1, (int) v.getProperty ("currentScene", 0));
    nextId = maxId + 1;
    auto err = publish();
    sendChangeMessage();
    return err;
}

void PatchModel::loadMinimal()
{
    clear();
    name = "Clean";
    const int di = nextId++;
    nodes.push_back ({ di, createNode ("clean_di"), 360, 200 });
    cables = { { inputId, 0, di, 0, false }, { di, 0, outputId, 0, false } };
    publish();
    sendChangeMessage();
}

void PatchModel::loadDefault()
{
    // Genre-oriented starting rig (metal / industrial): the lows stay clean and tight, the rest is
    // distorted and goes through amp + cab, then a final EQ. Every block is ready to tweak.
    //   In -> Compressor -> Splitter (2 bands, 150 Hz) -> Low:  Clean DI ----------------> Mixer -> EQ -> Out
    //                                                  -> High: Alpha-Omega -> Amp + Cab ->
    clear();
    name = "Init";
    auto add = [this] (const char* type, float x, float y) { const int id = nextId++; nodes.push_back ({ id, createNode (type), x, y }); return id; };
    auto set = [this] (int id, const char* param, float v) { if (auto* p = findNode (id)->node->findParam (param)) p->set (v); };
    findNode (inputId)->x = 20;  findNode (inputId)->y = 240;
    const int comp = add ("compressor", 160, 200);
    const int split = add ("splitter", 390, 200);
    const int clean = add ("clean_di", 640, 40);
    const int drive = add ("alpha_omega", 640, 330);
    const int amp = add ("dual_amp", 950, 330);
    const int mix = add ("mixer", 1250, 120);
    const int eq = add ("bass_eq", 1520, 160);
    findNode (outputId)->x = 1780; findNode (outputId)->y = 240;

    set (comp, "squash", 35);
    set (split, "mode", 1); set (split, "low", 150);
    set (clean, "lowcut", 30);
    set (drive, "drive", 55); set (drive, "dynamics", 30); set (drive, "blend", 100); set (drive, "character", 60);
    set (amp, "again", 15);
    set (mix, "level2", -3);
    cables = { { inputId, 0, comp, 0, false }, { comp, 0, split, 0, false },
               { split, 0, clean, 0, false }, { split, 1, drive, 0, false },
               { drive, 0, amp, 0, false },
               { clean, 0, mix, 0, false }, { amp, 0, mix, 1, false },
               { mix, 0, eq, 0, false }, { eq, 0, outputId, 0, false } };
    publish();
    sendChangeMessage();
}

} // namespace bp
