# Bipolar — Modular Bass Multi-Effects Engine

**Bipolar** is a **VST3 / AU / Standalone** audio processor for electric bass built with **C++20, JUCE 8 and CMake**, for **album recording/mixing** first and **live stage performance** later.

**Priority: Studio first.** The first target is a studio plugin used inside a DAW. Live-specific features (Live mode, MIDI footswitch/pedalboard control, setlists, Live Lock / Panic Bypass, tuner mute) are designed into the architecture but built only in the final *Live* milestone. The band plays live next summer.

Instead of a fixed linear signal chain, Bipolar is a **node graph**: effect nodes, utility nodes and modulation sources are connected with **stereo audio cables** and **Control Voltage (CV) cables**, between a fixed **Global Input** and **Global Output** stage. The whole graph is recalled through **Patches & Scenes**.

**Identity:** Bipolar aims to **sound unique**, not to replicate existing gear. Its character comes from the graph (combinations no pedalboard can do), from modulation (sound that reacts to how you play) and from experimental nodes. "Style" nodes are reference starting points that may evolve into original characters. For this reason there is **no NAM capture support** (captures are static snapshots that cannot be modulated); `.wav` IRs are supported for cabinets and creative convolution (users get them from IR libraries such as TONE3000; no third-party IRs ship with Bipolar).

**Audience & genres:** a product for **every bassist** (and producer) working in **metal, industrial and ambient / experimental** music. Rock and pop are not targets. Ease of use is the first priority. The full product vision is in `docs/VISION.md` — read it before design decisions.

- Repository: `mrfisto/Bipolar`
- Sister project: `mrfisto/SubNova` — the linear, "ready to play" multi-effect. It keeps evolving **in parallel** and is the source of most of the existing DSP (see *Reuse from SubNova*). Never break SubNova to serve Bipolar: copy and adapt code into Bipolar.
- Status: developed by the author with a public product in mind. Licence, signing and final names are decided before release (see `docs/VISION.md`).

---

## Working With the Author

- **Project language: English.** Everything in the project is written in English: UI text, error/status messages, node and parameter names, patch names, docs, code comments, test output, commit messages.
- **Always reply in Italian** in the conversation, in plain language. Explain technical choices with musical/practical consequences ("what you will hear", "what you will see"), not just code terms.
- Before large changes or new design decisions, **propose and wait for confirmation**. Small fixes inside the current milestone can be done directly.
- Report honestly: what was built, what was tested and how, what is still missing or uncertain.
- **Author's rig (for tuning sounds):** 4-string active bass, mostly played with a pick, E standard tuning. Target users also play 5/6-string and low tunings (see *Low tunings*).
- **Author's DAWs:** PreSonus Studio One Pro in the studio, Reaper at home (band members record remotely across northern Italy). Drums are MIDI and recorded first. Test sidechain (audio and MIDI) and IR file paths in both DAWs; patches must open on another computer where IR files may sit in a different place.

---

## Current Phase

**Milestone 2 — core bass rig built** (Compressor, Alpha·Omega, Triband Drive, Supa Fuzz, Amp + Cab with IR loading, 5-Band EQ, genre default patch; covered by the offline test), waiting for the author's listening test. **Milestone 1 — built and installed by the author (macOS package from CI).** The product vision changed after milestone 1 (Strata view as main UI, genre focus): see `docs/VISION.md`. Engine, Global I/O, utility nodes, Clean DI, Patch/Scene model, minimal canvas UI (`Source/UI/`) and offline tests are done. The UI spec for the author's Figma refinement is `docs/UI-spec.md`: when a Figma design arrives, adapt the UI to it. Studio-first (see *Milestones*). Work only on the current milestone unless asked otherwise; do not start nodes from later milestones.

---

## Core Architectural Rules (Non-Negotiable)

