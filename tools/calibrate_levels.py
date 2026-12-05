#!/usr/bin/env python3
"""Evens out the loudness of the built-in programs: renders every one (tests/dsp_test.cpp with RV_LEVELS), then sets
each program's volume so its loudest 50 ms sits at the same RMS (or its peak at a set ceiling), and writes tools/factory_levels.json, which
tools/factory.py applies. Run it after adding or changing built-in programs:

    RV_VS_ZIP=<your own Prophet VS firmware zip> python tools/calibrate_levels.py

With RV_VS_ZIP the programs play the VS waves they were designed for (the zip is read in place, never copied).
Program volume is a plain gain after everything else, so one pass is enough. Volumes are kept within 10-100.
"""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
OUT = os.path.join(HERE, "factory_levels.json")
TARGET = 0.08        # RMS of the loudest 50 ms, with the plugin's output gain (Volume 80), at the new program volume
PEAK = 0.6           # ... unless that would put the peak above this (drums and plucks are limited by their peaks)
LO, HI = 10, 100
KEEP = {"Init Revolver": 80, "Basic Program": 80}   # the templates keep the instrument's default volume


def main():
    if not os.environ.get("RV_VS_ZIP"):
        print("note: RV_VS_ZIP not set, so the programs play Revolver's own waves instead of the VS waves")
    subprocess.check_call([sys.executable, os.path.join(HERE, "factory.py")])
    tsv = os.path.join(PROJ, "build", "levels.tsv")
    env = dict(os.environ, RV_LEVELS=tsv)
    subprocess.check_call([sys.executable, os.path.join(HERE, "run_tests.py")], env=env, stdout=subprocess.DEVNULL)
    levels = {}
    with open(tsv, encoding="utf-8") as f:
        for line in f:
            name, vol, rms, peak = line.rstrip("\n").split("\t")
            vol, rms, peak = int(vol), float(rms), float(peak)
            new = round(min(vol * TARGET / rms, vol * PEAK / peak)) if rms > 1e-6 else HI
            if name in KEEP:
                new = KEEP[name]
            levels[name] = max(LO, min(HI, new))
            flag = "" if LO <= new <= HI else "  (clamped from %d)" % new
            print("  %-18s rms %.4f  peak %.3f  volume %3d -> %3d%s" % (name, rms, peak, vol, levels[name], flag))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(levels, f, indent=1, sort_keys=True)
        f.write("\n")
    subprocess.check_call([sys.executable, os.path.join(HERE, "factory.py")])
    print("levels: %d programs -> %s" % (len(levels), os.path.relpath(OUT)))


if __name__ == "__main__":
    main()
