#!/usr/bin/env python3
"""Revolver: the single source of truth for parameters, program decoding and the screen layout.

Revolver is a four-voice analog/digital hybrid after the Dave Smith Instruments Poly Evolver Keyboard (2005). Every
program parameter holds the value the original stores in its 128-byte program (Poly Evolver Keyboard manual 1.4,
"Program Parameter Data", pp. 66-74), and the 4 x 16 sequencer steps hold the 64 sequence bytes, so an Evolver or
Poly Evolver program dump (.syx) loads 1:1.

'src' says where a value comes from in the 192-byte program record (128 parameter bytes + 64 sequence bytes):
  ("E", n)       parameter byte n, value as stored
  ("LA", n)      LFO amount: byte n is 0..200 where 101..200 = amount 1..100 with key sync on -> the amount part
  ("LK", n)      ... and the key-sync part (0/1)
  ("LO", n)      HPF / distortion byte 0..199: 0..99 on the output, 100..199 = same level on the input -> level
  ("HI", n)      ... and the input/output (pre/post) part (0/1)
  ("KG", n)      key mode byte 0..23 = priority + 6 * group -> group (Poly, Mono, Unison 1, Unison 2)
  ("KP", n)      ... and the priority (0..5)
  ("S", n)       sequence byte n (0..63: sequence 1 steps 0..15, sequence 2 steps 16..31, ...)
  None           a plugin-only parameter (not part of a program)
The display kinds ('disp') are formatted by the plugin (src/Revolver.cpp).

Parameter order is FROZEN once anyone has projects: append only.
"""

NOTE = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

DEST = ["Off", "Osc 1 Freq", "Osc 2 Freq", "Osc 3 Freq", "Osc 4 Freq", "Osc All Freq", "Osc 1 Level", "Osc 2 Level",
        "Osc 3 Level", "Osc 4 Level", "Osc All Level", "Noise Level", "Ext In Level", "Osc 1 PW", "Osc 2 PW",
        "Osc All PW", "FM 4>3", "FM 3>4", "Ring 4>3", "Ring 3>4", "Lowpass Freq", "LP Split", "Resonance",
        "Highpass Freq", "VCA Level", "Output Pan", "Fdbk Freq", "Fdbk Level", "Delay 1 Time", "Delay 2 Time",
        "Delay 3 Time", "Delay All Time", "Delay 1 Amt", "Delay 2 Amt", "Delay 3 Amt", "Delay All Amt", "Delay Fdbk 1",
        "Delay Fdbk 2", "LFO 1 Freq", "LFO 2 Freq", "LFO 3 Freq", "LFO 4 Freq", "LFO All Freq", "LFO 1 Amt",
        "LFO 2 Amt", "LFO 3 Amt", "LFO 4 Amt", "LFO All Amt", "Filt Env Amt", "Amp Env Amt", "Env 3 Amt",
        "Env All Amt", "Filt Env Att", "Amp Env Att", "Env 3 Att", "Env All Att", "Filt Env Dec", "Amp Env Dec",
        "Env 3 Dec", "Env All Dec", "Filt Env Rel", "Amp Env Rel", "Env 3 Rel", "Env All Rel", "Left LP Freq",
        "Right LP Freq", "Left LP Reso", "Right LP Reso", "Distortion"]
# Revolver's own destinations (0.3.0), after the original's: 69.. in the ordinary lists, 76.. in the sequencer's
# (whose 69-75 are the original's sequencer-only ones), so original programs keep their numbers.
EXT_DEST = ["Wave Morph 3", "Wave Morph 4", "Wave Morph All", "Osc Morph"]
SEQ_DEST = DEST + ["Seq Clock", "MIDI Note", "MIDI Velocity", "MIDI Mod Whl", "MIDI Pressure", "MIDI Breath",
                   "MIDI Foot"] + EXT_DEST
DEST_ORIG = list(DEST)
DEST = DEST + EXT_DEST
SOURCES = ["Off", "Sequence 1", "Sequence 2", "Sequence 3", "Sequence 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4",
           "Filter Env", "Amp Env", "Envelope 3", "Ext In Peak", "Ext In EnvFol", "Pitch Bend", "Mod Wheel",
           "Pressure", "Breath", "Foot", "Velocity", "Key Number", "Expression", "Noise", "Osc 3", "Osc 4"]