### 1. Real-Time Audio Thread Safety
- **Zero heap allocations** inside `processBlock()` or any node's `process…()` method (`new`, `malloc`, `std::vector::push_back`/`resize`, `juce::String` construction/formatting, logging, file I/O are forbidden on the audio thread).
- **Zero locks** on the audio thread (`std::mutex`, `std::lock_guard`, `juce::CriticalSection` forbidden). Use atomics, lock-free FIFOs and pointer swaps.
- **Pre-allocate everything** in `prepareToPlay()` for `maximumBlockSize` and the current sample rate: buffers, delay lines, filters, IR buffers, oversampling stages, CV buffers.
- **Idle / bypass efficiency:** bypassed or disconnected nodes must not consume CPU (after their fade-out has finished).

### 2. Crossfades (Clicks and Pops)
- **Bypass toggles and graph topology changes:** short **linear** crossfade (`~5–15 ms`). The signals before/after are strongly correlated, and an equal-power fade would cause a ~+3 dB bump mid-fade.
- **Equal-power** crossfades only between **uncorrelated** signals (e.g. A/B between two different IRs or amps).
- Every continuous parameter is smoothed (no zipper noise).

### 3. Lock-Free Graph, Audio & CV
- Two cable types, never interchangeable (the UI refuses wrong connections):
  - **Audio** — mono/stereo signals, including frequency-band splits.
  - **CV** — unipolar (`0…1`) or bipolar (`−1…+1`) control signals at audio rate or block rate (envelopes, transients, pitch-to-CV, LFOs, gain reduction, macros).
- Graph edits happen on the message thread. The engine validates the graph, computes the execution order, and publishes an **immutable execution plan** to the audio thread via an atomic pointer swap. The old plan is freed off the audio thread.
- Topology changes use the crossfade in rule 2.

### 4. Automatic Latency Compensation Inside the Graph
- Every node reports its latency in samples (oversampling, lookahead, FFT, partitioned convolution…).
- The engine **automatically delay-aligns parallel branches** before every merge point (Mixer, multi-input nodes), so blending a clean branch with a latent branch never produces comb filtering.
- The total path latency is reported to the host with `setLatencySamples()` and updated when the graph changes.
- Patches without latent nodes must have **0 samples** of latency (important for tracking through the plugin, and later for live).

### 5. Feedback
- The graph is otherwise **acyclic**. A cycle is only allowed if it passes through a dedicated **Feedback node**, which adds a known minimal delay (one block or a fixed small delay) and a built-in safety limiter / gain cap.
- Any other cycle is refused at connection time with a clear message.
- Internal feedback inside a single node (delay repeats, reverb tanks) is fine and is that node's responsibility.

### 6. Global Input & Output Stages
- **Global Input (pre-graph):**
  - `Input Gain` — clean trim to calibrate passive/active pickups.
  - `Noise Gate` — fast, musical bass gate (`Threshold`, `Release`, `Hold`), smooth envelope.
  - `Tuner` — always available (mute-while-tuning comes with the *Live* milestone).
- **Global Output (post-graph):**
  - `Output Level` — master trim (plus optional multi-bus/stem outputs).
  - `Slam` — heavy, fast compressor (`10:1`, `2 ms` attack) to make every note hit at the same level; `0` = off. Ported from SubNova `Slam`.
  - `Soft Limiter` — soft-knee ceiling, peaks never exceed `−0.5 dBFS`.

### 7. DAW Automation & Macros
- Hosts need a **fixed parameter list**, while the graph changes. Therefore the plugin exposes a **fixed set of 16 Macros** (plus Global I/O parameters and Scene select) to the host.
- Any node parameter can be assigned to one or more Macros with range and curve. Macros are also MIDI-learnable.
- Node parameters themselves are stored in the patch, not as host parameters.

### 8. Impulse Responses (IR)
- `.wav` IRs are used in two places: the **Dual Amp + Dual IR** node (cabinets) and the creative **Convolver** node (any IR: rooms, objects, springs, arbitrary sounds).
- IR files are loaded, resampled to the host rate and prepared **off the audio thread**, then swapped in atomically with a crossfade.
- Convolution must be zero-latency (uniformly/non-uniformly partitioned with a direct-form head), or report its latency via rule 4.
- No NAM support (see *Identity*).

