#include "AudioGraph.h"
#include <map>
#include <queue>

namespace bp
{

namespace
{
    struct Info { int index; DSPNode* node; };

    bool portOk (DSPNode* n, int port, bool cv, bool output)
    {
        const int count = output ? (cv ? n->getNumCVOuts() : n->getNumAudioOuts())
                                 : (cv ? n->getNumCVIns() : n->getNumAudioIns());
        return port >= 0 && port < count;
    }

    // Topological order ignoring cables that enter a Feedback node. Empty if there is a cycle.
    std::vector<int> topoOrder (const GraphDesc& g, const std::map<int, Info>& idx)
    {
        const int n = (int) g.nodes.size();
        std::vector<int> indeg ((size_t) n, 0);
        std::vector<std::vector<int>> adj ((size_t) n);
        for (auto& c : g.cables)
        {
            const auto& s = idx.at (c.srcNode); const auto& d = idx.at (c.dstNode);
            if (d.node->isFeedback()) continue;
            adj[(size_t) s.index].push_back (d.index);
            ++indeg[(size_t) d.index];
        }
        std::queue<int> q;
        for (int i = 0; i < n; ++i) if (indeg[(size_t) i] == 0) q.push (i);
        std::vector<int> order;
        while (! q.empty())
        {
            const int v = q.front(); q.pop();
            order.push_back (v);
            for (int w : adj[(size_t) v]) if (--indeg[(size_t) w] == 0) q.push (w);
        }
        if ((int) order.size() != n) order.clear();
        return order;
    }

    std::map<int, Info> indexOf (const GraphDesc& g)
    {
        std::map<int, Info> m;
        for (int i = 0; i < (int) g.nodes.size(); ++i) m[g.nodes[(size_t) i].id] = { i, g.nodes[(size_t) i].node.get() };
        return m;
    }
}

juce::String AudioGraph::validate (const GraphDesc& g)
{
    std::map<int, Info> idx;
    for (int i = 0; i < (int) g.nodes.size(); ++i)
    {
        const auto& e = g.nodes[(size_t) i];
        if (e.node == nullptr) return "Nodo vuoto";
        if (idx.count (e.id)) return "Id di nodo duplicato";
        idx[e.id] = { i, e.node.get() };
    }
    if (! idx.count (g.inputNodeId) || ! idx.count (g.outputNodeId)) return "Mancano l'ingresso o l'uscita del grafo";

    for (size_t i = 0; i < g.cables.size(); ++i)
    {
        const auto& c = g.cables[i];
        if (! idx.count (c.srcNode) || ! idx.count (c.dstNode)) return "Cavo collegato a un nodo inesistente";
        if (c.srcNode == c.dstNode) return "Un nodo non puo' essere collegato a se stesso (usa il nodo Feedback)";
        if (! portOk (idx[c.srcNode].node, c.srcPort, c.cv, true) || ! portOk (idx[c.dstNode].node, c.dstPort, c.cv, false))
            return c.cv ? "Porta CV inesistente (i cavi CV vanno da un'uscita CV a un ingresso CV)"
                        : "Porta audio inesistente (i cavi audio vanno da un'uscita audio a un ingresso audio)";
        for (size_t j = 0; j < i; ++j) if (g.cables[j] == c) return "Cavo duplicato";
    }
    if (topoOrder (g, idx).empty())
        return "Questo collegamento crea un anello: il suono puo' tornare indietro solo passando da un nodo Feedback";
    return {};
}

std::unique_ptr<ExecutionPlan> AudioGraph::build (const GraphDesc& g, double sampleRate, int maxBlock) const
{
    auto idx = indexOf (g);
    const auto order = topoOrder (g, idx);
    const int n = (int) g.nodes.size();

    auto plan = std::make_unique<ExecutionPlan>();
    plan->maxBlock = maxBlock;
    plan->fadeStep = 1.0f / (float) (sampleRate * 0.008);
    plan->bypassStep = 1.0f / (float) (sampleRate * 0.010);

    auto newBuffer = [&plan, maxBlock] { plan->buffers.emplace_back (2, maxBlock); plan->buffers.back().clear(); return (int) plan->buffers.size() - 1; };

    // Output buffers of every node
    std::vector<std::vector<int>> aOut ((size_t) n), cOut ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        auto* node = g.nodes[(size_t) i].node.get();
        for (int p = 0; p < node->getNumAudioOuts(); ++p) aOut[(size_t) i].push_back (newBuffer());
        for (int p = 0; p < node->getNumCVOuts(); ++p) cOut[(size_t) i].push_back (newBuffer());
    }