CLOCK_DIV = ["Half", "Quarter", "Eighth", "8th Half Sw", "8th Swing", "8th Trip", "16th", "16th Half Sw",
             "16th Swing", "16th Trip", "32nd", "32nd Trip", "64th Trip"]
CLOCK_MULT = [0.5, 1, 2, 2, 2, 3, 4, 4, 4, 6, 8, 12, 24]       # steps per quarter note
CLOCK_SWING = [0, 0, 0, 1, 2, 0, 0, 1, 2, 0, 0, 0, 0]          # 1 = half swing, 2 = full swing
TRIGGERS = ["Seq or Key", "Seq Only", "Key Only", "Key Rst Seq", "Key Gates Seq", "Key Gate+Rst", "Ext In Gate",
            "Ext In Rst Seq", "Ext Gates Seq", "Ext Gate+Rst", "Key Seq Once", "Key Seq Once R", "Ext Steps Seq",
            "Key Steps Seq"]
PANS = ["L....R st 1", ".L..R. st 2", "..LR.. st 3", "Mono", "..RL.. rev 1", ".R..L. rev 2", "R....L rev 3"]
LFO_SHAPES = ["Triangle", "Rev Saw", "Sawtooth", "Square", "Random"]
INPUT_MODES = ["Stereo", "Mono Left", "Mono Right", "L Ctl R Audio"]
KEY_GROUPS = ["Poly", "Mono", "Unison 1", "Unison 2"]
KEY_PRIOS = ["Low Note", "Low Retrig", "High Note", "High Retrig", "Last Note", "Last Retrig"]
SHAPE_SEQ = ["Off", "Seq 1", "Seq 2", "Seq 3", "Seq 4"]
LFO_SYNC = ["32 Steps", "16 Steps", "8 Steps", "4 Steps", "2 Steps", "1 Step", "2/Step", "4/Step", "8/Step",
            "16/Step"]
LFO_SYNC_CYCLES_PER_STEP = [1 / 32, 1 / 16, 1 / 8, 1 / 4, 1 / 2, 1, 2, 4, 8, 16]
DLY_SYNC = ["32 Steps", "16 Steps", "8 Steps", "4 Steps", "2 Steps", "1 Step", "1/2 Step", "1/4 Step", "1/8 Step",
            "1/16 Step", "6 Steps", "3 Steps", "1.5 Steps", "2/3 Step", "1/3 Step", "1/6 Step"]
DLY_SYNC_STEPS = [32, 16, 8, 4, 2, 1, 1 / 2, 1 / 4, 1 / 8, 1 / 16, 6, 3, 1.5, 2 / 3, 1 / 3, 1 / 6]
BANKS = ["Built-in", "Bank 1", "Bank 2", "Bank 3", "Bank 4"]
SEQ_CLOCK = ["Program BPM", "MPC Tempo", "MPC Play"]

PARAMS = []


def _add(pid, name, kind, lo, hi, default, choices=None, disp="n", src=None, plugin=False, automatable=True):
    PARAMS.append(dict(id=pid, name=name, kind=kind, lo=lo, hi=hi, default=default, choices=choices, disp=disp,
                       src=src, plugin=plugin, automatable=automatable))


def N(pid, name, lo, hi, default, src, disp="n", **kw):
    _add(pid, name, "int", lo, hi, default, disp=disp, src=src, **kw)


def BI(pid, name, src, default=99):           # stored 0..198, shown -99..+99
    _add(pid, name, "int", 0, 198, default, disp="bip", src=src)


def CH(pid, name, choices, src, default=0, **kw):
    _add(pid, name, "choice", 0, len(choices) - 1, default, choices=list(choices), disp="c", src=src, **kw)


def SW(pid, name, src, default=0, labels=("Off", "On"), **kw):
    _add(pid, name, "bool", 0, 1, default, choices=list(labels), disp="c", src=src, **kw)


