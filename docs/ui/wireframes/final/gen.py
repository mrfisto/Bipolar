# Bipolar — final-milestone wireframes (all views and main panels), 1280 x 800 design frame.
# Every box shows its size in px; small tags (M3, M4…) say in which milestone the element arrives.
import sys, html
CSS = """
body{margin:0;background:#0b0c0f;font-family:-apple-system,Helvetica,Arial,sans-serif}
.frame{position:relative;width:1280px;height:800px;background:#121419;overflow:hidden}
.b{position:absolute;box-sizing:border-box;border:1px solid #3a3f4b;border-radius:6px;color:#d9dde6;
   font-size:12px;padding:5px 8px;background:#1a1d23;overflow:hidden}
.b .t{font-weight:700;font-size:12px;white-space:nowrap}
.b .d{position:absolute;right:5px;bottom:3px;font-size:9px;color:#9b7dff;font-family:Menlo,monospace}
.b .n{font-size:10.5px;color:#858c9c;margin-top:2px;line-height:1.35}
.b .m{position:absolute;right:4px;top:4px;font-size:9px;color:#121419;background:#ffb74d;border-radius:3px;padding:0 4px;font-weight:700}
.zone{background:#16181d;border:1px dashed #4a5060}
.acc{border-color:#9b7dff;border-width:2px}
.sub{background:#18202c}.body{background:#1a2722}.grit{background:#2a1d1d}.att{background:#28281a}.space{background:#1e1b2b}.voice{background:#2b2333}
.slot{background:#262a33}
.bar{background:#262a33;height:22px;border-radius:4px;padding:3px 8px;font-size:11px}
.bar i{position:absolute;left:0;top:0;bottom:0;background:#9b7dff55;border-radius:4px}
.dim{position:absolute;left:0;top:0;width:1280px;height:800px;background:#000a}
.modal{background:#1a1d23;border:1px solid #9b7dff;box-shadow:0 20px 60px #000}
"""
out = []
def box(x, y, w, h, t, n="", cls="", dims=True, m=""):
    d = f'<span class="d">{w}×{h}</span>' if dims else ""
    mm = f'<span class="m">{m}</span>' if m else ""
    nn = f'<div class="n">{n}</div>' if n else ""
    out.append(f'<div class="b {cls}" style="left:{x}px;top:{y}px;width:{w}px;height:{h}px"><div class="t">{t}</div>{nn}{d}{mm}</div>')
def bar(x, y, w, label, frac, m=""):
    mm = f'<span class="m">{m}</span>' if m else ""
    out.append(f'<div class="b bar" style="left:{x}px;top:{y}px;width:{w}px"><i style="width:{int(w*frac)}px"></i><span style="position:relative">{label}</span>{mm}</div>')
def raw(s): out.append(s)

def header(view, play=False):
    box(0, 0, 1280, 56, "", "", "zone", False)
    box(12, 8, 110, 40, "BIPOLAR", "logo")
    box(132, 8, 28, 40, "◀", "", "", False)
    box(164, 8, 220, 40, "Doom Low B", "click = patch browser · ● unsaved")
    box(388, 8, 28, 40, "▶", "", "", False)
    if not play:
        box(424, 8, 52, 40, "New", "", "", False)
        box(480, 8, 52, 40, "Save", "⌘S", "", False)
    x = 548
    for t in ["Play", "Strata", "Nodes"]:
        box(x, 10, 80, 36, t, "", "acc" if t == view else "", False); x += 84
    box(816, 8, 150, 40, "TUNER E1 +2c  ON", "click = big tuner")
    box(976, 8, 90, 40, "CPU 7%", "lat. 0", "", False)
    box(1076, 8, 140, 40, "IN ▮▮▮▯ OUT ▮▮▯▯", "gate LED · clip")
    box(1224, 8, 44, 40, "⚙", "", "", False)