### 9. Studio Mode (now) and Live Mode (later)
- **Studio (default, built first):** higher oversampling (e.g. 4x) on non-linear stages (distortion, wavefolding, crushing), higher-quality pitch modes, accurate latency reporting.
- **Live (final milestone):** lowest latency, light/selective oversampling, fast switching. Keep the architecture ready for it (per-node quality settings) but do not build it yet.
- **Multi-bus / stems** for recording where useful (Main Stereo, Clean DI / Sub anchor, Wet / Experimental tap).

### 10. Patches & Scenes
- **Patch:** the full graph (nodes, layout, audio & CV cables, IR file paths, Global I/O settings, Macro assignments) plus its **Scenes**.
- **Scenes:** **8 per patch**. A scene is a fast snapshot of node parameters + per-node bypass inside the active patch (e.g. verse / chorus / solo / a section played at a different pitch: the Pitch Shifter semitones are part of the scene). **Scene Morph Time** from `0 ms` (instant) to several hundred ms. No allocations during recall on the audio thread.
- **Tail spillover (default on):** when switching scene or patch, delay and reverb tails keep ringing until they decay naturally instead of being cut.
- Patches are saved as **human-readable, versioned files** (`juce::ValueTree` → XML or JSON, `version="1"`), so they can be shared and diffed. Always restore processor state before syncing the UI.
- Scene recall via UI, host automation (Scene select parameter) and **MIDI CC**. **MIDI Learn** for Macros. Footswitch/expression-pedal workflows and **setlists** (patches in concert order) belong to the *Live* milestone; the hardware controller is not chosen yet.

### 11. DSP Separate from UI
- Never put `juce::Component` or painting code inside DSP node classes.
- The DSP exposes atomic snapshots (levels, CV values, gain reduction, tuner pitch) that the UI polls for meters and cable animation.

### 12. No Placeholder Stubs
- Every node marked as implemented must contain real, working DSP and be covered by the offline test. No silent pass-through stubs.

---

## Usability Principles

The engine is powerful; the UI must never require understanding all of it to play.

0. **Do not replicate the physical world.** No pictures of pedals, amp heads or cabinets; controls describe the musical goal, not a circuit (see `docs/VISION.md`).
1. **Three views**, each hidden until needed:
   - **Play** — patch, scenes, goal macros, tuner. No cables visible. This is the live view.
   - **Strata (main view)** — the sound split by role: **Sub, Body, Grit, Attack, Space**. Each stratum holds its effects; split points can follow the played note; **reactions** to playing (dynamics, attack, pitch, technique) are set as plain rules ("when I hit hard → more grit"). This is what every bassist sees first.
   - **Nodes (expert view)** — the full graph: add nodes, draw audio/CV cables, feedback. Same patch as the Strata view.
2. **Never start from an empty view.** A new patch opens with a ready genre-oriented Strata setup (clean tight Sub, Grit with drive, Space empty). Ship genre patches (metal, industrial, ambient) with assigned goal macros, and insertable **templates** ("3-band split", "clean parallel", "multiband compression", **"Poly Octave"** = Pitch Shifter with Voice A +12 / Voice B −12).
3. **Smart insertion:** dropping a node on a cable inserts it in the chain; deleting a node reconnects the cable around it.
4. **Simple modulation:** drag from a CV output (e.g. LFO) directly onto any knob. The knob shows a ring with the modulation depth. No intermediate nodes required.
5. **The graph cannot break:** wrong cable types are impossible, cycles only via the Feedback node, output always protected by Slam/Limiter.
6. **Visual feedback:** level meters on nodes, cables that pulse with the signal, so it's always clear where the sound flows.

### Canvas Reference: ComfyUI
- Nodes as cards: title on top, knobs **inside** the node.
- Inputs on the left, outputs on the right; **cables colored by type** (audio / CV / pitch-note).
- **Double-click on the canvas** opens a search box to add a node by name.
- **Colored groups** and **collapsible nodes**; **reroute** points for long cables.
- Patches as shareable files (like ComfyUI workflows).
- Adapted for real-time audio: no "run" button (sound is always live), per-node **bypass** and **solo**, level meters, **zoom + minimap + full-screen**, a pinned **Macro Bar**.

