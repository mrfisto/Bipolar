// Bipolar offline test: runs the engine without a DAW and checks the milestone-1 rules.
// Exit code 0 = all checks passed.
#include "PluginProcessor.h"
#include "Nodes/NodeFactory.h"
#include <cstdio>

using namespace bp;

namespace
{
int failures = 0;
void check (bool ok, const char* what, const juce::String& detail = {})
{
    std::printf ("[%s] %s %s\n", ok ? " OK " : "FAIL", what, detail.toRawUTF8());
    if (! ok) ++failures;
}

constexpr double sr = 48000.0;
constexpr int block = 256;

// Test-only node: a pure delay that reports its latency (stands in for oversampling / lookahead).
class LatentNode : public DSPNode
{
public:
    explicit LatentNode (int s) : lat (s) {}
    juce::String getTypeId() const override { return "test_latent"; }
    juce::String getDisplayName() const override { return "Latent"; }
    void prepare (double, int) override { d.prepare (lat + 2); }
    void reset() override { d.reset(); }
    int getLatencySamples() const override { return lat; }
    void process (const ProcessIO& io) override
    {
        for (int i = 0; i < io.numSamples; ++i)
        {
            float l = io.audioIn[0].l[i], r = io.audioIn[0].r[i];
            d.process (l, r, lat);
            io.audioOut[0].l[i] = l; io.audioOut[0].r[i] = r;
        }
    }
    int lat; StereoDelay d;
};

// Test-only CV source: constant value.
class ConstCV : public DSPNode
{
public:
    juce::String getTypeId() const override { return "test_cv"; }
    juce::String getDisplayName() const override { return "Const CV"; }
    int getNumAudioIns() const override { return 0; }
    int getNumAudioOuts() const override { return 0; }
    int getNumCVOuts() const override { return 1; }
    void prepare (double, int) override {}
    void reset() override {}
    void process (const ProcessIO& io) override { std::fill (io.cvOut[0], io.cvOut[0] + io.numSamples, value.load()); }
    std::atomic<float> value { 0.0f };
};

// Runs a whole signal through the engine in blocks.
std::vector<float> run (AudioGraph& g, const std::vector<float>& in, int blk = block)
{
    std::vector<float> L (in), R (in);
    for (size_t off = 0; off < in.size(); off += (size_t) blk)
    {
        const int n = (int) std::min ((size_t) blk, in.size() - off);
        g.process (L.data() + off, R.data() + off, n);
    }
    return L;
}

std::vector<float> sine (float hz, float amp, int len)
{
    std::vector<float> x ((size_t) len);
    for (int i = 0; i < len; ++i) x[(size_t) i] = amp * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
    return x;
}

float rms (const std::vector<float>& x, int from, int to)
{
    double s = 0; for (int i = from; i < to; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
    return (float) std::sqrt (s / juce::jmax (1, to - from));
}

float maxStep (const std::vector<float>& x, int from = 1)
{
    float m = 0; for (size_t i = (size_t) from; i < x.size(); ++i) m = juce::jmax (m, std::abs (x[i] - x[i - 1]));
    return m;
}

// Synthetic bass riff: low B (30.9 Hz), low E (41.2), A (55), D (73.4), G (98), with plucks and decay.
std::vector<float> bassRiff (int len)
{
    const float notes[] = { 30.87f, 41.2f, 55.0f, 73.42f, 98.0f, 41.2f, 82.4f, 41.2f };
    std::vector<float> x ((size_t) len, 0.0f);
    const int noteLen = (int) (sr * 0.4);
    double ph = 0;
    for (int i = 0; i < len; ++i)
    {
        const int k = (i / noteLen) % 8; const int t = i % noteLen;
        const float f = notes[k];
        ph += f / sr;
        const float env = std::exp (-(float) t / (float) (sr * 0.35)) * (1.0f - std::exp (-(float) t / 40.0f));
        const double p = 2.0 * juce::MathConstants<double>::pi * ph;
        x[(size_t) i] = 0.5f * env * (float) (std::sin (p) + 0.5 * std::sin (2 * p) + 0.25 * std::sin (3 * p) + 0.1 * std::sin (5 * p));
    }
    return x;
}

// Runs one node directly (no graph) on a mono signal copied to both channels. Returns the left output.
std::vector<float> runNode (DSPNode& node, const std::vector<float>& in, int blk = block, std::vector<float>* cvOut = nullptr)
{
    std::vector<float> outL (in.size()), outR (in.size()), cv (in.size());
    std::vector<float> zeros ((size_t) blk, 0.0f);
    for (size_t off = 0; off < in.size(); off += (size_t) blk)
    {
        const int n = (int) std::min ((size_t) blk, in.size() - off);
        StereoIn si { in.data() + off, in.data() + off };
        StereoOut so { outL.data() + off, outR.data() + off };
        std::vector<const float*> cvIns ((size_t) node.getNumCVIns(), zeros.data());
        std::vector<float*> cvOuts ((size_t) node.getNumCVOuts(), cv.data() + off);
        ProcessIO io;
        io.numSamples = n; io.audioIn = &si; io.audioOut = &so;
        io.cvIn = cvIns.data(); io.cvOut = cvOuts.data();
        node.process (io);
    }
    if (cvOut != nullptr) *cvOut = cv;
    return outL;
}

NodePtr makeNode (const char* type)
{
    auto n = createNode (type);
    n->forcePrepare (sr, block);
    return n;
}

void setP (DSPNode& n, const char* id, float v) { n.findParam (id)->set (v); }

// Harmonic distortion + noise: share of the signal that is not the sine at frequency f.
float thd (const std::vector<float>& x, float f, int from, int to)
{
    const double period = sr / f;                      // measure over whole periods only
    to = from + (int) (std::floor ((to - from) / period) * period);
    double a = 0, b = 0, e = 0;
    for (int i = from; i < to; ++i)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f * i / sr;
        a += x[(size_t) i] * std::sin (w); b += x[(size_t) i] * std::cos (w); e += (double) x[(size_t) i] * x[(size_t) i];
    }
    const int n = to - from;
    a *= 2.0 / n; b *= 2.0 / n;
    const double fund = 0.5 * (a * a + b * b);
    const double total = e / n;
    return (float) std::sqrt (juce::jmax (0.0, total - fund) / juce::jmax (1.0e-12, total));
}

float dbRatio (float a, float b) { return juce::Decibels::gainToDecibels (a / juce::jmax (1.0e-9f, b), -200.0f); }

// Soft note then loud note (20 dB apart) at frequency f: returns loud/soft output ratio in dB.
float dynamicRange (DSPNode& node, float f)
{
    node.reset();
    auto soft = sine (f, 0.03f, (int) sr / 2), loud = sine (f, 0.3f, (int) sr / 2);
    std::vector<float> x (soft); x.insert (x.end(), loud.begin(), loud.end());
    auto y = runNode (node, x);
    return dbRatio (rms (y, 36000, 48000), rms (y, 12000, 24000));
}
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::MessageManager::getInstance();   // the processor owns a timer
    juce::Random rng (1234);