def footer():
    box(0, 728, 1280, 72, "", "", "zone", False)
    x = 12
    for i in range(1, 9):
        box(x, 738, 52, 52, str(i), "Verse" if i == 1 else "", "acc" if i == 1 else "", False); x += 56
    box(464, 738, 64, 52, "Store", "scene")
    box(536, 738, 84, 52, "Morph", "0–800 ms", "", False, "M7")
    x = 632
    for n in ["Growl", "Tight", "Weight", "Aggr.", "Width", "Space", "Motion", "Chaos"]:
        box(x, 736, 76, 56, n, "▬▬▬▭ 62", "", False); x += 80

def strata():
    header("Strata")
    box(0, 56, 1280, 96, "SPLIT MAP", "drag dividers · drag a band up/down = level · live spectrum behind", "zone")
    box(1112, 62, 156, 28, "◉ Follow note", "", "acc", False, "M4")
    box(12, 104, 200, 36, "SUB  20–90 Hz", "", "sub", False)
    box(216, 104, 360, 36, "BODY  90–700 Hz", "", "body", False)
    box(580, 104, 600, 36, "GRIT  700 Hz – 20 kHz", "", "grit", False)
    lanes = [("SUB", "sub", ["Compressor", "Octave −1"], "○"), ("BODY", "body", ["Compressor", "EQ"], "●"),
             ("GRIT", "grit", ["Triband Drive", "Fuzz", "EQ"], "●"), ("ATTACK", "att", ["Transient", "Crush"], "●"),
             ("SPACE", "space", ["Delay", "Reverb", "Freeze"], "○")]
    y = 152
    for name, cls, fx, v in lanes:
        box(0, y, 880, 100, "", "", "zone " + cls, False)
        box(8, y + 8, 140, 84, name, f"level · M · S<br>→ Voice {v}", cls)
        x = 160
        for f in fx:
            box(x, y + 14, 128, 72, f, "on/off · mini display"); x += 136
        box(x, y + 14, 56, 72, "+", "add", "slot", False)
        box(852, y + 8, 20, 84, "", "", "", False)
        y += 100
    box(0, 652, 880, 76, "", "", "zone voice", False)
    box(8, 658, 140, 64, "VOICE", "amp + cab<br>stage", "voice", True, "M2")
    box(156, 658, 200, 64, "Amp character", "Clean · Grind · Modern · Vintage", "slot")
    box(364, 658, 220, 64, "IR A ◀ blend ▶ IR B", "load .wav · align · phase", "slot")
    box(592, 658, 280, 64, "Response curve", "what the cab does to the sound", "slot")
    box(880, 152, 400, 576, "", "", "zone", False)
    for i, t in enumerate(["Controls", "Reactions", "Mod"]):
        box(892 + i * 124, 160, 120, 30, t, "", "acc" if i == 0 else "", False, "M4" if i else "")
    box(892, 198, 376, 100, "Display", "drive curve / EQ curve / gain reduction (direct manipulation)")
    yy = 308
    for lab, fr in [("Drive", .7), ("Dynamics (attack sensitivity)", .2), ("Tone", .55), ("Blend", .8), ("Level", .5)]:
        bar(892, yy, 376, lab, fr); yy += 28
    box(892, 452, 180, 150, "XY pad", "Drive × Tone", "", True)
    box(1080, 452, 188, 150, "Assign to macro", "right-click any control<br>→ macro · MIDI learn", "", True, "M7")
    box(892, 610, 376, 110, "Reactions on this effect", "When I hit hard → Drive +40 %<br>When note below C1 → Blend −20 %<br>+ add reaction", "", True, "M4")
    footer()

