#!/usr/bin/env python3
"""Revolver: generate, test, build and check everything with Akai's MPC Plugin SDK.

    python tools/build_all.py          parameters + programs, DSP tests, native build, skin + previews,
                                       native + arm32 + arm64, validation, host_sim, zip
    python tools/build_all.py test     parameters + programs, DSP tests only
    python tools/build_all.py native   ... and the native plugin (compile check)

Run it with a Python that has Pillow (the skin is drawn from code). The project lives in <sdk>/plugins/Revolver; set
MPC_SDK=/path/to/mpc-plugin-builder-sdk to build it from anywhere else. Works on Windows, macOS and Linux.
On Linux / WSL, tools/check_linux.sh adds the sanitizer, arm32 import and end-to-end checks.

RV_VS_ZIP=<your own Prophet VS firmware zip> also runs the wave-import test on it (read in place, never copied; the
decoded waves go to build/test_waves.dat, which stays out of the repo). Without it, a zip
whose name matches "*VS*Firmware*.zip" in your Downloads folder is used if there is one; otherwise the test is
skipped.
"""
import glob
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
NAME = "Revolver"
SLUG = "revolver"
# The pick-lists open over the page, so the validator sees them crossing the Q-Link frames underneath: expected (they
# only show while "Open List" names them). Those warnings are counted; any other warning stops the build.
LIST_WARNING = 'cuts through the control "list '


def step(title, cmd, cwd=None):
    print("== " + title, flush=True)
    r = subprocess.call(cmd, cwd=cwd)
    if r != 0:
        sys.exit("FAILED: " + title)


def find_vs_zip():
    if os.environ.get("RV_VS_ZIP"):
        return
    for c in sorted(glob.glob(os.path.join(os.path.expanduser("~"), "Downloads", "*VS*Firmware*.zip"))):
        os.environ["RV_VS_ZIP"] = c
        print("(VS wave-import test: using your %s, read in place)" % os.path.basename(c))
        return


def main():
    if not os.path.isfile(os.path.join(SDK, "tools", "build.py")):
        sys.exit("No MPC Plugin SDK at %s: put this folder in <sdk>/plugins/ or set MPC_SDK." % SDK)
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    step("parameters and built-in programs (tools/spec.py -> src/rv_params.h, tools/factory.py -> src/rv_factory.h)",
         [sys.executable, os.path.join(HERE, "gen_params.py")], cwd=PROJ)
    subprocess.check_call([sys.executable, os.path.join(HERE, "factory.py")], cwd=PROJ)
    find_vs_zip()
    step("DSP tests (zig c++ -O2, like the device build; demo renders in build/demo_*.wav)",
         [sys.executable, os.path.join(HERE, "run_tests.py")])
    if mode == "test":
        return
    build = [sys.executable, os.path.join(SDK, "tools", "build.py"), PROJ]
    shutil.rmtree(os.path.join(PROJ, "skins"), ignore_errors=True)
    step("native build (parameter list for the skin)", build + ["--target", "native"])
    if mode == "native":
        return
    step("skin: Poly Evolver-style panel pages",
         [sys.executable, os.path.join(HERE, "make_skin.py"), os.path.join(PROJ, "build", "params.json"),
          os.path.join(PROJ, "skins"), "--preview", os.path.join(PROJ, "docs", "skin-preview")])

    print("== native + arm32 + arm64, validate", flush=True)
    r = subprocess.run(build, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    with open(os.path.join(PROJ, "build", "validate.log"), "w", encoding="utf-8") as f:
        f.write(r.stdout)
    lines = r.stdout.splitlines()
    listw = [ln for ln in lines if LIST_WARNING in ln]
    for ln in lines:
        if LIST_WARNING not in ln:
            print(ln)
    if r.returncode != 0:
        sys.exit("FAILED: native + arm32 + arm64, validate (log: build/validate.log)")
    print("(%d of the validator warnings are pick-lists lying over Q-Link frames, by design)" % len(listw))
    other = [ln for ln in lines if re.search(r"\bWARN", ln) and LIST_WARNING not in ln]
    if other:
        sys.exit("FAILED: %d unexpected validator warning(s), see above and build/validate.log" % len(other))

    ext = ".dll" if os.name == "nt" else (".dylib" if sys.platform == "darwin" else ".so")
    host = os.path.join(SDK, ".sdk-tools", "host_sim" + (".exe" if os.name == "nt" else ""))
    step("host_sim (the MPC host's load sequence and quirks)",
         [host, os.path.join(PROJ, "build", "native", SLUG + ext), "test", "--wav", os.path.join(PROJ, "build", "test.wav")])
    shutil.rmtree(os.path.join(PROJ, "dist"), ignore_errors=True)
    step("package (dist/)", [sys.executable, os.path.join(SDK, "tools", "package.py"), PROJ,
                             "--out", os.path.join(PROJ, "dist")])
    print("\nOutput: " + os.path.join(PROJ, "build", "GreasyCratez - VST - " + NAME))


if __name__ == "__main__":
    main()
