# Bipolar — UI Specification (version 0, milestone 1)

This document describes **exactly** the UI that exists in the code today, plus the parts already
planned for later milestones, so it can be refined in Figma. Once the Figma design is ready, the code
will be adapted to it (colours, sizes, components).

> **Vision update (after milestone 1):** the main view of Bipolar will be the **Strata view**
> (Sub / Body / Grit / Attack / Space), not the node canvas. The canvas described here becomes the
> **Nodes (expert) view**. See `docs/VISION.md` — when designing in Figma, start from the Strata view
> and the Play view; keep this document for the colours, the components and the Nodes view.
> No pictures of pedals, amp heads or cabinets: show the sound, not the gear.

Screenshot of the current state: `docs/ui/canvas-v0.png` (1280 × 760, zoom 1).

---

## 1. Window

| Item | Value |
|---|---|
| Initial size | **1200 × 760** px (the screenshot is 1280 × 760) |
| Resizable | yes, from **900 × 560** to 3000 × 2000 |
| Structure | **Global bar** at the top (height **92 px**) + **Canvas** below (everything else) |
| Reference | ComfyUI (nodes as cards, knobs inside the nodes, curved cables coloured by type) |

All sizes are logical pixels (zoom 1, 1x density). On Retina screens everything doubles
automatically: work at 1x in Figma.

---

## 2. Colours (to become Figma *Variables*)

| Name | Hex | Use |
|---|---|---|
| `background` | `#121419` | canvas and window background |
| `grid` | `#1D2027` | grid dots (every 24 px, 1.5 px) |
| `panel` | `#1A1D23` | global bar, menus, tooltips |
| `nodeBody` | `#22252D` | node body, tuner background |
| `nodeTitle` | `#2C3039` | node title bar, buttons, combo boxes |
| `border` | `#3A3F4B` | borders, knob track, separators |
| `text` | `#D9DDE6` | main text |
| `textDim` | `#858C9C` | labels, port names, secondary text |
| `accent` | `#9B7DFF` | selection, knob value arc, Input/Output nodes (at 35%) |
| `audio` | `#4FC3F7` | **audio** cables and ports |
| `cv` | `#FFB74D` | **CV** (control) cables and ports |
| `on` | `#66E08A` | node active (power icon), meters |
| `error` | `#FF6B6B` | error messages, clipping meter |

Coming later: a third cable type, **pitch/note** (milestone 3), needs its own colour — please propose one.

---

## 3. Typography

Today: JUCE's default system sans-serif. Please choose the typeface (it is embedded in the plugin, so
it needs a free licence, e.g. Inter, IBM Plex Sans, JetBrains Mono for numbers).

| Element | Size | Weight |
|---|---|---|
| "BIPOLAR" logo | 20 | bold |
| Node title | 13 | bold |
| Bar section titles (INPUT, TUNER…) | 10 | bold, uppercase, `textDim` |
| Knob labels, port names | 11 | regular, `textDim` |
| Combo text | 11 | regular |
| Patch name | 14 | bold |
| Tuner note | 22 | bold |
| Status bar | 12 | regular |

---

## 4. Global bar (height 92 px)

Left to right, margins 8 px horizontal / 6 px vertical:

1. **Logo** "BIPOLAR" — 130 px area.
2. **INPUT** — 4 knobs, 54 px wide each: `Gain` (−24…+24 dB), `Gate` (threshold −96…−20 dB,
   −96 = "Off"), `Hold` (0…500 ms), `Release` (5…1000 ms).
3. **TUNER** — 150 px box: large note name (green `on` within ±3 cents, orange `cv` otherwise),
   cents and Hz on the right; below, a horizontal ±50 cent bar with a centre mark and an indicator.
   No note: "--".
4. **OUTPUT** — 2 knobs: `Slam` (0…1, heavy compressor), `Level` (−60…+12 dB).
5. **SCENE** — 8 square buttons (34 × 30) numbered 1–8. The active one is filled with `accent`.
   Stored scenes have a bright number (`text`), empty ones a dark number.
   Below: a wide **"Store scene"** button (stores the knobs and bypass of every node in the active scene).
6. **PATCH** — 230 px area on the right: patch name (centred) and 3 buttons `New` · `Open` · `Save`.

Each section has its title at the top (14 px high). Knobs have their label below (14 px).

---

## 5. Canvas

- `background` with a dot grid every 24 px.
- **Pan**: drag the background. **Zoom**: mouse wheel, 40% to 160%, centred on the mouse.
- **Double-click** or **right-click** on the background: "add node" menu with sections per category
  (today: *Utility*, *Bridge & Foundation*). Later (milestone 6) this becomes a ComfyUI-style
  **search box**: please design it already.