def play():
    header("Play", play=True)
    box(12, 68, 240, 720, "SETLIST", "1 Intro — Doom Low B<br>2 Rust — Industrial Grind<br>3 Void — Ambient Drift<br>…<br>drag to reorder", "zone", True, "M8")
    box(264, 68, 600, 56, "Doom Low B", "patch name · ◀ ▶", "acc")
    x, y = 264, 132
    for i in range(8):
        box(x, y, 144, 128, f"SCENE {i+1}", ["Verse", "Chorus", "Bridge", "Solo", "", "", "", ""][i], "acc" if i == 0 else "")
        x += 152
        if i == 3: x, y = 264, 268
    box(264, 404, 600, 300, "TUNER", "note · cents needle · on/off · mute output while tuning (M8)")
    box(264, 712, 192, 76, "PANIC BYPASS", "everything off, clean", "", True, "M8")
    box(468, 712, 192, 76, "LIVE LOCK", "no accidental edits", "", True, "M8")
    box(672, 712, 192, 76, "MIDI", "footswitch status · last CC", "", True, "M8")
    box(876, 68, 392, 720, "GOAL MACROS", "8 big vertical bars · name + value · MIDI-learnable", "zone")
    x = 888
    for n in ["Growl", "Tight", "Weight", "Aggr.", "Width", "Space", "Motion", "Chaos"]:
        box(x, 116, 44, 660, "", "", "", False); raw(f'<div style="position:absolute;left:{x}px;top:760px;width:44px;text-align:center;font-size:9px;color:#d9dde6">{n}</div>'); x += 47

def nodes():
    header("Nodes")
    box(0, 56, 1280, 672, "", "", "zone", False)
    box(12, 66, 300, 44, "🔍 Add node…   Templates ▾", "double-click canvas = search", "acc")
    box(1104, 66, 164, 44, "− 100% +  ⛶", "zoom · fit · full screen")
    raw('<div style="position:absolute;left:470px;top:150px;width:560px;height:420px;border:2px dashed #66e08a88;border-radius:10px;background:#66e08a10"></div>')
    box(480, 156, 200, 26, "Group: Grit chain", "", "", False, "M7")
    box(40, 330, 120, 64, "Input", "")
    box(200, 270, 200, 190, "Splitter", "ports · small knobs inside")
    box(500, 200, 200, 150, "Drive ⓢ ⏻", "solo · bypass")
    box(500, 380, 200, 36, "▸ Fuzz (collapsed)", "", "", False, "M7")
    box(780, 210, 220, 200, "Mixer", "")
    box(500, 440, 200, 110, "LFO", "CV out (orange)")
    raw('<div style="position:absolute;left:740px;top:470px;width:12px;height:12px;border-radius:6px;background:#ffb74d"></div>')
    box(760, 462, 120, 28, "reroute point", "", "", False, "M7")
    box(1100, 300, 120, 64, "Output", "")
    box(1060, 580, 208, 136, "Minimap", "", "", True, "M7")
    box(12, 680, 420, 36, "status / hints", "")
    footer()

def overlay_base(view):
    header(view)
    box(0, 56, 1280, 672, "", "", "zone", False)
    footer()
    raw('<div class="dim"></div>')

def browser():
    overlay_base("Strata")
    box(190, 100, 900, 600, "PATCH BROWSER", "", "modal")
    box(206, 140, 200, 544, "Categories", "★ Favourites<br>Metal<br>Industrial<br>Ambient / Experimental<br>User<br>Templates<br>Recent", "zone")
    box(414, 140, 400, 36, "🔍 Search…   tags: drop-B · fuzz · clean-sub", "")
    box(414, 184, 400, 500, "Patch list", "Doom Low B — metal · drop B<br>Industrial Grind — industrial<br>Void Drift — ambient<br>…<br>name · genre · tags · ★", "zone")
    box(822, 140, 252, 300, "Preview / info", "description · 8 scene names · macro names · author")
    box(822, 448, 252, 40, "Load", "", "acc", False)
    box(822, 496, 122, 36, "New", "", "", False); box(952, 496, 122, 36, "Save As", "", "", False)
    box(822, 540, 122, 36, "Rename", "", "", False); box(952, 540, 122, 36, "Delete", "", "", False)
    box(822, 584, 122, 36, "Import", ".bpatch", "", False); box(952, 584, 122, 36, "Export", "share", "", False)