# ---------------------------------------------------------------------------------------------------------------
# 0..: plugin parameters (parameter 0 must be harmless: the host nudges it on every load)
# ---------------------------------------------------------------------------------------------------------------
N("volume", "Volume", 0, 100, 80, None, plugin=True)
CH("bank", "Bank", BANKS, None, 0, plugin=True)
N("prog", "Program", 0, 127, 0, None, disp="prog", plugin=True)
N("romfile", "File", 0, 15, 0, None, disp="file", plugin=True)
SW("import", "Import", None, 0, plugin=True)
N("romstat", "Status", 0, 15, 0, None, disp="status", plugin=True, automatable=False)
N("voices", "Polyphony", 1, 8, 4, None, plugin=True)
SW("seqrun", "Seq Start/Stop", None, 0, labels=("Stopped", "Running"), plugin=True)
SW("seqreset", "Seq Reset", None, 0, plugin=True)
CH("seqclock", "Seq Clock", SEQ_CLOCK, None, 1, plugin=True)
SW("progdn", "Prog -", None, 0, plugin=True)
SW("progup", "Prog +", None, 0, plugin=True)
SW("bankdn", "Bank -", None, 0, plugin=True)
SW("bankup", "Bank +", None, 0, plugin=True)

# ---------------------------------------------------------------------------------------------------------------
# Program parameters 0..127 (manual pp. 66-71), in the original's order
# ---------------------------------------------------------------------------------------------------------------
for n, b in ((1, 0), (2, 4)):                                   # analog oscillators (1 = left, 2 = right)
    N("o%dfreq" % n, "Osc %d Freq" % n, 0, 120, 24, ("E", b), disp="note")
    N("o%dfine" % n, "Osc %d Fine" % n, 0, 100, 50, ("E", b + 1), disp="fine")
    N("o%dshape" % n, "Osc %d Shape" % n, 0, 102, 0, ("E", b + 2), disp="ashape")
    N("o%dlevel" % n, "Osc %d Level" % n, 0, 100, 50, ("E", b + 3))
for n, b in ((3, 8), (4, 12)):                                  # digital oscillators (3 = left, 4 = right)
    N("o%dfreq" % n, "Osc %d Freq" % n, 0, 120, 24, ("E", b), disp="note")
    N("o%dfine" % n, "Osc %d Fine" % n, 0, 100, 50, ("E", b + 1), disp="fine")
    N("o%dshape" % n, "Osc %d Wave" % n, 0, 127, 0, ("E", b + 2), disp="wave")
    N("o%dlevel" % n, "Osc %d Level" % n, 0, 100, 0, ("E", b + 3))
N("lpfreq", "LP Frequency", 0, 164, 100, ("E", 16))
BI("lpenv", "LP Env Amount", ("E", 17), 129)
N("lpa", "LP Attack", 0, 110, 0, ("E", 18))
N("lpd", "LP Decay", 0, 110, 55, ("E", 19))
N("lps", "LP Sustain", 0, 100, 30, ("E", 20))
N("lpr", "LP Release", 0, 110, 40, ("E", 21))
N("lpres", "LP Resonance", 0, 100, 10, ("E", 22))
N("lpkey", "LP Key Amount", 0, 100, 0, ("E", 23))
N("vcalvl", "VCA Level", 0, 100, 0, ("E", 24))
N("vcaenv", "VCA Env Amount", 0, 100, 100, ("E", 25))
N("vcaa", "VCA Attack", 0, 110, 0, ("E", 26))
N("vcad", "VCA Decay", 0, 110, 0, ("E", 27))
N("vcas", "VCA Sustain", 0, 100, 100, ("E", 28))
N("vcar", "VCA Release", 0, 110, 40, ("E", 29))
CH("pan", "Output Pan", PANS, ("E", 30), 0)
N("progvol", "Program Volume", 0, 100, 80, ("E", 31))
N("fbfreq", "Fdbk Freq", 0, 48, 24, ("E", 32), disp="fbnote")
N("fblevel", "Fdbk Level", 0, 100, 0, ("E", 33))
SW("grunge", "Grunge", ("E", 34), 0)
N("d1time", "Delay 1 Time", 0, 166, 80, ("E", 35), disp="dtime")
N("d1amt", "Delay 1 Amount", 0, 100, 0, ("E", 36))
N("dfb1", "Delay Fdbk 1", 0, 100, 0, ("E", 37))
N("dfb2", "Delay Fdbk 2", 0, 100, 0, ("E", 38))
N("hack", "Output Hack", 0, 14, 0, ("E", 39))
for n, b in ((1, 40), (2, 44)):
    N("l%dfreq" % n, "LFO %d Freq" % n, 0, 160, 70, ("E", b), disp="lfreq")
    CH("l%dshape" % n, "LFO %d Shape" % n, LFO_SHAPES, ("E", b + 1), 0)
    N("l%damt" % n, "LFO %d Amount" % n, 0, 100, 0, ("LA", b + 2))
    CH("l%ddest" % n, "LFO %d Dest" % n, DEST, ("E", b + 3), 0)