    // Latency: outLat[i] = alignment of the node's inputs + its own latency. Feedback outputs restart at 0.
    std::vector<int> align ((size_t) n, 0), outLat ((size_t) n, 0);
    for (int v : order)
    {
        auto* node = g.nodes[(size_t) v].node.get();
        int a = 0;
        if (! node->isFeedback())
            for (auto& c : g.cables)
                if (idx[c.dstNode].index == v) a = juce::jmax (a, outLat[(size_t) idx[c.srcNode].index]);
        align[(size_t) v] = a;
        outLat[(size_t) v] = node->isFeedback() ? 0 : a + node->getLatencySamples();
    }

    plan->steps.resize ((size_t) n);
    for (int k = 0; k < n; ++k)
    {
        const int v = order[(size_t) k];
        auto& st = plan->steps[(size_t) k];
        auto* node = g.nodes[(size_t) v].node.get();
        st.node = g.nodes[(size_t) v].node;
        st.audioOuts = aOut[(size_t) v];
        st.cvOuts = cOut[(size_t) v];
        st.audioIns.resize ((size_t) node->getNumAudioIns());
        st.cvIns.resize ((size_t) node->getNumCVIns());
        for (auto& ip : st.audioIns) ip.buffer = newBuffer();
        for (auto& ip : st.cvIns) ip.buffer = newBuffer();

        for (auto& c : g.cables)
        {
            if (idx[c.dstNode].index != v) continue;
            const int s = idx[c.srcNode].index;
            ExecutionPlan::Source src { c.cv ? cOut[(size_t) s][(size_t) c.srcPort] : aOut[(size_t) s][(size_t) c.srcPort], 0, -1 };
            if (! node->isFeedback())
            {
                src.delay = align[(size_t) v] - outLat[(size_t) s];
                if (src.delay > 0)
                {
                    plan->delays.emplace_back();
                    plan->delays.back().prepare (src.delay + 1);
                    src.delayLine = (int) plan->delays.size() - 1;
                }
            }
            (c.cv ? st.cvIns : st.audioIns)[(size_t) c.dstPort].sources.push_back (src);
        }
        if (node->isFeedback()) plan->feedbackSteps.push_back (k);
        if (g.nodes[(size_t) v].id == g.inputNodeId && ! st.audioOuts.empty()) plan->inputBuffer = st.audioOuts[0];
        if (g.nodes[(size_t) v].id == g.outputNodeId && ! st.audioIns.empty())
        {
            plan->outputBuffer = st.audioIns[0].buffer;
            plan->totalLatency = align[(size_t) v];
        }
    }

    // Raw pointers for the audio thread (buffers no longer move)
    for (auto& st : plan->steps)
    {
        for (auto& ip : st.audioIns) st.ioAudioIn.push_back ({ plan->buffers[(size_t) ip.buffer].getReadPointer (0), plan->buffers[(size_t) ip.buffer].getReadPointer (1) });
        for (int b : st.audioOuts) st.ioAudioOut.push_back ({ plan->buffers[(size_t) b].getWritePointer (0), plan->buffers[(size_t) b].getWritePointer (1) });
        for (auto& ip : st.cvIns) st.ioCvIn.push_back (plan->buffers[(size_t) ip.buffer].getReadPointer (0));
        for (int b : st.cvOuts) st.ioCvOut.push_back (plan->buffers[(size_t) b].getWritePointer (0));
    }
    return plan;
}

juce::String AudioGraph::publish (const GraphDesc& g, double sampleRate, int maxBlock)
{
    if (auto err = validate (g); err.isNotEmpty()) return err;
    for (auto& e : g.nodes) e.node->prepareIfNeeded (sampleRate, maxBlock);
    auto plan = build (g, sampleRate, maxBlock);
    latency.store (plan->totalLatency);
    pending.store (plan.get());
    owned.push_back (std::move (plan));
    freeRetiredPlans();
    return {};
}

void AudioGraph::freeRetiredPlans()
{
    auto* p = pending.load(); auto* a = active.load(); auto* s = seen.load();
    owned.erase (std::remove_if (owned.begin(), owned.end(), [&] (const std::unique_ptr<ExecutionPlan>& x)
                 { return x.get() != p && x.get() != a && x.get() != s; }), owned.end());
}

