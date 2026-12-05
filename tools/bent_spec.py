"""bent_spec.py - Revolver's BENT page: one of the Poly Evolver's voice boards after a circuit bender got to it
(drawn by tools/bent_board.py, the family's shared board; this file only says what is on Revolver's board).

The board is the hybrid voice: the wave ROM (U1) that feeds the DSP (U2, the digital oscillators, feedback and the
delay, clocked by Y1), the delay RAM (U3), the two analog VCOs (U4, U5) with their timing caps, the lowpass / VCA
(U6) and the CPU that runs the 4 x 16 sequencer (U7). The bends:
  DATA BUS  jumpers across the wave ROM's data lines        -> shorted bits, glitching high bits in osc 3 / 4
  DSP CLK   a trimpot in the DSP's crystal oscillator       -> the digital mixer sample-and-held, down to 1/32
  TOUCH     two brass body contacts on the VCO timing caps  -> the analog pitch wanders, mains hum gets in
  X-TALK    a bodge wire between the two VCOs               -> osc 1 and 2 frequency-modulate each other
  SEQ SLIP  an alligator lead on the CPU's step clock       -> steps repeat or jump
  DLY RAM   a wire on the delay RAM's address lines         -> the taps jump around the memory, writes stall
  ROM       the wave ROM's address lines: Stock / Swap / Stuck
  BEND      the toggle that switches all of it in (down = the stock synth)
Indigo solder mask (Revolver's panel colour), a walking fish in the copper (it evolves), REV GC-8.

The indigo mask and the fish are registered here, not in bent_board.py, so that file stays identical in every
plugin (MoodRing's copy is the master).
"""

import bent_board as bb

# ---- Revolver's own mask and mascot (added to the shared board's tables at import)
bb.MASKS.setdefault("indigo", dict(sub=(18, 14, 52), pour=(50, 42, 136), hi=(62, 54, 158), hi2=(88, 80, 194),
                                   hatch=(84, 76, 188), panel=(12, 9, 36), line=(212, 208, 246),
                                   dim=(192, 188, 238), edge=(10, 7, 32), bevel=(80, 72, 176)))

_mascot_mask = bb.mascot_mask


def _fish_mask(kind, x, y, s=1.0):
    """A fish crawling out of the water on two stubby legs (Revolver's mascot: it evolves)."""
    if kind != "walking fish":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        ax, ay = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    ell(100, 60, 72, 36)                                                   # body
    poly([(160, 60), (214, 22), (204, 60), (214, 98)])                     # tail
    poly([(70, 26), (96, 2), (128, 4), (132, 28)])                         # dorsal fin
    ell(48, 52, 7, 7, 0); ell(50, 52, 3, 3)                                # eye
    poly([(28, 70), (44, 66), (40, 74)], 0)                                # mouth
    for lx, ang in ((78, -8), (122, 10)):                                  # two stubby legs, mid-stride
        poly([(lx - 9, 86), (lx + 9, 86), (lx + 12 + ang, 122), (lx - 2 + ang, 122)])
        ell(lx + 6 + ang, 124, 12, 5)                                      # feet
    extras.append((bb.bezier(T(150, 40), T(140, 60), T(140, 64), T(150, 82), 20), 2.0))   # gill line
    for k in range(4):                                                     # bubbles behind it
        dots.append((T(232 + k * 12, 50 - k * 14)[0], T(232 + k * 12, 50 - k * 14)[1], (3.4 - k * 0.5) * s))
    for sx in range(60, 150, 18):                                          # scales
        extras.append((bb.bezier(T(sx, 44), T(sx + 8, 52), T(sx + 8, 68), T(sx, 76), 12), 1.3))
    return m, extras, dots


bb.mascot_mask = _fish_mask

ROM = (196, 262)    # U1 wave ROM
DSP = (500, 300)    # U2 DSP
Y1 = (500, 206)     # its crystal
RAM = (520, 410)    # U3 delay RAM
VCO1 = (790, 258)   # U4
VCO2 = (790, 348)   # U5
VCF = (1104, 300)   # U6 lowpass / VCA
CPU = (196, 400)    # U7 CPU (sequencer)


