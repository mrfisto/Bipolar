# Bipolar — Product Vision

## The problem

Almost every bass plugin on the market is a *digital museum*: it copies pedals, amp heads and
cabinets, and even draws them on screen. Fractal, Neural DSP and Helix allow parallel paths with
different amps, but that is still a physical multi-amp rig moved into a computer. The paradigm is the
same everywhere: **the UI asks you to think like a technician wiring gear, not like a musician who
wants a sound.**

Bipolar breaks with that. It does not replicate the physical world, neither in sound design nor in
graphics. No pedals, no amp heads, no chrome knobs.

## Who it is for

Bassists (and producers) working in **metal, industrial and ambient / experimental** music.
Rock and pop are **not** a target: no presets, defaults or design compromises for them.

What these genres need from a bass sound:

| Genre | Needs |
|---|---|
| **Metal** | a tight, mono, phase-coherent low end under heavy distortion; note definition on fast picking and palm mutes; low tunings (B, A, drop G/F#, baritone and 6-string down to ~23 Hz); a very fast gate; locking with double kick drums |
| **Industrial** | machine-like aggression: ring mod, crush, glitch, synth bass, tempo-synced rhythmic modulation and gating, sidechain pumping |
| **Ambient / experimental** | evolving textures: freeze, granular, shimmer, huge reverbs, swells, controlled feedback, slow modulation over minutes |

It is meant to be **usable by every bassist in these genres**, not only by people who like modular
synths.

## Five principles

### 1. Think in roles, not in gear — the Strata
Bass has a problem guitar doesn't have: the fundamental and sub must stay clean, tight and in phase,
while the character lives in the upper harmonics. Today you solve it by hand with crossovers and two
chains.

Bipolar splits the sound into **strata** every bassist understands:

| Stratum | What it is |
|---|---|
| **Sub** | the weight (fundamental and below) |
| **Body** | the note itself |
| **Grit** | upper harmonics, growl, distortion |
| **Attack** | the hit of the string or pick (transient) |
| **Space** | room, delays, reverbs, textures |

Each stratum has its own effects. The split points can **follow the note you play** (pitch-following
crossover): on low E the "sub" is at 41 Hz, at the 12th fret of the G string it is higher.

### 2. The sound reacts to how you play
A pedal doesn't know which note you play, how hard you hit or which technique you use. Bipolar does.
Reactions are set as plain musical rules, not as CV cables:
- distortion that opens only on hard hits;
- octave down only below a chosen note;
- reverb that blooms only on long, sustained notes;
- a different treatment for picked, finger and slapped notes.

**Attack sensitivity is a control, not a fixed character.** Analog drives already react to picking
dynamics (on guitar this is well known; on bass it exists too, e.g. touch-sensitive overdrives), so
this is not new in itself. What Bipolar adds is that the amount is **adjustable**: every drive has a
`Dynamics` (attack sensitivity) control from **0 = full-on, compressed, always saturated** (metal)
to **100 = strongly touch-sensitive**. Attack and sustain can also be driven differently
(the Attack stratum).

### 3. The sound knows it lives in a mix (studio first)
The real studio question is not "which amp" but "does the bass sit with the kick?".
- **Kick drum sidechain input**: the sub steps aside on each kick, or distortion and gates lock to it
  (essential with double kick). Two sources: the kick **audio**, or the **MIDI notes** of a MIDI
  drum track (pick the kick, snare or tom note; exact timing, follows velocity).
- **Tempo and key aware**: rhythmic effects follow the song tempo; the harmonizer knows the key.
- **"Does it translate?"**: keep the bass line audible on small speakers (phones, laptops) by adding
  harmonics in a controlled way.

### 4. Controls describe the goal, not the circuit
Instead of the gain/bass/mid/treble of an imaginary amp, the main controls describe the result:
*more growl*, *tighter low end*, *more weight*, *more aggression*, *wider*, *darker space*. Under the
hood each one moves many parameters. Familiar names (drive, fuzz, compressor) remain **inside** the
strata, so nobody feels lost.

### 5. Show the sound, not the gear
The graphics show where the energy is: the strata moving, the sub pulsing, the grit lighting up when
you dig in, the space breathing. No pictures of pedals, heads or cabinets.

## How the product is layered

| View | For whom | What you see |
|---|---|---|
| **Play** | live, quick use | patch, scenes, goal macros, tuner |
| **Strata** (main view) | every bassist | the five strata, their effects, the reactions to playing |
| **Nodes** (expert view) | sound designers | the full graph: any routing, CV cables, feedback |

The node engine built in milestone 1 is the foundation of all three: the Strata view is a structured
patch on top of the same graph. A patch too complex for the Strata view still opens there, with a
notice that it uses advanced routing.

## What stays the same
- The engine, scenes, patches and real-time rules.
- SubNova's sounds as the starting point of the DSP.
- Studio first, Live last.

## Risks (honest)
- Multiband processing alone is not new (e.g. Darkglass split designs, Kilohearts Multipass).
  The novelty is the **combination**: bass-specific strata that follow the note, reaction to playing,
  awareness of the mix, and a UI that doesn't depict gear.
- "Different" is not enough: it must **sound better** or get you to the right sound **faster**.
  It must be tested with real bassists of these genres, not only by its authors.
- People trust familiar metaphors: keep familiar effect names, organise them in a new way.

## Decisions to take before any public release
- Original names for every "Style" node (no brand names).
- JUCE licence: commercial licence for a closed/paid product, or open source (AGPLv3).
- Apple code signing and notarisation; Windows installer.
- A preset library of 20–30 genre patches with assigned goal macros.

## Decisions to re-check after beta testing

- **NAM captures:** not supported (captures replicate existing sounds, Bipolar creates new ones).
  Re-evaluate only if beta testers show it matters commercially. If ever added: an optional `.nam`
  "Capture" choice per rig in the Voice stage, never in factory patches. Cabinet `.wav` IRs are
  supported; users bring their own (e.g. from TONE3000).