void AudioGraph::runPlan (ExecutionPlan& p, const float* inL, const float* inR, int n)
{
    auto& bufs = p.buffers;
    if (p.inputBuffer >= 0)
    {
        bufs[(size_t) p.inputBuffer].copyFrom (0, 0, inL, n);
        bufs[(size_t) p.inputBuffer].copyFrom (1, 0, inR, n);
    }

    auto gather = [&] (const ExecutionPlan::InPort& ip, bool stereo)
    {
        auto& dst = bufs[(size_t) ip.buffer];
        dst.clear (0, n);
        for (auto& s : ip.sources)
        {
            const auto& src = bufs[(size_t) s.buffer];
            if (s.delayLine < 0)
            {
                dst.addFrom (0, 0, src, 0, 0, n);
                if (stereo) dst.addFrom (1, 0, src, 1, 0, n);
            }
            else
            {
                auto& dl = p.delays[(size_t) s.delayLine];
                const float* sl = src.getReadPointer (0);
                const float* sr = src.getReadPointer (stereo ? 1 : 0);
                float* dlL = dst.getWritePointer (0);
                float* dlR = dst.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    float l = sl[i], r = sr[i];
                    dl.process (l, r, s.delay);
                    dlL[i] += l;
                    if (stereo) dlR[i] += r;
                }
            }
        }
    };

    for (auto& st : p.steps)
    {
        auto& node = *st.node;
        for (auto& ip : st.audioIns) gather (ip, true);
        for (auto& ip : st.cvIns) gather (ip, false);

        const float target = node.bypassed.load (std::memory_order_relaxed) ? 0.0f : 1.0f;
        const bool hasThru = ! st.ioAudioIn.empty() && ! st.ioAudioOut.empty();
        if (target <= 0.0f && node.bypassMix <= 0.0f)
        {
            // Fully bypassed: no processing. Audio passes from the first input to the first output.
            for (size_t o = 0; o < st.ioAudioOut.size(); ++o)
            {
                auto& out = st.ioAudioOut[o];
                if (o == 0 && hasThru) { std::copy (st.ioAudioIn[0].l, st.ioAudioIn[0].l + n, out.l); std::copy (st.ioAudioIn[0].r, st.ioAudioIn[0].r + n, out.r); }
                else { std::fill (out.l, out.l + n, 0.0f); std::fill (out.r, out.r + n, 0.0f); }
            }
            for (auto* c : st.ioCvOut) std::fill (c, c + n, 0.0f);
            node.meter.store (0.0f, std::memory_order_relaxed);
            continue;
        }

        ProcessIO io { n, st.ioAudioIn.data(), st.ioAudioOut.data(), st.ioCvIn.data(), st.ioCvOut.data() };
        node.process (io);

        if (target < 1.0f || node.bypassMix < 1.0f)
        {
            float m = node.bypassMix;
            for (int i = 0; i < n; ++i)
            {
                m = target > m ? juce::jmin (target, m + p.bypassStep) : juce::jmax (target, m - p.bypassStep);
                for (size_t o = 0; o < st.ioAudioOut.size(); ++o)
                {
                    auto& out = st.ioAudioOut[o];
                    const float dl = (o == 0 && hasThru) ? st.ioAudioIn[0].l[i] : 0.0f;
                    const float dr = (o == 0 && hasThru) ? st.ioAudioIn[0].r[i] : 0.0f;
                    out.l[i] = m * out.l[i] + (1.0f - m) * dl;
                    out.r[i] = m * out.r[i] + (1.0f - m) * dr;
                }
                for (auto* c : st.ioCvOut) c[i] *= m;
            }
            node.bypassMix = m;
        }

        float peak = 0.0f;
        if (! st.ioAudioOut.empty())
            for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (st.ioAudioOut[0].l[i]), std::abs (st.ioAudioOut[0].r[i]));
        else if (! st.ioCvOut.empty())
            for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (st.ioCvOut[0][i]));
        else if (! st.ioAudioIn.empty())
            for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (st.ioAudioIn[0].l[i]), std::abs (st.ioAudioIn[0].r[i]));
        node.meter.store (juce::jmax (peak, node.meter.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
    }

    // Feedback nodes store this block's input for the next block.
    for (int k : p.feedbackSteps)
    {
        auto& st = p.steps[(size_t) k];
        if (st.audioIns.empty()) continue;
        gather (st.audioIns[0], true);
        st.node->capture (st.ioAudioIn[0], n);
    }
}

void AudioGraph::process (float* L, float* R, int n)
{
    // Confirm which pending plan we look at, so the message thread never frees it under us.
    ExecutionPlan* want = nullptr;
    do { want = pending.load(); seen.store (want); } while (want != pending.load());

    ExecutionPlan* cur = active.load();
    if (want != cur && (cur == nullptr || fadeGain <= 0.0f))
    {
        cur = want;
        active.store (cur);
    }
    if (cur == nullptr || cur->outputBuffer < 0 || n > cur->maxBlock)
    {
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        return;
    }

    runPlan (*cur, L, R, n);
    const auto& out = cur->buffers[(size_t) cur->outputBuffer];
    const float target = (want == cur) ? 1.0f : 0.0f;
    const float* ol = out.getReadPointer (0);
    const float* orr = out.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        fadeGain = target > fadeGain ? juce::jmin (1.0f, fadeGain + cur->fadeStep) : juce::jmax (0.0f, fadeGain - cur->fadeStep);
        L[i] = ol[i] * fadeGain;
        R[i] = orr[i] * fadeGain;
    }
}

} // namespace bp