def picker():
    overlay_base("Strata")
    box(160, 120, 960, 560, "ADD EFFECT TO GRIT", "opens from “+” in a lane", "modal")
    box(176, 164, 928, 36, "🔍 Search effect…", "")
    box(176, 208, 200, 456, "Categories", "Dynamics<br>Drive & Fuzz<br>Amp & Cab<br>EQ & Filter<br>Pitch<br>Modulation<br>Delay & Reverb<br>Texture (freeze, grain)<br>Glitch & Crush<br>Synth<br>Utility", "zone")
    names = [("Triband Drive", "mids distorted, lows clean"), ("Alpha·Omega", "modern bass distortion"), ("Supa Fuzz", "vintage fuzz, gated"),
             ("Wavefolder", "metallic overtones"), ("Wave Crush", "bit / rate reduction"), ("Ring Mod", "inharmonic, industrial"),
             ("Dynamic Filter", "envelope filter"), ("Formant", "talking bass"), ("Bass Synth", "pitch-tracking synth")]
    for i, (n, d) in enumerate(names):
        box(388 + (i % 3) * 240, 208 + (i // 3) * 152, 232, 144, n, d + "<br>mini preview")

def reactions():
    overlay_base("Strata")
    box(140, 90, 1000, 620, "REACTIONS & MACROS", "how the sound responds to your playing", "modal", True, "M4 / M7")
    box(156, 130, 968, 30, "Source   →   Condition / curve   →   Target   →   Amount", "", "", False)
    rows = [("Hit strength", "harder = more", "Grit › Triband Drive › Drive", "+40 %"),
            ("Note pitch", "below C1", "Sub › Octave −1 › On", "on"),
            ("Note length", "longer than 400 ms", "Space › Reverb › Mix", "+30 %"),
            ("Technique", "slap", "Attack › Transient › Level", "+3 dB"),
            ("Kick drum (sidechain)", "on each hit", "Sub › Level", "−6 dB"),
            ("Tempo LFO 1/8", "square", "Grit › Level", "gate")]
    y = 168
    for s, c, t, a in rows:
        box(156, y, 220, 44, s, "live meter ▮▮▮▯"); box(384, y, 220, 44, c, "curve editor")
        box(612, y, 380, 44, t, "pick any control"); box(1000, y, 124, 44, a, "")
        y += 52
    box(156, 484, 968, 36, "+ Add reaction", "", "acc", False)
    box(156, 532, 968, 166, "MACRO “Growl”", "targets: Triband Drive › Drive 20→80 % (curve) · Fuzz › Blend 0→40 % · EQ › Hi Mid +0→+4 dB<br>MIDI learn: CC 21 · rename · colour", "zone", True, "M7")

def settings():
    overlay_base("Strata")
    box(240, 100, 800, 600, "SETTINGS", "", "modal")
    tabs = ["Audio & Quality", "Input", "Output", "Sidechain", "MIDI", "Display", "About"]
    for i, t in enumerate(tabs):
        box(256, 140 + i * 44, 180, 38, t, "", "acc" if i == 0 else "", False)
    box(448, 140, 576, 544, "Audio & Quality", "", "zone")
    yy = 180
    for lab, fr, m in [("Quality: Studio ◀▶ Live", .2, "M8"), ("Oversampling 4x", .6, ""), ("Pitch tracking: accurate ◀▶ fast", .5, "")]:
        bar(460, yy, 552, lab, fr, m); yy += 32
    box(460, 290, 552, 120, "Output (tab)", "Level · Slam · Limiter ceiling −0.5 dBFS · stems: Main / DI / Wet (M7)")
    box(460, 418, 552, 120, "Input (tab)", "Gain · Gate threshold / hold / release · Tuner reference 440 Hz")
    box(460, 546, 552, 126, "Sidechain · MIDI · Display", "kick input routing (M4) · scene CC, macro learn, footswitch (M8) · UI scale 80–150 %")

frames = {"1-play": play, "2-strata": strata, "3-nodes": nodes, "4-patch-browser": browser,
          "5-add-effect": picker, "6-reactions-macros": reactions, "7-settings": settings}
for name, fn in frames.items():
    out.clear(); fn()
    open(f"{name}.html", "w").write(f"<html><head><style>{CSS}</style></head><body><div class='frame'>{''.join(out)}</div></body></html>")
print(" ".join(frames))