BI("e3amt", "Env 3 Amount", ("E", 48))
CH("e3dest", "Env 3 Dest", DEST, ("E", 49), 0)
N("e3a", "Env 3 Attack", 0, 110, 0, ("E", 50))
N("e3d", "Env 3 Decay", 0, 110, 50, ("E", 51))
N("e3s", "Env 3 Sustain", 0, 100, 0, ("E", 52))
N("e3r", "Env 3 Release", 0, 110, 30, ("E", 53))
CH("trigger", "Trigger Select", TRIGGERS, ("E", 54), 0)
N("xpose", "Key Off/Xpose", 0, 73, 13, ("E", 55), disp="xpose")
for s in range(4):
    CH("s%ddest" % (s + 1), "Seq %d Dest" % (s + 1), SEQ_DEST, ("E", 56 + s), 0)
N("noise", "Noise Level", 0, 100, 0, ("E", 60))
N("extin", "Ext In Level", 0, 100, 0, ("E", 61))
CH("inmode", "Input Mode", INPUT_MODES, ("E", 62), 0)
N("inhack", "Input Hack", 0, 14, 0, ("E", 63))
N("o1glide", "Osc 1 Glide", 0, 200, 0, ("E", 64), disp="glide")
SW("sync", "Sync 2>1", ("E", 65), 0)
N("bpm", "Program Tempo", 30, 250, 120, ("E", 66))
CH("clkdiv", "Clock Divide", CLOCK_DIV, ("E", 67), 6)
N("o2glide", "Osc 2 Glide", 0, 200, 0, ("E", 68), disp="glide")
N("slop", "Osc Slop", 0, 5, 0, ("E", 69))
N("bend", "Pitch Bend Range", 0, 12, 2, ("E", 70))
CH("keygrp", "Key Mode", KEY_GROUPS, ("KG", 71), 0)
CH("keyprio", "Key Priority", KEY_PRIOS, ("KP", 71), 4)
N("o3glide", "Osc 3 Glide", 0, 200, 0, ("E", 72), disp="glide")
N("fm43", "FM 4>3", 0, 100, 0, ("E", 73))
CH("o3seq", "Osc 3 Shape Seq", SHAPE_SEQ, ("E", 74), 0)
N("rm43", "Ring Mod 4>3", 0, 100, 0, ("E", 75))
N("o4glide", "Osc 4 Glide", 0, 200, 0, ("E", 76), disp="glide")
N("fm34", "FM 3>4", 0, 100, 0, ("E", 77))
CH("o4seq", "Osc 4 Shape Seq", SHAPE_SEQ, ("E", 78), 0)
N("rm34", "Ring Mod 3>4", 0, 100, 0, ("E", 79))
SW("poles", "LP 2/4 Pole", ("E", 80), 1, labels=("2 Pole", "4 Pole"))
N("lpvel", "LP Velocity", 0, 100, 0, ("E", 81))
N("lpamod", "LP Audio Mod", 0, 100, 0, ("E", 82))
N("lpsplit", "LP L/R Split", 0, 100, 0, ("E", 83))
N("hpf", "HP Frequency", 0, 99, 0, ("LO", 84))
SW("hppre", "HP Pre/Post", ("HI", 84), 0, labels=("Post", "Pre"))
for m, (bs, ba, bd) in enumerate(((85, 86, 87), (90, 91, 92), (93, 94, 95), (96, 97, 98))):
    CH("m%dsrc" % (m + 1), "Mod %d Source" % (m + 1), SOURCES, ("E", bs), 0)
    BI("m%damt" % (m + 1), "Mod %d Amount" % (m + 1), ("E", ba))
    CH("m%ddest" % (m + 1), "Mod %d Dest" % (m + 1), DEST, ("E", bd), 0)
