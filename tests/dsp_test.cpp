// Revolver DSP tests (no framework): program records, .syx import, Prophet VS wave import, every built-in program
// rendered (finite, audible, not clipping hard), the sequencer and key modes, CPU.
//   g++ -std=c++17 -O2 -Isrc tests/dsp_test.cpp -o build/dsp_test && ./build/dsp_test
// With RV_VS_ZIP pointing at the user's Prophet VS firmware zip, the wave import runs on it (read in place, never
// copied). Demo renders go to build/demo_*.wav for listening.
#include "rv_params.h"
#include "rv_synth.h"
#include "rv_store.h"
#include "rv_factory.h"
#include "rv_presets.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace rv;

static int fails = 0;
#undef near                      // windows.h defines it
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float SR = 48000.0f;
static WaveBank* gVs = nullptr;             // the user's VS waves (RV_VS_ZIP), used by every Rig once imported

// a built-in program by name (the bank is reordered by category, so never by number)
static int fac(const char* name)
{
    for (int k = 0; k < kFactoryCount; ++k)
        if (std::strcmp(kFactoryNames[k], name) == 0) return k;
    std::printf("FATAL: no built-in program \"%s\"\n", name);
    std::exit(2);
}

static void writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t)L.size(), bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2);
    u32((uint32_t)SR); u32((uint32_t)SR * 4); u16(4); u16(16); std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t)std::lround(clampf(L[i], -1.0f, 1.0f) * 32000.0f), b = (int16_t)std::lround(clampf(R[i], -1.0f, 1.0f) * 32000.0f);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

struct Rig
{
    int pv[kNumParams];
    Synth* s = new Synth();
    std::vector<float> L, R;
    Rig()
    {
        for (int i = 0; i < kNumParams; ++i) pv[i] = kParams[i].def;
        s->prepare(SR);
        if (gVs) { WaveBank& b = s->spareWaves(); b = *gVs; s->publishWaves(b); }
    }
    ~Rig() { delete s; }
    void load(const uint8_t* rec) { decodeProgram(rec, pv); }
    void loadFactory(int k) { Library none; std::string nm; programValues(none, 0, k, pv, nm); }
    // render 'blocks' of 128, return the peak; out* collects audio (plugin gain applied)
    float run(int blocks, bool& finite, std::vector<float>* oL = nullptr, std::vector<float>* oR = nullptr)
    {
        float pk = 0.0f;
        L.assign(128, 0.0f); R.assign(128, 0.0f);
        for (int b = 0; b < blocks; ++b)
        {
            std::fill(L.begin(), L.end(), 0.0f); std::fill(R.begin(), R.end(), 0.0f);
            s->render(pv, L.data(), R.data(), 128);
            for (int i = 0; i < 128; ++i)
            {
                const float g = 0.8f * 0.8f * 0.5f;   // the plugin's gain at Volume 80
                float l = L[i] * g, r = R[i] * g;
                if (!std::isfinite(l) || !std::isfinite(r)) finite = false;
                pk = std::max(pk, std::max(std::fabs(l), std::fabs(r)));
                if (oL) { oL->push_back(l); oR->push_back(r); }
            }
        }
        return pk;
    }
};

static std::vector<uint8_t> packMs(const uint8_t* d, size_t n)
{
    std::vector<uint8_t> o;
    for (size_t i = 0; i < n; i += 7)
    {
        uint8_t ms = 0;
        for (size_t k = 0; k < 7 && i + k < n; ++k) ms |= (uint8_t)(((d[i + k] >> 7) & 1) << k);
        o.push_back(ms);
        for (size_t k = 0; k < 7 && i + k < n; ++k) o.push_back(d[i + k] & 0x7F);
    }
    return o;
}