    // 1. Graph validation and default patch ---------------------------------------------------
    {
        AudioGraph g; PatchModel m (g);
        m.setAudioSettings (sr, block);
        check (g.getLatencySamples() == 0, "Default rig: 0 samples latency");
        {
            auto riff = bassRiff ((int) sr * 3);
            auto out = run (g, riff);
            bool finite = true; for (float v : out) finite = finite && std::isfinite (v);
            const float gainDb = juce::Decibels::gainToDecibels (rms (out, 24000, (int) sr * 3) / rms (riff, 24000, (int) sr * 3));
            check (finite && m.getNodes().size() == 9 && std::abs (gainDb) < 12.0f, "Default rig (comp, split, drive, amp + cab, EQ): valid output, level in range",
                   juce::String (gainDb, 1) + " dB");
        }
        m.loadMinimal();
        auto in = sine (82.4f, 0.5f, (int) sr);
        auto out = run (g, in);
        check (std::abs (rms (out, 24000, 48000) / rms (in, 24000, 48000) - 1.0f) < 0.01f, "Minimal patch (Clean DI): sound passes unchanged");

        const int a = m.addNode ("gain_vca", 300, 100);
        const int b = m.addNode ("gain_vca", 400, 100);
        check (m.connect ({ PatchModel::inputId, 0, a, 0 }).isEmpty() && m.connect ({ a, 0, b, 0 }).isEmpty(), "Chain connection");
        auto err = m.connect ({ b, 0, a, 0 });
        check (err.isNotEmpty(), "Loop without Feedback refused:", err);
        err = m.connect ({ PatchModel::inputId, 0, a, 0, true });
        check (err.isNotEmpty(), "Audio cable on CV port refused:", err);
        err = m.connect ({ a, 0, a, 0 });
        check (err.isNotEmpty(), "Node connected to itself refused:", err);
        const int fb = m.addNode ("feedback", 350, 300);
        check (m.connect ({ b, 0, fb, 0 }).isEmpty() && m.connect ({ fb, 0, a, 0 }).isEmpty(), "Loop through the Feedback node accepted");
    }