SW("envshape", "Env Shape", ("E", 88), 0, labels=("Exponential", "Linear"))
N("vcavel", "VCA Velocity", 0, 100, 0, ("E", 89))
N("d2time", "Delay 2 Time", 0, 166, 100, ("E", 99), disp="dtime")
N("d2amt", "Delay 2 Amount", 0, 100, 0, ("E", 100))
N("d3time", "Delay 3 Time", 0, 166, 120, ("E", 101), disp="dtime")
N("d3amt", "Delay 3 Amount", 0, 100, 0, ("E", 102))
N("dist", "Distortion", 0, 99, 0, ("LO", 103))
SW("distpre", "Dist Pre/Post", ("HI", 103), 0, labels=("Post", "Pre"))
for n, b in ((3, 104), (4, 108)):
    N("l%dfreq" % n, "LFO %d Freq" % n, 0, 160, 70, ("E", b), disp="lfreq")
    CH("l%dshape" % n, "LFO %d Shape" % n, LFO_SHAPES, ("E", b + 1), 0)
    N("l%damt" % n, "LFO %d Amount" % n, 0, 100, 0, ("LA", b + 2))
    CH("l%ddest" % n, "LFO %d Dest" % n, DEST, ("E", b + 3), 0)
N("e3delay", "Env 3 Delay", 0, 100, 0, ("E", 112))
N("e3vel", "Env 3 Velocity", 0, 100, 0, ("E", 113))
for fid, fname, b in (("peak", "Ext Peak", 114), ("envf", "Ext EnvFol", 116), ("vel", "Velocity", 118),
                      ("whl", "Mod Wheel", 120), ("prs", "Pressure", 122), ("brth", "Breath", 124),
                      ("foot", "Foot Ctrl", 126)):
    BI("%samt" % fid, "%s Amount" % fname, ("E", b))
    CH("%sdest" % fid, "%s Dest" % fname, DEST, ("E", b + 1), 0)
for n, b in ((1, 42), (2, 46), (3, 106), (4, 110)):
    SW("l%dsync" % n, "LFO %d Key Sync" % n, ("LK", b), 0)

# ---------------------------------------------------------------------------------------------------------------
# Sequencer: 4 x 16 steps, 0..100, 101 = reset (sequence length), 102 = rest (sequence 1 only)
# ---------------------------------------------------------------------------------------------------------------
for s in range(4):
    for k in range(16):
        N("s%d_%d" % (s + 1, k + 1), "Seq %d Step %d" % (s + 1, k + 1), 0, 102 if s == 0 else 101, 0,
          ("S", s * 16 + k), disp="step")

# ---------------------------------------------------------------------------------------------------------------
# 0.2.0 extensions (not on the original, appended): an on/off key per modulator, and modulators 5-8. They are part
# of the sound (saved in presets, back to their defaults when an original program is loaded) but have no byte in
# the 192-byte program record (src None, plugin False).
# ---------------------------------------------------------------------------------------------------------------
for m in (1, 2, 3, 4):
    SW("m%don" % m, "Mod %d On" % m, None, 1)
for m in (5, 6, 7, 8):
    CH("m%dsrc" % m, "Mod %d Source" % m, SOURCES, None, 0)
    BI("m%damt" % m, "Mod %d Amount" % m, None)
    CH("m%ddest" % m, "Mod %d Dest" % m, DEST, None, 0)
    SW("m%don" % m, "Mod %d On" % m, None, 1)

# ---------------------------------------------------------------------------------------------------------------
# 0.3.0 extensions (appended): wave morph on each digital oscillator (wave A = Shape, wave B, morph 0-100, either
# a straight A > B crossfade or a scan through every wave between them) and Osc Morph, which fades between the
# analog pair and the digital pair (stored 0..200, 100 = both as set).
# ---------------------------------------------------------------------------------------------------------------
for n in (3, 4):
    N("o%dwaveb" % n, "Osc %d Wave B" % n, 0, 127, 0, None, disp="wave")
    N("o%dmorph" % n, "Osc %d Morph" % n, 0, 100, 0, None)
    SW("o%dscan" % n, "Osc %d Morph Scan" % n, None, 0, labels=("A > B", "Scan"))
N("oscmorph", "Osc Morph", 0, 200, 100, None, disp="omorph")

# ---------------------------------------------------------------------------------------------------------------
# 0.3.1 (appended): which pick-list is showing (0 = none). The MPC's own menu overlay opens with empty rows for a
# third-party plugin (MPC OS 3.10.1.12), so the lists are drawn by the skin: touching a menu box sets this, the list
# of that menu is shown while it has that value, and the plugin puts it back to 0 once a choice was made (and when a
# project or preset is loaded). Value k + 1 = MENUS[k]: append only, like the parameters. A plugin parameter: not
# part of a program or preset.
# (An ordinary, automatable parameter on purpose: the touch keys known to work on the device are all of that kind.)
# ---------------------------------------------------------------------------------------------------------------
MENUS = ["inmode", "seqclock", "keyprio"]
CH("uiopen", "Open List", ["Closed"] + [p["name"] for m in MENUS for p in PARAMS if p["id"] == m], None, 0, plugin=True)

