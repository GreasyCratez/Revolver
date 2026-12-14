#!/usr/bin/env python3
"""Revolver skin: writes Plugin Skins (TUI.json, Q-Links.json, PNGs) from tools/spec.py, plus previews.

Look: the Poly Evolver Keyboard's panel, measured on a photo of the instrument:
  * panel: muted indigo; the audio path's sections (oscillators, filter, amplifier, highpass, feedback, distortion,
    delay, hack, voice volume) are saturated blue, the modulation / sequencer / misc sections a darker blue; all have
    a thin light-blue rounded outline and a small bold capital title at the top left.
  * lettering: bold rounded white capitals and lower case ("Frequency", "Shape/PW", "Key Amount").
  * pots: black knob, silver-grey sheen on the cap, white pointer. Selectors (frequency in semitones, destinations,
    sources, clock divide, BPM, delay time, the LFO and modulator knobs) are the panel's endless encoders: a chrome
    ring round a glossy black centre, no pointer (a small notch turns so the screen shows movement).
  * keys: small silver ovals that light red.
  * orange signal-flow arrows with a round node where they leave a section.

Every page is one part of that panel:
  * knobs on the Q-Links sit in line, four to a bank, as a row or a column (spec.PAGES); the MPC frames the bank
    whose knobs are live.
  * keys, menus and the few touch-only knobs sit beside the knobs they belong to, each with its own touch area
    (checked: no two touch areas overlap, and no Q-Link frame cuts through a control). They are parameters too.
  * a menu box opens a pick-list drawn by this skin over the page (see "Pick-lists" below), not the MPC's own menu
    overlay, which shows empty rows for a third-party plugin.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import random
import re
import shutil
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
import spec  # noqa: E402
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  (the family's shared BENT board; identical in every GreasyCratez plugin)
import bent_spec  # noqa: E402   (what is on Revolver's board)

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
FONT_PANEL = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")      # the panel lettering (bold, rounded by a stroke)
FONT_NAME = "Titillium Web"
P = spec.IDX
W, HT, SS = 1280, 628, 4

# palette (sampled from the photo)
BG_TOP, BG_BOT = (60, 58, 136), (44, 42, 108)           # the indigo panel
SEC_TOP, SEC_BOT = (40, 76, 232), (30, 58, 204)         # audio-path sections
SEC_EDGE = (132, 156, 240)
DARK_TOP, DARK_BOT = (40, 42, 150), (30, 32, 122)       # modulation / sequencer / misc sections
DARK_EDGE = (120, 132, 226)
ARROW = (255, 158, 40)
WHITE, DIM = (255, 255, 255), (200, 208, 255)
VALUE = (220, 238, 255)
LCD_BG, LCD_TEXT = (18, 28, 150), (204, 224, 255)

# geometry
K = 64                         # knob
CW = 116                       # knob cell width (touch area)
CELL_H = K + 46
LED = (88, 46)                 # key image (w, h); the oval key is drawn inside
ROWS4 = [106, 240, 374, 508]
COLX = [367, 626, 885, 1144]   # four knob columns right of a 224 px side block
XS = [420, 660, 900, 1140]     # four knob columns inside a panel section (room for a key at its left)
MENU_H = 38

# The Poly Evolver Keyboard sits between two hardwood end panels: Revolver's pages get a walnut cheek at each side
# (the same wood as the rest of the GreasyCratez family). The layouts below are written for a panel from x = 10 to
# 1270; Lay maps them into the room between the cheeks (X, WD), so knob sizes stay as they are.
CHEEK = 44
XL, XR = 52, 1228
SX = (XR - XL) / 1260.0
WOOD_DARK, WOOD_LIGHT = (82, 40, 20), (168, 98, 56)
LED_BLUE = (40, 120, 255)            # the panel's LEDs: the original's are blue


def X(x):
    return int(round(XL + (x - 10) * SX))


def WD(w):
    return int(round(w * SX))

# the panel's endless encoders (no pointer); everything else is a pot
ENC = [r"^o\dfreq$", r"^o\dseq$", r"dest$", r"src$", r"^l\d(freq|amt|shape)$", r"^m\damt$", r"^d\dtime$", r"^bpm$",
       r"^clkdiv$", r"^trigger$", r"^xpose$", r"^bend$", r"^slop$", r"^voices$", r"^romfile$", r"^pan$", r"^inhack$"]


def is_enc(pid):
    return any(re.search(pat, pid) for pat in ENC)


def H(pid):
    return "Parameter %d" % P[pid]


def font(path, size):
    return ImageFont.truetype(path, size)


_PF = {}


def panel_font(size, weight=700):
    key = (size, weight)
    if key not in _PF:
        f = ImageFont.truetype(FONT_PANEL, size)
        try:
            f.set_variation_by_axes([weight])
        except Exception:
            pass
        _PF[key] = f
    return _PF[key]


def rgba(c, a=255):
    return tuple(c) + (a,)


def argb(c, a=255):
    return "%02x%02x%02x%02x" % (a, c[0], c[1], c[2])


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


# ------------------------------------------------------------------------------------------------------------------
# lettering: the panel's bold rounded face (Montserrat bold with a soft round stroke, drawn 4x and scaled down)
# ------------------------------------------------------------------------------------------------------------------
_TEXT = {}


def soft_text(s, size, fill, stroke=0.35, weight=700):
    key = (s, size, tuple(fill), stroke, weight)
    if key not in _TEXT:
        f = panel_font(size * SS, weight)
        sw = int(round(stroke * SS))
        l, t, r, b = f.getbbox(s, stroke_width=sw)
        asc, desc = f.getmetrics()
        w, h = r - l + 2 * SS, asc + desc + 2 * sw + 2 * SS
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).text((SS - l, SS + sw), s, font=f, fill=255, stroke_width=sw, stroke_fill=255)
        m = m.resize((max(1, w // SS), max(1, h // SS)), Image.LANCZOS)
        g = Image.new("RGBA", m.size, tuple(fill) + (0,))
        g.putalpha(m)
        _TEXT[key] = g
    return _TEXT[key]


def put(im, g, xy, anchor="mm"):
    x, y = xy
    w, h = g.size
    x -= {"l": 0, "m": w / 2.0, "r": w}[anchor[0]]
    y -= {"t": 0, "m": h / 2.0, "b": h}[anchor[1]]
    im.alpha_composite(g, (int(round(x)), int(round(y))))


def label(im, xy, s, size=14, fill=WHITE, anchor="mm", stroke=0.35):
    for i, ln in enumerate(s.split("|")):
        put(im, soft_text(ln, size, fill, stroke), (xy[0], xy[1] + i * (size + 2)), anchor)


def plain(d, xy, s, size, fill, anchor="lm"):
    d.text(xy, s, font=font(FONT_MED, size), fill=fill, anchor=anchor)


# ------------------------------------------------------------------------------------------------------------------
# labels: the panel's own names, in its capitalisation
# ------------------------------------------------------------------------------------------------------------------
LABELS = {"volume": "Master Volume", "progvol": "Level", "voices": "Polyphony", "xpose": "Key Off/Xpose",
          "bend": "Pitch Wheel Range", "slop": "Osc Slop", "romfile": "File", "noise": "Level", "pan": "Output Pan",
          "lpfreq": "Frequency", "lpres": "Resonance", "lpenv": "Env Amount", "lpvel": "Velocity",
          "lpkey": "Key Amount", "lpamod": "Audio Mod", "lpsplit": "L/R Split",
          "vcalvl": "VCA Level", "vcaenv": "Env Amount", "vcavel": "Velocity",
          "hpf": "Frequency", "fbfreq": "Frequency", "fblevel": "Level", "dist": "Distortion", "hack": "Amount",
          "extin": "Level", "inhack": "Input Hack", "dfb1": "Feedback 1", "dfb2": "Feedback 2",
          "e3dest": "Destination", "e3amt": "Amount", "e3vel": "Velocity", "e3delay": "Delay",
          "fm43": "FM", "fm34": "FM", "rm43": "Ring Mod", "rm34": "Ring Mod", "o3seq": "Shape Seq", "o4seq": "Shape Seq",
          "bpm": "BPM", "clkdiv": "Clock Divide", "trigger": "Trigger Select", "o3waveb": "Wave B", "o4waveb": "Wave B",
          "o3morph": "Morph", "o4morph": "Morph", "oscmorph": "Osc Morph"}
BY_STEM = [(r"^o\dfreq$", "Frequency"), (r"^o\dfine$", "Fine"), (r"^o\dshape$", "Shape/PW"), (r"^o\dlevel$", "Level"),
           (r"^o\dglide$", "Glide"), (r"^(lp|vca|e3)a$", "Attack"), (r"^(lp|vca|e3)d$", "Decay"),
           (r"^(lp|vca|e3)s$", "Sustain"), (r"^(lp|vca|e3)r$", "Release"),
           (r"^l\dfreq$", "Frequency"), (r"^l\damt$", "Amount"), (r"^l\dshape$", "Shape"), (r"^l\ddest$", "Destination"),
           (r"^m\dsrc$", "Source"), (r"^m\damt$", "Amount"), (r"^m\ddest$", "Destination"),
           (r"^d\dtime$", "Time"), (r"^d\damt$", "Amount"), (r"amt$", "Amount"), (r"dest$", "Destination")]


def lab(pid):
    if pid in LABELS:
        return LABELS[pid]
    m = re.match(r"^s\d_(\d+)$", pid)
    if m:
        return m.group(1)
    for pat, t in BY_STEM:
        if re.search(pat, pid):
            return t
    return spec.PARAMS[P[pid]]["name"]


def bipolar(pid):
    return spec.PARAMS[P[pid]]["disp"] in ("bip", "fine", "omorph")


# ------------------------------------------------------------------------------------------------------------------
# layout
# ------------------------------------------------------------------------------------------------------------------
class Lay:
    def __init__(self, pg):
        self.pg = pg
        self.w = []          # controls (touchable or live text)
        self.d = []          # painted decoration, in order
        self.q = {pid: g for g, (_, ids) in enumerate(pg["groups"]) for pid in ids}

    # every x below is in layout units (10..1270) and is mapped between the wood cheeks here
    def section(self, x0, y0, x1, y1, title=None, dark=False):
        self.d.append(("section", X(x0), y0, X(x1), y1, dark))
        if title:
            self.d.append(("title", X(x0) + 16, y0 + 18, title))

    def text(self, x, y, s, size=14, fill=WHITE, anchor="mm", stroke=0.35):
        self.d.append(("text", X(x), y, s, size, fill, anchor, stroke))

    def note(self, x, y, lines, size=15, fill=DIM):
        self.d.append(("note", X(x), y, lines, size, fill))

    def arrow(self, pts, node=True, head=True):
        self.d.append(("arrow", [(X(x), y) for x, y in pts], node, head))

    def rule(self, x0, x1, y, text=None):
        self.d.append(("rule", X(x0), X(x1), y, text))

    def art(self, kind, *a):
        if kind == "adsr":
            a = (X(a[0]), a[1], WD(a[2])) + tuple(a[3:])
        elif kind == "logo":
            a = (X(a[0]),) + tuple(a[1:])
        self.d.append((kind,) + a)

    def knob(self, pid, cx, cy, text=None, value=True):
        cx = X(cx)
        self.w.append(dict(kind="knob", param=pid, cx=cx, cy=cy, size=K, value=value, enc=is_enc(pid),
                           label=text if text is not None else lab(pid), qlink=pid in self.q))

    def row(self, ids, cy, xs=XS, labels=None):
        for c, pid in enumerate(ids):
            self.knob(pid, xs[c], cy, labels[c] if labels else None)

    def column(self, ids, cx, rows=ROWS4, labels=None):
        for r, pid in enumerate(ids):
            self.knob(pid, cx, rows[r], labels[r] if labels else None)

    def led(self, pid, cx, y, text, idx=None, lpos="below"):
        p = spec.PARAMS[P[pid]]
        self.w.append(dict(kind="led", param=pid, cx=X(cx), y=y, label=text, lpos=lpos,
                           idx=1 if idx is None else idx, n=1 if idx is None else len(p["choices"])))

    def menu(self, pid, cx, y, w, text):
        self.w.append(dict(kind="menu", param=pid, cx=X(cx), y=y, w=WD(w), h=MENU_H, label=text))

    def lcd(self, pid, x, y, w, h, size):
        self.w.append(dict(kind="lcd", param=pid, x=X(x), y=y, w=WD(w), h=h, size=size))

    def status(self, pid, x, y, w, h, size=18):
        self.w.append(dict(kind="status", param=pid, x=X(x), y=y, w=WD(w), h=h, size=size))

    def push(self, pid, x, y, w, h, text):
        self.w.append(dict(kind="push", param=pid, x=X(x), y=y, w=WD(w), h=h, text=text))


def bounds(wd):
    k = wd["kind"]
    if k == "knob":
        return wd["cx"] - CW // 2, wd["cy"] - wd["size"] // 2, CW, CELL_H
    if k == "led":
        return wd["cx"] - LED[0] // 2, wd["y"], LED[0], LED[1]
    if k == "menu":
        return wd["cx"] - wd["w"] // 2, wd["y"], wd["w"], wd["h"]
    return wd["x"], wd["y"], wd["w"], wd["h"]


def side(L, title, lines):
    """The narrow block at the left: what the page is (not on the original; the panel has no room for words)."""
    L.section(10, 8, 234, 620, title, dark=True)
    L.note(26, 62, lines)


def flow_out(L, y, x0=1240):
    L.arrow([(x0, y), (1266, y)])


def lay_analog(L):
    g = L.pg["groups"]
    side(L, "ANALOG OSC", ["osc 1: left channel", "osc 2: right channel", "(hardwired, as on the", "original; Output Pan",
                            "on FILTER > AMP", "moves the channels)", "", "Shape/PW: Saw, Tri,", "Saw/Tri, Pulse 0-99",
                            "", "Glide past 100:", "fingered; fully up:", "keyboard off"])
    L.section(242, 8, 1240, 330, "OSCILLATORS")
    L.text(268, 92, "1", 15)
    L.text(268, 226, "2", 15)
    L.text(330, 92, "L", 13)
    L.text(330, 226, "R", 13)
    L.text(298, 58, "Analog", 13)
    L.led("sync", 298, 132, "Sync 2->1")
    L.row(g[0][1], 92)
    L.row(g[1][1], 226)
    flow_out(L, 170)
    L.section(242, 338, 790, 620, "GLIDE")
    L.section(798, 338, 1010, 620, "NOISE")
    L.section(1018, 338, 1240, 620, "MISC PARAMETERS", dark=True)
    L.row(g[2][1], 456, labels=["Osc 1 Glide", "Osc 2 Glide", "Level", "Osc Slop"])


def lay_digital(L):
    g = L.pg["groups"]
    side(L, "DIGITAL OSC", ["osc 3: left channel", "osc 4: right channel", "", "Shape/PW 1-95: the", "Prophet VS ROM waves",
                             "(import your VS", "firmware: PROGRAM", "> ROM)", "96: Revolver's own", "97-128: user waves", "",
                             "Shape Seq: the wave", "follows a sequence", "", "FM / Ring Mod: from", "the other digital osc"])
    L.section(242, 8, 1240, 316, "OSCILLATORS")
    L.section(242, 324, 1240, 620, "OSCILLATORS")
    for y0, n, ch in ((8, "3", "L"), (324, "4", "R")):
        L.text(268, y0 + 84, n, 15)
        L.text(330, y0 + 84, ch, 13)
        L.text(298, y0 + 50, "Digital", 13)
    L.row(g[0][1], 92)
    L.row(g[1][1], 226)
    L.row(g[2][1], 400)
    L.row(g[3][1], 534)
    flow_out(L, 160)
    flow_out(L, 470)


def lay_morph(L):
    g = L.pg["groups"]
    side(L, "MORPH", ["Revolver's own (not", "on the original)", "", "Wave Morph: each", "digital osc fades from",
                      "Wave A (its Shape/PW)", "to Wave B", "", "Scan lit: it passes", "through every wave", "between A and B",
                      "", "Osc Morph: fades", "between the analog", "pair and the digital", "pair", "",
                      "all three are mod", "destinations (Wave", "Morph 3 / 4 / All,", "Osc Morph)"])
    L.section(242, 8, 1010, 208, "WAVE MORPH - OSC 3")
    L.section(242, 216, 1010, 416, "WAVE MORPH - OSC 4")
    for r, (n, cy) in enumerate(((3, 92), (4, 300))):
        L.led("o%dscan" % n, 298, cy - 20, "Scan")
        L.row(g[r][1], cy, labels=["Wave A", "Wave B", "Morph"])
        L.arrow([(XS[0] + 66, cy - 4), (XS[1] - 66, cy - 4)], node=False)
    L.section(242, 424, 1010, 620, "OSC MORPH")
    L.text(XS[0], 500, "Analog", 15)
    L.text(XS[0], 522, "osc 1 / 2", 13, DIM)
    L.knob("oscmorph", XS[1], 500, "Osc Morph")
    L.text(XS[2], 500, "Digital", 15)
    L.text(XS[2], 522, "osc 3 / 4", 13, DIM)
    L.arrow([(XS[1] - 70, 500), (XS[0] + 50, 500)], node=False)
    L.arrow([(XS[1] + 70, 500), (XS[2] - 50, 500)], node=False)
    L.section(1018, 8, 1270, 620, "HOW TO USE", dark=True)
    L.note(1034, 62, ["sweep it by hand:", "Morph on a Q-Link", "", "sweep it with a mod:", "MOD > LFOs, ENV 3,", "MODS or CTRL, choose",
                      "destination Wave", "Morph All or Osc", "Morph", "", "step it: SEQ > SETUP,", "a sequence's", "destination", "",
                      "try B017 Wave Morph", "Pad and B018", "Analog > Digital"])


def lay_lowpass(L):
    g = L.pg["groups"]
    side(L, "FILTER", ["two filters, left and", "right, moved together", "", "4/2 Pole lit: 4-pole;", "it self-oscillates at",
                       "high resonance", "", "Key Amount 72 = one", "semitone per key", "", "Audio Mod: osc 1 into",
                       "the left filter, osc 2", "into the right", "", "L/R Split pulls the", "two cutoffs apart"])
    L.section(242, 8, 1240, 620, "LOW PASS FILTER")
    L.led("poles", 298, 62, "4/2 Pole")
    L.row(g[0][1], 92)
    L.row(g[1][1], 262)
    L.row(g[2][1], 458)
    L.art("adsr", XS[0] - 30, 350, XS[3] - XS[0] + 60, 50)
    flow_out(L, 300)


def lay_amp(L):
    g = L.pg["groups"]
    side(L, "AMP", ["VCA Level opens the", "amplifier without the", "envelope (drones)", "", "Output Pan: where the",
                    "left and right channels", "go (stereo 1-3, mono,", "reverse 1-3); it also", "decides which side",
                    "feeds back into which", "", "Env Shape lit: linear", "envelopes (all three)"])
    L.section(242, 8, 1240, 352, "AMPLIFIER")
    L.row(g[0][1], 92)
    L.row(g[1][1], 250)
    flow_out(L, 180)
    L.section(342, 360, 500, 620, "VOICE VOL")
    L.section(580, 360, 740, 620, "MASTER", dark=True)
    L.arrow([(500, 476), (574, 476)])
    L.row(g[2][1], 466, xs=XS[:2], labels=["Level", "Volume"])
    L.section(820, 360, 1240, 620, "MISC PARAMETERS", dark=True)
    L.led("envshape", 900, 420, "Env Shape")
    L.note(960, 430, ["unlit: exponential", "lit: linear"], 15)


def lay_fbdist(L):
    g = L.pg["groups"]
    side(L, "EFFECTS", ["after the amplifier:", "highpass > tuned", "feedback > distortion", "> delay > output hack",
                        "> voice volume", "", "Pre/Post lit: before", "the filter, on the", "external input only",
                        "(an MPC instrument", "has no audio input)", "", "Grunge: nasty feedback", "at high levels"])
    L.section(342, 8, 500, 316, "HP FILTER")
    L.section(580, 8, 980, 316, "TUNED FEEDBACK")
    L.section(1060, 8, 1220, 316, "DISTORTION")
    L.arrow([(500, 130), (574, 130)])
    L.arrow([(980, 130), (1054, 130)])
    L.arrow([(1220, 130), (1262, 130)])
    L.row(g[0][1], 100)
    L.led("hppre", XS[0], 226, "Pre/Post")
    L.led("grunge", (XS[1] + XS[2]) // 2, 226, "Grunge")
    L.led("distpre", XS[3], 226, "Pre/Post")
    L.section(342, 324, 500, 620, "OUTPUT HACK")
    L.section(580, 324, 740, 620, "VOICE VOL")
    L.arrow([(500, 440), (574, 440)])
    L.row(g[1][1], 430, xs=XS[:2])
    L.section(800, 324, 1262, 620, "EXTERNAL IN", dark=True)
    L.knob("extin", 890, 430)
    L.knob("inhack", 1150, 430)
    L.menu("inmode", 1020, 560, 240, "Input Mode")


def lay_delay(L):
    g = L.pg["groups"]
    side(L, "DELAY", ["three taps from one", "delay line (both sides", "in, taps out to both)", "",
                      "Time 0-150: up to 1 s;", "22-94 are tuned", "semitones (C7-C1);", "past 150: synced to",
                      "the sequencer step", "", "Feedback 1: back into", "the delay", "Feedback 2: back into", "the filter"])
    L.section(242, 8, 1240, 620, "DELAY")
    for c in range(3):
        L.text(XS[c], 48, str(c + 1), 16)
    L.rule(XS[0] - 60, XS[2] + 60, 66)
    L.row(g[0][1], 150)
    L.row(g[1][1], 420)
    flow_out(L, 300)


def lay_env3(L):
    g = L.pg["groups"]
    side(L, "ENV 3", ["a third ADSR with its", "own destination and", "amount (-99..+99)", "", "Delay holds it off",
                      "after the key", "", "Velocity scales its", "level by key velocity"])
    L.section(242, 8, 1240, 620, "ENVELOPE 3", dark=True)
    L.row(g[0][1], 130)
    L.row(g[1][1], 400)
    L.art("adsr", XS[0] - 30, 520, XS[3] - XS[0] + 60, 70)


def four_columns(L, key_fmt, key_text):
    edges = [242, 501, 760, 1019, 1270]
    for c, (name, ids) in enumerate(L.pg["groups"]):
        x1 = edges[c + 1] - (8 if c < 3 else 0)
        L.section(edges[c], 8, x1, 620, name.upper(), dark=True)
        L.column(ids, COLX[c])
        L.led(key_fmt % name.split(" ")[1], x1 - 52, 10, key_text, lpos="left")


def lay_lfos(L):
    side(L, "LFOs", ["four LFOs per voice", "", "Frequency 0-150", "(90 = 8 Hz, then", "semitones); past 150:",
                     "synced to the", "sequencer step", "", "Key Sync: restart on", "every key (the", "original stores it as",
                     "amounts over 100)"])
    four_columns(L, "l%ssync", "Key Sync")


def lay_mods(L):
    first = L.pg["first"]
    extra = ["", "5-8 are Revolver's", "own extra slots"] if first == 5 else ["", "more slots: press", "MOD again (5-8)"]
    side(L, "MODULATORS", ["any source to any", "destination, amount", "-99..+99", "", "On: the key in each", "slot's corner; unlit",
                           "= that route is off", "(its settings stay)", "", "sources include the", "sequences, LFOs,",
                           "envelopes, noise and", "the digital oscillators"] + extra)
    four_columns(L, "m%son", "On")


def lay_ctrl(L):
    g = L.pg["groups"]
    side(L, "CONTROLLERS", ["the fixed routes:", "each controller has", "an amount (-99..+99)", "and a destination", "",
                            "Foot Controller: CC 4", "Breath: CC 2", "", "In Peak / In Env", "Follower need an audio",
                            "input (none on an", "MPC instrument)"])
    L.section(242, 8, 1240, 316, "MODULATORS - FIXED", dark=True)
    L.section(242, 324, 1240, 620, "MODULATORS - FIXED", dark=True)
    heads = (["Velocity", "Mod Wheel", "Pressure", "Breath"], ["Foot Controller", "In Peak", "In Env Follower"])
    for c, t in enumerate(heads[0]):
        L.text(XS[c], 40, t, 14)
    for c, t in enumerate(heads[1]):
        L.text(XS[c], 356, t, 14)
    L.row(g[0][1], 96)
    L.row(g[1][1], 218)
    L.row(g[2][1], 412, xs=XS[:3])
    L.row(g[3][1], 534, xs=XS[:3])


def lay_seq(L):
    n = L.pg["n"]
    g = L.pg["groups"]
    L.section(10, 8, 234, 620, "SEQUENCE %d" % n, dark=True)
    L.knob("s%ddest" % n, 122, 96)
    L.led("seqrun", 70, 232, "Start/Stop")
    L.led("seqreset", 174, 232, "Reset")
    L.note(26, 330, ["0-100 per step; past", "100: Reset (sequence", "length)" + (", then Rest" if n == 1 else ""), "",
                     "to pitch: one step =", "a half semitone", "", "clock, trigger and", "key gating: SETUP"])
    L.section(242, 8, 1270, 620, "SEQUENCER", dark=True)
    for r in range(4):
        L.row(g[r][1], ROWS4[r], xs=COLX)


def lay_seqsetup(L):
    g = L.pg["groups"]
    L.section(10, 8, 234, 620, "SEQUENCER", dark=True)
    L.led("seqrun", 70, 60, "Start/Stop")
    L.led("seqreset", 174, 60, "Reset")
    L.menu("seqclock", 122, 178, 196, "Clock")
    L.note(26, 240, ["Program BPM: the", "program's tempo", "MPC Tempo: the MPC's", "MPC Play: runs with", "the MPC's transport",
                     "", "Key Gates Seq (and the", "other auto modes):", "each key plays its", "own sequence; no", "start needed"])
    L.section(242, 8, 1240, 316, "SEQUENCER", dark=True)
    L.section(242, 324, 1240, 620, "SEQUENCER", dark=True)
    L.row(g[0][1], 130, xs=XS[:3])
    L.text(XS[0] - 60, 356, "Destination", 14, WHITE, "lm")
    L.row(g[1][1], 440, labels=["Seq 1", "Seq 2", "Seq 3", "Seq 4"])


def lay_program(L):
    g = L.pg["groups"]
    L.section(10, 8, 1270, 214, None, dark=True)
    L.art("logo", 34, 36)
    L.lcd("prog", 30, 70, 640, 120, 40)
    for i, (word, dn, up) in enumerate((("Bank", "bankdn", "bankup"), ("Program", "progdn", "progup"))):
        cx = 830 + i * 290
        L.text(cx, 62, word, 15)
        L.led(dn, cx - 56, 84, "- / No" if i else "-")
        L.led(up, cx + 56, 84, "+ / Yes" if i else "+")
    L.note(720, 192, ["or pick a program from the MPC's preset menu / browser above"], 15)
    RX = [110, 290, 470, 650]
    L.section(10, 222, 760, 418, "VOLUME / VOICES", dark=True)
    L.section(10, 424, 760, 620, "MISC PARAMETERS", dark=True)
    for r, top in enumerate((222, 424)):
        for c, pid in enumerate(g[r][1]):
            L.knob(pid, RX[c], top + 84, {"progvol": "Voice Volume"}.get(pid))
    L.section(768, 222, 1270, 620, "MISC PARAMETERS - KEY MODE", dark=True)
    for i, t in enumerate(spec.KEY_GROUPS):
        L.led("keygrp", 830 + i * 116, 268, t, idx=i)
    L.menu("keyprio", 1019, 388, 300, "Key Mode priority (Mono / Unison)")
    L.note(790, 456, ["Poly: up to 'Polyphony' voices (4 on the", "original); the oldest note is stolen", "",
                      "Unison 2 detunes more than Unison 1"], 15)
    L.led("envshape", 1180, 530, "Env Shape")


def lay_rom(L):
    L.section(10, 8, 1270, 214, None, dark=True)
    L.art("logo", 34, 36)
    L.lcd("prog", 30, 70, 520, 120, 36)
    L.push("import", 580, 70, 250, 62, "Import")
    L.text(850, 100, "Status", 14, WHITE, "lm")
    L.status("romstat", 580, 144, 670, 52)
    L.section(10, 222, 1270, 418, "FILE", dark=True)
    L.knob("romfile", 110, 310, value=False)
    L.knob("volume", 290, 310)
    L.text(410, 262, "Selected file (turn File)", 14, WHITE, "lm")
    L.status("romfile", 400, 280, 850, 60, 20)
    L.section(10, 426, 1270, 620, "HOW TO", dark=True)
    L.note(34, 466, ["Prophet VS waves: copy your VS firmware EPROMs (the .zip, or the two 32 KB .bin halves) onto the MPC:",
                     "    the drive root, its ROMs folder, or ROM/ in this plugin's folder. Turn File to it, press Import.",
                     "Programs: Evolver / Poly Evolver program dumps (.syx, or a .zip of them) go to Bank 1-4, as dumped.",
                     "Everything is kept in ROMs/Revolver on the drive; programs also become MPC presets (preset browser).",
                     "Nothing leaves your MPC, and no Sequential data ships with Revolver."], 16, WHITE)


LAYOUTS = {"analog": lay_analog, "digital": lay_digital, "morph": lay_morph, "lowpass": lay_lowpass, "amp": lay_amp, "fbdist": lay_fbdist,
           "delay": lay_delay, "env3": lay_env3, "lfos": lay_lfos, "mods": lay_mods, "ctrl": lay_ctrl, "seq": lay_seq,
           "seqsetup": lay_seqsetup, "program": lay_program, "rom": lay_rom}


def page_layout(pg):
    """Lay a page out; return (Lay, Q-Link rectangles). Checks the layout rules."""
    L = Lay(pg)
    if pg["lay"] == "bent":             # the BENT board: drawn and laid out by bent_board (the family's look)
        assert bent_board.qlink_rows(bent_spec.SPEC) == [ids for _, ids in pg["groups"]], "BENT: spec.py and bent_spec.py disagree"
        return L, bent_board.qlink_rects()
    LAYOUTS[pg["lay"]](L)
    touch = [wd for wd in L.w if wd["kind"] in ("knob", "led", "menu", "push")]
    rects = []
    for g, (gname, ids) in enumerate(pg["groups"]):
        cells = []
        for pid in ids:
            hit = [wd for wd in touch if wd["param"] == pid and wd.get("qlink")]
            assert len(hit) == 1, "%s: %s is not placed exactly once as a Q-Link control" % (pg["tab"], pid)
            cells.append(hit[0])
        axis = "cx" if pg["dir"] == "Column" else "cy"
        assert len({c[axis] for c in cells}) == 1, "%s: group %s is not in line" % (pg["tab"], gname)
        order = [bounds(c)[1 if pg["dir"] == "Column" else 0] for c in cells]
        assert order == sorted(order), "%s: group %s is out of order" % (pg["tab"], gname)
        bs = [bounds(c) for c in cells]
        x0, y0 = min(b[0] for b in bs) - 5, min(b[1] for b in bs) - 12
        x1, y1 = max(b[0] + b[2] for b in bs) + 5, max(b[1] + b[3] for b in bs) + 5
        rects.append((x0, y0, x1 - x0, y1 - y0))
        for wd in touch:
            if wd in cells:
                continue
            bx, by, bw, bh = bounds(wd)
            assert bx >= x1 or bx + bw <= x0 or by >= y1 or by + bh <= y0, \
                "%s: the %s frame cuts %s %s" % (pg["tab"], gname, wd["kind"], wd["param"])
    for i, a in enumerate(touch):
        ax, ay, aw, ah = bounds(a)
        assert ax >= 0 and ay >= 0 and ax + aw <= W and ay + ah <= HT, "%s: %s %s is off the page" % (pg["tab"], a["kind"], a["param"])
        for b in touch[i + 1:]:
            bx, by, bw, bh = bounds(b)
            assert ax >= bx + bw or bx >= ax + aw or ay >= by + bh or by >= ay + ah, \
                "%s: %s %s overlaps %s %s" % (pg["tab"], a["kind"], a["param"], b["kind"], b["param"])
    return L, ["%d %d %d %d" % r for r in rects]


# ------------------------------------------------------------------------------------------------------------------
# images
# ------------------------------------------------------------------------------------------------------------------
def knob_strip(size, enc, frames=128):
    """The panel's knobs from above. Pot: black, a silver-grey sheen on the cap, white pointer. Encoder: black with a
    chrome ring round a glossy centre and no pointer; a small notch on the ring turns."""
    big = size * SS
    c, cy, R = big / 2.0, big * 0.47, big * 0.455
    base = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([c - R + big * 0.05, cy - R + big * 0.09, c + R + big * 0.05, cy + R + big * 0.09], fill=(0, 0, 24, 200))
    base = Image.alpha_composite(base, sh.filter(ImageFilter.GaussianBlur(big * 0.035)))
    d = ImageDraw.Draw(base)
    for i in range(40):                                      # the black body, lighter towards the top edge
        t = i / 39.0
        r = R * (1 - 0.16 * t)
        d.ellipse([c - r, cy - r, c + r, cy + r], fill=rgba(mix((44, 46, 54), (10, 11, 14), t)))
    d.ellipse([c - R, cy - R, c + R, cy + R], outline=(2, 2, 6, 255), width=SS)
    rc = R * 0.80
    cap = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    cd = ImageDraw.Draw(cap)
    if enc:
        for i in range(24):                                  # chrome ring: bright at the top left, dark opposite
            t = i / 23.0
            r = rc * (1.0 - 0.20 * t)
            cd.ellipse([c - r, cy - r, c + r, cy + r], fill=rgba(mix((236, 240, 248), (120, 126, 140), abs(t - 0.5) * 2)))
        ri = rc * 0.78
        for i in range(30):                                  # glossy black centre
            t = i / 29.0
            r = ri * (1.0 - 0.6 * t)
            ox, oy = -ri * 0.22 * t, -ri * 0.30 * t
            cd.ellipse([c + ox - r, cy + oy - r, c + ox + r, cy + oy + r], fill=rgba(mix((8, 9, 12), (70, 74, 88), t ** 2.2)))
        cd.ellipse([c - ri, cy - ri, c + ri, cy + ri], outline=(40, 42, 50, 255), width=max(1, SS // 2))
    else:
        for i in range(36):                                  # silver-grey sheen from the upper left
            t = i / 35.0
            r = rc * (1.0 - 0.62 * t)
            ox, oy = -rc * 0.26 * t, -rc * 0.34 * t
            cd.ellipse([c + ox - r, cy + oy - r, c + ox + r, cy + oy + r], fill=rgba(mix((38, 40, 48), (176, 182, 196), t ** 1.5)))
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).ellipse([c - rc, cy - rc, c + rc, cy + rc], fill=255)
    base.paste(cap, (0, 0), mask)
    ImageDraw.Draw(base).ellipse([c - rc, cy - rc, c + rc, cy + rc], outline=(6, 6, 10, 255), width=max(1, SS // 2))
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for fi in range(frames):
        ang = math.radians(-90 - 150 + 300 * fi / (frames - 1.0))
        im = base.copy()
        dd = ImageDraw.Draw(im)
        if enc:
            px_, py_ = c + math.cos(ang) * rc * 0.89, cy + math.sin(ang) * rc * 0.89
            rr = big * 0.035
            dd.ellipse([px_ - rr, py_ - rr, px_ + rr, py_ + rr], fill=(20, 22, 28, 255))
        else:
            p0 = (c + math.cos(ang) * rc * 0.12, cy + math.sin(ang) * rc * 0.12)
            p1 = (c + math.cos(ang) * R * 0.95, cy + math.sin(ang) * R * 0.95)
            dd.line([p0, p1], fill=(0, 0, 0, 150), width=int(big * 0.105))
            dd.line([p0, p1], fill=(255, 255, 255, 255), width=int(big * 0.066))
        strip.paste(im.resize((size, size), Image.LANCZOS), (0, fi * size))
    return strip


def led_img(on):
    """The panel's small silver oval key; it lights blue from inside (the original's LEDs are blue)."""
    iw, ih = LED
    big = Image.new("RGBA", (iw * SS, ih * SS), (0, 0, 0, 0))
    bw, bh = 46 * SS, 28 * SS
    bx, by = (iw * SS - bw) // 2, (ih * SS - bh) // 2
    sh = Image.new("RGBA", big.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([bx + SS, by + 3 * SS, bx + bw + SS, by + bh + 4 * SS], fill=(0, 0, 20, 210))
    big = Image.alpha_composite(big, sh.filter(ImageFilter.GaussianBlur(2.2 * SS)))
    if on:
        gl = Image.new("RGBA", big.size, (0, 0, 0, 0))
        ImageDraw.Draw(gl).ellipse([bx - 3 * SS, by - 3 * SS, bx + bw + 3 * SS, by + bh + 3 * SS], fill=(40, 120, 255, 160))
        big = Image.alpha_composite(big, gl.filter(ImageFilter.GaussianBlur(4 * SS)))
    d = ImageDraw.Draw(big)
    d.ellipse([bx, by, bx + bw, by + bh], fill=(18, 18, 26, 255))
    for i in range(24):                                      # silver cap
        t = i / 23.0
        ix, iy = (bw - 4 * SS) * 0.44 * t, (bh - 4 * SS) * 0.44 * t
        d.ellipse([bx + 2 * SS + ix, by + 2 * SS + iy - bh * 0.08 * t, bx + bw - 2 * SS - ix, by + bh - 2 * SS - iy - bh * 0.08 * t],
                  fill=rgba(mix((124, 130, 146), (232, 236, 244), t ** 0.8)))
    if on:
        gl = Image.new("RGBA", big.size, (0, 0, 0, 0))
        ImageDraw.Draw(gl).ellipse([bx + bw * 0.16, by + bh * 0.14, bx + bw * 0.84, by + bh * 0.86], fill=(30, 110, 255, 235))
        big = Image.alpha_composite(big, gl.filter(ImageFilter.GaussianBlur(2.4 * SS)))
        d = ImageDraw.Draw(big)
        d.ellipse([bx + bw * 0.40, by + bh * 0.30, bx + bw * 0.60, by + bh * 0.58], fill=(214, 236, 255, 235))
    return big.resize((iw, ih), Image.LANCZOS)


def rounded(w, h, radius, outline=None, ow=1, grad=None):
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    g = Image.new("RGB", (1, h * SS))
    for y in range(h * SS):
        g.putpixel((0, y), mix(grad[0], grad[1], y / max(1, h * SS - 1)))
    g = g.resize((w * SS, h * SS)).convert("RGBA")
    m = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=radius * SS, fill=255)
    big.paste(g, (0, 0), m)
    if outline:
        ImageDraw.Draw(big).rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=radius * SS, outline=rgba(outline), width=ow * SS)
    return big.resize((w, h), Image.LANCZOS)


def push_img(text_, on, w, h):
    im = rounded(w, h, 8, outline=(4, 4, 10), ow=2, grad=((255, 150, 50), (190, 70, 10)) if on else ((66, 68, 82), (24, 25, 34)))
    label(im, (w // 2, h // 2 - 1), text_, 20, WHITE, stroke=0.5)
    return im


def menu_box(w, h):
    im = rounded(w, h, 6, outline=(6, 8, 40), ow=2, grad=((30, 44, 170), LCD_BG))
    # the arrow goes on a layer of its own and is composited: drawing a translucent colour straight onto an RGBA
    # image REPLACES the pixels (the arrow was a see-through hole in the box, not a soft arrow on it)
    ov = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(ov).polygon([(w - 20, h // 2 - 3), (w - 10, h // 2 - 3), (w - 15, h // 2 + 4)], fill=rgba(LCD_TEXT, 170))
    return Image.alpha_composite(im, ov)


# ------------------------------------------------------------------------------------------------------------------
# Pick-lists. The MPC's own MenuOverlay opens with empty rows for a third-party plugin (seen on MPC OS 3.10.1.12 with
# replacementStrings written as documented), so every menu is drawn here: touching the menu box sets "Open List" to
# that menu's number, and while it has that number the page shows, on top of everything else,
#   a dimming layer over the whole page (touch it: Open List = 0, the list closes),
#   the list panel with the names baked in, one radio Button per name on the menu's own parameter,
#   and a Close key.
# The plugin sets Open List back to 0 as soon as the menu's parameter changes. Long lists run in columns (down the
# first column, then the next) so that every panel fits the page with the names at LIST_FONT.
# ------------------------------------------------------------------------------------------------------------------
LIST_CH, LIST_GAP, LIST_HEAD, LIST_PAD = 52, 8, 60, 16
LIST_ROWS, LIST_FONT, LIST_MIN_CW = 7, 22, 170         # rows per column of a long list; name size; narrowest cell
CLOSE, CLOSE_TEXT, DIM_LAYER = (112, 44), "Close", (6, 6, 30, 165)
NLIST = len(spec.MENUS) + 1                             # values of "Open List": 0 = none, k + 1 = spec.MENUS[k]
_GEOM = {}


def list_geom(pid):
    if pid not in _GEOM:
        p = spec.PARAMS[P[pid]]
        n = len(p["choices"])
        cols = 1 if n <= 6 else (n + LIST_ROWS - 1) // LIST_ROWS
        rows = (n + cols - 1) // cols
        cw = max(LIST_MIN_CW, 20 + max(soft_text(c, LIST_FONT, WHITE).size[0] for c in p["choices"]) + 42)
        need = LIST_PAD + 18 + soft_text(p["name"].upper(), 17, WHITE, 0.4).size[0] + 28 + CLOSE[0] + LIST_PAD   # the head line
        pw = 2 * LIST_PAD + cols * cw + (cols - 1) * LIST_GAP
        if pw < need:
            cw += (need - pw + cols - 1) // cols
            pw = 2 * LIST_PAD + cols * cw + (cols - 1) * LIST_GAP
        ph = LIST_HEAD + rows * LIST_CH + (rows - 1) * LIST_GAP + LIST_PAD
        assert pw <= W - 8 and ph <= HT - 8, "the %s list (%d names) does not fit the page: %d x %d" % (pid, n, pw, ph)
        px, py = (W - pw) // 2, (HT - ph) // 2
        cells = [(px + LIST_PAD + (j // rows) * (cw + LIST_GAP), py + LIST_HEAD + (j % rows) * (LIST_CH + LIST_GAP)) for j in range(n)]
        _GEOM[pid] = dict(px=px, py=py, pw=pw, ph=ph, cw=cw, cols=cols, rows=rows, cells=cells,
                          close=(px + pw - LIST_PAD - CLOSE[0], py + 8))
    return _GEOM[pid]


def list_panel(pid):
    """The panel of one pick-list: title and the names in their cells (the Close key lies over its corner)."""
    g = list_geom(pid)
    p = spec.PARAMS[P[pid]]
    im = rounded(g["pw"], g["ph"], 13, outline=DARK_EDGE, ow=2, grad=(DARK_TOP, DARK_BOT))
    ImageDraw.Draw(im).rectangle([LIST_PAD, 20, LIST_PAD + 6, 40], fill=rgba(ARROW))
    label(im, (LIST_PAD + 18, 30), p["name"].upper(), 17, WHITE, "lm", 0.4)
    for j, name in enumerate(p["choices"]):
        x, y = g["cells"][j][0] - g["px"], g["cells"][j][1] - g["py"]
        im.alpha_composite(rounded(g["cw"], LIST_CH, 7, outline=(6, 8, 40), ow=1, grad=((30, 44, 170), LCD_BG)), (x, y))
        label(im, (x + 20, y + LIST_CH // 2 - 1), name, LIST_FONT, WHITE, "lm")
    return im


def opt_img(cw, on):
    """What lies over a name in a pick-list: nothing, or the orange frame and blue lamp of the current choice."""
    if not on:
        return Image.new("RGBA", (cw, LIST_CH), (0, 0, 0, 0))
    big = Image.new("RGBA", (cw * SS, LIST_CH * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([SS, SS, cw * SS - SS - 1, LIST_CH * SS - SS - 1], radius=7 * SS, fill=rgba(ARROW, 46),
                        outline=rgba(ARROW), width=3 * SS)
    d.ellipse([(cw - 32) * SS, (LIST_CH // 2 - 7) * SS, (cw - 14) * SS, (LIST_CH // 2 + 7) * SS], fill=(50, 130, 255, 255),
              outline=(8, 30, 110, 255), width=max(1, SS // 2))
    return big.resize((cw, LIST_CH), Image.LANCZOS)


def page_menus(L):
    out = []
    for wd in L.w:
        if wd["kind"] == "menu" and wd["param"] not in out:
            out.append(wd["param"])
    return out


# ------------------------------------------------------------------------------------------------------------------
# backgrounds
# ------------------------------------------------------------------------------------------------------------------
_BASE = []
ASSET_CACHE = {}


def panel_base():
    if not _BASE:
        rnd = random.Random(2005)
        im = Image.new("RGB", (W, HT))
        px = im.load()
        for y in range(HT):
            c = mix(BG_TOP, BG_BOT, y / (HT - 1.0))
            n = rnd.randint(-1, 1)
            for x in range(W):
                k = 0.93 + 0.07 * min(x, W - 1 - x, 80) / 80.0
                px[x, y] = (int(c[0] * k) + n, int(c[1] * k) + n, int(c[2] * k) + n)
        _BASE.append(im.convert("RGBA"))
    return _BASE[0].copy()


def section_img(im, x0, y0, x1, y1, dark):
    w, h = x1 - x0, y1 - y0
    top, bot = (DARK_TOP, DARK_BOT) if dark else (SEC_TOP, SEC_BOT)
    sec = rounded(w, h, 13, outline=DARK_EDGE if dark else SEC_EDGE, ow=2, grad=(top, bot))
    im.alpha_composite(sec, (x0, y0))


_TICKS = {}


def draw_ticks(im, cx, cy, size, bip):
    """Fine scale marks round a pot (the panel prints none; kept faint so a value can be read at a glance)."""
    key = (size, bip)
    if key not in _TICKS:
        n = (size + 40) * SS
        big = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        d = ImageDraw.Draw(big)
        r0, r1 = size * 0.60 * SS, size * 0.66 * SS
        for i in range(11):
            a = math.radians(-90 - 150 + 30 * i)
            end = i in (0, 10) or (bip and i == 5)
            d.line([(n / 2 + math.cos(a) * r0, n / 2 + math.sin(a) * r0),
                    (n / 2 + math.cos(a) * (r1 + (2 * SS if end else 0)), n / 2 + math.sin(a) * (r1 + (2 * SS if end else 0)))],
                   fill=rgba(WHITE, 190 if end else 90), width=int(SS * (1.6 if end else 1.1)))
        _TICKS[key] = big.resize((size + 40, size + 40), Image.LANCZOS)
    g = _TICKS[key]
    im.alpha_composite(g, (int(cx - g.size[0] // 2), int(cy - size * 0.03 - g.size[1] // 2)))


def draw_pill(im, cx, cy, w=100, h=22):
    ImageDraw.Draw(im, "RGBA").rounded_rectangle([cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2], radius=6, fill=(10, 12, 70, 150))


def draw_lcd(im, x, y, w, h):
    d = ImageDraw.Draw(im, "RGBA")
    d.rounded_rectangle([x - 8, y - 8, x + w + 8, y + h + 8], radius=8, fill=(4, 4, 12, 255), outline=(70, 74, 130, 255), width=1)
    g = Image.new("RGB", (1, h))
    for yy in range(h):
        t = yy / (h - 1.0)
        g.putpixel((0, yy), mix((34, 54, 204), LCD_BG, abs(t - 0.4) * 1.6))
    im.paste(g.resize((w, h)).convert("RGBA"), (x, y))
    # Shading goes on layers of their own and is composited: drawing a translucent colour straight onto an RGBA image
    # REPLACES the pixels, and the page is flattened afterwards (up to 0.3.0 the faint dot-matrix lines came out as a
    # solid black grid that way).
    rows, cols = (Image.new("RGBA", (w + 1, h + 1), (0, 0, 0, 0)) for _ in range(2))
    dr, dc = ImageDraw.Draw(rows), ImageDraw.Draw(cols)
    for yy in range(1, h, 3):
        dr.line([(1, yy), (w - 1, yy)], fill=(0, 0, 0, 30))
    for xx in range(1, w, 3):
        dc.line([(xx, 1), (xx, h - 1)], fill=(0, 0, 0, 14))
    for layer in (rows, cols):
        im.alpha_composite(layer, (x, y))
    ImageDraw.Draw(im).rectangle([x, y, x + w, y + h], outline=(2, 6, 40, 255), width=2)


def draw_logo(im, x, y):
    """REVOLVER: wide white capitals with an orange 'R' and a thin orange underline (Revolver's own mark)."""
    s = "REVOLVER"
    f = panel_font(26 * SS, 800)
    gap = 5 * SS
    widths = [f.getbbox(ch)[2] - f.getbbox(ch)[0] for ch in s]
    asc, desc = f.getmetrics()
    m = Image.new("RGBA", (sum(widths) + gap * (len(s) - 1) + 8 * SS, asc + desc + 8 * SS), (0, 0, 0, 0))
    dd = ImageDraw.Draw(m)
    xx = 4 * SS
    for i, ch in enumerate(s):
        dd.text((xx - f.getbbox(ch)[0], 4 * SS), ch, font=f, fill=ARROW + (255,) if i == 0 else WHITE + (255,))
        xx += widths[i] + gap
    m = m.crop(m.getbbox())
    m = m.resize((m.size[0] // SS, m.size[1] // SS), Image.LANCZOS)
    im.alpha_composite(m, (x, y - m.size[1] // 2))
    d = ImageDraw.Draw(im, "RGBA")
    d.line([(x + 2, y + m.size[1] // 2 + 4), (x + m.size[0], y + m.size[1] // 2 + 4)], fill=rgba(ARROW, 220), width=2)
    label(im, (x + m.size[0] + 24, y + 1), "Analog / Digital Synth", 13, DIM, "lm")
    gc_mark(im, (x + m.size[0] + 306, y + 1), 14, (240, 58, 62))


def crate_mark(im, x, y, s, col, a=255):
    """Our mark's record crate, filled: two sleeves standing in a slatted crate with a hand hole. Top left at x, y; it
    is 32 x 30 units of s pixels. Drawn at 4 x into a mask and laid on im (RGB or RGBA) in col."""
    k = 4
    u = s * k
    w, h = int(32 * u) + k, int(30 * u) + k
    m = Image.new("L", (w, h), 0)
    md = ImageDraw.Draw(m)
    md.rectangle([6 * u, 0, 26 * u, 6 * u], fill=255)                                     # the sleeves
    md.rectangle([2 * u, 4 * u, 30 * u, 10 * u], fill=255)
    md.rectangle([0, 9 * u, 32 * u, 30 * u], fill=255)                                     # the crate
    for j in range(3):
        md.rectangle([3 * u, (13 + j * 6) * u, 29 * u, (14.5 + j * 6) * u], fill=0)         # slats
    md.rounded_rectangle([11 * u, 11 * u, 21 * u, 14 * u], radius=u, fill=0)              # hand hole
    m = m.resize((max(1, w // k), max(1, h // k)), Image.LANCZOS)
    m = m.point(lambda v: v * a // 255)
    pos = (int(round(x)), int(round(y)))
    if im.mode == "RGBA":
        lay = Image.new("RGBA", m.size, tuple(col[:3]) + (0,))
        lay.putalpha(m)
        im.alpha_composite(lay, pos)
    else:
        im.paste(tuple(col[:3]), pos + (pos[0] + m.width, pos[1] + m.height), m)


def gc_mark(im, xy, size, fill, track=1.6):
    """Our mark, centred on xy: the record crate and GREASYCRATEZ in panel capitals."""
    f = panel_font(size * 2, 700)
    word = "GREASYCRATEZ"
    widths = [f.getlength(ch) for ch in word]
    tw = sum(widths) + track * 2 * (len(word) - 1)
    lyr = Image.new("RGBA", (int(tw) + 8, size * 3), (0, 0, 0, 0))
    dd, xx = ImageDraw.Draw(lyr), 4
    for ch, w_ in zip(word, widths):
        dd.text((xx, size * 1.5), ch, font=f, fill=rgba(fill), anchor="lm")
        xx += w_ + track * 2
    lyr = lyr.resize((max(1, lyr.width // 2), max(1, lyr.height // 2)), Image.LANCZOS)
    cs = size * 0.036
    gap = size * 0.45
    x0 = xy[0] - (32 * cs + gap + lyr.width) / 2
    crate_mark(im, x0, xy[1] - 15 * cs - 1, cs, fill)
    im.alpha_composite(lyr, (int(x0 + 32 * cs + gap - 2), int(xy[1] - lyr.height / 2)))


# ------------------------------------------------------------------------------------------------------------------
# the wood: the Poly Evolver Keyboard's hardwood end panels (walnut, as on QuadBank)
# ------------------------------------------------------------------------------------------------------------------
_CHEEKS = []


def wood_cheek(w, h, seed, mirror):
    """A wooden end cheek seen from above: warm brown, long wavy grain, a knot, a rounded oiled edge."""
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h))
    px = im.load()
    waves = [(rnd.uniform(40, 90), rnd.uniform(0, 6.3), rnd.uniform(2.0, 5.0)) for _ in range(3)]
    knots = [(rnd.uniform(0, w), rnd.uniform(0, h), rnd.uniform(18, 40)) for _ in range(2)]
    for y in range(h):
        for x in range(w):
            xx = x + sum(a * math.sin(y / p + ph) for p, ph, a in waves)
            for kx, ky, kr in knots:
                dx, dy = x - kx, (y - ky) * 0.35
                dd = dx * dx + dy * dy
                if dd < kr * kr * 9:
                    xx += 14.0 * kr / (math.sqrt(dd) + kr) * (1 if dx >= 0 else -1)
            g = 0.5 + 0.5 * math.sin(xx * 0.95)                    # fine grain lines
            g2 = 0.5 + 0.5 * math.sin(xx * 0.23 + 1.3)             # broad bands
            px[x, y] = mix(WOOD_LIGHT, WOOD_DARK, 0.55 * g ** 3 + 0.45 * g2)
    im = im.convert("RGBA")
    sh = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(sh)
    for x in range(w):                                         # oil sheen towards the outer edge, dark at the joint
        t = x / float(w - 1)
        if mirror:
            t = 1.0 - t
        hl = math.exp(-((t - 0.32) / 0.16) ** 2) * 60
        dk = max(0.0, (t - 0.80) / 0.20) ** 1.5 * 150 + max(0.0, (0.10 - t) / 0.10) * 70
        d.line([(x, 0), (x, h)], fill=(255, 236, 210, int(hl)) if hl > dk else (20, 8, 2, int(dk)))
    return Image.alpha_composite(im, sh)


def burned(text_, size, angle):
    """Text burned into the wood (a laser mark): dark, a faint light lip under it."""
    f = font(FONT_SEMI, size * 2)
    l, t, r, b = f.getbbox(text_)
    gap = int(size * 0.5)
    wdt = r - l + gap * (len(text_) - 1)
    lyr = Image.new("RGBA", (wdt + 12, b - t + 14), (0, 0, 0, 0))
    d = ImageDraw.Draw(lyr)
    x = 6
    for ch in text_:
        d.text((x - l, 8 - t), ch, font=f, fill=(255, 226, 190, 46))     # the lip
        d.text((x - l, 6 - t), ch, font=f, fill=(44, 18, 6, 170))        # the burn
        x += f.getbbox(ch)[2] - f.getbbox(ch)[0] + gap
    lyr = lyr.rotate(angle, resample=Image.BICUBIC, expand=True)
    return lyr.resize((max(1, lyr.width // 2), max(1, lyr.height // 2)), Image.LANCZOS)


def cheeks():
    """Both cheeks, their shadow on the panel and the burned marks, as one layer over a page."""
    if not _CHEEKS:
        im = Image.new("RGBA", (W, HT), (0, 0, 0, 0))
        sh = Image.new("RGBA", (W, HT), (0, 0, 0, 0))
        d = ImageDraw.Draw(sh)
        d.rectangle([CHEEK - 4, 0, CHEEK + 5, HT], fill=(0, 0, 16, 150))
        d.rectangle([W - CHEEK - 5, 0, W - CHEEK + 4, HT], fill=(0, 0, 16, 150))
        im = Image.alpha_composite(im, sh.filter(ImageFilter.GaussianBlur(4)))
        im.alpha_composite(wood_cheek(CHEEK, HT, 11, False), (0, 0))
        im.alpha_composite(wood_cheek(CHEEK, HT, 23, True), (W - CHEEK, 0))
        left = burned("REVOLVER", 11, 90)
        im.alpha_composite(left, ((CHEEK - left.width) // 2 - 2, HT - 34 - left.height))
        right = burned("GREASYCRATEZ", 11, -90)
        im.alpha_composite(right, (W - CHEEK + (CHEEK - right.width) // 2 + 2, 34))
        _CHEEKS.append(im)
    return _CHEEKS[0]


def draw_arrow(im, pts, node=True, head=True):
    g = Image.new("RGBA", (W * 2, HT * 2), (0, 0, 0, 0))
    d = ImageDraw.Draw(g)
    q = [(x * 2, y * 2) for x, y in pts]
    d.line(q, fill=rgba(ARROW, 255), width=5, joint="curve")
    if node:
        x, y = q[0]
        d.ellipse([x - 9, y - 9, x + 9, y + 9], fill=rgba(ARROW), outline=(120, 60, 0, 255), width=2)
    if head:
        (xa, ya), (xb, yb) = q[-2], q[-1]
        ang = math.atan2(yb - ya, xb - xa)
        tip = (xb + math.cos(ang) * 10, yb + math.sin(ang) * 10)
        l_ = (xb + math.cos(ang + 2.5) * 20, yb + math.sin(ang + 2.5) * 20)
        r_ = (xb + math.cos(ang - 2.5) * 20, yb + math.sin(ang - 2.5) * 20)
        d.polygon([tip, l_, r_], fill=rgba(ARROW, 255))
    im.alpha_composite(g.resize((W, HT), Image.LANCZOS))


def draw_adsr(im, x, y, w, h):
    g = Image.new("RGBA", ((w + 8) * SS, (h + 8) * SS), (0, 0, 0, 0))
    base, top = y + h - 6, y + 6
    pts = [(x, base), (x + w * 0.16, top), (x + w * 0.36, y + h * 0.5), (x + w * 0.74, y + h * 0.5), (x + w, base)]
    ImageDraw.Draw(g).line([((px_ - x + 4) * SS, (py_ - y + 4) * SS) for px_, py_ in pts], fill=rgba(WHITE, 110), width=2 * SS, joint="curve")
    im.alpha_composite(g.resize((w + 8, h + 8), Image.LANCZOS), (x - 4, y - 4))


def draw_bg(L):
    im = panel_base()
    for op in L.d:
        if op[0] == "section":
            section_img(im, op[1], op[2], op[3], op[4], op[5])
    for op in L.d:
        k = op[0]
        if k == "title":
            label(im, (op[1], op[2]), op[3], 13, WHITE, "lm", 0.4)
        elif k == "text":
            label(im, (op[1], op[2]), op[3], op[4], op[5], op[6], op[7])
        elif k == "note":
            d = ImageDraw.Draw(im, "RGBA")
            for i, s in enumerate(op[3]):
                plain(d, (op[1], op[2] + i * (op[4] + 6)), s, op[4], rgba(op[5]))
        elif k == "arrow":
            draw_arrow(im, op[1], op[2], op[3])
        elif k == "rule":
            ImageDraw.Draw(im, "RGBA").line([(op[1], op[3]), (op[2], op[3])], fill=(255, 255, 255, 150), width=1)
        elif k == "logo":
            draw_logo(im, op[1], op[2])
        elif k == "adsr":
            draw_adsr(im, op[1], op[2], op[3], op[4])
    for wd in L.w:
        k = wd["kind"]
        if k == "knob":
            s, cx, cy = wd["size"], wd["cx"], wd["cy"]
            if not wd["enc"]:
                draw_ticks(im, cx, cy, s, bipolar(wd["param"]))
            label(im, (cx, cy + s // 2 + 13), wd["label"], 14)
            if wd["value"]:
                draw_pill(im, cx, cy + s // 2 + 34)
        elif k == "led":
            iw, ih = LED
            if wd.get("lpos") == "left":
                label(im, (wd["cx"] - iw // 2 + 14, wd["y"] + ih // 2), wd["label"], 13, WHITE, "rm")
            else:
                label(im, (wd["cx"], wd["y"] + ih + 6), wd["label"], 13)
        elif k == "menu":
            label(im, (wd["cx"], wd["y"] - 12), wd["label"], 13, WHITE)
            im.alpha_composite(ASSET_CACHE["menu_%d.png" % wd["w"]], (wd["cx"] - wd["w"] // 2, wd["y"]))
        elif k == "lcd":
            draw_lcd(im, wd["x"], wd["y"], wd["w"], wd["h"])
        elif k == "status":
            x, y, w, h = bounds(wd)
            ImageDraw.Draw(im, "RGBA").rounded_rectangle([x, y, x + w, y + h], radius=7, fill=rgba(LCD_BG), outline=(4, 8, 40, 255), width=2)
    im.alpha_composite(cheeks())
    return im.convert("RGB")


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def tlabel(kind, colour, height, just="horizontallyCentred verticallyCentred", txt=None):
    pairs = [("version", 1),
             ("textStyle", obj(("version", 1),
                               ("font", obj(("version", 1), ("name", FONT_NAME), ("style", "SemiBold"), ("height", float(height)))),
                               ("colour", colour), ("justification", just), ("case", "Original"))),
             ("type", kind), ("handleName", "Data")]
    if txt is not None:
        pairs.append(("text", txt))
    return Obj(pairs)


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", "ccffffff"),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def cell_def(qlink, enc, value=True):
    w, h, strip, frames, sx = CW, CELL_H, "knob_enc.png" if enc else "knob_pot.png", 128, (CW - K) // 2
    vy = K + 23
    acts = []
    if qlink:
        acts.append(action("Mouse Down", "Q-Link", "Data", ""))
    acts += [action("Double Click", "Show Overlay", "Data", "knob overlay"),
             action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]
    children = [focus_child(w, h), entry("strip", "Knob", knob_filmstrip_data(strip, frames), "%d 0 %d %d" % (sx, K, K), "No", "Show", "Always")]
    if value:
        children.append(entry("value", "Label", tlabel("Value", argb(VALUE), 18.0), "0 %d %d 22" % (vy, w), "No", "Show", "Always"))
    return component_definition(acts, children, "00000000")


def btn_name(text_):
    return re.sub(r"[^a-z0-9]+", "_", text_.lower()).strip("_")


def build(pages_w, out_dir):
    defs = []
    for q in (True, False):
        for enc in (False, True):
            for val in (True, False):
                defs.append(("knob_%s_%s%s" % ("q" if q else "t", "e" if enc else "p", "" if val else "_n"), cell_def(q, enc, val)))
    bgc = "ff1c1e6e"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    bdefs, bchildren, _ = bent_board.tui_page(bent_spec.SPEC, H)
    defs += list(bdefs.items())

    def children(L):
        if L.pg["lay"] == "bent":
            return bchildren
        ch = []
        for i, wd in enumerate(L.w):
            k = wd["kind"]
            remap = [("Data", H(wd["param"]))]
            nm = "%s %d" % (wd["param"], i)
            b = "%d %d %d %d" % bounds(wd)
            if k == "knob":
                cname = "knob_%s_%s%s" % ("q" if wd["qlink"] else "t", "e" if wd["enc"] else "p", "" if wd["value"] else "_n")
                ch.append(entry(nm, cname, obj(("version", 1), ("handleName", "Data")), b, "Yes", "Hide", "Always", remap=remap))
            elif k == "menu":
                # the current choice as text, under a see-through key that opens the pick-list of this menu
                bx, by, bw, bh = bounds(wd)
                ch.append(entry(nm, "Label", tlabel("Value", argb(LCD_TEXT), 19.0), "%d %d %d %d" % (bx + 6, by, bw - 28, bh),
                                "No", "Show", "Always", remap=remap))
                ch.append(entry(nm + " open", "Button", button_data("hit_%d.png" % bw, "hit_%d.png" % bw, spec.MENUS.index(wd["param"]) + 1, NLIST),
                                b, "No", "Hide", "Always", remap=[("Data", H("uiopen"))]))
            elif k == "led":
                ch.append(entry(nm, "Button", button_data("led_on.png", "led_off.png", wd["idx"], wd["n"]), b, "No", "Hide", "Always", remap=remap))
            elif k == "push":
                ch.append(entry(nm, "Button", button_data("push_on.png", "push_off.png", 1, 1), b, "No", "Hide", "Always", remap=remap))
            elif k == "lcd":
                ch.append(entry(nm, "Label", tlabel("Value", argb(LCD_TEXT), float(wd["size"]), "left verticallyCentred"),
                                "%d %d %d %d" % (wd["x"] + 24, wd["y"], wd["w"] - 36, wd["h"]), "No", "Show", "Always", remap=remap))
            elif k == "status":
                ch.append(entry(nm, "Label", tlabel("Value", argb(LCD_TEXT), float(wd["size"]), "left verticallyCentred"),
                                "%d %d %d %d" % (wd["x"] + 16, wd["y"], wd["w"] - 24, wd["h"]), "No", "Show", "Always", remap=remap))
        # the pick-lists of this page, last = on top of everything; each shows only while Open List names it
        for pid in page_menus(L):
            k_open = spec.MENUS.index(pid) + 1
            vis = ["IndexedEnabling/%d/%d/%s" % (k_open, NLIST, H("uiopen"))]
            g = list_geom(pid)
            n = len(spec.PARAMS[P[pid]]["choices"])
            ropen = [("Data", H("uiopen"))]
            ch.append(entry("list %s dim" % pid, "Button", button_data("list_dim.png", "list_dim.png", 0, NLIST), "0 0 %d %d" % (W, HT),
                            "No", "Hide", "Always", remap=ropen, invalidating=vis))
            ch.append(entry("list %s panel" % pid, "Button", button_data("list_%s.png" % pid, "list_%s.png" % pid, k_open, NLIST),
                            "%d %d %d %d" % (g["px"], g["py"], g["pw"], g["ph"]), "No", "Hide", "Always", remap=ropen, invalidating=vis))
            for j, (cx_, cy_) in enumerate(g["cells"]):
                ch.append(entry("list %s %d" % (pid, j), "Button", button_data("opt_on_%d.png" % g["cw"], "opt_off_%d.png" % g["cw"], j, n),
                                "%d %d %d %d" % (cx_, cy_, g["cw"], LIST_CH), "No", "Hide", "Always",
                                remap=[("Data", H(pid))], invalidating=vis))
            ch.append(entry("list %s close" % pid, "Button", button_data("list_close.png", "list_close.png", 0, NLIST),
                            "%d %d %d %d" % (g["close"][0], g["close"][1], CLOSE[0], CLOSE[1]), "No", "Hide", "Always", remap=ropen, invalidating=vis))
        return ch

    keys = []
    for pg, _, _, _ in pages_w:
        if pg["key"] not in keys:
            keys.append(pg["key"])
    tabs, qmaps = [], []
    sub = {k: 0 for k in keys}
    for pg, L, rects, _ in pages_w:
        fk = keys.index(pg["key"])
        si = sub[pg["key"]]
        sub[pg["key"]] += 1
        bg = "bg_%s.png" % btn_name(pg["tab"])
        tabs.append(obj(("version", 1), ("tabName", pg["tab"]), ("fnKeyIndex", fk), ("fnKeySubIndex", si),
                        ("componentDefinition", component_definition([], children(L), "ff34327a", bg_image=bg)),
                        ("qlinkBoundsData", rects)))
        m = {}
        for g, (_, ids) in enumerate(pg["groups"]):
            for k, pid in enumerate(ids):
                q = 13 + g - 4 * k if pg["dir"] == "Column" else 13 + k - 4 * g
                m[q] = P[pid]
        qmaps.append(obj(("Tab", fk + 1), ("SubTab", si + 1),
                         ("Bank Direction", "Column" if pg["dir"] == "Column" else "RowTopDown"),
                         ("Q-Links", Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17)))))
    reps = []
    for p in spec.PARAMS:
        if p["kind"] in ("choice", "bool"):
            reps.append(obj(("key", H(p["id"])), ("value", list(p["choices"]))))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", reps),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    tui = obj(("pageData", page))
    prog = Obj(("Q-Link %d" % (i + 1), P[pid]) for i, pid in enumerate(spec.PROGRAM_QLINKS))
    ql = obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
             ("Screen Mode Q-Links", obj(("version", 4), ("map", qmaps))),
             ("Program Mode Q-Links", prog))
    with open(os.path.join(out_dir, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(os.path.join(out_dir, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(ql) + "\n")
    return len(tabs), keys


# ------------------------------------------------------------------------------------------------------------------
# previews (default values, as the MPC shows a page)
# ------------------------------------------------------------------------------------------------------------------
NOTE = spec.NOTE


def demo_text(pid):
    p = spec.PARAMS[P[pid]]
    v = p["default"]
    d = p["disp"]
    if pid == "prog":
        return "B001 Init Revolver"
    if pid == "romfile":
        return "VS firmware.zip"
    if pid == "romstat":
        return "VS waves, 16 programs"
    if p["kind"] in ("choice", "bool"):
        return p["choices"][v]
    if d == "bip":
        return "0" if v == 99 else "%+d" % (v - 99)
    if d == "fine":
        return "0" if v == 50 else "%+d" % (v - 50)
    if d == "note":
        return "%s %d" % (NOTE[v % 12], v // 12 - 2)
    if d == "fbnote":
        return "%s %d" % (NOTE[(v + 24) % 12], (v + 24) // 12 - 2)
    if d == "ashape":
        return ["Saw", "Tri", "Saw/Tri"][v] if v < 3 else "Pulse %d" % (v - 3)
    if d == "wave":
        return "%d  VS %d" % (v + 1, v + 32)
    if d == "omorph":
        return "Both" if v == 100 else ("Analog %d" % (100 - v) if v < 100 else "Digital %d" % (v - 100))
    if d == "xpose":
        return "Key Off" if v == 0 else ("0" if v == 37 else "%+d" % (v - 37))
    if d == "glide":
        return "Off" if v == 0 else str(v)
    if d == "dtime":
        if v <= 22:
            sec = v / 22.0 / 2093.005
        elif v <= 94:
            sec = 2 ** ((v - 22) / 12.0) / 2093.005
        else:
            sec = 0.0305782 * 32.70 ** ((v - 94) / 56.0)
        return "%d  %.0f ms" % (v, sec * 1000) if sec >= 0.01 else "%d  %.1f ms" % (v, sec * 1000)
    if d == "lfreq":
        hz = 0.033333 * 245.27 ** (v / 90.0) if v <= 90 else 8.1758 * 2 ** ((v - 90) / 12.0)
        return "%d  %.2f Hz" % (v, hz) if hz < 1 else "%d  %.1f Hz" % (v, hz)
    return str(v)


def norm(pid):
    p = spec.PARAMS[P[pid]]
    return (p["default"] - p["lo"]) / float(max(1, p["hi"] - p["lo"]))


def preview(bg, L, assets, qrect):
    im = bg.convert("RGBA")
    d = ImageDraw.Draw(im, "RGBA")
    tw = font(FONT_SEMI, 17)
    for wd in L.w:
        k = wd["kind"]
        x, y, w, h = bounds(wd)
        if k == "knob":
            st = assets["knob_enc.png" if wd["enc"] else "knob_pot.png"]
            fi = int(round(norm(wd["param"]) * 127))
            im.alpha_composite(st.crop((0, fi * K, K, (fi + 1) * K)), (wd["cx"] - K // 2, y))
            if wd["value"]:
                d.text((wd["cx"], y + K + 34), demo_text(wd["param"]), font=tw, fill=rgba(VALUE), anchor="mm")
        elif k == "menu":
            d.text((wd["cx"] - 8, y + h // 2), demo_text(wd["param"]), font=tw, fill=rgba(LCD_TEXT), anchor="mm")
        elif k == "led":
            on = spec.PARAMS[P[wd["param"]]]["default"] == wd["idx"]
            im.alpha_composite(assets["led_on.png" if on else "led_off.png"], (x, y))
        elif k == "push":
            im.alpha_composite(assets["push_off.png"], (x, y))
        elif k in ("lcd", "status"):
            d.text((x + (24 if k == "lcd" else 16), y + h // 2), demo_text(wd["param"]), font=font(FONT_SEMI, int(wd["size"] * 0.9)),
                   fill=rgba(LCD_TEXT), anchor="lm")
    if qrect:
        x, y, w, h = map(int, qrect.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im.convert("RGB")


def check_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    want = [p["name"] for p in spec.PARAMS]
    if names != want:
        for i, (a, b) in enumerate(zip(names, want)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(want)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    spec.check()
    check_params(a.params)
    laid = [(pg,) + page_layout(pg) for pg in spec.PAGES]
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)
        ASSET_CACHE[name] = im

    save("knob_pot.png", knob_strip(K, False))
    save("knob_enc.png", knob_strip(K, True))
    save("led_on.png", led_img(True))
    save("led_off.png", led_img(False))
    save("push_on.png", push_img("Import", True, WD(250), 62))
    save("push_off.png", push_img("Import", False, WD(250), 62))
    for _, L, _ in laid:
        for wd in L.w:
            if wd["kind"] == "menu" and "menu_%d.png" % wd["w"] not in assets:
                save("menu_%d.png" % wd["w"], menu_box(wd["w"], wd["h"]))
                save("hit_%d.png" % wd["w"], Image.new("RGBA", (wd["w"], wd["h"]), (0, 0, 0, 0)))
            if wd["kind"] == "menu":
                assert wd["param"] in spec.MENUS, "%s: the menu %s has no pick-list (spec.MENUS)" % (L.pg["tab"], wd["param"])
    save("list_dim.png", Image.new("RGBA", (W, HT), DIM_LAYER))
    save("list_close.png", push_img(CLOSE_TEXT, False, CLOSE[0], CLOSE[1]))
    for pid in spec.MENUS:
        g = list_geom(pid)
        save("list_%s.png" % pid, list_panel(pid))
        if "opt_on_%d.png" % g["cw"] not in assets:
            save("opt_on_%d.png" % g["cw"], opt_img(g["cw"], True))
            save("opt_off_%d.png" % g["cw"], opt_img(g["cw"], False))
    bassets = bent_board.make_assets(bent_spec.SPEC)        # the BENT board's knob, ROM keys and BEND toggle
    for name, im in bassets.items():
        save(name, im)
    pages_w = []
    for pg, L, rects in laid:
        bg = bent_board.render_page(bent_spec.SPEC) if pg["lay"] == "bent" else draw_bg(L)
        bg.save(os.path.join(a.out, "bg_%s.png" % btn_name(pg["tab"])), optimize=True)
        pages_w.append((pg, L, rects, bg))
    ntabs, keys = build(pages_w, a.out)
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for f in os.listdir(a.preview):
            if f.startswith("Revolver - "):
                os.remove(os.path.join(a.preview, f))
        shown = set()
        for pg, L, rects, bg in pages_w:
            if pg["lay"] == "bent":
                pv = bent_board.page_with_widgets(bg, bent_spec.SPEC, bassets, bent_spec.DEMO).convert("RGB")
            else:
                pv = preview(bg, L, assets, rects[0] if rects else None)
            pv.save(os.path.join(a.preview, "Revolver - %s %s.png" % (pg["key"], pg["tab"].replace("/", "-"))))
            for pid in page_menus(L):                        # every pick-list once, open over the page it belongs to
                if pid in shown:
                    continue
                shown.add(pid)
                g = list_geom(pid)
                im = pv.convert("RGBA")
                im.alpha_composite(assets["list_dim.png"])
                im.alpha_composite(assets["list_%s.png" % pid], (g["px"], g["py"]))
                im.alpha_composite(assets["opt_on_%d.png" % g["cw"]], g["cells"][spec.PARAMS[P[pid]]["default"]])
                im.alpha_composite(assets["list_close.png"], g["close"])
                im.convert("RGB").save(os.path.join(a.preview, "Revolver - list %s.png" % pid))
        assert shown == set(spec.MENUS), "pick-lists on no page: %s" % sorted(set(spec.MENUS) - shown)
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d tabs on %d function keys (%s), %d files, %.1f KB" % (ntabs, len(keys), ", ".join(keys),
                                                                             len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