---

## Node Catalog

Every node implements a uniform `DSPNode` interface: `prepare`, `processAudioAndCV`, `reset`, `getLatencySamples`, `getParameterDescriptors`, `getCVOutputs`.

> Brand names (Darkglass, Boss, EHX, Strymon, Walrus, Sonicake, SansAmp, Tone Bender…) are **provisional working names** describing the target character. They must be replaced with original names before any public release.

### Utility Nodes (infrastructure, not counted as effects)
- **Splitter / Crossover** — parallel copies, or 2–3 frequency bands (Linkwitz-Riley, phase-coherent when summed).
- **Mixer / Merge** — sums branches with per-input level, pan, phase invert, mute/solo.
- **Feedback** — the only way to create a cycle (rule 5): send/return with delay, gain cap and limiter.
- **Gain / VCA** — CV-controllable volume and pan (volume swells, tremolo, gating, ducking).
- **CV Tools** — scale, offset, invert, sum, slew/smooth, rectify, threshold-to-gate.

### Zone 1: Bridge & Foundation (11 nodes)
1. **Pitch-Following Crossover** *(Experimental)* — crossover frequency follows the played note, splitting fundamental/sub from upper harmonics.
2. **Transient / Sustain Splitter** *(Experimental)* — splits attack from sustained body (audio outputs); emits attack gate/envelope CV.
3. **Env / Pitch-to-CV Matrix** *(Experimental)* — CV only: envelope follower, transient triggers, tracked pitch/note CV.
4. **Mud-Guard Sidechain Ducker** *(Experimental)* — ducks wet/ambient or upper-band wash from a dry/low-end sidechain or CV. Uses zero-latency band filters, **not FFT**.
5. **Pitch Shifter** *(Staple)* — **must keep exactly the SubNova controls and behavior**: transposes the whole signal (works on chords too) with `Semitones` `−24…+24`, `Fine` `±50` cents, `Mix`; the author relies on it because songs often require playing at a different pitch. Only the sound quality improves (see *Technical Notes: pitch*). Extra **Voice B** (own interval + level), **off by default**: with A=+12 / B=−12 it becomes a polyphonic octaver, with other intervals a harmonizer. CV pitch modulation. SubNova's pre/post position parameter is replaced by placing the node anywhere in the graph.
6. **Clean DI & Phase Mixer** *(Staple)* — clean anchor with phase invert and manual time alignment for parallel blending.
7. **Studio Bass Compressor** *(Staple)* — bass dynamics; gain-reduction envelope as CV output.
8. **Octave / Sub** *(Staple)* — monophonic, analog-style (OC-2 type), always zero latency: `Sub −1` and `Sub −2` (each with level and tone, from round to gritty), `Octave +1` (rectifier-style), `Dry` level. Follows the bass dynamics and timbre. On chords it "warbles" like a real OC-2; for chords use the Pitch Shifter (Poly Octave template).
9. **Dual Amp + Dual IR Blend** *(Staple)* — two amp stages (including a **SansAmp-style** preamp mode) and two `.wav` IR loaders with A/B crossfade (CV-modulatable), stereo pan, phase invert, peak/sample alignment.
10. **5-Band Bass EQ** *(Staple)* — `Bass`, `Low Mid`, `Hi Mid`, `Treble`, `High Cut` low-pass; CV-modulatable bands.
11. **Mod Source** *(Experimental)* — LFO (shapes, tempo sync), Sample & Hold / random, step sequencer (tempo sync). CV outputs only.