    // 2. Latency compensation --------------------------------------------------------------------
    {
        AudioGraph g;
        GraphDesc d;
        auto in = createNode ("graph_in"), out = createNode ("graph_out"), split = createNode ("splitter"), mix = createNode ("mixer");
        auto lat = std::make_shared<LatentNode> (100);
        d.nodes = { { 1, in }, { 2, out }, { 3, split }, { 4, lat }, { 5, mix } };
        d.inputNodeId = 1; d.outputNodeId = 2;
        d.cables = { { 1, 0, 3, 0 }, { 3, 0, 4, 0 }, { 4, 0, 5, 0 }, { 3, 1, 5, 1 }, { 5, 0, 2, 0 } };
        check (g.publish (d, sr, block).isEmpty(), "Parallel graph with latent branch published");
        check (g.getLatencySamples() == 100, "Latency reported to host = 100 samples", juce::String (g.getLatencySamples()));
        std::vector<float> x ((size_t) sr / 2, 0.0f);
        x[4800] = 0.5f;
        auto y = run (g, x);
        int peaks = 0, where = -1;
        for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 0.05f) { ++peaks; where = (int) i; }
        check (peaks == 1 && where == 4900 && std::abs (y[4900] - 1.0f) < 0.01f,
               "Branches aligned: a single impulse (coherent sum, no comb filtering)",
               "peaks=" + juce::String (peaks) + " pos=" + juce::String (where) + " amp=" + juce::String (where >= 0 ? y[(size_t) where] : 0.0f));
    }

    // 3. Crossover: the bands sum back flat ------------------------------------------------------
    {
        AudioGraph g; PatchModel m (g);
        m.setAudioSettings (sr, block);
        for (auto& c : std::vector<Cable> (m.getCables())) m.disconnect (c);
        const int sp = m.addNode ("splitter", 200, 200), mx = m.addNode ("mixer", 400, 200);
        m.setParam (sp, "mode", 2); m.setParam (sp, "low", 150); m.setParam (sp, "high", 1200);
        m.connect ({ PatchModel::inputId, 0, sp, 0 });
        for (int k = 0; k < 3; ++k) m.connect ({ sp, k, mx, k });
        m.connect ({ mx, 0, PatchModel::outputId, 0 });
        float worst = 0;
        for (float f : { 40.0f, 100.0f, 150.0f, 400.0f, 1200.0f, 3000.0f, 9000.0f })
        {
            auto in = sine (f, 0.3f, (int) sr / 2);
            auto out = run (g, in);
            worst = juce::jmax (worst, std::abs (juce::Decibels::gainToDecibels (rms (out, 12000, 24000) / rms (in, 12000, 24000))));
        }
        check (worst < 0.1f, "3-band crossover: flat sum (max error in dB)", juce::String (worst, 3));
    }

    // 4. Feedback: echoes, bounded ---------------------------------------------------------------
    {
        AudioGraph g; PatchModel m (g);
        m.setAudioSettings (sr, block);
        for (auto& c : std::vector<Cable> (m.getCables())) m.disconnect (c);
        const int mx = m.addNode ("mixer", 300, 200), fb = m.addNode ("feedback", 300, 400), gain = m.addNode ("gain_vca", 400, 400);
        m.setParam (fb, "amount", 0.95f); m.setParam (fb, "tone", 12000);
        m.setParam (gain, "gain", 12.0f);              // deliberately unstable loop: +12 dB
        m.connect ({ PatchModel::inputId, 0, mx, 0 });
        m.connect ({ mx, 0, PatchModel::outputId, 0 });
        m.connect ({ mx, 0, gain, 0 });
        m.connect ({ gain, 0, fb, 0 });
        m.connect ({ fb, 0, mx, 1 });
        std::vector<float> x ((size_t) sr * 3, 0.0f);
        for (int i = 4800; i < 4900; ++i) x[(size_t) i] = 0.3f;
        auto y = run (g, x);
        float peak = 0; bool finite = true;
        for (float v : y) { peak = juce::jmax (peak, std::abs (v)); finite = finite && std::isfinite (v); }
        check (finite && peak < 4.0f, "Unstable feedback loop (+12 dB) stays bounded", "peak=" + juce::String (peak, 2));
        check (std::abs (y[4800 + block + 50]) > 0.05f, "Feedback returns the signal after one block");
    }

    // 5. CV into the VCA ---------------------------------------------------------------------------
    {
        AudioGraph g;
        auto cv = std::make_shared<ConstCV>();
        GraphDesc d;
        d.nodes = { { 1, createNode ("graph_in") }, { 2, createNode ("graph_out") }, { 3, createNode ("gain_vca") }, { 4, cv } };
        d.inputNodeId = 1; d.outputNodeId = 2;
        d.cables = { { 1, 0, 3, 0 }, { 3, 0, 2, 0 }, { 4, 0, 3, 0, true } };
        check (g.publish (d, sr, block).isEmpty(), "CV cable into the VCA accepted");
        auto in = sine (82.4f, 0.5f, (int) sr / 2);
        cv->value = 0.0f; auto a = run (g, in);
        cv->value = -1.0f; auto b = run (g, in);
        cv->value = 1.0f; auto c = run (g, in);
        check (std::abs (rms (a, 12000, 24000) / rms (in, 12000, 24000) - 1.0f) < 0.01f, "CV = 0: volume unchanged");
        check (rms (b, 12000, 24000) < 1.0e-4f, "CV = -1: VCA closed");
        check (std::abs (rms (c, 12000, 24000) / rms (in, 12000, 24000) - 2.0f) < 0.02f, "CV = +1: +6 dB");
    }

    // 6. Clicks: bypass and graph change -----------------------------------------------------------
    {
        AudioGraph g; PatchModel m (g);
        m.setAudioSettings (sr, block);
        m.loadMinimal();
        const int di = m.getNodes()[2].id;
        m.setParam (di, "level", 6.0f);
        auto in = sine (82.4f, 0.4f, (int) sr * 2);
        const float sineStep = maxStep (sine (82.4f, 0.8f, 4800));   // +6 dB sine
        std::vector<float> L (in), R (in);
        for (size_t off = 0; off < in.size(); off += block)
        {
            if (off <= (size_t) (sr * 0.5) && (size_t) (sr * 0.5) < off + block) m.setBypass (di, true);
            if (off == (size_t) (sr * 0.8)) m.setBypass (di, false);
            if (off == (size_t) (sr * 1.2)) { const int v = m.addNode ("gain_vca", 500, 300); m.disconnect ({ di, 0, PatchModel::outputId, 0 }); m.connect ({ di, 0, v, 0 }); m.connect ({ v, 0, PatchModel::outputId, 0 }); }
            g.process (L.data() + off, R.data() + off, block);
        }
        const float step = maxStep (L, (int) (sr * 0.1));
        check (step <= sineStep * 1.05f, "No clicks on bypass and graph changes",
               "max step " + juce::String (step, 5) + " vs sine " + juce::String (sineStep, 5));
    }

    // 7. Patch file round trip and scenes ---------------------------------------------------------
    {
        AudioGraph g; PatchModel m (g);
        m.setAudioSettings (sr, block);
        const int sp = m.addNode ("splitter", 100, 50), mx = m.addNode ("mixer", 200, 60);
        m.setParam (sp, "mode", 1); m.setParam (mx, "pan2", -0.5f);
        m.connect ({ PatchModel::inputId, 0, sp, 0 }); m.connect ({ sp, 0, mx, 0 }); m.connect ({ sp, 1, mx, 1 });
        m.storeScene (0);
        m.setParam (mx, "level1", -12.0f); m.setBypass (sp, true);
        m.storeScene (3);
        const auto xml1 = m.toValueTree().toXmlString();

        AudioGraph g2; PatchModel m2 (g2);
        const size_t nodeCount = m.getNodes().size();
        auto err = m2.fromValueTree (juce::ValueTree::fromXml (xml1));
        check (err.isEmpty() && m2.toValueTree().toXmlString() == xml1, "Patch saved and reloaded identical", err);

        m2.recallScene (0);
        check (m2.findNode (mx)->node->findParam ("level1")->get() == 0.0f && ! m2.findNode (sp)->node->bypassed.load(), "Scene 1 recalled");
        m2.recallScene (3);
        check (m2.findNode (mx)->node->findParam ("level1")->get() == -12.0f && m2.findNode (sp)->node->bypassed.load(), "Scene 4 recalled");
        check (m2.fromValueTree (juce::ValueTree ("Banana")).isNotEmpty() && m2.getNodes().size() == nodeCount, "Invalid file refused, current patch untouched");

        const int before = (int) m.getCables().size();
        m.removeNode (sp);
        check (m.getCables().size() < (size_t) before && m.findNode (sp) == nullptr, "Node deleted with its cables");
    }

    // 8. Whole plugin: global stages, ceiling, tuner, gate, state ----------------------------------
    {
        BipolarProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        auto riff = bassRiff ((int) sr * 4);
        auto render = [&] (const std::vector<float>& x, int blk)
        {
            std::vector<float> outL;
            juce::AudioBuffer<float> buf (2, blk); juce::MidiBuffer midi;
            for (size_t off = 0; off < x.size(); off += (size_t) blk)
            {
                const int n = (int) std::min ((size_t) blk, x.size() - off);
                buf.setSize (2, n, false, false, true);
                for (int ch = 0; ch < 2; ++ch) buf.copyFrom (ch, 0, x.data() + off, n);
                p.processBlock (buf, midi);
                outL.insert (outL.end(), buf.getReadPointer (0), buf.getReadPointer (0) + n);
            }
            return outL;
        };
        auto y = render (riff, 512);
        bool finite = true; for (float v : y) finite = finite && std::isfinite (v);
        check (finite, "Plugin: bass riff (low B, low E...) through the default rig, valid output");

        // Bass on the right input only (stereo track / interface input 2): both speakers play
        {
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
            double eL = 0, eR = 0;
            for (int b = 0; b < 200; ++b)
            {
                for (int i = 0; i < 512; ++i)
                {
                    buf.setSample (0, i, 0.0f);
                    buf.setSample (1, i, riff[(size_t) (b * 512 + i) % riff.size()]);
                }
                p.processBlock (buf, midi);
                if (b >= 100) for (int i = 0; i < 512; ++i) { eL += buf.getSample (0, i) * buf.getSample (0, i); eR += buf.getSample (1, i) * buf.getSample (1, i); }
            }
            const float bal = (float) (10.0 * std::log10 ((eL + 1.0e-12) / (eR + 1.0e-12)));
            check (std::abs (bal) < 1.0f && eL > 1.0e-3, "Bass on one input only: sound on both speakers", "L/R balance " + juce::String (bal, 2) + " dB");
        }

        p.patch.loadMinimal(); p.runMessageThreadTasks();
        y = render (riff, 512);

        // Block larger than prepared (some hosts do it): processed in chunks
        auto y2 = render (riff, 2048);
        bool same = true; for (size_t i = 48000; i < y.size(); ++i) same = same && std::abs (y[i] - y2[i]) < 1.0e-4f;
        check (same, "Blocks larger than prepared: same result");

        // Ceiling with heavy input and Slam
        p.apvts.getParameter ("inGain")->setValueNotifyingHost (p.apvts.getParameter ("inGain")->convertTo0to1 (24.0f));
        p.apvts.getParameter ("slam")->setValueNotifyingHost (1.0f);
        auto hot = render (riff, 512);
        float peak = 0; for (float v : hot) peak = juce::jmax (peak, std::abs (v));
        check (peak <= juce::Decibels::decibelsToGain (-0.5f) + 1.0e-6f, "Limiter: peaks below -0.5 dBFS with +24 dB and Slam at max",
               juce::String (juce::Decibels::gainToDecibels (peak), 2) + " dBFS");
        p.apvts.getParameter ("slam")->setValueNotifyingHost (0.0f);
        p.apvts.getParameter ("inGain")->setValueNotifyingHost (p.apvts.getParameter ("inGain")->convertTo0to1 (0.0f));

        // Tuner on low E and low B
        for (float f : { 41.2f, 30.87f, 23.12f, 98.0f })
        {
            render (sine (f, 0.3f, (int) sr / 2), 512);
            const float hz = p.inputStage.tunerHz.load();
            check (std::abs (1200.0f * std::log2 (hz / f)) < 3.0f, "Tuner", juce::String (f, 2) + " Hz -> " + juce::String (hz, 2) + " Hz");
        }

        // Tuner off: no reading
        p.apvts.getParameter ("tunerOn")->setValueNotifyingHost (0.0f);
        render (sine (41.2f, 0.3f, (int) sr / 4), 512);
        check (p.inputStage.tunerHz.load() == 0.0f, "Tuner switched off: no reading");
        p.apvts.getParameter ("tunerOn")->setValueNotifyingHost (1.0f);

        // Gate: hiss below threshold is silenced, notes pass
        p.apvts.getParameter ("gateThr")->setValueNotifyingHost (p.apvts.getParameter ("gateThr")->convertTo0to1 (-50.0f));
        std::vector<float> hiss ((size_t) sr);
        for (auto& v : hiss) v = 0.001f * (rng.nextFloat() * 2 - 1);   // about -66 dBFS
        auto gh = render (hiss, 512);
        check (rms (gh, 24000, 48000) < 1.0e-5f, "Noise gate: hiss silenced");
        auto gn = render (sine (41.2f, 0.3f, (int) sr / 2), 512);
        check (rms (gn, 12000, 24000) > 0.15f, "Noise gate: the note passes");

        // State: save, change, restore
        int di = -1;
        for (auto& e : p.patch.getNodes()) if (e.node->getTypeId() == "clean_di") di = e.id;
        p.patch.setParam (di, "level", -7.0f);
        juce::MemoryBlock state; p.getStateInformation (state);
        p.patch.setParam (di, "level", 3.0f);
        p.apvts.getParameter ("gateThr")->setValueNotifyingHost (0.0f);
        p.setStateInformation (state.getData(), (int) state.getSize());
        check (p.patch.findNode (di)->node->findParam ("level")->get() == -7.0f
               && std::abs (p.apvts.getRawParameterValue ("gateThr")->load() + 50.0f) < 0.2f, "Plugin state saved and restored");

        // Scene select from the host
        p.patch.storeScene (0);
        p.patch.setParam (di, "level", -20.0f);
        p.patch.storeScene (5);
        p.patch.setParam (di, "level", 9.0f);   // unsaved edit: overwritten by the recall
        auto* sc = p.apvts.getParameter ("scene");
        const float l0 = -7.0f;
        sc->setValueNotifyingHost (sc->convertTo0to1 (5.0f)); p.runMessageThreadTasks();
        const float l5 = p.patch.findNode (di)->node->findParam ("level")->get();
        sc->setValueNotifyingHost (sc->convertTo0to1 (0.0f)); p.runMessageThreadTasks();
        const float l0b = p.patch.findNode (di)->node->findParam ("level")->get();
        check (l0 == -7.0f && l5 == -20.0f && l0b == -7.0f, "Scene change from the host (scene 1 -> 6 -> 1)", juce::String (l0) + " " + juce::String (l5) + " " + juce::String (l0b));
    }

    // 9. Milestone 2 nodes ---------------------------------------------------------------------------
    {
        auto riff = bassRiff ((int) sr * 2);
        std::vector<float> hotRiff (riff); for (auto& v : hotRiff) v *= 4.0f;
        for (auto* type : { "compressor", "bass_eq", "alpha_omega", "triband_drive", "supa_fuzz", "dual_amp" })
        {
            auto n = makeNode (type);
            bool ok = n->getLatencySamples() == 0;
            float peak = 0;
            NodeParam* choice = nullptr;
            for (auto& p : n->getParams()) if (! p->choices.isEmpty()) { choice = p.get(); break; }
            const int variants = choice != nullptr ? choice->choices.size() : 1;
            for (int v = 0; v < variants; ++v)
            {
                if (choice != nullptr) choice->set ((float) v);
                for (auto* x : { &riff, &hotRiff })
                {
                    auto y = runNode (*n, *x);
                    for (float s : y) { ok = ok && std::isfinite (s); peak = juce::jmax (peak, std::abs (s)); }
                }
            }
            check (ok && peak < 8.0f, (juce::String (type) + ": valid output on a bass riff (normal and +12 dB), 0 latency").toRawUTF8(),
                   "peak " + juce::String (peak, 2));
        }

        // Compressor: squashes a 20 dB jump, reports gain reduction on its CV output
        {
            auto c = makeNode ("compressor");
            setP (*c, "squash", 80); setP (*c, "attack", 2);
            auto soft = sine (110.0f, 0.03f, (int) sr / 2), loud = sine (110.0f, 0.3f, (int) sr / 2);
            std::vector<float> x (soft); x.insert (x.end(), loud.begin(), loud.end());
            std::vector<float> cv;
            auto y = runNode (*c, x, block, &cv);
            const float range = dbRatio (rms (y, 36000, 48000), rms (y, 12000, 24000));
            check (range < 10.0f, "Compressor: a 20 dB jump comes out smaller", juce::String (range, 1) + " dB");
            check (cv[46000] > 0.2f && cv[20000] < cv[46000], "Compressor: gain reduction CV follows the level", juce::String (cv[20000], 2) + " -> " + juce::String (cv[46000], 2));
            setP (*c, "blend", 0); c->reset();
            auto dry = runNode (*c, x);
            const float makeupDb = juce::Decibels::gainToDecibels (rms (dry, 36000, 48000) / rms (x, 36000, 48000));
            check (std::abs (makeupDb) < 0.05f, "Compressor: Blend 0 = untouched signal", juce::String (makeupDb, 3) + " dB");
        }

        // 5-band EQ: flat at default, bands where expected, high cut
        {
            auto eq = makeNode ("bass_eq");
            auto gainAt = [&] (float f)
            {
                eq->reset();
                auto x = sine (f, 0.2f, (int) sr / 2);
                auto y = runNode (*eq, x);
                return dbRatio (rms (y, 12000, 24000), rms (x, 12000, 24000));
            };
            float worst = 0;
            for (float f : { 40.0f, 200.0f, 1000.0f, 5000.0f }) worst = juce::jmax (worst, std::abs (gainAt (f)));
            check (worst < 0.05f, "EQ: flat at default", juce::String (worst, 3) + " dB");
            setP (*eq, "bass", 12);
            const float b40 = gainAt (40.0f);
            setP (*eq, "bass", 0); setP (*eq, "lomid", -12); setP (*eq, "lomidf", 300);
            const float m300 = gainAt (300.0f);
            setP (*eq, "lomid", 0); setP (*eq, "highcut", 3000);
            const float c10k = gainAt (10000.0f);
            check (b40 > 10.5f && b40 < 12.5f && m300 < -11.0f && m300 > -12.5f && c10k < -24.0f, "EQ: Bass +12 at 40 Hz, Low Mid -12 at 300 Hz, High Cut 3 kHz",
                   juce::String (b40, 1) + " / " + juce::String (m300, 1) + " / " + juce::String (c10k, 1) + " dB");
        }

        // Triband Drive: the lows stay clean even at full drive, the mids distort
        {
            auto t = makeNode ("triband_drive");
            setP (*t, "drive", 100); setP (*t, "hidrive", 100); setP (*t, "lowx", 250);
            auto low = sine (41.2f, 0.3f, (int) sr);
            setP (*t, "midlvl", -36); setP (*t, "highlvl", -36);
            auto yl = runNode (*t, low);
            const float lowThd = thd (yl, 41.2f, 24000, 48000), lowGain = dbRatio (rms (yl, 24000, 48000), rms (low, 24000, 48000));
            check (lowThd < 0.03f && std::abs (lowGain) < 1.0f, "Triband: low E stays clean with drive at 100 % (low band)",
                   "THD " + juce::String (lowThd * 100.0f, 2) + " %, gain " + juce::String (lowGain, 2) + " dB");
            setP (*t, "midlvl", -8); setP (*t, "highlvl", -10); setP (*t, "lowlvl", -36);
            auto mid = sine (500.0f, 0.3f, (int) sr / 2);
            setP (*t, "drive", 0); t->reset();
            const float thd0 = thd (runNode (*t, mid), 500.0f, 12000, 24000);
            setP (*t, "drive", 100); t->reset();
            const float thd1 = thd (runNode (*t, mid), 500.0f, 12000, 24000);
            check (thd1 > 0.2f && thd1 > thd0 * 2.0f, "Triband: the mid band distorts with Drive", "THD " + juce::String (thd0 * 100.0f, 1) + " % -> " + juce::String (thd1 * 100.0f, 1) + " %");
        }

        // Dynamics on every drive: 0 = levelled (full-on), 100 = touch-sensitive
        for (auto* type : { "alpha_omega", "triband_drive", "supa_fuzz" })
        {
            auto d = makeNode (type);
            if (d->findParam ("blend") != nullptr) setP (*d, "blend", 100);
            if (d->findParam ("lowlvl") != nullptr) setP (*d, "lowlvl", -36);
            setP (*d, "dynamics", 0);   const float r0 = dynamicRange (*d, 220.0f);
            setP (*d, "dynamics", 50);  const float r50 = dynamicRange (*d, 220.0f);
            setP (*d, "dynamics", 100); const float r100 = dynamicRange (*d, 220.0f);
            check (r0 < r50 && r50 < r100 && r100 - r0 > 8.0f, (juce::String (type) + ": Dynamics 0 / 50 / 100 (loud vs soft note, input 20 dB apart)").toRawUTF8(),
                   juce::String (r0, 1) + " / " + juce::String (r50, 1) + " / " + juce::String (r100, 1) + " dB");
        }

        // Supa Fuzz: Bias gates the decaying notes
        {
            auto f = makeNode ("supa_fuzz");
            setP (*f, "blend", 100); setP (*f, "sustain", 80);
            auto quiet = sine (110.0f, 0.01f, (int) sr / 2);
            const float open = rms (runNode (*f, quiet), 12000, 24000);
            setP (*f, "bias", 100); f->reset();
            const float gated = rms (runNode (*f, quiet), 12000, 24000);
            check (dbRatio (gated, open) < -10.0f, "Supa Fuzz: high Bias chokes quiet notes (gated, sputtering)", juce::String (dbRatio (gated, open), 1) + " dB");
        }

        // Amp + Cab: IR loading, fallback, patch round trip, cab switching without clicks
        {
            auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bipolar_test_ir.wav");
            {
                tmp.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (tmp.createOutputStream());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1, 24, {}, 0));
                if (w != nullptr) os.release();
                juce::AudioBuffer<float> ir (1, 4410);
                juce::Random r (7);
                for (int i = 0; i < 4410; ++i) ir.setSample (0, i, (r.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / 300.0f));
                if (w != nullptr) w->writeFromAudioSampleBuffer (ir, 0, 4410);
            }
            AudioGraph g; PatchModel m (g);
            m.setAudioSettings (sr, block);
            m.loadMinimal();
            for (auto& c : std::vector<Cable> (m.getCables())) m.disconnect (c);
            const int amp = m.addNode ("dual_amp", 300, 100);
            m.connect ({ PatchModel::inputId, 0, amp, 0 }); m.connect ({ amp, 0, PatchModel::outputId, 0 });
            auto* node = dynamic_cast<DualAmpNode*> (m.findNode (amp)->node.get());
            auto riffA = bassRiff ((int) sr);
            auto builtIn = run (g, riffA);
            const auto badErr = m.loadNodeFile (amp, 0, juce::File::getSpecialLocation (juce::File::currentExecutableFile));
            check (badErr.isNotEmpty(), "Amp + Cab: a non-audio file is refused with a message", badErr);
            const auto err = m.loadNodeFile (amp, 0, tmp);
            bool ready = false;
            for (int k = 0; k < 200 && ! ready; ++k) { run (g, sine (80.0f, 0.1f, block)); ready = node->isIRReady (0); juce::Thread::sleep (5); }
            auto withIR = run (g, riffA);
            bool finite = true; for (float v : withIR) finite = finite && std::isfinite (v);
            float delta = 0; for (int i = 12000; i < 48000; ++i) delta = juce::jmax (delta, std::abs (withIR[(size_t) i] - builtIn[(size_t) i]));
            const float irDb = dbRatio (rms (withIR, 12000, 48000), rms (builtIn, 12000, 48000));
            check (err.isEmpty() && ready && finite && delta > 1.0e-3f, "Amp + Cab: IR loaded (44.1 kHz file, 48 kHz session) and used",
                   err + " level vs built-in " + juce::String (irDb, 1) + " dB");

            const auto xml = m.toValueTree().toXmlString();
            AudioGraph g2; PatchModel m2 (g2);
            m2.setAudioSettings (sr, block);
            const auto lerr = m2.fromValueTree (juce::ValueTree::fromXml (xml));
            check (lerr.isEmpty() && m2.findNode (amp)->node->getFilePath (0) == tmp.getFullPathName() && xml.contains ("<File"),
                   "Amp + Cab: IR path saved in the patch and reloaded", lerr);

            {   // Patch from another computer: the saved path does not exist here, the IR folder has the file.
                auto lib = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bipolar_test_irlib");
                lib.deleteRecursively();
                const auto found = lib.getChildFile ("Cabs").getChildFile ("BIPOLAR_TEST_IR.wav");
                found.getParentDirectory().createDirectory();
                tmp.copyFileTo (found);
                bool allFound = true;
                juce::String detail;
                for (auto foreign : { juce::String ("/Users/someone/Desktop/old/bipolar_test_ir.wav"),
                                      juce::String ("C:\\Users\\someone\\IR\\bipolar_test_ir.wav") })
                {
                    AudioGraph g3; PatchModel m3 (g3);
                    m3.setAudioSettings (sr, block);
                    m3.setFileSearchFolder (lib);
                    const auto err3 = m3.fromValueTree (juce::ValueTree::fromXml (xml.replace (tmp.getFullPathName(), foreign)));
                    const auto got = m3.findNode (amp)->node->getFilePath (0);
                    allFound = allFound && err3.isEmpty() && got == found.getFullPathName();
                    detail << got << " ";
                }
                AudioGraph g4; PatchModel m4 (g4);
                m4.setAudioSettings (sr, block);
                m4.setFileSearchFolder (lib);
                const juce::String gone ("/nowhere/not_there.wav");
                m4.fromValueTree (juce::ValueTree::fromXml (xml.replace (tmp.getFullPathName(), gone)));
                const bool keepsMissing = m4.findNode (amp)->node->getFilePath (0) == gone;
                check (allFound && keepsMissing, "Amp + Cab: IR from another computer found by name in the IR folder (macOS and Windows paths)", detail);
                lib.deleteRecursively();
            }

            m.clearNodeFile (amp, 0);
            auto back = run (g, riffA);
            float d2 = 0; for (int i = 12000; i < 48000; ++i) d2 = juce::jmax (d2, std::abs (back[(size_t) i] - builtIn[(size_t) i]));
            check (node->getFilePath (0).isEmpty() && d2 < 0.05f, "Amp + Cab: IR removed, back to the built-in cab", juce::String (d2, 4));

            auto steady = sine (82.4f, 0.3f, (int) sr);
            std::vector<float> L (steady), R (steady);
            for (size_t off = 0; off < steady.size(); off += block)
            {
                if (off <= (size_t) (sr * 0.5) && (size_t) (sr * 0.5) < off + block) m.setParam (amp, "acab", 1.0f);   // Tight -> Deep
                g.process (L.data() + off, R.data() + off, (int) std::min ((size_t) block, steady.size() - off));
            }
            const float before = maxStep (std::vector<float> (L.begin() + 12000, L.begin() + 23000));
            const float during = maxStep (std::vector<float> (L.begin() + 23500, L.begin() + 26000));
            check (during < before * 2.0f, "Amp + Cab: switching cab crossfades (no click)", juce::String (during, 4) + " vs " + juce::String (before, 4));
            tmp.deleteFile();
        }

        // CPU: the default rig must run much faster than real time
        {
            AudioGraph g; PatchModel m (g);
            m.setAudioSettings (sr, block);
            auto x = bassRiff ((int) sr * 10);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            run (g, x);
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
            check (secs < 5.0, "Default rig CPU: 10 s of audio processed in", juce::String (secs, 2) + " s (" + juce::String (10.0 / secs, 1) + "x real time)");
        }
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "THERE ARE FAILURES", failures);
    juce::MessageManager::deleteInstance();
    return failures == 0 ? 0 : 1;
}
