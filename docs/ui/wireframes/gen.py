# Generates wireframes of the three Bipolar views (1280 x 800 design frame) as HTML.
import sys
W, H = 1280, 800
CSS = """
body{margin:0;background:#0b0c0f;font-family:-apple-system,Helvetica,Arial,sans-serif}
.frame{position:relative;width:1280px;height:800px;background:#121419;overflow:hidden}
.b{position:absolute;box-sizing:border-box;border:1px solid #3a3f4b;border-radius:6px;color:#d9dde6;
   font-size:12px;padding:6px 8px;background:#1a1d23}
.b .t{font-weight:700;font-size:12px;letter-spacing:.02em}
.b .d{position:absolute;right:6px;bottom:4px;font-size:10px;color:#9b7dff;font-family:Menlo,monospace}
.b .n{font-size:11px;color:#858c9c;margin-top:3px;line-height:1.35}
.zone{background:#16181d;border:1px dashed #4a5060}
.acc{border-color:#9b7dff}
.sub{background:#1b2230}.body{background:#1d2a26}.grit{background:#2c2020}.att{background:#2a2a1c}.space{background:#1f1c2c}
.slot{background:#262a33}
.bar{background:#262a33;height:22px;border-radius:4px;padding:3px 8px;font-size:11px}
.bar i{position:absolute;left:0;top:0;bottom:0;background:#9b7dff55;border-radius:4px}
.title{position:absolute;left:12px;top:-30px;color:#d9dde6;font-weight:700;font-size:16px}
"""
def box(x, y, w, h, t, n="", cls="", dims=True):
    d = f'<span class="d">{w}×{h}</span>' if dims else ""
    nn = f'<div class="n">{n}</div>' if n else ""
    return f'<div class="b {cls}" style="left:{x}px;top:{y}px;width:{w}px;height:{h}px"><div class="t">{t}</div>{nn}{d}</div>'
def bar(x, y, w, label, frac):
    return f'<div class="b bar" style="left:{x}px;top:{y}px;width:{w}px"><i style="width:{int(w*frac)}px"></i><span style="position:relative">{label}</span></div>'

def header(view):
    s = box(0, 0, 1280, 56, "", "", "zone", False)
    s += box(12, 8, 150, 40, "BIPOLAR", "logo")
    s += box(176, 8, 300, 40, "◀  Patch: Doom Low B  ▶   ★ Save", "patch browser")
    tabs = ["Play", "Strata", "Nodes"]
    x = 520
    for t in tabs:
        s += box(x, 10, 80, 36, t, "", "acc" if t == view else "", False); x += 84
    s += box(800, 8, 170, 40, "TUNER  E1 +2c  [ON]", "on/off")
    s += box(984, 8, 180, 40, "IN ▮▮▮▯  OUT ▮▮▯▯", "meters + gate LED")
    s += box(1176, 8, 92, 40, "⚙", "Slam · I/O")
    return s

def footer():
    s = box(0, 728, 1280, 72, "", "", "zone", False)
    x = 12
    for i in range(1, 9):
        s += box(x, 738, 52, 52, str(i), "", "acc" if i == 1 else "", False); x += 56
    s += box(x + 4, 738, 76, 52, "Store", "scene")
    s += box(560, 736, 708, 56, "GOAL MACROS (8)", "Growl · Tight · Weight · Aggression · Width · Space · Motion · Chaos", "")
    return s

def frame(view, body):
    return f'<div class="frame">{header(view)}{body}{footer() if view != "Play" else ""}</div>'

def strata():
    s = box(0, 56, 1280, 96, "SPLIT MAP  (frequency 20 Hz – 20 kHz, log)",
            "drag the dividers · [Follow note] · live spectrum behind", "zone")
    s += box(12, 108, 200, 36, "SUB  20–90 Hz", "", "sub", False)
    s += box(216, 108, 360, 36, "BODY  90–700 Hz", "", "body", False)
    s += box(580, 108, 688, 36, "GRIT  700 Hz – 20 kHz", "", "grit", False)
    lanes = [("SUB", "sub", ["Compressor", "Octave −1"]), ("BODY", "body", ["Amp + IR", "EQ"]),
             ("GRIT", "grit", ["Triband Drive", "Fuzz", "EQ"]), ("ATTACK", "att", ["Transient", "Crush"]),
             ("SPACE", "space", ["Delay", "Reverb", "Freeze"])]
    y = 152
    for name, cls, fx in lanes:
        s += box(0, y, 880, 112, "", "", "zone " + cls, False)
        s += box(8, y + 8, 140, 96, name, "level · mute · solo<br>stratum meter", cls)
        x = 160
        for f in fx:
            s += box(x, y + 16, 128, 80, f, "on/off · mini display", "slot")
            x += 140
        s += box(x, y + 16, 64, 80, "+", "add", "slot", False)
        s += box(852, y + 8, 20, 96, "", "", "", False)
        y += 115
    s += box(880, 152, 400, 576, "INSPECTOR — selected effect", "", "zone")
    s += box(892, 184, 376, 96, "Display", "e.g. drive curve, EQ curve, gain reduction", "")
    yy = 292
    for lab, fr in [("Drive", .7), ("Dynamics (attack sensitivity)", .2), ("Tone", .55), ("Blend", .8), ("Level", .5)]:
        s += bar(892, yy, 376, lab, fr); yy += 30
    s += box(892, 448, 376, 268, "REACTIONS",
             "When I hit hard → Drive +40 %<br>When note is below C1 → Octave −1 on<br>When note is long → Space +30 %<br>+ add reaction", "")
    return s

def play():
    s = box(0, 56, 1280, 744, "", "", "zone", False)
    s += box(24, 76, 740, 64, "Doom Low B", "patch name, large · ◀ ▶ to change patch", "acc")
    x, y = 24, 156
    for i in range(8):
        s += box(x, y, 176, 150, f"SCENE {i+1}", "Verse / Chorus / … (editable name)", "acc" if i == 0 else "")
        x += 188
        if i == 3: x, y = 24, 318
    s += box(24, 484, 740, 300, "TUNER (large)", "note · cents needle · on/off · mute (Live milestone)", "")
    s += box(788, 76, 468, 708, "GOAL MACROS", "8 large vertical bars, name + value", "zone")
    x = 800
    for i, n in enumerate(["Growl", "Tight", "Weight", "Aggr.", "Width", "Space", "Motion", "Chaos"]):
        s += box(x, 120, 52, 600, n, "", "", False); x += 57
    return s

def nodes():
    s = box(0, 56, 1280, 672, "NODE CANVAS (expert view)", "pan · zoom · double-click = search box · cables audio / CV / pitch", "zone")
    s += box(60, 300, 120, 70, "Input", "", "")
    s += box(260, 240, 190, 190, "Splitter", "ports · controls inside", "")
    s += box(540, 150, 200, 160, "Drive", "", "")
    s += box(540, 380, 200, 160, "Clean DI", "", "")
    s += box(820, 250, 210, 220, "Mixer", "", "")
    s += box(1110, 320, 120, 70, "Output", "", "")
    s += box(380, 90, 360, 44, "🔍 Search node…", "opens on double-click", "acc")
    s += box(1060, 580, 208, 136, "Minimap", "", "")
    s += box(12, 680, 420, 36, "status / hints bar", "", "", True)
    return s

views = {"play": ("Play", play()), "strata": ("Strata", strata()), "nodes": ("Nodes", nodes())}
which = sys.argv[1]
name, body = views[which]
open(sys.argv[2], "w").write(f"<html><head><style>{CSS}</style></head><body>{frame(name, body)}</body></html>")