### Zone 2: Aggressive Soul (10 nodes)
12. **Asymmetric Wavefolder** *(Experimental)* — multi-stage folding and rectification, metallic synth-like overtones.
13. **Frequency Shifter / Ring Mod** *(Experimental)* — linear frequency shifting and ring modulation, industrial/inharmonic textures.
14. **Gated Glitch / Stutter** *(Experimental)* — transient- or clock-triggered buffer capture, stutter, chop.
15. **Darkglass Alpha·Omega Ultra (Style)** *(Staple)* — dual-character modern bass distortion (Alpha/Omega blend), clean blend, tone/EQ shaping, oversampling.
16. **Supa Tone Bender Fuzz (Style)** *(Staple)* — vintage fuzz with bias/gate character; CV on saturation/bias.
17. **Sonicake Wave Crush (Style)** *(Staple)* — sample-rate reduction and bit-crushing; CV on rate/depth.
18. **Boss SYB-5 Bass Synth (Style)** *(Staple)* — pitch-tracking synth waveforms + resonant filter; CV pitch/gate/filter outputs.
19. **Dynamic Filter** *(Staple)* — resonant multimode filter (`LP` / `BP` / `HP`) with internal envelope follower and CV cutoff; "Autowah" is a preset of this node. Exposes its filter envelope as CV.
20. **Formant Filter** *(Experimental)* — vowel/formant filter ("talking" bass), vowel position CV-modulatable.
21. **Triband Drive** *(Staple)* — SubNova's signature distortion: lows kept clean, distortion only on the mid band, highs blended (`Grunt`, `Attack`, crossover points). Ported from SubNova `MidDrive`.