int main()
{
    // ---------- records: every built-in program decodes and re-encodes to the same bytes
    for (int k = 0; k < kFactoryCount; ++k)
    {
        int v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = kParams[i].def;
        decodeProgram(kFactory[k], v);
        uint8_t rec[kRecSize];
        encodeProgram(v, rec);
        CHECK(std::memcmp(rec, kFactory[k], kRecSize) == 0, "program %d does not round-trip", k);
    }
    // split bytes: LFO amount 150 = 50 with key sync; HPF 130 = 30 pre; key mode 20 = unison 2, high retrig
    {
        uint8_t rec[kRecSize];
        std::memcpy(rec, kFactory[0], kRecSize);
        rec[42] = 150; rec[84] = 130; rec[71] = 21; rec[103] = 7;
        int v[kNumParams];
        decodeProgram(rec, v);
        CHECK(v[P_L1AMT] == 50 && v[P_L1SYNC] == 1, "lfo amt/sync %d %d", v[P_L1AMT], v[P_L1SYNC]);
        CHECK(v[P_HPF] == 30 && v[P_HPPRE] == 1, "hpf %d %d", v[P_HPF], v[P_HPPRE]);
        CHECK(v[P_KEYGRP] == 3 && v[P_KEYPRIO] == 3, "keymode %d %d", v[P_KEYGRP], v[P_KEYPRIO]);
        CHECK(v[P_DIST] == 7 && v[P_DISTPRE] == 0, "dist");
        uint8_t back[kRecSize];
        encodeProgram(v, back);
        CHECK(back[42] == 150 && back[84] == 130 && back[71] == 21 && back[103] == 7, "split bytes re-encode");
    }

    // ---------- .syx: program + name + waveshape dumps in the documented packed format
    {
        std::vector<uint8_t> syx;
        auto msg = [&](uint8_t cmd, std::vector<uint8_t> body) {
            syx.insert(syx.end(), {0xF0, 0x01, 0x20, 0x01, cmd});
            syx.insert(syx.end(), body.begin(), body.end());
            syx.push_back(0xF7);
        };
        std::vector<uint8_t> b = {2, 5};
        auto pk = packMs(kFactory[3], kRecSize);
        CHECK(pk.size() == 220, "packed program is %zu bytes", pk.size());
        b.insert(b.end(), pk.begin(), pk.end());
        msg(0x02, b);
        std::vector<uint8_t> nm = {2, 5};
        for (char c : std::string("Test Name 123   ")) nm.push_back((uint8_t)c);
        msg(0x11, nm);
        uint8_t wv[256];
        for (int i = 0; i < 128; ++i) { int16_t s = (int16_t)(std::sin(i * 2 * M_PI / 128) * 30000); wv[2 * i] = (uint8_t)(s & 0xFF); wv[2 * i + 1] = (uint8_t)((s >> 8) & 0xFF); }
        auto pw = packMs(wv, 256);
        CHECK(pw.size() == 293, "packed wave is %zu bytes", pw.size());
        std::vector<uint8_t> wb = {100};
        wb.insert(wb.end(), pw.begin(), pw.end());
        msg(0x0A, wb);
        Library lib;
        WaveBank* w = new WaveBank();
        builtinWaves(*w);
        bool wc = false;
        SyxResult r = importSyx(syx, lib, *w, wc);
        CHECK(r.programs == 1 && r.names == 1 && r.waves == 1 && wc, "syx %d %d %d", r.programs, r.names, r.waves);
        CHECK(lib.used[2][5] && std::memcmp(lib.slot[2][5].rec, kFactory[3], kRecSize) == 0, "syx program bytes");
        CHECK(slotName(lib.slot[2][5]) == "Test Name 123", "syx name '%s'", slotName(lib.slot[2][5]).c_str());
        CHECK(std::fabs(w->w[100][32] - 30000.0f / 32768.0f) < 1e-3f, "syx wave %f", w->w[100][32]);
        delete w;
    }

    // ---------- Prophet VS firmware: the user's zip if given
    if (const char* zip = std::getenv("RV_VS_ZIP"))
    {
        Library lib;
        WaveBank* w = new WaveBank();
        builtinWaves(*w);
        bool wc = false, pc = false;
        std::string msg = importFile(zip, lib, *w, wc, pc);
        std::printf("VS import: %s\n", msg.c_str());
        CHECK(wc && w->fromRom == 1, "VS waves not imported: %s", msg.c_str());
        // wave 1 is a cosine to 12 bits
        double err = 0;
        for (int i = 0; i < 128; ++i) err = std::max(err, std::fabs(w->w[0][i] - std::cos(i * 2 * M_PI / 128) * 2047.0 / 2048.0));
        CHECK(err < 2.0 / 2048.0, "VS wave 1 is not the cosine (err %g)", err);
        CHECK(std::fabs(w->w[96][5] - w->w[0][5]) < 1e-9f, "user wave 97 = copy of 1");
        bool blank = true;
        for (int i = 0; i < 128; ++i) blank = blank && std::fabs(w->w[94][i]) < 0.01f;
        CHECK(blank, "VS wave 95 (VS 126) should be the blank wave");
        // the save / load cycle
        CHECK(saveWaves("build/test_waves.dat", *w), "save waves");
        WaveBank* w2 = new WaveBank();
        CHECK(loadWaves("build/test_waves.dat", *w2) && std::memcmp(w2->w, w->w, sizeof(w->w)) == 0 && w2->fromRom, "load waves");
        delete w2;
        gVs = w;                                 // kept: the programs below play the VS waves
    }
    else std::printf("VS import: skipped (set RV_VS_ZIP)\n");

    // ---------- every built-in program: a chord, held then released
    for (int k = 0; k < kFactoryCount; ++k)
    {
        Rig r;
        r.loadFactory(k);
        bool fin = true;
        std::vector<float> L, R;
        const int notes[3] = {48, 55, 60};
        const bool mono = r.pv[P_KEYGRP] != 0;
        for (int i = 0; i < (mono ? 1 : 3); ++i) r.s->noteOn(r.pv, notes[i], 100);
        float pk = r.run(375 * 3 / 2, fin, &L, &R);
        for (int i = 0; i < 3; ++i) r.s->noteOff(r.pv, notes[i]);
        pk = std::max(pk, r.run(375, fin, &L, &R));
        double rms = 0; for (float x : L) rms += x * x; rms = std::sqrt(rms / L.size());
        std::printf("  %-18s peak %.3f  rms %.4f\n", kFactoryNames[k], pk, rms);
        CHECK(fin, "%s: not finite", kFactoryNames[k]);
        CHECK(pk > 0.02f, "%s: (nearly) silent, peak %f", kFactoryNames[k], pk);
        CHECK(pk < 2.5f, "%s: far too loud, peak %f", kFactoryNames[k], pk);
        char fn[96];
        std::snprintf(fn, sizeof(fn), "build/demo_%03d.wav", k + 1);
        writeWav(fn, L, R);
    }

    // ---------- loudness of every built-in program, for tools/calibrate_levels.py (RV_LEVELS=<output file>)
    // Played the way the category is meant to be: one key for mono patches and drums, a chord for the rest; held
    // longer for pads, drones, effects and sequences. Written per program: name, program volume, the loudest 50 ms
    // RMS (both channels), the peak.
    if (const char* lvPath = std::getenv("RV_LEVELS"))
    {
        std::FILE* lf = std::fopen(lvPath, "w");
        CHECK(lf != nullptr, "cannot write %s", lvPath);
        for (int k = 0; lf && k < kFactoryCount; ++k)
        {
            Rig r;
            r.loadFactory(k);
            const std::string cat = kCategoryNames[kFactoryCategory[k]];
            const bool drum = cat == "Drums & Perc", bass = cat == "Bass";
            const bool longHold = cat == "Pad" || cat == "Drones & Atmos" || cat == "FX & Texture" || cat == "Sequence & Arp";
            const bool mono = r.pv[P_KEYGRP] != 0 || drum;
            const int chord[3] = {bass ? 36 : 48, 55, 60};
            const int keys[3] = {drum ? 60 : chord[0], chord[1], chord[2]};
            const int held = drum ? 120 : longHold ? 1500 : 750;    // blocks of 128
            bool fin = true;
            std::vector<float> L, R;
            for (int i = 0; i < (mono ? 1 : 3); ++i) r.s->noteOn(r.pv, keys[i], 100);
            r.run(held, fin, &L, &R);
            for (int i = 0; i < 3; ++i) r.s->noteOff(r.pv, keys[i]);
            r.run(250, fin, &L, &R);
            const size_t w = (size_t)(SR * 0.05f);
            double best = 0, acc = 0, peak = 0;
            for (size_t i = 0; i < L.size(); ++i)
            {
                acc += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
                peak = std::max(peak, (double)std::max(std::fabs(L[i]), std::fabs(R[i])));
                if (i >= w) acc -= 0.5 * ((double)L[i - w] * L[i - w] + (double)R[i - w] * R[i - w]);
                if (i + 1 >= w) best = std::max(best, acc / (double)w);
            }
            std::fprintf(lf, "%s\t%d\t%.6f\t%.6f\n", kFactoryNames[k], r.pv[P_PROGVOL], std::sqrt(std::max(best, 0.0)), peak);
        }
        if (lf) std::fclose(lf);
    }

    // ---------- output pan: the firmware's gain pairs (osc 1 alone is the left channel)
    {
        const float want[7] = {1.0f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f, 0.0f};
        for (int p = 0; p < 7; ++p)
        {
            Rig r;
            r.loadFactory(fac("Basic Program"));
            r.pv[P_PAN] = p; r.pv[P_O2LEVEL] = 0; r.pv[P_O3LEVEL] = 0; r.pv[P_O4LEVEL] = 0;
            r.s->noteOn(r.pv, 60, 100);
            bool fin = true;
            std::vector<float> L, R;
            r.run(100, fin, &L, &R);
            double el = 0, er = 0;
            for (size_t i = L.size() / 2; i < L.size(); ++i) { el += L[i] * L[i]; er += R[i] * R[i]; }
            const double share = std::sqrt(el) / (std::sqrt(el) + std::sqrt(er) + 1e-12);
            CHECK(std::fabs(share - want[p]) < 0.01, "pan %d: left share %.3f, want %.2f", p, share, want[p]);
        }
    }
    // ---------- free-running sequencer: voice 1 plays it, a key plays on another voice
    {
        Rig r;
        r.loadFactory(fac("Seq Bassline"));          // Seq Bassline, switched to the free-running trigger
        r.pv[P_TRIGGER] = 0;
        r.pv[P_SEQCLOCK] = 0;
        bool fin = true;
        r.s->setSeqRun(r.pv, true);
        float pk = r.run(375, fin);
        CHECK(r.s->seqRunning() && pk > 0.02f, "free sequencer silent (%f)", pk);
        r.s->setSeqRun(r.pv, false);
        CHECK(!r.s->seqRunning(), "sequencer did not stop");
    }
    // ---------- unison: all voices sound
    {
        Rig r;
        r.loadFactory(fac("Unison Monster"));
        r.s->noteOn(r.pv, 40, 120);
        bool fin = true;
        r.run(50, fin);
        CHECK(r.s->activeVoices() == r.pv[P_VOICES], "unison voices %d", r.s->activeVoices());
    }
    // ---------- voices go idle after release
    {
        Rig r;
        r.loadFactory(fac("Stereo Brass"));
        r.pv[P_D1AMT] = 0;
        r.s->noteOn(r.pv, 60, 100);
        bool fin = true;
        r.run(100, fin);
        r.s->noteOff(r.pv, 60);
        r.run(1500, fin);
        CHECK(r.s->activeVoices() == 0, "voice still active after release (%d)", r.s->activeVoices());
    }
    // ---------- pitch: osc 1 alone, sawtooth, open filter: note 69 must be 440 Hz
    {
        Rig r;
        r.loadFactory(fac("Basic Program"));
        r.s->noteOn(r.pv, 69, 100);
        bool fin = true;
        std::vector<float> L, R;
        r.run(400, fin, &L, &R);
        int cross = 0;
        for (size_t i = 24000; i + 1 < L.size(); ++i) if (L[i] <= 0.0f && L[i + 1] > 0.0f) ++cross;
        const double hz = cross / ((L.size() - 24001) / (double)SR);
        CHECK(std::fabs(hz - 440.0) < 4.0, "note 69 plays %.1f Hz", hz);
        std::printf("  pitch check: note 69 -> %.1f Hz\n", hz);
    }

    // ---------- modulators 5-8 and the on/off keys: velocity -> all osc frequency, +48 half semitones = 2 octaves
    for (int pass = 0; pass < 3; ++pass)
    {
        Rig r;
        r.loadFactory(fac("Basic Program"));
        const int srcP = pass == 2 ? P_M2SRC : P_M5SRC, amtP = pass == 2 ? P_M2AMT : P_M5AMT;
        const int dstP = pass == 2 ? P_M2DEST : P_M5DEST, onP = pass == 2 ? P_M2ON : P_M5ON;
        r.pv[srcP] = 19; r.pv[amtP] = 99 + 48; r.pv[dstP] = 5; r.pv[onP] = pass == 0 ? 1 : 0;
        r.s->noteOn(r.pv, 69, 127);
        bool fin = true;
        std::vector<float> L, R;
        r.run(400, fin, &L, &R);
        int cross = 0;
        for (size_t i = 24000; i + 1 < L.size(); ++i) if (L[i] <= 0.0f && L[i + 1] > 0.0f) ++cross;
        const double hz = cross / ((L.size() - 24001) / (double)SR), want = pass == 0 ? 1760.0 : 440.0;
        CHECK(std::fabs(hz - want) < want * 0.01, "mod slot pass %d plays %.1f Hz, want %.0f", pass, hz, want);
    }

    // ---------- wave morph: A > B at 0 / 100 equals the plain waves, 50 is neither; scan passes the waves between
    {
        auto render = [](int a, int b, int morph, int scan, std::vector<float>& out) {
            Rig r;
            r.loadFactory(fac("Basic Program"));
            r.pv[P_O1LEVEL] = 0; r.pv[P_O3LEVEL] = 100; r.pv[P_O3SHAPE] = a; r.pv[P_O3WAVEB] = b;
            r.pv[P_O3MORPH] = morph; r.pv[P_O3SCAN] = scan; r.pv[P_PAN] = 0; r.pv[P_VCAR] = 0;
            r.s->noteOn(r.pv, 45, 127);
            bool fin = true;
            std::vector<float> R;
            r.run(60, fin, &out, &R);
        };
        auto diff = [](const std::vector<float>& x, const std::vector<float>& y) {
            double d = 0, e = 0;
            for (size_t i = 2000; i < x.size(); ++i) { d += (x[i] - y[i]) * (x[i] - y[i]); e += x[i] * x[i]; }
            return std::sqrt(d / std::max(1e-12, e));
        };
        std::vector<float> wa, wb, m0, m100, m50, s100, s0, mid, w7;
        render(3, 11, 0, 0, m0); render(3, 3, 0, 0, wa); render(11, 11, 0, 0, wb); render(3, 11, 100, 0, m100);
        render(3, 11, 50, 0, m50); render(3, 11, 100, 1, s100); render(3, 11, 0, 1, s0); render(3, 11, 50, 1, mid); render(7, 7, 0, 0, w7);
        CHECK(diff(m0, wa) < 1e-4 && diff(m100, wb) < 1e-3, "A > B ends: %g %g", diff(m0, wa), diff(m100, wb));
        CHECK(diff(m50, wa) > 0.05 && diff(m50, wb) > 0.05, "A > B at 50 is neither wave");
        CHECK(diff(s0, wa) < 1e-4 && diff(s100, wb) < 1e-3, "scan ends: %g %g", diff(s0, wa), diff(s100, wb));
        CHECK(diff(mid, w7) < 1e-3, "scan at 50 between waves 4 and 12 is wave 8 (%g)", diff(mid, w7));
    }
    // ---------- osc morph: analog only / digital only silence the other pair; Osc Morph as a destination
    {
        auto level = [](int morph, bool analogOnly) {
            Rig r;
            r.loadFactory(fac("Basic Program"));
            r.pv[P_PAN] = 0; r.pv[P_O1LEVEL] = analogOnly ? 60 : 0; r.pv[P_O3LEVEL] = analogOnly ? 0 : 60; r.pv[P_OSCMORPH] = morph;
            r.s->noteOn(r.pv, 57, 127);
            bool fin = true;
            return r.run(80, fin);
        };
        CHECK(level(100, true) > 0.03f && level(100, false) > 0.03f, "osc morph centre: both pairs sound");
        CHECK(level(200, true) < 1e-4f && level(200, false) > 0.03f, "digital only: analog silent (%g)", level(200, true));
        CHECK(level(0, false) < 1e-4f && level(0, true) > 0.03f, "analog only: digital silent (%g)", level(0, false));
        Rig r;
        r.loadFactory(fac("Basic Program"));
        r.pv[P_PAN] = 0; r.pv[P_OSCMORPH] = 200;                 // digital only; velocity pulls it back to both
        r.pv[P_VELAMT] = 0; r.pv[P_VELDEST] = kOrigDests + 3;
        r.s->noteOn(r.pv, 57, 127);
        bool fin = true;
        CHECK(r.run(80, fin) > 0.03f, "Osc Morph destination moves the morph");
        // the sequencer's own numbering: 76.. are the extras, 69 stays the clock
        CHECK(seqDest(20) == 20 && seqDest(69) == 0 && seqDest(75) == 0 && seqDest(76) == D_WM3 && seqDest(79) == D_OMORPH, "seq dest map");
    }

    // ---------- the instrument's measured curves (Morpho-PE docs/FIRMWARE.md) and the envelope built on them
    {
        auto near = [](double a, double b, double tol) { return std::fabs(a - b) <= tol * std::fabs(b); };
        CHECK(near(envRampSeconds(0), 0.001, 0.01) && near(envRampSeconds(100), 10.0, 0.04) && near(envRampSeconds(110), 44.739, 0.01),
              "attack ramp %g %g %g", envRampSeconds(0), envRampSeconds(100), envRampSeconds(110));
        CHECK(near(envTauSeconds(0), 0.000278, 0.02) && near(envTauSeconds(110), 9.32, 0.01), "decay tau %g %g", envTauSeconds(0), envTauSeconds(110));
        CHECK(envDelaySeconds(0) == 0.0f && near(envDelaySeconds(1), 0.0245, 0.01) && near(envDelaySeconds(100), 18.13, 0.01),
              "env 3 delay %g %g", envDelaySeconds(1), envDelaySeconds(100));
        CHECK(near(12.0 / glideSemisPerSec(1), 0.00614, 0.02) && near(12.0 / glideSemisPerSec(99), 0.783, 0.02),
              "glide octave %g s at 1, %g s at 99", 12.0 / glideSemisPerSec(1), 12.0 / glideSemisPerSec(99));
        CHECK(near(hpHz(99), 21551, 0.001) && near(hpHz(87), 10775.5, 0.001), "highpass %g", hpHz(99));
        CHECK(distGain(1) == 1.0f && near(distGain(20), 32.44, 0.001) && near(distGain(99), 1659, 0.001), "dist gain %g", distGain(99));
        CHECK(near(lfoHz(0), 0.0333, 0.01) && near(lfoHz(31), 1.0, 0.01) && near(lfoHz(90), 8.1758, 0.001) && near(lfoHz(150), 261.63, 0.01),
              "lfo %g %g %g", lfoHz(0), lfoHz(31), lfoHz(150));
        CHECK(near(amtLfo(100), 1.0, 1e-6) && near(amtLfo(5), 300.0 / 25600, 1e-4) && near(amtLfo(16), 0.16, 1e-4), "amtLfo %g", amtLfo(5));
        CHECK(near(amtS99(72), 0.72, 1e-6) && near(amtS99(-99), -1.26, 1e-4) && amtS99(0) == 0.0f, "amtS99 %g", amtS99(99));
        CHECK(kUnisonCents[0][3] == 3 && kUnisonCents[1][3] == 8, "unison table");
        CHECK(std::fabs(envCurveInv(envCurve(0.37f)) - 0.37f) < 1e-4f && std::fabs(envCurve(1.0f) - 1.0f) < 1e-5f, "env curve inverse");
        // linear attack at 50 takes envRampSeconds(50); exponential decay falls to 1/e of the way in tau; release 4x slower
        const float dt = 16.0f / 48000.0f;
        Env e;
        e.gateOn(0.0f, true);
        float t = 0.0f;
        while (e.st == Env::Attack && t < 5.0f) { e.tick(50, 50, 0.0f, 50, true, dt); t += dt; }
        CHECK(near(t, envRampSeconds(50), 0.02), "linear attack %g s, want %g", t, envRampSeconds(50));
        Env x;
        x.gateOn(0.0f, false);
        while (x.st == Env::Attack) x.tick(0, 50, 0.0f, 50, false, dt);
        t = 0.0f;
        while (x.v > 0.36788f && t < 5.0f) { x.tick(0, 50, 0.0f, 50, false, dt); t += dt; }
        CHECK(near(t, envTauSeconds(50), 0.05), "exp decay to 1/e in %g s, want %g", t, envTauSeconds(50));
        Env y;
        y.gateOn(0.0f, false);
        y.v = 1.0f; y.st = Env::Sustain;
        y.gateOff();
        t = 0.0f;
        while (y.v > 0.36788f && t < 5.0f) { y.tick(0, 50, 1.0f, 50, false, dt); t += dt; }
        CHECK(near(t, 4.0 * envTauSeconds(50), 0.05), "exp release to 1/e in %g s, want %g", t, 4.0 * envTauSeconds(50));
        // a retrigger in the attack carries on from the current level (no drop)
        Env z;
        z.gateOn(0.0f, false);
        for (int i = 0; i < 20; ++i) z.tick(60, 50, 0.5f, 50, false, dt);
        const float before = z.v;
        z.gateOn(0.0f, false);
        z.tick(60, 50, 0.5f, 50, false, dt);
        CHECK(z.v >= before && z.v - before < 0.05f, "retrigger jumped from %g to %g", before, z.v);
    }

    // ---------- grunge: the digital mixer wraps round instead of saturating, so the sound changes
    {
        auto renderG = [](int grunge, std::vector<float>& out) {
            std::vector<float> unused;
            Rig r;
            r.loadFactory(fac("Grunge Bass"));     // Grunge Bass: tuned feedback 72
            r.pv[P_GRUNGE] = grunge; r.pv[P_FBLEVEL] = 100; r.pv[P_O3LEVEL] = 100; r.pv[P_DIST] = 0;
            r.s->noteOn(r.pv, 36, 120);
            bool fin = true;
            r.run(200, fin, &out, &unused);
            return fin;
        };
        std::vector<float> g0, g1;
        const bool f0 = renderG(0, g0), f1 = renderG(1, g1);
        double d = 0.0;
        for (size_t i = 0; i < g0.size() && i < g1.size(); ++i) d += std::fabs(g0[i] - g1[i]);
        CHECK(f0 && f1 && d / (double)g0.size() > 1e-3, "grunge on/off sound the same (%g)", d / (double)g0.size());
    }

    // ---------- BENT (0.6.0): Bend Off ignores every bend (bit-identical); each bend alone changes the sound, stays sane
    {
        auto render = [&](const char* prog, int bendOn, int which, int val, std::vector<float>& out, float& pk) {
            Rig r;
            r.loadFactory(fac(prog));
            r.pv[P_D1AMT] = 40; r.pv[P_D1TIME] = 60;          // the delay runs, so Dly RAM has memory to bend
            r.pv[P_O3LEVEL] = 60; r.pv[P_O4LEVEL] = 60;       // the digital pair sounds, for Data Bus / DSP Clk / ROM
            if (which < 0) { for (int i = 0; i < 6; ++i) r.pv[P_B_DATA + i] = 100; r.pv[P_B_ROM] = 2; }
            else r.pv[which] = val;
            r.pv[P_B_BEND] = bendOn;
            r.pv[P_TRIGGER] = 0; r.pv[P_SEQCLOCK] = 0;
            r.s->setSeqRun(r.pv, true);
            r.s->noteOn(r.pv, 48, 100);
            r.s->noteOn(r.pv, 55, 100);
            bool fin = true;
            std::vector<float> unused;
            pk = r.run(500, fin, &out, &unused);
            return fin;
        };
        for (const char* prog : {"Seq Bassline", "Unison Monster", "Basic Program"})
        {
            std::vector<float> a, b;
            float pa = 0, pb = 0;
            render(prog, 0, P_VOLUME, 80, a, pa);
            render(prog, 0, -1, 0, b, pb);
            CHECK(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0,
                  "%s: Bend Off with every bend turned up is not the stock sound", prog);
        }
        std::vector<float> stock;
        float ps = 0;
        render("Seq Bassline", 1, P_VOLUME, 80, stock, ps);
        const int which[7] = {P_B_DATA, P_B_CLOCK, P_B_TOUCH, P_B_XTALK, P_B_SLIP, P_B_RAM, P_B_ROM};
        const int vals[7] = {100, 100, 100, 100, 100, 100, 1};
        for (int k = 0; k < 8; ++k)
        {
            std::vector<float> o;
            float pk = 0;
            const bool fin = k < 7 ? render("Seq Bassline", 1, which[k], vals[k], o, pk) : render("Seq Bassline", 1, P_B_ROM, 2, o, pk);
            double d = 0.0;
            for (size_t i = 0; i < o.size() && i < stock.size(); ++i) d += std::fabs(o[i] - stock[i]);
            d /= (double)std::max<size_t>(1, o.size());
            CHECK(fin && pk < 3.0f, "bend %d: not finite or too loud (%f)", k, pk);
            CHECK(d > 1e-4, "bend %d does nothing (%g)", k, d);
        }
        // Bend On with every knob at 0 and ROM Stock is the stock sound too
        std::vector<float> z;
        float pz = 0;
        render("Seq Bassline", 0, P_VOLUME, 80, z, pz);
        CHECK(z.size() == stock.size() && std::memcmp(z.data(), stock.data(), z.size() * sizeof(float)) == 0,
              "Bend On with nothing bent changes the sound");
    }

    // ---------- CPU: 8 voices of the heaviest program (all oscillators, delay, feedback, distortion)
    {
        Rig r;
        r.loadFactory(fac("Unison Monster"));
        r.pv[P_KEYGRP] = 0; r.pv[P_VOICES] = 8;
        r.pv[P_D1AMT] = 30; r.pv[P_D2AMT] = 30; r.pv[P_D3AMT] = 30; r.pv[P_FBLEVEL] = 50; r.pv[P_HPF] = 20;
        r.pv[P_LPAMOD] = 30; r.pv[P_FM43] = 30; r.pv[P_RM34] = 30;
        for (int i = 0; i < 8; ++i) r.s->noteOn(r.pv, 40 + i * 3, 100);
        bool fin = true;
        auto t0 = std::chrono::steady_clock::now();
        const int blocks = 375 * 10;                  // 10 s of audio
        r.run(blocks, fin);
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU: 8 voices, 10 s of audio in %.3f s (%.2f %% of one core)\n", sec, sec * 10.0);
        CHECK(fin, "CPU test not finite");
    }
    {
        Rig r;
        r.loadFactory(fac("Unison Monster"));
        r.pv[P_KEYGRP] = 0; r.pv[P_VOICES] = 8;
        r.pv[P_D1AMT] = 30; r.pv[P_D2AMT] = 30; r.pv[P_D3AMT] = 30; r.pv[P_FBLEVEL] = 50; r.pv[P_HPF] = 20;
        for (int i = 0; i < 6; ++i) r.pv[P_B_DATA + i] = 70;
        r.pv[P_B_ROM] = 1; r.pv[P_B_BEND] = 1;
        for (int i = 0; i < 8; ++i) r.s->noteOn(r.pv, 40 + i * 3, 100);
        bool fin = true;
        auto t0 = std::chrono::steady_clock::now();
        r.run(375 * 10, fin);
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU: 8 voices fully bent, 10 s of audio in %.3f s (%.2f %% of one core)\n", sec, sec * 10.0);
        CHECK(fin, "bent CPU test not finite");
    }

    std::printf(fails ? "DSP TESTS FAILED: %d\n" : "DSP tests: all passed\n", fails);
    return fails ? 1 : 0;
}