# ---------------------------------------------------------------------------------------------------------------
# 0.6.0 (appended): the BENT page (GreasyCratez BENT series, REV GC-8): what a circuit bender did to the voice boards.
# Part of a program (Revolver's extension values, like the morphs), so "Bent: ..." programs carry them; not in the
# 192-byte record and no MIDI CC. While Bend is Off every bend is ignored and the sound is the stock Revolver's.
#   Data Bus   wave ROM data lines shorted: the digital oscillators' samples lose bits / stick, glitches flip high bits
#   DSP Clk    the DSP clock trimmed down: the digital mixer (osc 3/4, FM, ring, feedback) sample-and-held, aliasing
#   Touch      body contacts on the analog VCOs' timing caps: wandering pitch and mains hum under a finger
#   X-Talk     a bodge wire between the analog VCOs: osc 1 and 2 frequency-modulate each other at audio rate
#   Seq Slip   the sequencer's step clock glitched: steps repeat or jump to a random step
#   Dly RAM    delay RAM address lines shorted: the taps jump around the memory, writes stall (stutter)
#   ROM        the wave ROM's address lines: Stock, Swap (low lines crossed: grit) or Stuck (A5 high: half the wave)
#   Bend       the master toggle (down = stock)
# ---------------------------------------------------------------------------------------------------------------
N("b_data", "Data Bus", 0, 100, 0, None)
N("b_clock", "DSP Clk", 0, 100, 0, None)
N("b_touch", "Touch", 0, 100, 0, None)
N("b_xtalk", "X-Talk", 0, 100, 0, None)
N("b_slip", "Seq Slip", 0, 100, 0, None)
N("b_ram", "Dly RAM", 0, 100, 0, None)
CH("b_rom", "ROM", ["Stock", "Swap", "Stuck"], None, 0)
SW("b_bend", "Bend", None, 0)
BENT = ["b_data", "b_clock", "b_touch", "b_xtalk", "b_slip", "b_ram", "b_rom", "b_bend"]

IDX = {p["id"]: i for i, p in enumerate(PARAMS)}

# ---------------------------------------------------------------------------------------------------------------
# Screen: six function keys (all visible at once on the MPC), each a part of the Poly Evolver panel, with sub-tabs.
# Each page lists its Q-Link banks: 'groups' = up to 4 banks of up to 4 parameter ids, 'dir' = Row (a bank runs
# left to right; banks top to bottom) or Column (a bank is a vertical column, like the four LFOs side by side).
# Everything else on a page (keys, menus, touch knobs) is placed by tools/make_skin.py ('lay').
#
#   OSC      ANALOG (osc 1 / 2), DIGITAL (osc 3 / 4), MORPH (Revolver's wave morph and analog/digital morph)
#   FILTER   LOWPASS (filter + filter envelope), AMP (VCA + amp envelope)
#   FX       FB/DIST (highpass, tuned feedback, distortion, hack), DELAY (three taps), BENT (the circuit bends)
#   MOD      ENV 3, LFOs, MODS 1-4, MODS 5-8 (Revolver's extra slots), CTRL (velocity, wheel, pressure, ...)
#   SEQ      SEQ 1 .. SEQ 4 (16 steps each, one per Q-Link), SETUP (clock, trigger, destinations)
#   PROGRAM  PROGRAM (program, key mode, voice), ROM (Prophet VS waves, program dumps)
# ---------------------------------------------------------------------------------------------------------------
def _seq_page(s):
    st = ["s%d_%d" % (s, k) for k in range(1, 17)]
    return dict(key="SEQ", tab="SEQ %d" % s, title="Sequence %d" % s, dir="Row", lay="seq", n=s,
                groups=[("steps 1-4", st[0:4]), ("steps 5-8", st[4:8]), ("steps 9-12", st[8:12]),
                        ("steps 13-16", st[12:16])])