### Zone 3: Ambient Soul (10 nodes)
22. **Spectral Freeze / Drone** *(Experimental)* — freezes harmonic content into a sustained pad; the dry path stays zero-latency (the frozen pad may use FFT, its latency is irrelevant).
23. **Granular Pitch Cloud** *(Experimental)* — micro-grains with pitch scatter, octave/fifth intervals, stereo spread, CV grain control.
24. **Physical Resonator / Tank** *(Experimental)* — tuned modal/comb resonators, high-passed so the low end stays clean.
25. **Tape Wow & Flutter** *(Experimental)* — pitch drift, speed warble, warm saturation. Applicable to anything in the graph.
26. **Chorus / Dimension** *(Staple)* — two modes: **Bass Clone style** (low-frequency crossover keeps sub/lows dry and tight) and **Dimension C style** (wide, subtle multi-mode dimension).
27. **Phaser / Flanger** *(Staple)* — classic bass phaser and flanger modes, with low-end crossover; CV on rate/depth.
28. **Walrus Monumental Tremolo (Style)** *(Staple)* — standard and harmonic tremolo, tempo sync, LFO CV output.
29. **Strymon El Capistan Delay (Style)** *(Staple)* — two modes: **Nova** (SubNova's original delay, unchanged sound) and **Tape** (multi-head tape echo, wow/flutter, tape age/crinkle, feedback trails).
30. **Walrus Descent Reverb (Style)** *(Staple)* — two modes: **Nebula** (SubNova's original reverb, unchanged sound) and **Descent** (lush ambient reverb with octave-up/octave-down shimmer voices; requires the reworked pitch shifter).
31. **Convolver** *(Experimental)* — loads any `.wav` IR (rooms, objects, springs, arbitrary sounds) for creative convolution; pre-delay, stretch, high/low cut, CV-modulatable mix.

---

## Reuse from SubNova

Source files in `mrfisto/SubNova` (`Source/`). Copy and adapt into Bipolar's `DSPNode` interface; fix known issues while porting.

| Bipolar node | SubNova code | Notes |
|---|---|---|
| Studio Bass Compressor | `BassCompressor` (FX.h) | add GR CV output |
| Triband Drive | `MidDrive` (Amp.h) + band split in `PluginProcessor` | |
| Supa Tone Bender Fuzz | `SupaFuzz` (FX.h) | |
| Dual Amp + Dual IR | `Cab`, `PostFilter` (Amp.h) | base only |
| Boss SYB-5 Bass Synth | `NovaSynth`, `PitchTracker` (Synth.h) | |
| Dynamic Filter | `AutoWah`, `SVF`, `EnvFollower` (FX.h) | |
| Chorus / Dimension | `BassChorus` (FX.h) | Bass Clone mode |
| Monumental Tremolo | `NovaTremolo` (FX.h) | |
| El Capistan Delay | `NovaDelay` (FX.h) | kept as-is in **Nova** mode; base for **Tape** mode |
| Descent Reverb | `NebulaReverb` (FX.h) | kept as-is in **Nebula** mode; + shimmer for **Descent** mode |
| Gated Glitch / Stutter | `ChaosEngine` (DSP.h) | |
| Wave Crush | crush stage of `ChaosEngine` (DSP.h) | |
| Global Output Slam | `Slam` (Amp.h) | |
| Utilities | `DCBlocker`, `SampleDelay`, `OnePoleLP` | |
| Pitch Shifter | `PitchShifter`, `ZeroLatencyShifter` (DSP.h) + `psSemi`/`psFine`/`psMix` params | **same controls and behavior**; rework splices only (see below) |
| Octave / Sub | `Octaver`, `SubOctave` (FX.h) | **rewrite** with the OC-2 method (see below) |

---

## Technical Notes

### Pitch (shifter, octave, sub)
Measurements on SubNova recordings showed audible artifacts in the existing implementations:
- `ZeroLatencyShifter` (used by the octaver and pitch): constant splice clicks (~39/s on octave down), worse on intervals like +4 and when followed by fuzz.
- `SubOctave`: square wave with hard edges ("digital" with Tone maxed) and miscounts on string noise/harmonics (~29 glitches/s); `−2` muted below 90 Hz, so silent on low notes.

Rules for Bipolar:
- **Octave down and sub:** analog-style method (OC-2 type) — flip the signal polarity on zero crossings of the tracked fundamental. No splices, no hard edges, zero latency, follows the bass dynamics and timbre. `−2` must work on the lowest notes.
- **Other intervals:** time-domain shifter with **pitch-synchronous splices** (splice points aligned to the tracked period).
- **Pitch Shifter:** same user-facing behavior as SubNova. On single notes, splices are synchronized to the tracked period (no clicks); on chords pitch sync is not possible, so a good generic splice/crossfade is used (acceptable, not perfect). Verify with the offline click counter against SubNova's measurements (e.g. +4 into fuzz, −12).
- **No dedicated polyphonic octave node:** polyphony is covered by the Pitch Shifter's two voices.

### Drives: attack sensitivity
Every drive/distortion/fuzz node has a `Dynamics` (attack sensitivity) control: **0 = full-on, compressed, always saturated** (metal), **50 = natural** (like a pedal), up to **100 = strongly touch-sensitive** (drive follows picking dynamics). Implemented once in `DSP/Drive.h` (`DriveDynamics`: envelope-driven gain `(ref/env)^k` into the drive stage). Attack and sustain can be driven differently through the Attack stratum (Transient/Sustain Splitter).

### Low tunings
Target instruments go down to ~23 Hz (6-string / baritone drop F#0 = 23.1 Hz, low B = 30.9 Hz, drop A = 27.5 Hz). Tuner, pitch trackers, octave/sub and pitch-following crossovers must work from **20 Hz**. Pitch detection needs one period: ~43 ms at 23 Hz.

### Pitch tracking delay
Detecting a low note needs at least one period: ~24 ms on low E (41 Hz), ~32 ms on low B (31 Hz). The **audio** is not delayed, but pitch-driven CV/crossover/synth respond after this time. Document it in the UI; never claim instant tracking.

### Spectral / FFT
FFT processing adds latency. Allowed only where latency doesn't hurt (e.g. Spectral Freeze pad) and always reported via rule 4. Prefer zero-latency filter banks for ducking and splitting.

---

## Milestones

1. **Engine + minimal canvas.** *(done)* CMake/JUCE setup; lock-free graph with execution plan, latency compensation and Feedback rules; Global Input (Gain, Gate, Tuner) & Output (Level, Slam, Limiter); utility nodes (Splitter/Crossover, Mixer, Feedback, Gain/VCA); Clean DI & Phase Mixer; Patch/Scene model and file format; minimal node canvas (now the future *Nodes* view); offline test harness.
2. **Core bass rig (sounds good on its own).** *(built, waiting for listening test)* Studio Bass Compressor, Dual Amp + Dual IR, Alpha·Omega, Triband Drive, 5-Band EQ, Supa Fuzz — every drive with the `Dynamics` control. Genre-oriented default patch.
3. **Strata view (main UI).** Sub / Body / Grit / Attack / Space built on the graph (fixed crossovers first), effects per stratum, goal macros, Nodes view as expert view, view switcher. Designed from the author's Figma refinement.
4. **Pitch, reactions & mix awareness.** Pitch Shifter (SubNova behavior, cleaner, + Voice B), Octave / Sub, Pitch-Following Crossover (strata that follow the note), Transient/Sustain Splitter (Attack stratum), Env/Pitch-to-CV Matrix, **reaction rules** in the Strata view, kick-drum **sidechain input** (audio, or **MIDI**: the drum notes of a MIDI drum track, choosing the kick/snare/tom note, sample-accurate and velocity-sensitive; test in Studio One Pro and Reaper), Mud-Guard Ducker, Mod Source, CV Tools, drag-to-modulate on knobs.
5. **Aggressive Soul (metal / industrial).** Wavefolder, Frequency Shifter/Ring Mod, Glitch/Stutter, Wave Crush, SYB-5 Synth, Dynamic Filter, Formant Filter; tempo-synced rhythmic gating.
6. **Ambient Soul.** Spectral Freeze, Granular Cloud, Resonator, Tape Wow & Flutter, Chorus/Dimension, Phaser/Flanger, Tremolo, El Capistan, Descent, Convolver.
7. **Studio polish.** Play view, Macro Bar, MIDI Learn for Macros, Scene morph, tail spillover, templates, node search box, groups, minimap, multi-bus/stem outputs, "does it translate" small-speaker check, genre preset library.
8. **Live** (before next summer's concerts). Live mode, footswitch/expression pedal workflows on the chosen MIDI controller, setlists, tuner mute, Live Lock / Panic Bypass, CPU and latency checks for stage use.

Verify compilation and run the offline test after every small step inside a milestone.

---

## Build & Test

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Artifacts: `build/Bipolar_artefacts/Release/` (VST3, AU on macOS, Standalone).

Offline test (modeled on SubNova `tests/OfflineTest.cpp`):
```bash
cmake -B build -DBIPOLAR_TESTS=ON && cmake --build build
./build/BipolarTest_artefacts/Release/BipolarTest
```
The test must: run every implemented node and example patch on a synthetic bass riff (including low E/B), check output is finite and within the limiter ceiling, measure latency compensation on parallel branches, count clicks/discontinuities on bypass and graph changes, and optionally write WAV files for listening.

CI: GitHub Actions builds macOS (Universal) and Windows, like SubNova's `.github/workflows/build.yml`.

---

## Repository Layout (target)

```
CMakeLists.txt
Source/
  Engine/      graph, execution plan, latency compensation, CV bus, patch/scene model
  Nodes/       one header/cpp per node, grouped by zone (Utility/, Zone1/, Zone2/, Zone3/)
  DSP/         shared building blocks (filters, envelope, pitch tracker, oversampling)
  UI/          canvas, node views, macro bar
  PluginProcessor.*, PluginEditor.*
Patches/       example patches (human-readable)
tests/         offline test
docs/          design notes, UI spec
```

---

## Conventions

- C++20, JUCE 8 (fetched via CMake `FetchContent`), no other dependencies without asking.
- One node per file; node classes contain no UI code.
- Commit small, coherent steps with clear messages; never commit build outputs or large binaries.
- **License:** JUCE is used under AGPLv3 while the project is personal/open; a closed-source or paid release would require a commercial JUCE license. Keep this in mind before adding third-party code (check license compatibility).

---

## Ideas for Later (not planned)
- **Looper** for live practice/performance.
- **MIDI out** of tracked notes, to drive external synths in the DAW.
- **Optional NAM capture — decided against for now (author, after milestone 2).** Captures replicate existing sounds; Bipolar creates new ones. Re-evaluate only **after beta testing**, and only if it makes commercial sense. If ever added: one `.nam` "Capture" choice per rig inside the Voice stage (Amp + Cab), not before milestone 3, never used in factory patches.