- **Status bar** at the bottom left (24 px high, over the canvas): shows a fixed hint (`textDim`)
  or, for 5 seconds, a message (`text`) or an error (`error`). Example error:
  *"This connection creates a loop: sound can only flow back through a Feedback node"*.

### 5.1 Node (card)

```
   ┌──────────────────────────────┐
   │ Title                    ⏻  │  ← title bar 26 px, 6 px corners
   │ ▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬  │  ← 2 px level meter (bottom of the title bar)
  ●│ In                     Out  │●  ← port rows, 18 px each
  ●│ Gain CV                      │
   │  ( )     ( )     ( )        │  ← control grid: 56 × 64 cells
   │ Gain     Pan    CV Depth    │
   └──────────────────────────────┘
```

| Item | Value |
|---|---|
| Width | max(150, columns × 56 + 16) + 14 margin for the ports (Input/Output: min 110) |
| Control columns | 3 (4 when the node has more than 9 controls, e.g. Mixer) |
| Control cell | 56 × 64: knob 48 × 46 at the top, 16 px label below |
| Corners | 6 px |
| Border | 1 px `border`; **selected**: 2 px `accent` |
| Title | 13 bold, 9 px left padding |
| Power icon (bypass) | 18 × 18 at the right of the title: green `on` = active, grey `textDim` = bypassed |
| Meter | 2 px line under the title: track `border`, fill `on` (−60…0 dB), `error` above −1 dB |
| Bypassed node | everything below the title covered with `background` at 55% |
| Input / Output nodes | title bar `accent` at 35%, no power icon |

**Ports**: 12 px circle centred on the card edge (half outside), 1.6 px outline in the type colour
(`audio` or `cv`); **filled** when connected, hollow when free. Inputs on the left, outputs on the
right, audio ports first, then CV ports. Port name next to it (11, `textDim`).

**Controls inside the node** (3 kinds):
- **Rotary knob**: 3 px `border` track (~300° arc), 3 px `accent` value arc, filled centre
  (`nodeTitle` lightened), 2 px `text` pointer. Bipolar parameters (e.g. Pan) start from the centre.
  While dragging, a bubble shows the value (e.g. "−4.0 dB", "1.20 kHz"). Double-click = default value.
- **Toggle** (e.g. Phase, Mute): 48 × 22 button, text = first word of the name; on = `accent`.
- **Menu** (e.g. Splitter Mode: Copies / 2 bands / 3 bands): 56 × 22 combo, text 11, small triangle on the right.

### 5.2 Cables

- Horizontal Bézier curve: control points at ±max(40, half the horizontal distance).
- Two overlapping strokes: **glow** 5–9 px wide (alpha 0.18–0.43) + **line** 2.2 px (alpha 0.55–1).
  Glow thickness and brightness follow the signal level of the source node: **the cable pulses with the sound**.
- Colour by type: audio `#4FC3F7`, CV `#FFB74D`.
- **Cable being drawn** (while dragging): dashed 6/4, 2 px.

### 5.3 Interactions (today)

| Action | Result |
|---|---|
| Drag a node's title / body | moves the node |
| Drag from a port to another port | creates the cable (either direction) |
| Drag from a connected input | unplugs the cable and carries it elsewhere (drop on empty space removes it) |
| Right-click a cable | "Disconnect cable" menu |
| Right-click a node | "Bypass/Enable", "Delete" menu |
| Click the power icon | bypass on/off |
| Delete / Backspace | deletes the selected node (the chain reconnects around it) |
| Invalid connection | not created, red message in the status bar |

---

## 6. Nodes available today and their controls

