#!/usr/bin/env python3
"""Revolver's built-in programs (original designs, no Sequential/DSI data) -> src/rv_factory.h.

100 programs in 11 categories. Each program is the spec defaults plus overrides by parameter id, encoded into the
Poly Evolver's 192-byte program record exactly as an imported .syx program would be, so built-in and imported
programs take the same path. Sequences are given as lists of 16 step values (101 = reset, 102 = rest).

The categories become the MPC preset folders ("Factory - Bass", ...) and the order of the built-in bank. Program
volumes come from tools/factory_levels.json (written by tools/calibrate_levels.py, which renders every program and
evens out their loudness); a program missing there keeps the volume given here.

The digital-oscillator waves are chosen by what the Prophet VS waves sound like once you import your VS firmware (the
wave numbers below are Revolver's 0-based values: wave n on the screen is n - 1 here). Without the VS waves the same
numbers play Revolver's own wave set, which differs, so these programs sound their best with the VS waves loaded.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import spec  # noqa: E402

D = {n: i for i, n in enumerate(spec.DEST)}
SD = {n: i for i, n in enumerate(spec.SEQ_DEST)}
S = {n: i for i, n in enumerate(spec.SOURCES)}
TRIG = {n: i for i, n in enumerate(spec.TRIGGERS)}

# ---- digital waves by character (VS wave on screen = value + 1), from their spectra
W_SINE = 0          # 1   sine
W_SAW = 1           # 2   sawtooth
W_SQUARE = 2        # 3   square
W_SOFT = 3          # 4   near-sine, a touch of 4th / 10th
W_BRIGHT = 8        # 9   bright, wide spectrum with a strong fundamental
W_FORM_I = 9        # 10  formant around the 9th harmonic
W_FORM_A = 10       # 11  formant around 4th-5th
W_BUZZ = 11         # 12  very bright buzz
W_VOX1 = 13         # 14  formant around the 25th harmonic, no fundamental (thin vowel)
W_VOX2 = 14         # 15  formant around the 16th, no fundamental (nasal vowel)
W_ODDBRIGHT = 15    # 16  bright odd harmonics (hollow square)
W_HOLLOW = 18       # 19  even harmonics only (2, 6, 10): hollow, octave-up
W_RICH = 20         # 21  harmonics 1-4 strong: round and full
W_FORM_O = 6        # 7   formant around 5th-6th (an "o")
W_ORGAN = 35        # 36  harmonics 1-4 even: organ-like
W_FORM_HI = 56      # 57  formant around the 13th
W_ODD7 = 62         # 63  odd, 7th strong: reedy
W_OCT = 64          # 65  pure 2nd harmonic (sine an octave up)
W_HARSH = 70        # 71  very high partials only: glassy, harsh
W_BELL1 = 81        # 82  two inharmonic-sounding partials (7, 6): bell
W_BELL2 = 82        # 83  partials 8 and 13: bell
W_MARIMBA = 85      # 86  partials 1 + 4 (a marimba bar's tuning)
W_MUSICBOX = 86     # 87  partials 1 + 16
W_DIGI = 93         # 94  high odd cluster: digital grit


def bip(v):
    return 99 + v


def seq(n, steps):
    return {"s%d_%d" % (n, k + 1): v for k, v in enumerate(steps)}


# ---- helpers: each returns a dict of overrides; P() merges them
def P(*parts, **kw):
    out = {}
    for p in parts:
        out.update(p)
    out.update(kw)
    return out


NOA = dict(o1level=0, o2level=0)                    # analog oscillators off


def A(s1=0, s2=0, l1=50, l2=50, f1=24, f2=24, d1=50, d2=50):
    """Analog osc 1 / 2: shape (0 saw, 1 tri, 2 saw+tri, 3 + pw = pulse, 53 = square), level, freq (24 = key), fine."""
    return dict(o1shape=s1, o2shape=s2, o1level=l1, o2level=l2, o1freq=f1, o2freq=f2, o1fine=d1, o2fine=d2)


def DG(w3=0, w4=0, l3=50, l4=50, f3=24, f4=24, d3=50, d4=50):
    """Digital osc 3 / 4: wave, level, freq (24 = key), fine."""
    return dict(o3shape=w3, o4shape=w4, o3level=l3, o4level=l4, o3freq=f3, o4freq=f4, o3fine=d3, o4fine=d4)


def LP(f, res=0, env=0, a=0, d=55, s=30, r=40, key=0, vel=0, poles=1, split=0, amod=0):
    """Lowpass: frequency (semitones, = the MIDI note of the cutoff), resonance, env amount (+-99 semitones), ADSR."""
    return dict(lpfreq=f, lpres=res, lpenv=bip(env), lpa=a, lpd=d, lps=s, lpr=r, lpkey=key, lpvel=vel, poles=poles,
                lpsplit=split, lpamod=amod)


def AMP(a=0, d=0, s=100, r=20, vel=0, lvl=0):
    return dict(vcaa=a, vcad=d, vcas=s, vcar=r, vcavel=vel, vcalvl=lvl)


def E3(dest, amt, a=0, d=50, s=0, r=30, delay=0, vel=0):
    return dict(e3dest=D[dest], e3amt=bip(amt), e3a=a, e3d=d, e3s=s, e3r=r, e3delay=delay, e3vel=vel)


def LFO(n, freq, amt, dest, shape=0, sync=0):
    """freq 0-150 (31 = 1 Hz, 46 = 2 Hz, 76 = 5 Hz), 151-160 synced (151 = 32 steps ... 156 = 1 step, 157 = 2 per step)."""
    return {"l%dfreq" % n: freq, "l%damt" % n: amt, "l%ddest" % n: D[dest], "l%dshape" % n: shape, "l%dsync" % n: sync}


def MOD(n, src, amt, dest):
    return {"m%dsrc" % n: S[src], "m%damt" % n: bip(amt), "m%ddest" % n: D[dest]}


def DLY(t1=80, a1=0, fb1=0, t2=100, a2=0, t3=120, a3=0, fb2=0):
    """Delay taps: time 0-150 (130 = 0.28 s, 140 = 0.5 s, 150 = 1 s) or synced 151-166 (154 = 4 steps, 155 = 2,
    156 = 1 step, 161 = 6 steps, 162 = 3 steps: a dotted 8th at 16th steps)."""
    return dict(d1time=t1, d1amt=a1, dfb1=fb1, d2time=t2, d2amt=a2, d3time=t3, d3amt=a3, dfb2=fb2)


def MONO(prio=4, glide=0, fingered=False):
    g = 0 if glide == 0 else (glide + 99 if fingered else glide)
    return dict(keygrp=1, keyprio=prio, o1glide=g, o2glide=g, o3glide=g, o4glide=g)


def SEQ(div=6, trig="Key Gates Seq", **dests):
    out = dict(trigger=TRIG[trig], clkdiv=div)
    for k, v in dests.items():                      # s1="Osc All Freq", ...
        out["%sdest" % k] = SD[v]
    return out


# ---- the programs: (category, name, overrides)
PROGRAMS = [
    # ================================================================ Basics
    ("Basics", "Init Revolver", {}),
    ("Basics", "Basic Program", dict(lpenv=bip(0), lpfreq=164, lpres=0, o2level=0, pan=3)),
    ("Basics", "Analog Template", P(A(0, 53, 50, 40, d2=54), LP(76, res=10, env=30, d=60, s=40, r=30), AMP(r=23))),
    ("Basics", "Digital Template", P(NOA, DG(W_SAW, W_SQUARE, 50, 40, d4=53), LP(110, env=10, d=60, s=50, r=30),
                                     AMP(r=23))),

    # ================================================================ Bass
    ("Bass", "Grunge Bass", dict(o1shape=0, o2shape=53, o1freq=12, o2freq=12, o2fine=46, o1level=70, o2level=70,
                                 lpfreq=54, lpres=34, lpenv=bip(58), lpd=46, lps=20, fbfreq=12, fblevel=72, grunge=1,
                                 dist=30, keygrp=1, keyprio=1, o1glide=8, o2glide=8, vcar=20)),
    # nostalgic: the three-oscillator mono bass, square sub an octave down
    ("Bass", "Fat Finger Bass", P(A(0, 53, 90, 80, f2=12), DG(W_SAW, 0, 40, 0, d3=53),
                                  LP(52, res=18, env=38, d=55, s=25, r=12, key=20, vel=25),
                                  AMP(0, 60, 80, 12, vel=30), MONO(), pan=3, dist=3)),
    ("Bass", "Rubber Funk", P(A(53, 13, 100, 50), LP(48, res=55, env=52, d=46, s=10, r=10, vel=40, poles=0),
                              AMP(0, 55, 60, 10, vel=40), MONO(prio=5), MOD(1, "Velocity", 20, "Resonance"), pan=3,
                              dist=4)),
    # nostalgic: the squelchy single-saw bass (play legato for the slides)
    ("Bass", "Acid Squelch", P(A(0, 0, 100, 0), LP(45, res=82, env=58, d=46, s=0, r=10, vel=30), AMP(0, 70, 70, 10),
                               MONO(glide=12, fingered=True), dist=5, pan=3, velamt=bip(25),
                               veldest=D["Filt Env Amt"])),
    # modern: the trap 808 - long sine with a pitch drop and slides between held notes
    ("Bass", "808 Glide Sub", P(NOA, DG(W_SINE, 0, 100, 0), LP(164), AMP(0, 100, 0, 30),
                                E3("Osc All Freq", 14, d=26), MONO(glide=20, fingered=True), dist=9, pan=3)),
    # modern: the drum & bass Reese - detuned saws, unison, a slowly moving filter split
    ("Bass", "Reese Bass", P(A(0, 0, 60, 60, d1=44, d2=56), LP(66, res=20, env=12, d=70, s=80, r=20), AMP(r=16),
                             LFO(1, 18, 30, "LP Split"), LFO(2, 24, 4, "Osc 2 Freq"), keygrp=3, keyprio=4)),
    # modern: neuro / dubstep growl - FM into a resonant filter, wobbling in 8ths (mod wheel deepens it)
    ("Bass", "Neuro Growl", P(NOA, DG(W_SAW, W_SQUARE, 70, 40, f4=36), LP(60, res=45, env=10, s=100, r=14),
                              LFO(1, 155, 60, "Lowpass Freq"), LFO(2, 155, 50, "FM 4>3", shape=2),
                              AMP(r=14), MONO(), fm43=30, dist=8, whlamt=bip(40), whldest=D["LFO All Amt"], pan=3)),
    ("Bass", "Hollow Sub", P(NOA, DG(W_SINE, W_OCT, 100, 26), LP(164), AMP(r=16), MONO(), pan=3)),
    # nostalgic: the 80s sync bass - envelope sweeping the synced oscillator
    ("Bass", "Sync Bass", P(A(0, 53, 100, 70, f1=36), E3("Osc 1 Freq", 30, d=45), LP(70, res=20, env=40, d=52, s=20,
                            r=12), AMP(0, 60, 70, 12), MONO(), sync=1, pan=3, dist=3)),
    ("Bass", "Digi Pluck Bass", P(NOA, DG(W_RICH, W_SAW, 100, 85, d4=53), LP(64, res=30, env=45, d=45, s=20, r=12,
                                  poles=0), AMP(0, 55, 40, 12), MONO(), pan=3, dist=6)),
    # Dave Smith style: tuned feedback ringing an octave below
    ("Bass", "Feedback Bass", P(A(0, 53, 90, 60, f2=12), LP(55, res=25, env=40, d=50, s=20, r=12),
                                AMP(0, 60, 60, 12), MONO(), fbfreq=12, fblevel=45, dist=4, pan=3)),
    # modern: techno rumble - the delay fed back into the filter
    ("Bass", "Techno Rumble", P(A(1, 0, 100, 0), LP(50, res=30, env=20, d=70, s=0, r=40), AMP(0, 80, 0, 40),
                                DLY(155, 45, 0, fb2=55), MONO(), noise=20, dist=6, pan=3)),

    # ================================================================ Lead
    ("Lead", "Sync Screamer", dict(o1shape=0, o2shape=0, sync=1, o1freq=36, o1level=70, o2level=0, lpfreq=100,
                                   lpres=28, lpenv=bip(40), lpd=58, lps=50, e3dest=D["Osc 1 Freq"], e3amt=bip(60),
                                   e3d=60, e3s=0, whlamt=bip(50), whldest=D["Osc 1 Freq"], keygrp=1, keyprio=4,
                                   o1glide=20, o2glide=20, l1freq=96, l1amt=1, l1dest=D["Osc All Freq"], dist=22,
                                   d1time=128, d1amt=20, pan=3)),
    ("Lead", "Unison Monster", dict(o1shape=0, o2shape=0, o3shape=7, o3level=40, o4shape=12, o4level=40, o2fine=56,
                                    lpfreq=70, lpres=22, lpenv=bip(50), lpd=60, lps=40, keygrp=3, keyprio=4, slop=3,
                                    o1glide=12, o2glide=12, o3glide=12, o4glide=12, dist=12)),
    # nostalgic: the classic mono lead - three oscillators, glide, vibrato on the mod wheel
    ("Lead", "Mini Lead", P(A(0, 53, 80, 60, d2=53), DG(W_SAW, 0, 40, 0, f3=12),
                            LP(70, res=20, env=35, d=60, s=55, r=20, key=36), AMP(r=20), MONO(glide=8),
                            LFO(1, 78, 0, "Osc All Freq"), whlamt=bip(6), whldest=D["LFO 1 Amt"], pan=3)),
    # delayed vibrato: Env 3 (delay 0.7 s) fades the LFO in
    ("Lead", "Square Whistle", P(A(13, 13, 100, 100, d2=52), LP(100, env=10, s=80), AMP(5, 0, 100, 25), MONO(glide=10),
                                 LFO(1, 80, 0, "Osc All Freq"), E3("LFO 1 Amt", 5, a=60, s=100, delay=20), pan=3)),
    # modern: synthwave - tight unison, dotted-8th echo
    ("Lead", "Synthwave Lead", P(A(0, 53, 55, 45, d1=47, d2=53), LP(90, res=12, env=20, d=60, s=60, r=30),
                                 AMP(2, 0, 100, 30), DLY(162, 35, 40), LFO(1, 78, 2, "Osc All Freq"), keygrp=2, pan=2)),
    # modern: hyperpop - bright, crushed, fast vibrato, an octave-up partner
    ("Lead", "Hyper Lead", P(NOA, DG(W_BUZZ, W_SAW, 90, 75, f4=36), LP(120), AMP(r=20), MONO(glide=6),
                             LFO(1, 86, 4, "Osc All Freq"), DLY(156, 25, 30), hack=3, dist=5, pan=3)),
    # nostalgic: 8-bit
    ("Lead", "Chip Lead", P(NOA, DG(W_SQUARE, 0, 90, 0), LP(164), AMP(r=10), MONO(), LFO(1, 86, 3, "Osc All Freq"),
                            hack=8, pan=3)),
    # Revolver's wave morph: the mod wheel opens the vowel
    ("Lead", "Vocal Lead", P(NOA, DG(W_VOX2, W_FORM_O, 100, 90), LP(110), AMP(4, 0, 100, 25), MONO(glide=10),
                             LFO(1, 78, 0, "Osc All Freq"), E3("LFO 1 Amt", 4, a=55, s=100, delay=15),
                             LFO(2, 16, 20, "Wave Morph All"), whlamt=bip(70), whldest=D["Wave Morph All"],
                             o3waveb=W_FORM_A, o4waveb=W_FORM_I, dist=7, pan=3)),
    # Dave Smith style: tuned feedback, resonance and distortion; aftertouch opens it
    ("Lead", "Feedback Scream", P(A(0, 0, 60, 60, d2=55), LP(80, res=55, env=25, d=70, s=60), AMP(r=20), MONO(),
                                  fbfreq=36, fblevel=50, dist=10, hpf=10, prsamt=bip(30), prsdest=D["Lowpass Freq"])),
    # nostalgic: the portamento whistle of 90s West Coast hip hop
    ("Lead", "West Coast Whine", P(NOA, DG(W_SOFT, 0, 100, 0), LP(164), AMP(10, 0, 100, 25), MONO(glide=30),
                                   LFO(1, 78, 4, "Osc All Freq"), DLY(154, 15, 20), pan=3, dist=4)),
    ("Lead", "Dirty Saw Lead", P(A(0, 0, 60, 60, d2=56), LP(96, res=15, env=15, s=70), AMP(r=20), MONO(),
                                 DLY(155, 20, 30), dist=14, hpf=12)),
    ("Lead", "Ring Lead", P(NOA, DG(W_SAW, W_SINE, 70, 50, f4=31), LP(110, res=10, env=20, s=70), AMP(r=20), MONO(),
                            LFO(1, 30, 8, "Osc 4 Freq"), rm43=80)),

    # ================================================================ Pad
    ("Pad", "VS Glass Pad", dict(o1level=0, o2level=0, o3shape=1, o4shape=17, o3level=62, o4level=62, o4fine=56,
                                 lpfreq=96, lpres=12, lpenv=bip(20), lpa=70, lpd=80, lps=60, lpr=74, vcaa=72, vcad=60,
                                 vcas=90, vcar=78, l1freq=30, l1amt=30, l1dest=D["LP Split"], l2freq=22, l2shape=0,
                                 l2amt=40, l2dest=D["Output Pan"], d1time=126, d2time=134, d1amt=26, d2amt=22,
                                 dfb1=38, progvol=78, pan=2)),
    ("Pad", "Split Filter Pad", dict(o1shape=1, o2shape=2, o2fine=58, o3shape=40, o3level=30, o1level=55, o2level=55,
                                     lpfreq=74, lpres=46, lpsplit=40, lpenv=bip(24), lpa=60, lpd=80, lps=60, lpr=76,
                                     vcaa=60, vcad=70, vcas=90, vcar=80, l1freq=18, l1amt=60, l1dest=D["LP Split"],
                                     l2freq=40, l2amt=20, l2dest=D["Resonance"], d1time=150, d1amt=20, dfb1=40)),
    ("Pad", "Wave Morph Pad", dict(o1level=0, o2level=0, o3level=64, o4level=64, o4fine=55, o3shape=0, o3waveb=30,
                                   o3scan=1, o3morph=50, o4shape=40, o4waveb=70, o4scan=1, o4morph=50, l1freq=28,
                                   l1amt=50, l1dest=D["Wave Morph All"], lpfreq=104, lpres=14, lpenv=bip(16), lpa=64,
                                   lpd=80, lps=70, lpr=76, vcaa=66, vcad=60, vcas=92, vcar=78, d1time=128, d2time=138,
                                   d1amt=24, d2amt=20, dfb1=36, whlamt=bip(50), whldest=D["Wave Morph All"])),
    # nostalgic: the warm 80s poly pad - detuned saws, 2-pole filter, slow drift
    ("Pad", "Warm Poly Pad", P(A(0, 0, 50, 50, d1=46, d2=54), LP(70, res=10, env=18, a=60, d=80, s=70, r=60, key=18,
                               poles=0), AMP(55, 0, 100, 60), LFO(1, 30, 30, "Output Pan"),
                               LFO(2, 22, 2, "Osc 2 Freq"), slop=2)),
    ("Pad", "Neon Sweep", P(A(0, 53, 50, 45, d2=53), LP(50, res=40, env=50, a=86, d=95, s=40, r=70),
                            AMP(60, 0, 100, 65), DLY(140, 20, 40))),
    ("Pad", "Choir Pad", P(NOA, DG(W_FORM_A, W_VOX2, 85, 85, d4=53), LP(100), AMP(70, 0, 100, 70),
                           LFO(1, 18, 40, "Wave Morph All"), LFO(2, 76, 2, "Osc All Freq"),
                           o3waveb=W_FORM_O, o4waveb=W_FORM_I, o3morph=50, o4morph=50)),
    # modern: lo-fi - tape wow and flutter, crushed and dark
    ("Pad", "Lofi Tape Pad", P(A(1, 0, 45, 40, d2=52), DG(W_SOFT, 0, 30, 0), LP(70, env=10, a=40, s=80, r=50,
                               poles=0), AMP(40, 0, 100, 55), LFO(1, 20, 4, "Osc All Freq", shape=4),
                               LFO(2, 60, 2, "Osc All Freq"), slop=5, hack=5, hpf=6)),
    # modern: ambient - octave-up glass, long echoes, slow movement
    ("Pad", "Ambient Shimmer", P(NOA, DG(W_BRIGHT, W_SINE, 40, 50, f3=36, f4=48), LP(104), AMP(80, 0, 100, 80),
                                 DLY(146, 40, 65, 150, 30), LFO(1, 16, 30, "Output Pan"),
                                 LFO(2, 20, 30, "Lowpass Freq"), hpf=14)),
    # Dave Smith style: feedback level breathing under a dark pad
    ("Pad", "Dark Matter", P(A(0, 1, 50, 50, f1=12, d2=52), LP(52, res=35), AMP(80, 0, 100, 75),
                             LFO(1, 9, 50, "Fdbk Level"), LFO(2, 13, 25, "Lowpass Freq"), DLY(148, 25, 50),
                             fbfreq=19, fblevel=30)),
    # Dave Smith style: four slow LFOs at unrelated rates, never the same twice
    ("Pad", "Evolving Pad", P(A(0, 53, 40, 40), DG(W_ORGAN, W_FORM_O, 40, 40),
                              LP(82, res=20, env=20, a=70, d=90, s=60, r=70), AMP(70, 0, 100, 70),
                              LFO(1, 10, 40, "Osc All PW"), LFO(2, 14, 50, "LP Split"), LFO(3, 7, 30, "Wave Morph All"),
                              LFO(4, 4, 60, "Output Pan"), o3waveb=W_VOX1, o4waveb=W_FORM_A, o3morph=40, o4morph=40,
                              slop=1, dist=3, pan=2)),
    # nostalgic: the string machine - two PWM pulses through a short modulated delay (chorus)
    ("Pad", "String Machine", P(A(53, 53, 50, 50, d2=54), LP(88, poles=0), AMP(50, 0, 100, 55),
                                LFO(1, 56, 15, "Osc 1 PW"), LFO(2, 60, 15, "Osc 2 PW"), DLY(76, 45),
                                LFO(3, 40, 10, "Delay 1 Time"), hpf=8)),
    # modern: future bass - bright stacked saws pumping to the beat
    ("Pad", "Future Chords", P(A(0, 0, 55, 55, d1=45, d2=55), DG(W_SAW, W_SAW, 35, 35, f3=36, f4=36, d3=47, d4=53),
                               LP(100, res=8, env=15, d=60, s=70, r=30), AMP(2, 0, 100, 35),
                               LFO(1, 154, 70, "VCA Level", shape=2))),

    # ================================================================ Keys & Poly
    ("Keys & Poly", "Stereo Brass", dict(o1shape=0, o2shape=0, o2fine=57, o1level=60, o2level=60, lpfreq=58,
                                         lpres=18, lpenv=bip(62), lpa=18, lpd=60, lps=40, lpr=44, lpvel=40, vcaa=14,
                                         vcad=50, vcas=85, vcar=46, vcavel=35, l1freq=94, l1amt=2,
                                         l1dest=D["Osc All Freq"], d1time=120, d1amt=18, dfb1=20, slop=2)),
    ("Keys & Poly", "Ring Tines", dict(o1level=0, o2level=0, o3shape=0, o4shape=3, o3freq=36, o4freq=48, o4fine=58,
                                       o3level=30, o4level=30, rm43=70, rm34=70, lpfreq=130, vcaa=0, vcad=72, vcas=20,
                                       vcar=60, l1freq=100, l1amt=8, l1dest=D["Ring 4>3"], d1time=118, d1amt=24)),
    # nostalgic: poly brass with a slow filter swell
    ("Keys & Poly", "Poly Brass", P(A(0, 0, 55, 55, d1=47, d2=53), LP(58, res=12, env=45, a=30, d=70, s=50, r=30,
                                    vel=30), AMP(16, 60, 85, 30, vel=25), LFO(1, 78, 1, "Osc All Freq"), slop=2)),
    # nostalgic: the bright 80s rock brass stab
    ("Keys & Poly", "Jump Brass", P(A(0, 0, 60, 60, d2=56), LP(64, res=8, env=50, a=8, d=58, s=45, r=18),
                                    AMP(3, 50, 80, 18), slop=1)),
    # nostalgic: the 80s FM electric piano - velocity brightens the tine
    ("Keys & Poly", "Digital EP", P(NOA, DG(W_SINE, W_SINE, 70, 8), LP(164), AMP(0, 84, 30, 55, vel=40),
                                    E3("FM 4>3", 30, d=55, vel=60), LFO(1, 40, 25, "Output Pan"), fm43=20, pan=3)),
    ("Keys & Poly", "Drawbar Organ", P(NOA, DG(W_ORGAN, W_OCT, 60, 35), LP(164), AMP(r=10),
                                       LFO(1, 82, 30, "Output Pan"), LFO(2, 82, 1, "Osc All Freq"), dist=2)),
    ("Keys & Poly", "Clav Funk", P(A(13, 28, 75, 50), LP(66, res=45, env=50, d=40, s=10, r=8, vel=50, poles=0),
                                   AMP(0, 50, 20, 8, vel=40), hpf=12)),
    # nostalgic: the 90s house organ stab, dotted echo
    ("Keys & Poly", "House Stab", P(A(53, 0, 30, 0), DG(W_ORGAN, W_RICH, 60, 40),
                                    LP(84, res=15, env=30, d=45, s=0, r=15), AMP(0, 52, 0, 16),
                                    DLY(162, 20, 25), dist=3, pan=3)),
    # modern: lo-fi hip hop keys - soft, crushed, wobbly
    ("Keys & Poly", "Lofi Keys", P(A(1, 0, 75, 0), DG(W_SINE, 0, 75, 0), LP(76, env=20, d=70, s=30, r=45, vel=20,
                                   poles=0), AMP(0, 86, 20, 50, vel=30), LFO(1, 22, 3, "Osc All Freq", shape=4),
                                   slop=4, hack=6, hpf=8, dist=6, pan=3)),
    ("Keys & Poly", "Wurly Bark", P(A(53, 1, 55, 30), LP(80, res=10, env=30, d=60, s=30, r=25, vel=60),
                                    AMP(0, 80, 30, 25, vel=50), LFO(1, 62, 20, "VCA Level"), dist=4, pan=3)),

    # ================================================================ Pluck & Mallet
    ("Pluck & Mallet", "Feedback Pluck", dict(o1level=0, o2level=0, noise=0, e3dest=D["Noise Level"], e3amt=bip(99),
                                              e3a=0, e3d=14, e3s=0, e3r=10, fbfreq=24, fblevel=97, lpfreq=110,
                                              lpres=0, lpenv=bip(0), vcaa=0, vcad=0, vcas=100, vcar=50,
                                              velamt=bip(40), veldest=D["Fdbk Level"], d1time=140, d1amt=14,
                                              dfb1=25)),
    ("Pluck & Mallet", "Harp Pluck", P(A(1, 0, 60, 0), DG(W_SINE, 0, 40, 0, f3=36),
                                       LP(96, env=30, d=50, s=0, r=40, key=30), AMP(0, 80, 0, 55),
                                       DLY(140, 18, 30), dist=4, pan=3)),
    # accurate: a marimba bar's first overtone is tuned two octaves up and dies away first
    ("Pluck & Mallet", "Marimba", P(NOA, DG(W_SINE, W_SINE, 60, 0, f4=48), LP(164), AMP(0, 62, 0, 30, vel=40),
                                    E3("Osc 4 Level", 50, d=35), pan=3)),
    # a kalimba tine: a high, inharmonic overtone (about 5.9x) that fades fast, and a little click
    ("Pluck & Mallet", "Kalimba", P(NOA, DG(W_SINE, W_SINE, 60, 0, f4=55, d4=20), LP(164), AMP(0, 66, 0, 35),
                                    E3("Osc 4 Level", 60, d=30), pan=3)),
    ("Pluck & Mallet", "Pizz Strings", P(A(0, 0, 55, 55, d2=54), LP(70, res=5, env=35, d=40, s=0, r=25, key=30,
                                         vel=30, poles=0), AMP(0, 52, 0, 28, vel=30))),
    ("Pluck & Mallet", "Koto Pluck", P(A(13, 0, 75, 0), LP(80, res=25, env=40, d=46, s=0, r=30), AMP(0, 72, 0, 40),
                                       E3("Osc All Freq", 2, d=30), DLY(150, 15), dist=3, pan=3)),
    # modern: the EDM pluck with a dotted-8th echo
    ("Pluck & Mallet", "Synth Pluck", P(A(0, 0, 55, 55, d1=46, d2=54), LP(62, res=20, env=48, d=44, s=0, r=25),
                                        AMP(0, 56, 0, 30), DLY(162, 30, 40))),
    # a steel pan: fundamental, octave and twelfth, struck bright
    ("Pluck & Mallet", "Steel Drum", P(NOA, DG(W_SINE, W_SINE, 60, 25, f4=36), LP(164), AMP(0, 68, 0, 40),
                                       E3("FM 4>3", 25, d=45), rm43=15, pan=3)),

    # ================================================================ Bells & FM
    ("Bells & FM", "FM Bells", dict(o1level=0, o2level=0, o3shape=0, o4shape=0, o3freq=36, o4freq=55, o4fine=53,
                                    o3level=70, o4level=20, fm43=46, rm34=30, e3dest=D["FM 4>3"], e3amt=bip(40),
                                    e3d=70, e3s=0, lpfreq=140, lpenv=bip(0), vcaa=0, vcad=88, vcas=0, vcar=86,
                                    d1time=132, d2time=142, d1amt=24, d2amt=18, dfb1=30, pan=3)),
    # accurate-ish: FM at a 3.5 : 1 ratio, the classic recipe for a tubular bell
    ("Bells & FM", "Tubular Bell", P(NOA, DG(W_SINE, W_SINE, 60, 0, f4=46, d4=19), LP(164), AMP(0, 95, 0, 80),
                                     E3("FM 4>3", 30, d=80), DLY(144, 20, 30), fm43=25, pan=3)),
    ("Bells & FM", "Crystal Bell", P(NOA, DG(W_BELL1, W_BELL2, 55, 45, f4=36), LP(140), AMP(0, 90, 0, 75),
                                     DLY(154, 25, 45), LFO(1, 40, 30, "Output Pan"), dist=3, pan=2)),
    ("Bells & FM", "Glass Harmonica", P(NOA, DG(W_SINE, W_SOFT, 50, 40, f3=36, f4=36, d4=53), LP(164),
                                        AMP(65, 0, 100, 70), LFO(1, 70, 1, "Osc All Freq"), pan=2)),
    # gamelan: ring modulation at an inharmonic 2.76 : 1
    ("Bells & FM", "Gamelan", P(NOA, DG(W_SINE, W_SINE, 40, 20, f4=42, d4=10), LP(164), AMP(0, 88, 0, 70),
                                DLY(146, 18), rm43=50, pan=3)),
    ("Bells & FM", "Metal Keys", P(NOA, DG(W_SAW, W_SINE, 55, 0, f4=31), LP(130), AMP(0, 76, 20, 40, vel=30),
                                   E3("FM 4>3", 40, d=58, vel=50), fm43=40, dist=4, pan=3)),
    ("Bells & FM", "Music Box", P(NOA, DG(W_SINE, W_MUSICBOX, 50, 25, f3=48, f4=36), LP(164), AMP(0, 76, 0, 60),
                                  DLY(144, 15, 20), pan=3)),
    ("Bells & FM", "Celesta", P(NOA, DG(W_SINE, W_MARIMBA, 55, 30, f3=36, f4=36), LP(164),
                                AMP(0, 80, 0, 55, vel=30), pan=3)),

    # ================================================================ Sequence & Arp (hold a key)
    ("Sequence & Arp", "Wave Sequencer", dict(o1level=0, o2level=0, o3level=70, o4level=70, o3seq=1, o4seq=2,
                                              o4fine=53, lpfreq=110, lpres=20, lpenv=bip(10), vcaa=0, vcad=56,
                                              vcas=30, vcar=40, trigger=TRIG["Key Gates Seq"], clkdiv=6, d1time=156,
                                              d1amt=30, dfb1=35,
                                              **seq(1, [5, 12, 23, 31, 44, 50, 61, 70, 8, 15, 27, 33, 40, 57, 66, 88]),
                                              **seq(2, [70, 60, 50, 40, 30, 20, 10, 1, 75, 65, 55, 45, 35, 25, 15, 5]))),
    ("Sequence & Arp", "Seq Bassline", dict(o1shape=0, o2shape=60, o1freq=12, o2freq=12, o2fine=52, o1level=70,
                                            o2level=55, lpfreq=50, lpres=40, lpenv=bip(55), lpd=38, lps=10, vcad=40,
                                            vcas=40, vcar=20, trigger=TRIG["Key Gates Seq"],
                                            s1dest=SD["Osc All Freq"], s2dest=SD["Lowpass Freq"], bpm=120, clkdiv=6,
                                            **seq(1, [0, 0, 24, 0, 14, 0, 26, 12, 0, 0, 24, 102, 14, 19, 26, 34]),
                                            **seq(2, [0, 10, 30, 5, 20, 0, 40, 15, 0, 25, 35, 10, 20, 5, 45, 30]))),
    ("Sequence & Arp", "Echo Steps", dict(o1shape=53, o2shape=40, o1level=60, o2level=50, lpfreq=88, lpres=30,
                                          lpenv=bip(40), lpd=40, lps=0, vcad=46, vcas=0, vcar=40,
                                          trigger=TRIG["Key Gates Seq"], clkdiv=6, s1dest=SD["Osc All Freq"],
                                          d1time=156, d2time=161, d3time=160, d1amt=40, d2amt=30, d3amt=22, dfb1=40,
                                          **seq(1, [24, 38, 31, 48, 24, 38, 31, 43, 101] + [0] * 7))),
    ("Sequence & Arp", "Hack Machine", dict(o1level=0, o2level=0, noise=60, o3level=50, o3shape=60, o3freq=20,
                                            lpfreq=120, lpres=50, lpenv=bip(-40), lpd=30, vcad=30, vcas=0, vcar=24,
                                            hack=9, dist=40, progvol=40, trigger=TRIG["Key Gates Seq"], clkdiv=6,
                                            s1dest=SD["Lowpass Freq"], s2dest=SD["Output Pan"],
                                            **seq(1, [90, 10, 40, 10, 90, 10, 60, 30, 90, 10, 40, 10, 90, 70, 20, 50]),
                                            **seq(2, [0, 100, 20, 80, 40, 60, 0, 100, 50, 50, 0, 100, 20, 80, 40,
                                                      60]), pan=6)),
    # nostalgic: 70s Berlin-school sequence - minor pattern, filter walking with it, echo
    ("Sequence & Arp", "Berlin School", P(A(0, 53, 55, 40), LP(60, res=40, env=40, d=42, s=10, r=20),
                                          AMP(0, 50, 30, 20), DLY(162, 30, 35),
                                          SEQ(s1="Osc All Freq", s2="Lowpass Freq"),
                                          seq(1, [0, 24, 14, 20, 0, 24, 14, 6, 0, 24, 14, 20, 10, 24, 14, 6]),
                                          seq(2, [0, 20, 10, 30, 5, 25, 15, 40, 0, 20, 10, 30, 5, 35, 20, 45]))),
    # nostalgic: the acid line - rests, accents on the filter and resonance
    ("Sequence & Arp", "Acid Line", P(A(0, 0, 100, 0), LP(48, res=80, env=50, d=40, s=0, r=10), AMP(0, 50, 60, 10),
                                      MONO(), SEQ(s1="Osc All Freq", s2="Lowpass Freq", s3="Resonance"),
                                      seq(1, [0, 24, 0, 102, 6, 0, 24, 14, 0, 102, 20, 0, 24, 6, 0, 10]),
                                      seq(2, [0, 30, 0, 0, 10, 0, 40, 0, 0, 0, 25, 0, 35, 0, 0, 15]),
                                      seq(3, [0, 10, 0, 0, 5, 0, 15, 0, 0, 0, 10, 0, 15, 0, 0, 5]), dist=5, pan=3)),
    # a minor-7th chord stab gated by the rests in sequence 1, dub echo
    ("Sequence & Arp", "Techno Stab Seq", P(A(0, 0, 55, 55, f2=31), DG(W_ORGAN, 0, 40, 0, f3=34),
                                            LP(70, res=30, env=35, d=40, s=0, r=15), AMP(0, 46, 0, 15),
                                            DLY(162, 35, 50, fb2=10), SEQ(s2="Lowpass Freq"),
                                            seq(1, [0, 102, 102, 0, 102, 102, 0, 102, 102, 102, 0, 102, 0, 102, 102,
                                                    102]),
                                            seq(2, [0, 0, 20, 0, 10, 0, 30, 0, 0, 15, 0, 25, 0, 0, 35, 10]))),
    # modern: trance gate - a held chord chopped into a rhythm
    ("Sequence & Arp", "Trance Gate", P(A(0, 0, 50, 50, d1=46, d2=54), DG(W_SAW, 0, 30, 0, f3=36), LP(90, res=10),
                                        AMP(0, 0, 100, 14), DLY(162, 25, 40), SEQ(),
                                        seq(1, [0, 0, 102, 0, 0, 102, 0, 102, 0, 0, 102, 0, 0, 102, 0, 0]))),
    # modern: synthwave octave-and-minor arpeggio
    ("Sequence & Arp", "Synthwave Arp", P(A(0, 53, 55, 45, d2=53), LP(80, res=15, env=30, d=48, s=20, r=20),
                                          AMP(0, 55, 40, 20), DLY(162, 35, 45), SEQ(s1="Osc All Freq"),
                                          seq(1, [0, 6, 14, 24, 0, 6, 14, 24, 0, 6, 14, 24, 14, 6, 24, 48]))),
    # Dave Smith style: four sequences of different lengths (7, 5, 3, 6 steps) drifting against each other
    ("Sequence & Arp", "Polyrhythm", P(A(0, 53, 45, 45), DG(W_RICH, W_FORM_O, 35, 35),
                                       LP(70, res=35, env=30, d=44, s=0, r=20), AMP(0, 50, 20, 20), DLY(163, 25, 40),
                                       SEQ(s1="Osc All Freq", s2="Lowpass Freq", s3="Output Pan", s4="Wave Morph All"),
                                       seq(1, [0, 14, 24, 10, 20, 6, 24, 101] + [0] * 8),
                                       seq(2, [10, 40, 20, 60, 0, 101] + [0] * 10),
                                       seq(3, [0, 50, 100, 101] + [0] * 12),
                                       seq(4, [0, 30, 60, 100, 60, 30, 101] + [0] * 9),
                                       o3waveb=W_VOX2, o4waveb=W_BRIGHT, pan=6)),
    # glitch / IDM: sequence 1 picks osc 3's wave every step, crushed, scattered across the stereo field
    ("Sequence & Arp", "Glitch Seq", P(NOA, DG(W_BUZZ, W_HOLLOW, 50, 50), LP(110), AMP(0, 40, 0, 10),
                                       DLY(165, 20), SEQ(s2="Output Pan", s3="Osc All Freq"),
                                       seq(1, [9, 63, 14, 71, 19, 3, 87, 12, 9, 63, 14, 94, 19, 3, 82, 57]),
                                       seq(2, [0, 100, 30, 70, 50, 0, 100, 20, 80, 50, 0, 100, 40, 60, 10, 90]),
                                       seq(3, [0, 24, 0, 0, 12, 0, 24, 36, 0, 0, 24, 0, 12, 0, 48, 0]),
                                       o3seq=1, hack=7, pan=6)),
    # modern: minimal techno plucks
    ("Sequence & Arp", "Minimal Plucks", P(A(53, 0, 50, 0), DG(W_SINE, 0, 40, 0, f3=36),
                                           LP(70, res=35, env=40, d=38, s=0, r=15), AMP(0, 40, 0, 15),
                                           DLY(162, 35, 55), SEQ(s2="Lowpass Freq", s3="Osc All Freq"),
                                           seq(1, [0, 102, 0, 0, 102, 0, 102, 0, 0, 102, 0, 102, 0, 0, 102, 0]),
                                           seq(2, [0, 0, 25, 10, 0, 35, 0, 15, 0, 0, 30, 0, 20, 0, 40, 5]),
                                           seq(3, [0, 0, 0, 14, 0, 0, 20, 0, 0, 0, 0, 14, 0, 24, 0, 0]),
                                           dist=4, pan=3)),

    # ================================================================ Drums & Perc
    # (one hit per key, tuned at C4 = MIDI 60;
    # other keys retune them)
    # a sine with a fast pitch drop and a noise click
    ("Drums & Perc", "Analog Kick", P(NOA, DG(W_SINE, 0, 100, 0, f3=0), LP(70, env=60, d=20, s=0),
                                      AMP(0, 59, 0, 30), E3("Osc All Freq", 70, d=26), noise=15, dist=5, pan=3)),
    ("Drums & Perc", "808 Boom", P(NOA, DG(W_SINE, 0, 100, 0, f3=0), LP(164), AMP(0, 91, 0, 40),
                                   E3("Osc All Freq", 20, d=30), dist=3, pan=3)),
    ("Drums & Perc", "Snare Crack", P(A(1, 0, 70, 0, f1=18), LP(110, env=20, d=40, s=0), AMP(0, 49, 0, 28),
                                      E3("Osc All Freq", 25, d=24), noise=100, hpf=14, pan=3, dist=4)),
    # accurate: a clap is three or four quick bursts then a tail. A 41 Hz falling-saw LFO cuts the noise into bursts
    # (the VCA envelope is at 60 so the LFO can close it fully) and Env 3 fades the LFO out over about 120 ms
    ("Drums & Perc", "Hand Clap", P(NOA, LP(108, res=20, poles=0), AMP(0, 56, 0, 30),
                                    LFO(1, 118, 100, "VCA Level", shape=1, sync=1),
                                    E3("LFO 1 Amt", -99, a=40, d=50, s=100), vcaenv=60, noise=100, hpf=34, pan=3,
                                    dist=9)),
    ("Drums & Perc", "Closed Hat", P(NOA, DG(W_ODDBRIGHT, W_ODDBRIGHT, 25, 25, f3=84, f4=91), LP(164),
                                     AMP(0, 30, 0, 18), noise=90, rm43=30, hpf=72, pan=3, dist=5)),
    ("Drums & Perc", "Open Hat", P(NOA, DG(W_ODDBRIGHT, W_ODDBRIGHT, 25, 25, f3=84, f4=91), LP(164),
                                   AMP(0, 62, 0, 50), noise=90, rm43=30, hpf=72, pan=3, dist=3)),
    ("Drums & Perc", "Tom Drop", P(A(1, 0, 100, 0, f1=9), LP(100, env=20, d=40, s=0), AMP(0, 66, 0, 35),
                                   E3("Osc All Freq", 18, d=46), noise=8, pan=3, dist=5)),
    # accurate: the classic drum-machine cowbell is two square waves at 540 and 800 Hz through a band-pass
    # (exact on middle C, key 60)
    ("Drums & Perc", "Cowbell", P(A(53, 53, 90, 90, f1=37, d1=10, f2=43, d2=90), LP(100, res=30, poles=0),
                                  AMP(0, 46, 0, 20), hpf=40, pan=3, dist=5)),

    # ================================================================ FX & Texture
    ("FX & Texture", "Riser", P(A(0, 0, 40, 40, d2=55), LP(40, res=40, env=60, a=96, d=110, s=100, r=60),
                                AMP(80, 0, 100, 60), E3("Osc All Freq", 24, a=96, s=100), DLY(156, 30, 50),
                                noise=50)),
    ("FX & Texture", "Laser Zap", P(A(0, 0, 100, 0, f1=60), LP(130, res=40), AMP(0, 51, 0, 20),
                                    E3("Osc All Freq", 80, d=40), DLY(163, 25, 45), dist=5, pan=3)),
    ("FX & Texture", "Space Wind", P(NOA, LP(70, res=75, split=30), AMP(85, 0, 100, 85),
                                     LFO(1, 12, 40, "Lowpass Freq"), LFO(2, 9, 60, "Output Pan"),
                                     LFO(3, 7, 30, "Resonance"), noise=100, dist=5, pan=2)),
    ("FX & Texture", "Alarm", P(A(53, 0, 55, 0, f1=36), LP(110), AMP(r=20),
                               LFO(1, 46, 12, "Osc All Freq", shape=3), pan=3)),
    ("FX & Texture", "Glitch Rain", P(NOA, DG(W_DIGI, W_HARSH, 80, 80, f3=48, f4=55), LP(164), AMP(0, 40, 0, 30),
                                      LFO(1, 100, 30, "Osc All Freq", shape=4), LFO(2, 86, 60, "Output Pan", shape=4),
                                      DLY(165, 30, 50), hack=9, dist=6, pan=2)),
    ("FX & Texture", "Radio Static", P(NOA, DG(W_BUZZ, W_SINE, 60, 60, f4=40), LP(96, res=30), AMP(20, 0, 100, 40),
                                       LFO(1, 86, 40, "Osc 4 Freq", shape=4), noise=70, rm43=60, hack=10, hpf=30,
                                       pan=3)),
    ("FX & Texture", "Sonar Ping", P(NOA, DG(W_SINE, 0, 70, 0, f3=36), LP(164), AMP(0, 46, 0, 30),
                                     DLY(150, 50, 70, 146, 25), E3("Osc All Freq", -3, d=50), pan=3)),
    ("FX & Texture", "Robot Voice", P(NOA, DG(W_VOX1, W_FORM_O, 90, 80), LP(120), AMP(r=15), MONO(),
                                      LFO(1, 156, 60, "Wave Morph 3", shape=3), rm43=40, hack=4,
                                      o3waveb=W_FORM_A, o3morph=50)),

    # ================================================================ Drones & Atmos
    ("Drones & Atmos", "Drone Machine", dict(o1shape=1, o2shape=1, o1freq=12, o2freq=19, o3shape=33, o3level=36,
                                             o1level=60, o2level=60, vcalvl=60, lpfreq=60, lpres=60, lpenv=bip(0),
                                             l1freq=8, l1amt=40, l1dest=D["Lowpass Freq"], l2freq=12, l2amt=50,
                                             l2dest=D["Fdbk Level"], fbfreq=19, fblevel=40, l3freq=5, l3amt=50,
                                             l3dest=D["Output Pan"], d1time=146, d1amt=30, dfb1=50)),
    ("Drones & Atmos", "Analog > Digital", dict(o1shape=0, o2shape=0, o2fine=56, o1level=60, o2level=60, o3shape=11,
                                                o4shape=22, o3level=64, o4level=64, o4fine=46, oscmorph=10,
                                                e3dest=D["Osc Morph"], e3amt=bip(99), e3a=86, e3d=90, e3s=60, e3r=60,
                                                whlamt=bip(99), whldest=D["Osc Morph"], lpfreq=96, lpres=20,
                                                lpenv=bip(30), lpd=70, lps=50, vcaa=10, vcad=60, vcas=90, vcar=60,
                                                d1time=124, d1amt=18, dfb1=24)),
    ("Drones & Atmos", "Feedback Drone", P(A(1, 1, 40, 40, f1=12, f2=19), LP(64, res=40), AMP(90, 0, 100, 90),
                                           LFO(1, 5, 6, "Fdbk Freq"), LFO(2, 10, 40, "Lowpass Freq"),
                                           DLY(148, 25, 50), fbfreq=12, fblevel=70)),
    ("Drones & Atmos", "Cathedral", P(A(1, 0, 30, 0, f1=12), DG(W_ORGAN, W_SOFT, 50, 40, f4=36), LP(100),
                                      AMP(70, 0, 100, 90), DLY(146, 35, 70, 150, 30, 140, 25), hpf=4)),
    ("Drones & Atmos", "Deep Ocean", P(NOA, DG(W_SINE, 0, 90, 0, f3=12), LP(46, res=50), AMP(95, 0, 100, 95),
                                       LFO(1, 3, 60, "Lowpass Freq"), LFO(2, 5, 70, "Output Pan"), DLY(150, 30, 60),
                                       noise=60, pan=3)),
    ("Drones & Atmos", "Tension", P(A(0, 0, 50, 50, f2=25), DG(W_HOLLOW, 0, 40, 0, f3=30), LP(70, res=30, env=10),
                                    AMP(85, 0, 100, 80), LFO(1, 4, 30, "LP Split"), DLY(144, 20, 40), slop=3)),

    # ================================================================ Bent (0.6.0: the BENT page, Bend switched on)
    # the wave ROM rewired: a digital pad with its address lines swapped, a few data lines shorted, the DSP slowed
    ("Bent", "Bent: ROM Rot", P(NOA, DG(W_RICH, W_FORM_A, 95, 85, d4=53), LP(100, res=20, env=15, d=60, s=60, r=55),
                                AMP(30, 0, 100, 60), DLY(144, 25, 40), LFO(1, 20, 40, "Wave Morph All"),
                                o3waveb=W_VOX1, o4waveb=W_BELL1, b_rom=1, b_data=40, b_clock=30, b_bend=1, dist=3)),
    # a Berlin-school line whose step clock slips and whose echo memory skips
    ("Bent", "Bent: Slip Seq", P(A(0, 53, 55, 40), LP(60, res=40, env=40, d=42, s=10, r=20), AMP(0, 50, 30, 20),
                                 DLY(162, 35, 40), SEQ(s1="Osc All Freq", s2="Lowpass Freq"),
                                 seq(1, [0, 24, 14, 20, 0, 24, 14, 6, 0, 24, 14, 20, 10, 24, 14, 6]),
                                 seq(2, [0, 20, 10, 30, 5, 25, 15, 40, 0, 20, 10, 30, 5, 35, 20, 45]),
                                 b_slip=45, b_ram=35, b_bend=1)),
    # a finger on the VCO caps: a lead that wanders and hums, the two oscillators leaking into each other
    ("Bent", "Bent: Finger", P(A(0, 53, 90, 75, d2=53), LP(90, res=25, env=20, d=55, s=60, r=30), AMP(5, 0, 100, 30),
                               MONO(glide=30), DLY(140, 20, 30), b_touch=60, b_xtalk=25, b_bend=1, pan=3, dist=4)),
    # bass through a starved DSP: sample-and-hold grit, a stuck ROM line, a couple of data lines shorted
    ("Bent", "Bent: Crushbox", P(A(0, 0, 90, 0, f1=12), DG(W_SAW, W_BUZZ, 90, 70, f3=12, f4=24),
                                 LP(72, res=35, env=45, d=40, s=30, r=15), AMP(0, 50, 60, 15), MONO(),
                                 b_clock=70, b_data=55, b_rom=2, b_bend=1, pan=3, dist=8)),
    # the analog VCOs cross-wired at audio rate: metallic keys
    ("Bent", "Bent: Crosstalk", P(A(1, 0, 55, 55, f2=31), LP(100, res=10, env=20, d=55, s=0, r=45),
                                  AMP(0, 60, 0, 45), DLY(146, 25, 40), b_xtalk=80, b_touch=15, b_bend=1)),
    # plucks into a delay whose memory jumps and stalls (stutters), the sequencer slipping now and then
    ("Bent", "Bent: RAM Echo", P(A(53, 0, 50, 0), DG(W_SINE, 0, 40, 0, f3=36), LP(70, res=35, env=40, d=38, s=0, r=15),
                                 AMP(0, 40, 0, 15), DLY(156, 45, 55, 161, 30), SEQ(s2="Lowpass Freq"),
                                 seq(1, [0, 102, 0, 0, 102, 0, 102, 0, 0, 102, 0, 102, 0, 0, 102, 0]),
                                 seq(2, [0, 0, 25, 10, 0, 35, 0, 15, 0, 0, 30, 0, 20, 0, 40, 5]),
                                 b_ram=80, b_slip=20, b_bend=1)),
]

CATEGORIES = []
for _c, _n, _o in PROGRAMS:
    if _c not in CATEGORIES:
        CATEGORIES.append(_c)

LEVELS_FILE = os.path.join(HERE, "factory_levels.json")


def levels():
    try:
        with open(LEVELS_FILE, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def values(over):
    v = {p["id"]: p["default"] for p in spec.PARAMS}
    for k, x in over.items():
        assert k in v, k
        p = spec.PARAMS[spec.IDX[k]]
        assert p["lo"] <= x <= p["hi"], (k, x)
        v[k] = x
    return v


def encode(v):
    rec = [0] * 192
    for p in spec.PARAMS:
        if not p["src"]:
            continue
        t, n = p["src"]
        x = v[p["id"]]
        if t == "S":
            rec[128 + n] = x
        elif t in ("E", "LA", "LO"):
            rec[n] = x
        elif t == "LK":
            if x and rec[n] > 0:
                rec[n] += 100
        elif t == "HI":
            if x:
                rec[n] += 100
        elif t == "KG":
            rec[n] = x * 6
        elif t == "KP":
            rec[n] += x
    return rec


def main():
    out = os.path.join(HERE, "..", "src", "rv_factory.h")
    names = [n for _c, n, _o in PROGRAMS]
    assert len(set(names)) == len(names), "duplicate program name"
    assert len(PROGRAMS) <= 128
    lv = levels()
    L = ["// rv_factory.h - GENERATED by tools/factory.py. Revolver's built-in programs (original designs).",
         "// SPDX-License-Identifier: MIT", "#pragma once", "#include <cstdint>", "", "namespace rv {", "",
         "constexpr int kFactoryCount = %d;" % len(PROGRAMS),
         "constexpr int kCategoryCount = %d;" % len(CATEGORIES),
         "static const char* const kCategoryNames[kCategoryCount] = {%s};" % ", ".join('"%s"' % c for c in CATEGORIES),
         "static const char* const kFactoryNames[kFactoryCount] = {%s};" % ", ".join('"%s"' % n for n in names),
         "static const uint8_t kFactoryCategory[kFactoryCount] = {%s};"
         % ", ".join(str(CATEGORIES.index(c)) for c, _n, _o in PROGRAMS),
         "static const uint8_t kFactory[kFactoryCount][192] = {"]
    ext = []
    for _cat, name, over in PROGRAMS:
        assert len(name) <= 16, name
        over = dict(over)
        if name in lv:
            over["progvol"] = int(lv[name])
        v = values(over)
        rec = encode(v)
        L.append("    {%s}," % ", ".join(str(b) for b in rec))
        ext.append([(spec.IDX[q["id"]], v[q["id"]]) for q in spec.PARAMS
                    if not q["src"] and not q["plugin"] and v[q["id"]] != q["default"]])
    L.append("};")
    n = max(len(e) for e in ext) + 1
    L += ["", "// Revolver's extension parameters of each program (not in the 192-byte record): {parameter, value}, -1 ends",
          "constexpr int kFactoryExtMax = %d;" % n, "static const short kFactoryExt[kFactoryCount][kFactoryExtMax][2] = {"]
    for e in ext:
        L.append("    {%s}," % ", ".join("{%d, %d}" % x for x in e + [(-1, 0)]))
    L += ["};", "", "} // namespace rv"]
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")
    print("factory: %d built-in programs in %d categories -> %s" % (len(PROGRAMS), len(CATEGORIES),
                                                                   os.path.relpath(out)))


if __name__ == "__main__":
    main()