def parts(d, lyr):
    _ = lyr
    # wave ROM and its data lines
    bb.dip(d, ROM[0], ROM[1], 28, 186, 50, ["27C512", "WAVE ROM"], print_size=12)
    bb.silk_text(d, (ROM[0] - 112, ROM[1] + 40), "U1", 13)
    bb.silk_text(d, (ROM[0] + 132, ROM[1] - 38), "D0-D7", 11, anchor="mm")
    # the DSP, its crystal and the CLK trimpot
    bb.dip(d, DSP[0], DSP[1], 40, 214, 60, ["DSP", "OSC 3/4  FB  DELAY"], print_size=12)
    bb.silk_text(d, (DSP[0] - 128, DSP[1] + 44), "U2", 13)
    bb.crystal(d, Y1[0], Y1[1], "24.576")
    bb.silk_text(d, (Y1[0] + 40, Y1[1] - 22), "Y1", 13)
    bb.trimpot(d, 410, 204, 26, 35)
    bb.silk_text(d, (410, 230), "CLK", 12, anchor="mm")
    # delay RAM
    bb.dip(d, RAM[0], RAM[1], 28, 160, 44, ["SRAM", "DELAY"], print_size=12)
    bb.silk_text(d, (RAM[0] + 96, RAM[1] + 30), "U3", 13)
    # the analog VCOs, their timing caps, TOUCH
    for k, (x, y) in enumerate((VCO1, VCO2)):
        bb.dip(d, x, y, 16, 118, 40, ["VCO %d" % (k + 1)], print_size=13)
        bb.silk_text(d, (x - 80, y + 26), "U%d" % (k + 4), 13)
        bb.film_box(d, x + 106, y, 40, 18, "1n")
        bb.silk_text(d, (x + 106, y - 22), "C%d" % (k + 11), 11, anchor="mm")
    bb.body_contact(d, 930, 210)
    bb.body_contact(d, 970, 236)
    # lowpass / VCA, rails
    bb.dip(d, VCF[0], VCF[1], 18, 120, 44, ["VCF / VCA", "2/4 POLE"], print_size=11)
    bb.silk_text(d, (VCF[0] - 80, VCF[1] + 34), "U6", 13)
    bb.electrolytic(d, 1196, 356, 12, "+15")
    bb.electrolytic(d, 1240, 356, 12, "-15")
    bb.resistor(d, 1040, 1140, 362)
    # the CPU that steps the sequencer
    bb.dip(d, CPU[0], CPU[1], 40, 186, 52, ["CPU", "SEQ 4 x 16"], print_size=12)
    bb.silk_text(d, (CPU[0] - 112, CPU[1] + 40), "U7", 13)
    bb.led(d, 316, 450, 7, col=(60, 130, 255))                             # a blue clock LED, as on the panel
    bb.silk_text(d, (330, 450), "CLK", 11, anchor="lm")


def on_tape(d, lyr):
    _ = lyr


PRODUCT = "Revolver"
TABS = ["OSC", "FILTER", "FX", "MOD", "SEQ", "PROGRAM"]
ACTIVE = 2
DEMO = {"b_data": (0.4, "40"), "b_clock": (0.3, "30"), "b_touch": (0.6, "60"), "b_xtalk": (0.25, "25"),
        "b_slip": (0.45, "45"), "b_ram": (0.0, "0"), "b_rom": (1, ""), "b_bend": (1, "")}