| Node | Ports | Controls |
|---|---|---|
| **Input** / **Output** | Out / In | none |
| **Splitter / Crossover** | In → Low/A, Mid/B, High/C | Mode (menu), Low X (40–1000 Hz), High X (300–8000 Hz) |
| **Mixer** | In 1–4 → Out | per input: Level, Pan, Phase, Mute; Master |
| **Gain / VCA** | In, Gain CV → Out | Gain, Pan, CV Depth |
| **Feedback** | In → Out | Amount (0–0.95), Extra Delay (0–500 ms), Tone |
| **Clean DI** | In → Out | Level, Phase, Align (0–5 ms), Low Cut, High Cut |
| **Compressor** (M2) | In → Out, Gain red. CV | Squash, Attack, Release, Blend, Level |
| **Alpha·Omega** (M2) | In → Out | Drive, Alpha/Omega, Dynamics, Growl, Bite, Blend, Bass, Mid, Mid Freq, Treble, Level |
| **Triband Drive** (M2) | In → Out | Drive, Type (Tube/Grind/Fuzz), Dynamics, Grunt, Attack, High Drive, Fizz, Low X, High X, Low/Mid/High Level |
| **Supa Fuzz** (M2) | In → Out | Sustain, Tone, Bias, Dynamics, Blend, Level |
| **Amp + Cab** (M2, the Voice stage) | In → Out | Amp A/B (Clean/Grind/Modern/Vintage), Gain A/B, Cab A/B (Tight/Deep/IR file/Off), A/B blend, Phase B, Align B, Width, Level; buttons **IR A / IR B: load…** |
| **5-Band EQ** (M2) | In → Out | Bass, Low Mid + freq, High Mid + freq, Treble, High Cut, Level |

**Dynamics** (every drive): 0 = levelled, always full-on (metal); 50 = natural, like a pedal;
100 = very touch-sensitive (soft playing cleans up). Worth a dedicated control design: it is the
same concept on every drive.

In the next milestones about 30 nodes arrive (some with many controls, e.g. Dual Amp). Please plan for:
**collapsible/expandable** nodes, **pages or sections** inside large nodes, and room for a small
**display** (e.g. EQ curve, compressor gain reduction, LFO waveform).

---

## 7. Already planned for later milestones (to be designed)

So the Figma design can account for them now:

1. **Three levels of use** (milestone 6): **Play** (patch, scenes and Macro Bar only, no cables — the
   live view), **Edit** (graph visible, knobs and bypass), **Build** (add nodes, cables, modulation).
   Needs a view switcher.
2. Pinned **Macro Bar**: 16 macros (large knobs with assignable names), linkable to any knob.
3. **Drag-to-modulate** (milestone 3): drag from a CV output (e.g. LFO) straight onto a knob; the knob
   shows a **ring** with the modulation depth.
4. **Search box** to add nodes (double-click).
5. **Coloured groups**, **collapsible nodes**, **reroute points** for long cables, **minimap**,
   **full screen**, per-node **solo**.
6. **Scene morph** (time 0 … a few hundred ms).
7. **Live** (milestone 7): big buttons readable on stage, full-screen tuner with mute, setlists,
   "Panic bypass".
8. Pitch tracking: the UI must state that pitch-following nodes respond after ~24–32 ms on the low
   strings (never "instant").

---

## 8. How to hand over the Figma design

So it can be used directly:

- **Variables** for colours (same names as the table in §2, or new names if you change them) and for
  the main sizes (bar height, knob cells, corner radii).
- **Components** with variants: `Node` (normal / selected / bypassed / collapsed), `Port`
  (audio / cv / pitch × free / connected), `Knob` (normal / modulated / dragging), `Toggle`, `Combo`,
  `SceneButton` (empty / stored / active), `Cable` (audio / cv, idle / with signal).
- One frame per view: **Play**, **Edit**, **Build** at 1200 × 760 (plus a small 900 × 560 version).
- Auto-layout where possible: it shows how the UI behaves when the window is resized.
- Share the Figma file link: it can be read directly through the Figma connector to take colours,
  sizes and components.

---

## 9. Design frames v1 (Play / Strata / Nodes) — work on these in Figma

Wireframes: `docs/ui/wireframes/play.png`, `strata.png`, `nodes.png`
(generated by `docs/ui/wireframes/gen.py`; boxes show their size in px).

| Item | Value |
|---|---|
| **Design frame** | **1280 × 800 px at 1x** (16:10). Export assets at 1x and 2x. |
| Minimum window | 1024 × 640 (80 %) — layouts must still work |
| Maximum | 1920 × 1200 (150 %) — the UI scales proportionally |
| Grid | 4 px base, 8 px spacing between elements, 12 px outer margins |
| Header (all views) | 1280 × 56: logo 150 · patch browser 300 · view switcher (3 × 80) · tuner 170 · meters 180 · settings 92 |
| Footer (Strata, Nodes) | 1280 × 72: scenes 8 × 52 + Store 76 · goal macros 708 × 56 |

**Strata view** (main view)
| Zone | Size |
|---|---|
| Split map (frequency bands Sub / Body / Grit, draggable dividers, *Follow note*) | 1280 × 96 |
| Lanes area: 5 strata lanes (Sub, Body, Grit, Attack, Space) | 880 × 576, each lane ~112 high |
| Lane header (name, level, mute, solo, meter) | 140 × 96 |
| Effect slot (name, on/off, mini display) | 128 × 80, 12 px gap, max 5 per lane + "add" |
| Inspector (selected effect: display 376 × 96, controls, **Reactions**) | 400 × 576 |