PAGES = [
    dict(key="OSC", tab="ANALOG", title="Analog oscillators 1 / 2", dir="Row", lay="analog",
         groups=[("osc 1", ["o1freq", "o1fine", "o1shape", "o1level"]),
                 ("osc 2", ["o2freq", "o2fine", "o2shape", "o2level"]),
                 ("glide / noise", ["o1glide", "o2glide", "noise", "slop"])]),
    dict(key="OSC", tab="DIGITAL", title="Digital oscillators 3 / 4", dir="Row", lay="digital",
         groups=[("osc 3", ["o3freq", "o3fine", "o3shape", "o3level"]),
                 ("osc 3 mod", ["fm43", "rm43", "o3seq", "o3glide"]),
                 ("osc 4", ["o4freq", "o4fine", "o4shape", "o4level"]),
                 ("osc 4 mod", ["fm34", "rm34", "o4seq", "o4glide"])]),
    dict(key="OSC", tab="MORPH", title="Wave morph / osc morph", dir="Row", lay="morph",
         groups=[("osc 3", ["o3shape", "o3waveb", "o3morph"]),
                 ("osc 4", ["o4shape", "o4waveb", "o4morph"]),
                 ("osc morph", ["oscmorph"])]),
    dict(key="FILTER", tab="LOWPASS", title="Low pass filter", dir="Row", lay="lowpass",
         groups=[("filter", ["lpfreq", "lpres", "lpenv", "lpvel"]),
                 ("envelope", ["lpa", "lpd", "lps", "lpr"]),
                 ("key / audio", ["lpkey", "lpamod", "lpsplit"])]),
    dict(key="FILTER", tab="AMP", title="Amplifier", dir="Row", lay="amp",
         groups=[("amplifier", ["vcalvl", "vcaenv", "vcavel", "pan"]),
                 ("envelope", ["vcaa", "vcad", "vcas", "vcar"]),
                 ("volume", ["progvol", "volume"])]),
    dict(key="FX", tab="FB/DIST", title="Highpass, feedback, distortion", dir="Row", lay="fbdist",
         groups=[("hp / feedback / dist", ["hpf", "fbfreq", "fblevel", "dist"]),
                 ("hack / level", ["hack", "progvol"])]),
    dict(key="FX", tab="DELAY", title="Delay", dir="Row", lay="delay",
         groups=[("time / feedback 1", ["d1time", "d2time", "d3time", "dfb1"]),
                 ("amount / feedback 2", ["d1amt", "d2amt", "d3amt", "dfb2"])]),
    dict(key="FX", tab="BENT", title="Circuit-bent voice boards", dir="Row", lay="bent",
         groups=[("bends", BENT[0:4]), ("bends / switch", BENT[4:8])]),
    dict(key="MOD", tab="ENV 3", title="Envelope 3", dir="Row", lay="env3",
         groups=[("routing", ["e3dest", "e3amt", "e3vel", "e3delay"]),
                 ("envelope", ["e3a", "e3d", "e3s", "e3r"])]),
    dict(key="MOD", tab="LFOs", title="LFOs", dir="Column", lay="lfos",
         groups=[("LFO %d" % n, ["l%dfreq" % n, "l%damt" % n, "l%dshape" % n, "l%ddest" % n]) for n in (1, 2, 3, 4)]),
    dict(key="MOD", tab="MODS 1-4", title="Modulators 1-4", dir="Column", lay="mods", first=1,
         groups=[("mod %d" % m, ["m%dsrc" % m, "m%ddest" % m, "m%damt" % m]) for m in (1, 2, 3, 4)]),
    dict(key="MOD", tab="MODS 5-8", title="Modulators 5-8", dir="Column", lay="mods", first=5,
         groups=[("mod %d" % m, ["m%dsrc" % m, "m%ddest" % m, "m%damt" % m]) for m in (5, 6, 7, 8)]),
    dict(key="MOD", tab="CTRL", title="Controllers", dir="Row", lay="ctrl",
         groups=[("amount", ["velamt", "whlamt", "prsamt", "brthamt"]),
                 ("destination", ["veldest", "whldest", "prsdest", "brthdest"]),
                 ("amount", ["footamt", "peakamt", "envfamt"]),
                 ("destination", ["footdest", "peakdest", "envfdest"])]),
    _seq_page(1), _seq_page(2), _seq_page(3), _seq_page(4),
    dict(key="SEQ", tab="SETUP", title="Sequencer setup", dir="Row", lay="seqsetup",
         groups=[("clock", ["bpm", "clkdiv", "trigger"]),
                 ("destination", ["s1dest", "s2dest", "s3dest", "s4dest"])]),
    dict(key="PROGRAM", tab="PROGRAM", title="Program", dir="Row", lay="program",
         groups=[("level", ["volume", "progvol", "voices"]),
                 ("keyboard", ["xpose", "bend", "slop"])]),
    dict(key="PROGRAM", tab="ROM", title="Waves and programs", dir="Row", lay="rom",
         groups=[("file", ["romfile", "volume"]), ("import", ["import"])]),
]