SPEC = dict(
    mask="indigo",
    title="REVOLVER",
    rev="REV GC-8",
    mascot=("walking fish", 622, 384, 0.5),
    seed=8,
    top=[
        dict(kind="knob", param="b_data", name="Data Bus", to=(ROM[0] + 60, ROM[1] - 30)),
        dict(kind="knob", param="b_clock", name="DSP Clk", to=(410, 192)),
        dict(kind="knob", param="b_touch", name="Touch", to=(930, 198)),
        dict(kind="knob", param="b_xtalk", name="X-Talk", to=(VCO1[0] + 40, VCO1[1] - 24), pad_dx=60),
    ],
    bottom=[
        dict(kind="knob", param="b_slip", name="Seq Slip", to=(CPU[0], CPU[1] + 30), pad_dx=100),
        dict(kind="knob", param="b_ram", name="Dly RAM", to=(RAM[0] - 40, RAM[1] + 26), pad_dx=100),
        dict(kind="seg", param="b_rom", name="ROM", options=["Stock", "Swap", "Stuck"]),
        dict(kind="toggle", param="b_bend", name="BEND"),
    ],
    traces=[
        [(ROM[0] + 93, ROM[1]), (370, ROM[1]), (388, 282), (393, 282)],                  # ROM -> DSP
        [(Y1[0], Y1[1] + 12), (Y1[0], 270)],                                              # crystal -> DSP
        [(DSP[0], DSP[1] + 30), (DSP[0], RAM[1] - 22)],                                   # DSP <-> RAM
        [(DSP[0] + 107, 300), (690, 300), (706, 284), (731, 284)],                        # DSP -> VCOs (pitch DACs)
        [(690, 300), (706, 316), (706, 348), (731, 348)],
        [(VCO1[0] + 126, VCO1[1]), (1000, VCO1[1]), (1020, 286), (1044, 286)],            # VCOs -> VCF
        [(VCO2[0] + 126, VCO2[1]), (1000, VCO2[1]), (1020, 316), (1044, 316)],
        [(CPU[0] + 93, CPU[1]), (330, CPU[1]), (360, 370), (393, 324)],                   # CPU -> DSP
        [(VCF[0] + 60, 300), (1218, 300), (1218, 330)],                                   # VCF -> rails
    ],
    parts=parts,
    tape=[(432, 466, 130, 34, -4, 41)],
    on_tape=on_tape,
    wires=[
        ((ROM[0] - 40, ROM[1] - 26), (ROM[0] - 10, 196), (ROM[0] + 40, 196), (ROM[0] + 70, ROM[1] - 26), (240, 200, 40)),
        ((ROM[0] - 60, ROM[1] + 26), (ROM[0] - 20, 330), (ROM[0] + 60, 330), (ROM[0] + 80, ROM[1] + 26), (60, 160, 236)),
        ((930, 210), (900, 240), (900, 250), (VCO1[0] + 106, VCO1[1] - 10), (236, 236, 236)),     # finger -> C11
        ((970, 236), (990, 290), (960, 330), (VCO2[0] + 106, VCO2[1] - 10), (236, 236, 236)),     # finger -> C12
        ((VCO1[0] - 40, VCO1[1] + 20), (700, 300), (700, 310), (VCO2[0] - 40, VCO2[1] - 20), (80, 200, 90)),   # X-TALK
        ((RAM[0] + 60, RAM[1] - 22), (600, 360), (660, 440), (RAM[0] + 40, RAM[1] + 22), (240, 200, 40)),       # address
    ],
    leads=[((CPU[0] + 60, CPU[1] - 26), (Y1[0] - 30, Y1[1] + 6), 80, 120, (220, 40, 40), 30)],             # step clock
    glue=[(700, 304, 14, 10)],
    kapton=[(ROM[0] + 10, 330, 34, 14, -6, 23)],
    sticker=(1196, 172),
    notes=[
        (36, 166, "short the bus", 19, -3),
        (300, 156, "slow the DSP", 19, 3),
        (870, 168, "touch me", 20, -3),
        (640, 186, "cross 'em", 19, 4),
        (40, 456, "slip!", 20, -4),
        (616, 340, "skip ram", 19, 3),
        (760, 462, "swap A0-A3", 18, -2),
        (1086, 456, "flip it", 20, -5),
    ],
    arrows=[],
    skulls=[(1238, 236, 10)],
    stars=[(30, 230), (1250, 250)],
    tag=(410, 452),
    legend=(846, 404),
)