**Play view**: patch name 740 × 64 · 8 scene pads 176 × 150 (2 rows of 4) · large tuner 740 × 300 ·
goal macros panel 468 × 708 with 8 vertical bars.

**Nodes view**: canvas 1280 × 672 · search box 360 × 44 · minimap 208 × 136 · status bar 420 × 36 ·
node cards as in §5.1.

The current code still uses 1200 × 760; it moves to 1280 × 800 with the Strata view (milestone 3).

## 10. Controls: beyond the rotary knob

The rotary knob is itself a copy of hardware, and dragging it with a mouse (up/down? in a circle?)
is not obvious to many people. Proposal for Bipolar:

| Control | Where | Why |
|---|---|---|
| **Value bar** (horizontal fill, name and value inside, drag left/right, double-click = default, Shift = fine) | inspector parameters | readable at a glance, precise, the value is always visible, no hidden gesture |
| **Direct manipulation** on displays | split map (drag band dividers, drag a band up/down for level), EQ curve points, drive curve | you touch the sound itself, not a control that represents it |
| **Large vertical bars / faders** | goal macros, Play view | readable on stage, easy to hit, also with touch |
| **XY pad** (two parameters at once) | optional for pairs such as Drive × Tone, Decay × Size | expressive, one gesture shapes the sound |
| **Small knobs** | only in the Nodes view (compact node cards) | space efficient for experts |

Every continuous control shows a **modulation ring/band** when a reaction or a CV moves it.

---

## 11. Final views (all milestones) — the complete picture for Figma

Wireframes of the **finished product** (milestone 8) are in `docs/ui/wireframes/final/`
(generated by `gen.py`, rendered @2x by `shot.js`). Design frame **1280 × 800 @1x**, same grid
and limits as section 9. Every box shows its size in px. **Orange tags (M2…M8)** mark the
milestone in which that element arrives; untagged elements arrive with the Strata view (M3).
Design everything now, so the look stays coherent as features land.

| File | Frame |
|---|---|
| `1-play.png` | Play view (live): setlist (M8), patch name, 8 scene pads, big tuner, Panic / Live Lock / MIDI (M8), 8 vertical goal macros |
| `2-strata.png` | Strata view (main): split map + Follow note (M4), 5 lanes, **Voice stage** (M2), inspector with Controls / Reactions / Mod tabs |
| `3-nodes.png` | Nodes view (expert, will be renamed later): add-node search + templates, zoom/fit/full screen, groups, collapsed nodes, reroute, minimap (M7) |
| `4-patch-browser.png` | Patch browser overlay 900×600: categories, search/tags, list, preview, Load / New / Save As / Rename / Delete / Import / Export |
| `5-add-effect.png` | Add-effect picker 960×560, opened from “+” in a lane |
| `6-reactions-macros.png` | Reactions & Macros editor 1000×620: source → condition → target → amount (M4), macro targets + MIDI learn (M7) |
| `7-settings.png` | Settings 800×600: Audio & Quality / Input / Output / Sidechain / MIDI / Display / About |

### Header (all views, 1280 × 56)
Logo 110 · ◀ · patch name 220 (click = browser, ● = unsaved changes) · ▶ ·
**New 52 · Save 52 (Strata and Nodes only; ⌘/Ctrl+S)** · view switcher 3 × 80 ·
tuner 150 (with on/off) · CPU/latency 90 · IN/OUT meters 140 · settings 44.
Play has no New/Save: on stage you only browse patches (◀ ▶), you never edit them.
New opens the genre default patch (never an empty one); Save As / Rename live in the browser.

### Footer (Strata and Nodes, 1280 × 72)
8 scene buttons 52×52 · Store 64 · Morph 84 (M7) · 8 goal macros 76×56 (value bars, not knobs).

### Voice stage (amp + cab)
A fixed stage under the five strata (880 × 76): **Amp character** (Clean / Grind / Modern / Vintage —
described by sound, no amp pictures), **IR A ◀ blend ▶ IR B** (.wav, align, phase), and a
**response curve** that shows what the cab does to the sound. Each lane header has
**→ Voice ○/●**: on = that stratum goes through amp + cab, off = it bypasses it
(typical: Sub and Space off, Body / Grit / Attack on). Built on the Dual Amp + Dual IR node (M2).