PROGRAM_QLINKS = ["lpfreq", "lpres", "lpenv", "lpd", "vcaa", "vcad", "vcas", "vcar", "o3shape", "o4shape", "fm43",
                  "dist", "d1amt", "dfb1", "fblevel", "l1amt"]

# ---------------------------------------------------------------------------------------------------------------
# The Poly Evolver's MIDI CC map (manual pp. 50-51). The value 0..127 is scaled to the parameter's range.
# CC 13 is listed twice in the manual (expression and highpass); Revolver uses CC 13 for the highpass and CC 11
# (the usual expression controller) for expression.
# ---------------------------------------------------------------------------------------------------------------
CC_MAP = {20: "o1freq", 21: "o2freq", 22: "o3freq", 23: "o4freq", 24: "o1level", 25: "o2level", 26: "o3level",
          27: "o4level", 28: "o1shape", 29: "o2shape", 30: "o3shape", 31: "o4shape", 40: "fm43", 41: "fm34",
          42: "rm43", 43: "rm34", 62: "noise", 52: "lpfreq", 53: "lpres", 54: "lpenv", 55: "lpa", 56: "lpd", 57: "lps",
          58: "lpr", 59: "lpamod", 60: "lpsplit", 61: "lpkey", 75: "vcaa", 76: "vcad", 77: "vcas", 78: "vcar",
          13: "hpf", 85: "fbfreq", 86: "fblevel", 12: "dist", 102: "d1time", 103: "d2time", 104: "d3time",
          105: "d1amt", 106: "d2amt", 107: "d3amt", 108: "dfb1", 109: "dfb2"}


def cc_params():
    out = [-1] * 128
    for cc, pid in CC_MAP.items():
        out[cc] = IDX[pid]
    return out


def check():
    ids = [p["id"] for p in PARAMS]
    assert len(ids) == len(set(ids)), "duplicate ids"
    # every program byte 0..127 and every sequence byte 0..63 is decoded by exactly one parameter (split bytes twice)
    seen_e, seen_s = {}, set()
    for p in PARAMS:
        if p["src"]:
            t, n = p["src"]
            if t == "S":
                assert n not in seen_s
                seen_s.add(n)
            else:
                seen_e.setdefault(n, []).append(t)
    assert sorted(seen_e) == list(range(128)), [n for n in range(128) if n not in seen_e]
    assert len(seen_s) == 64
    keys = []
    for pg in PAGES:
        if pg["key"] not in keys:
            keys.append(pg["key"])
        assert len(pg["groups"]) <= 4, pg["tab"]
        seen = set()
        for _, g in pg["groups"]:
            assert 1 <= len(g) <= 4, (pg["tab"], g)
            for pid in g:
                assert pid in IDX, pid
                assert pid not in seen, (pg["tab"], pid)
                seen.add(pid)
    assert len(keys) <= 6 and len(PAGES) <= 32, (keys, len(PAGES))
    for k in keys:
        assert sum(1 for pg in PAGES if pg["key"] == k) <= 8, k
    for pid in PROGRAM_QLINKS:
        assert pid in IDX, pid
    assert len(PROGRAM_QLINKS) == 16
    ui = PARAMS[IDX["uiopen"]]
    assert IDX["uiopen"] == 240 and len(ui["choices"]) == len(MENUS) + 1 and len(set(MENUS)) == len(MENUS)
    assert [p["id"] for p in PARAMS[241:]] == BENT, "the BENT parameters follow Open List, in this order"
    for pid in MENUS:
        assert PARAMS[IDX[pid]]["kind"] == "choice", pid
    return len(PARAMS)


if __name__ == "__main__":
    print(check(), "parameters,", len(PAGES), "pages")
