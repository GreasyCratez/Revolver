// rv_synth.h - Revolver's voices and their control: the Poly Evolver voice (left/right analog oscillators 1/2,
// digital oscillators 3/4, noise, two lowpass filters, VCA, output pan, highpass, tuned feedback, distortion with
// noise gate, three-tap delay, output hack), its 3 envelopes, 4 LFOs, 4 modulators, the fixed controller routes, the
// 4 x 16 step sequencer, the key modes and voice assignment.
//
// SPDX-License-Identifier: MIT
//
// Signal flow (manual p. 13, panel order): [osc 1 + osc 3 (+ring) + noise | osc 2 + osc 4 (+ring) + noise]
//   + tuned feedback + delay feedback 2 -> lowpass L | R -> VCA -> output pan -> highpass -> (tuned feedback tap)
//   -> distortion (+gate) -> delay (mono in, 3 taps out to both sides, feedback 1) -> output hack -> program volume.
// Modulation: every source is added in the destination's own units (docs/ENGINE.md): an amount of 99 on a full
// source moves a destination 99 of its steps; oscillator / feedback frequency steps are half semitones, as the
// sequencer's are.
#pragma once
#include "rv_params.h"
#include "rv_dsp.h"
#include "rv_waves.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace rv {

// destination numbers (manual p. 72)
enum Dest : int {
    D_O1F = 1, D_O2F, D_O3F, D_O4F, D_OAF, D_O1L, D_O2L, D_O3L, D_O4L, D_OAL, D_NOISE, D_EXTIN, D_PW1, D_PW2, D_PWA,
    D_FM43, D_FM34, D_RM43, D_RM34, D_LP, D_SPLIT, D_RES, D_HP, D_VCA, D_PAN, D_FBF, D_FBA, D_DT1, D_DT2, D_DT3,
    D_DTA, D_DA1, D_DA2, D_DA3, D_DAA, D_DFB1, D_DFB2, D_LF1, D_LF2, D_LF3, D_LF4, D_LFA, D_LA1, D_LA2, D_LA3, D_LA4,
    D_LAA, D_E1A, D_E2A, D_E3A, D_EAA, D_E1AT, D_E2AT, D_E3AT, D_EAAT, D_E1D, D_E2D, D_E3D, D_EAD, D_E1R, D_E2R,
    D_E3R, D_EAR, D_LPL, D_LPR, D_RESL, D_RESR, D_DIST,
    // Revolver's own (not on the original): wave morph of osc 3 / 4 / both, analog <> digital osc morph
    D_WM3, D_WM4, D_WMA, D_OMORPH, D_NUM
};
constexpr int kSeqClockDest = 69;      // sequencer-only destination: clock multiplier

// Modulation depth per destination: the destination steps a full-scale source moves at full amount (an LFO at amount
// 100, or a -99..+99 amount of 72 / 0.72, see amtLfo / amtS99), as measured in the instrument's DSP (Morpho-PE's
// docs/FIRMWARE.md sections 6 and 11). In Revolver's own units: oscillator and feedback frequency steps are half
// semitones (100 = 50 semitones), pan steps are 0.06 of a position (78.5 = 4.7 positions). Negative: a positive amount
// shortens the time (delay times, envelope rates). Distortion: 100 adds 200 to the gain. Lowpass (56 semitones) is an
// estimate (it goes through the voice CPU's calibration); split and Revolver's own morph destinations keep 100.
static const float kDepth[D_NUM] = {
    0,
    100, 100, 100, 100, 100,                 // osc 1-4 / all frequency
    78.5f, 78.5f, 78.5f, 78.5f, 78.5f,       // osc 1-4 / all level
    78.5f, 78.5f,                            // noise, ext in level
    155, 155, 155,                           // pulse width 1, 2, all
    78.5f, 78.5f, 78.5f, 78.5f,              // FM 4>3, 3>4, ring 4>3, 3>4
    56, 100, 100, 50, 78.5f, 78.5f,          // lowpass, split, resonance, highpass, VCA level, pan
    100, 100,                                // feedback frequency, level
    -50, -50, -50, -50,                      // delay 1-3 / all time
    78.5f, 78.5f, 78.5f, 78.5f, 78.5f, 100,  // delay 1-3 / all amount, feedback 1, feedback 2
    100, 100, 100, 100, 100,                 // LFO 1-4 / all frequency
    100, 100, 100, 100, 100,                 // LFO 1-4 / all amount
    99, 78.5f, 99, 99,                       // filter / amp / env 3 / all envelope amount
    -50, -50, -50, -50,                      // attacks
    -50, -50, -50, -50,                      // decays
    -50, -50, -50, -50,                      // releases
    56, 56, 100, 100,                        // left / right lowpass, left / right resonance
    100,                                     // distortion
    100, 100, 100, 100                       // wave morph 3 / 4 / all, osc morph (Revolver's)
};
static_assert(sizeof(kDepth) / sizeof(kDepth[0]) == D_NUM, "one depth per destination");

// Unison detune per voice in cents (the instrument's main-CPU table): Unison 1 -1 +1 -3 +3, Unison 2 -3 +3 -8 +8;
// voices 5-8 repeat it.
static const float kUnisonCents[2][4] = {{-1, 1, -3, 3}, {-3, 3, -8, 8}};

// The DSP's full scale for the back half of the voice (distortion clip, noise gate, output hack). A voice peaks near it.
constexpr float kDspFS = 1.0f;
// Full scale of the digital mixer (osc 3 / 4, ring mod, tuned feedback, delay feedback 2): it saturates there, or with
// Grunge on wraps round (integer overflow, as the instrument's DSP does). Two oscillators at full level fit.
constexpr float kMixFS = 2.0f;

// A sequencer destination value -> modulation destination (0 = none). The sequencer's list is the original's 0-68,
// its own 69-75 (clock, MIDI out), then Revolver's extras from 76.
inline int seqDest(int v)
{
    if (v < kOrigDests) return v;
    if (v < kOrigDests + 7) return 0;
    return kOrigDests + (v - (kOrigDests + 7));
}

struct Controllers
{
    float bend = 0.0f, wheel = 0.0f, pressure = 0.0f, breath = 0.0f, foot = 0.0f, expr = 0.0f, bright = 0.0f;
    float ccVolume = 1.0f;
    bool sustain = false;
};

// ---------------------------------------------------------------------------------------------------------------
// Sequencer: 4 x 16 steps; one runner per voice (gated modes) plus the free-running one.
// ---------------------------------------------------------------------------------------------------------------
struct SeqRunner
{
    bool running = false, gate = false, once = false, finishing = false;
    int pos[4] = {0, 0, 0, 0};
    float val[4] = {0, 0, 0, 0};
    double phase = 0.0;          // 0..1 within the current step
    int stepNo = 0;              // steps played since start (swing alternation)
    bool rest = false;
    Rng brng;                    // BENT Seq Slip's own random state (the stock sequencer never draws from it)

    void stop() { running = false; gate = false; finishing = false; }
    void resetPos() { for (int s = 0; s < 4; ++s) pos[s] = 0; phase = 0.0; stepNo = 0; finishing = false; }

    // read the step values at the current positions and move on; returns true if the step gates (not a rest)
    bool takeStep(const int* pv)
    {
        bool wrapped1 = false;
        // BENT Seq Slip: the step clock glitches; a step repeats, or all four sequences jump to a random step
        if (pv[P_B_BEND] && pv[P_B_SLIP] > 0 && brng.unit() < (float)pv[P_B_SLIP] * 0.005f)
        {
            if (brng.next() & 0x100) { const int j = (int)(brng.next() >> 9) & 15; for (int s = 0; s < 4; ++s) pos[s] = j; }
            else for (int s = 0; s < 4; ++s) pos[s] = (pos[s] + 15) & 15;
        }
        for (int s = 0; s < 4; ++s)
        {
            int v = pv[P_S1_1 + s * 16 + pos[s]];
            if (v == 101) { pos[s] = 0; v = pv[P_S1_1 + s * 16]; if (s == 0) wrapped1 = true; }
            if (v <= 100) val[s] = (float)v;
            if (s == 0) rest = v == 102;
            pos[s] = (pos[s] + 1) & 15;
            if (s == 0 && pos[0] == 0) wrapped1 = true;
        }
        if (once && wrapped1) finishing = true;
        ++stepNo;
        return !rest;
    }

    void start(const int* pv, bool fromTop)
    {
        if (fromTop) resetPos();
        running = true;
        phase = 0.0;
        gate = takeStep(pv);
    }

    // Advance by dt seconds; step = seconds per step. gateOn / gateOff report edges in this call.
    void advance(const int* pv, double dt, double step, int swing, bool& gateOn, bool& gateOff)
    {
        gateOn = gateOff = false;
        if (!running) return;
        double len = step;
        if (swing) len *= (stepNo & 1) ? (swing == 2 ? 4.0 / 3.0 : 7.0 / 6.0) : (swing == 2 ? 2.0 / 3.0 : 5.0 / 6.0);
        double ph = phase + dt / std::max(1e-4, len);
        if (gate && phase < 0.5 && ph >= 0.5) { gate = false; gateOff = true; }
        if (ph >= 1.0)
        {
            if (finishing) { stop(); gateOff = gateOff || gate; gate = false; return; }
            ph -= std::floor(ph);
            if (gate) { gateOff = true; }
            gate = takeStep(pv);
            if (gate) gateOn = true;
            if (ph >= 0.5 && gate) { gate = false; gateOff = true; }
        }
        phase = ph;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Voice
// ---------------------------------------------------------------------------------------------------------------
struct Voice
{
    // identity / keys
    int note = -1;               // MIDI note (or -1: no key, e.g. the free sequencer voice)
    float vel = 0.8f;
    bool held = false, sustained = false, legato = false, active = false, started = false;
    float detune = 0.0f;         // unison spread in semitones
    uint32_t age = 0;
    bool seqVoice = false;       // gets the sequencer's values this block

    // oscillators
    AnalogOsc a1, a2;
    WaveOsc w3, w4;
    float o3 = 0.0f, o4 = 0.0f;
    float glide[4] = {0, 0, 0, 0};
    bool glideInit = false;
    float slop[4] = {0, 0, 0, 0}, slopT[4] = {0, 0, 0, 0};
    float dtPrev[4] = {0, 0, 0, 0}, lvPrev[4] = {0, 0, 0, 0};
    float wmPrev[2] = {0, 0};
    int wmA[2] = {-1, -1}, wmB[2] = {-1, -1};

    // filters / amp
    Ladder fl, fr;
    Hp2 h1l, h2l, h1r, h2r;
    float gPrevL = 0.1f, gPrevR = 0.1f, vcaPrev = 0.0f;
    Env fenv, aenv, env3;
    Lfo lfo[4];
    float lfoOut[4] = {0, 0, 0, 0};
    float md[D_NUM] = {0}, mdPrev[D_NUM] = {0};

    // tuned feedback
    std::vector<float> fbL, fbR;
    int fbW = 0;
    float fbLast[2] = {0, 0};
    float fbPer = 100.0f;
    // distortion noise gate (the instrument's: open / hold / fade)
    int gateState = 0, gateHold = 0;
    float gatePeak = 0.0f, gateGain = 0.0f, gateFade = 0.0f, gateFrom = 0.0f;
    // delay
    std::vector<float> dly;
    int dW = 0;
    float dT[3] = {1000, 1000, 1000};
    float tapSum = 0.0f;
    float dcxL = 0.0f, dcxR = 0.0f;
    // housekeeping
    float quietSec = 0.0f;
    Rng rng;
    SeqRunner seq;
    // BENT (0.6.0): the bends' own state and random generator, so the stock sound never changes
    Rng brng;
    float bTouch = 0.0f, bTouchT = 0.0f, bHumPh = 0.0f, bHumPh2 = 0.0f, bxs1 = 0.0f, bClk = 0.0f, bHoldL = 0.0f, bHoldR = 0.0f;
    int bRamMask = 0, bRamStall = 0;

    void prepare(float sr, uint32_t seed)
    {
        fbL.assign(4096, 0.0f);
        fbR.assign(4096, 0.0f);
        dly.assign((size_t)(sr * 1.02f) + 8, 0.0f);
        rng.s = 0x1234567u + seed * 0x9E3779B9u;
        brng.s = 0xB3E7C0DEu + seed * 0x85EBCA6Bu;
        seq.brng.s = 0x5EC5u + seed * 0xC2B2AE35u;
        for (auto& l : lfo) l.ph = rng.unit();
        reset();
    }

    void reset()
    {
        std::fill(fbL.begin(), fbL.end(), 0.0f);
        std::fill(fbR.begin(), fbR.end(), 0.0f);
        std::fill(dly.begin(), dly.end(), 0.0f);
        fl.reset(); fr.reset(); h1l.reset(); h2l.reset(); h1r.reset(); h2r.reset();
        fenv.kill(); aenv.kill(); env3.kill();
        active = started = held = sustained = false;
        note = -1;
        tapSum = 0.0f; dcxL = dcxR = 0.0f; fbLast[0] = fbLast[1] = 0.0f;
        gateState = gateHold = 0; gatePeak = gateGain = gateFade = gateFrom = 0.0f;
        glideInit = false;
        bTouch = bTouchT = bxs1 = bClk = bHoldL = bHoldR = 0.0f;
        bRamMask = bRamStall = 0;
        seq.stop();
    }

    void trigger(const int* pv, float sr)
    {
        (void)sr;
        const bool lin = pv[P_ENVSHAPE] != 0;
        fenv.gateOn(0.0f, lin);
        aenv.gateOn(0.0f, lin);
        env3.gateOn(envDelaySeconds((float)pv[P_E3DELAY]), lin);
        for (int i = 0; i < 4; ++i)
            if (pv[P_L1SYNC + i]) lfo[i].ph = 0.0f;
        active = started = true;
        quietSec = 0.0f;
    }

    void release()
    {
        fenv.gateOff(); aenv.gateOff(); env3.gateOff();
    }

    static inline float velScale(int amt, float vel) { float a = (float)amt * 0.01f; return 1.0f - a + a * vel; }

    // -------------------------------------------------------------------------------------------------------
    // one control block: modulation + kCtl samples of audio, added into L / R
    // -------------------------------------------------------------------------------------------------------
    void render(const int* pv, const WaveBank& wb, const Controllers& ctl, const SeqRunner* sq, double stepSec,
                float sr, float* outL, float* outR, int n)
    {
        const float dt = (float)n / sr;
        const bool lin = pv[P_ENVSHAPE] != 0;

        // ----- LFOs (rates / amounts from last block's modulation)
        for (int i = 0; i < 4; ++i)
        {
            const int f = pv[P_L1FREQ + lfoOff(i)];
            float hz;
            if (f > 150) hz = kLfoSyncCyclesPerStep[std::min(9, f - 151)] / (float)stepSec;
            else hz = lfoHz((float)f + mdPrev[D_LF1 + i] + mdPrev[D_LFA]);
            lfoOut[i] = lfo[i].tick(hz, pv[P_L1SHAPE + lfoOff(i)], dt, rng);
        }
        // ----- envelopes
        // rate value: parameter plus modulation (kDepth makes a positive amount shorten the stage)
        auto T = [&](int base, int d1, int dAll) { return clampf((float)pv[base] + mdPrev[d1] + mdPrev[dAll], 0.0f, 110.0f); };
        const float fe = fenv.tick(T(P_LPA, D_E1AT, D_EAAT), T(P_LPD, D_E1D, D_EAD), pv[P_LPS] * 0.01f,
                                   T(P_LPR, D_E1R, D_EAR), lin, dt);
        const float ae = aenv.tick(T(P_VCAA, D_E2AT, D_EAAT), T(P_VCAD, D_E2D, D_EAD), pv[P_VCAS] * 0.01f,
                                   T(P_VCAR, D_E2R, D_EAR), lin, dt);
        const float e3 = env3.tick(T(P_E3A, D_E3AT, D_EAAT), T(P_E3D, D_E3D, D_EAD), pv[P_E3S] * 0.01f,
                                   T(P_E3R, D_E3R, D_EAR), lin, dt);

        // ----- sources (manual p. 74)
        float src[25];
        src[0] = 0.0f;
        for (int s = 0; s < 4; ++s) src[1 + s] = (sq ? sq->val[s] : 0.0f) * 0.01f;
        for (int i = 0; i < 4; ++i) src[5 + i] = lfoOut[i];
        src[9] = fe; src[10] = ae; src[11] = e3; src[12] = 0.0f; src[13] = 0.0f;
        src[14] = ctl.bend; src[15] = ctl.wheel; src[16] = ctl.pressure; src[17] = ctl.breath; src[18] = ctl.foot;
        src[19] = vel; src[20] = note >= 0 ? (float)note / 127.0f : 0.0f; src[21] = ctl.expr;
        src[22] = rng.bipolar(); src[23] = o3; src[24] = o4;

        // ----- routing, in destination units
        float m[D_NUM];
        std::fill(m, m + D_NUM, 0.0f);
        // add: in destination steps (the sequencer); addS: a source times an amount fraction, scaled by kDepth
        auto add = [&](int dest, float v) { if (dest > 0 && dest < D_NUM) m[dest] += v; };
        auto addS = [&](int dest, float v) { if (dest > 0 && dest < D_NUM) m[dest] += v * kDepth[dest]; };
        for (int i = 0; i < 4; ++i)
        {
            const float amt = clampf((float)pv[P_L1AMT + lfoOff(i)] + mdPrev[D_LA1 + i] + mdPrev[D_LAA], 0.0f, 100.0f);
            addS(pv[P_L1DEST + lfoOff(i)], lfoOut[i] * amtLfo(amt));
        }
        addS(pv[P_E3DEST], e3 * velScale(pv[P_E3VEL], vel)
                               * amtS99((float)(pv[P_E3AMT] - 99) + mdPrev[D_E3A] + mdPrev[D_EAA]));
        // modulators 1-4 (the original's) and 5-8 (Revolver's), each with an on/off key: source, amount, dest, on
        static const int ms[8][4] = {{P_M1SRC, P_M1AMT, P_M1DEST, P_M1ON}, {P_M2SRC, P_M2AMT, P_M2DEST, P_M2ON},
                                     {P_M3SRC, P_M3AMT, P_M3DEST, P_M3ON}, {P_M4SRC, P_M4AMT, P_M4DEST, P_M4ON},
                                     {P_M5SRC, P_M5AMT, P_M5DEST, P_M5ON}, {P_M6SRC, P_M6AMT, P_M6DEST, P_M6ON},
                                     {P_M7SRC, P_M7AMT, P_M7DEST, P_M7ON}, {P_M8SRC, P_M8AMT, P_M8DEST, P_M8ON}};
        for (auto& r : ms)
            if (pv[r[3]]) addS(pv[r[2]], src[std::min(24, pv[r[0]])] * amtS99((float)(pv[r[1]] - 99)));
        addS(pv[P_VELDEST], vel * amtS99((float)(pv[P_VELAMT] - 99)));
        addS(pv[P_WHLDEST], ctl.wheel * amtS99((float)(pv[P_WHLAMT] - 99)));
        addS(pv[P_PRSDEST], ctl.pressure * amtS99((float)(pv[P_PRSAMT] - 99)));
        addS(pv[P_BRTHDEST], ctl.breath * amtS99((float)(pv[P_BRTHAMT] - 99)));
        addS(pv[P_FOOTDEST], ctl.foot * amtS99((float)(pv[P_FOOTAMT] - 99)));
        if (sq) for (int s = 0; s < 4; ++s) add(seqDest(pv[P_S1DEST + s]), sq->val[s]);
        std::copy(m, m + D_NUM, md);

        // ----- oscillator pitches
        const int xp = pv[P_XPOSE];
        const float bend = ctl.bend * (float)pv[P_BEND];
        float dtOsc[4];
        int gl[4] = {pv[P_O1GLIDE], pv[P_O2GLIDE], pv[P_O3GLIDE], pv[P_O4GLIDE]};
        const int fr_[4] = {P_O1FREQ, P_O2FREQ, P_O3FREQ, P_O4FREQ};
        const float keyNote = (note >= 0 && xp > 0) ? (float)(note + xp - 37) + detune : 0.0f;
        // ----- BENT (Bend on only): control-rate parts of the bends
        const bool bent = pv[P_B_BEND] != 0;
        float tPitch = 0.0f, humAmt = 0.0f, xt = 0.0f, clkStep = 1.0f, dGl = 0.0f;
        int dMask = 0, rom = 0, ramMask = 0;
        bool ramStall = false;
        if (bent)
        {
            // Touch: a finger on the VCOs' timing caps -> slow wander (to +-2.5 semitones) and a 50 Hz wobble + hum
            const float tc = (float)pv[P_B_TOUCH] * 0.01f;
            if (tc > 0.0f)
            {
                if (brng.unit() < dt * (1.0f + 6.0f * tc)) bTouchT = brng.bipolar() * tc * tc * 2.5f;
                bTouch += (bTouchT - bTouch) * std::min(1.0f, dt * (2.0f + 10.0f * tc));
                bHumPh += 50.0f * dt;
                bHumPh -= std::floor(bHumPh);
                tPitch = bTouch + 0.15f * tc * std::sin(2.0f * kPi * bHumPh);
                humAmt = tc * tc * 0.08f;
            }
            // X-Talk: osc 1 and 2 frequency-modulate each other
            const float xc = (float)pv[P_B_XTALK] * 0.01f;
            xt = xc * xc * 1.4f;
            // DSP Clk: the digital mixer runs at 1/1 .. 1/32 of the rate (sample and hold)
            const float cc = (float)pv[P_B_CLOCK] * 0.01f;
            clkStep = 1.0f / (1.0f + 31.0f * cc * cc);
            // Data Bus: shorted data lines (more as it turns) and random high-bit glitches
            static const int kDataMask[12] = {0, 0x001, 0x003, 0x009, 0x019, 0x059, 0x0D9, 0x1D9, 0x3D9, 0x7D9, 0x7DB, 0xFDB};
            const int db = pv[P_B_DATA];
            dMask = kDataMask[std::min(11, (db * 11 + 50) / 100)];
            dGl = db > 0 ? (float)(db * db) * 2e-7f : 0.0f;
            rom = std::min(2, std::max(0, pv[P_B_ROM]));
            // Dly RAM: an address line of the delay memory shorted now and then; writes stall (the memory repeats)
            const float rc = (float)pv[P_B_RAM] * 0.01f;
            if (rc > 0.0f)
            {
                if (brng.unit() < dt * (0.5f + 12.0f * rc)) bRamMask = brng.unit() < 0.35f ? 0 : (256 << (int)((brng.next() >> 9) % 7));
                if (bRamStall > 0) --bRamStall;
                else if (brng.unit() < dt * 6.0f * rc * rc) bRamStall = 4 + (int)((brng.next() >> 9) % (uint32_t)(8 + 120 * rc));
                ramMask = bRamMask;
                ramStall = bRamStall > 0;
            }
        }
        for (int i = 0; i < 4; ++i)
        {
            float target = gl[i] >= 200 ? 0.0f : keyNote;
            if (!glideInit) glide[i] = target;
            int g = gl[i];
            const bool fingered = g > 100 && g < 200;
            if (fingered) g -= 99;
            if (g <= 0 || g >= 200 || (fingered && !legato)) glide[i] = target;
            else
            {
                // constant speed in semitones, as the instrument's voice CPU glides
                const float step = glideSemisPerSec((float)g) * dt, dg = target - glide[i];
                glide[i] = std::fabs(dg) <= step ? target : glide[i] + (dg > 0.0f ? step : -step);
            }
            // slop: slow random drift, up to about 3 cents per step of Osc Slop
            if (pv[P_SLOP] > 0)
            {
                if (rng.unit() < dt * 2.0f) slopT[i] = rng.bipolar() * 0.03f * (float)pv[P_SLOP];
                slop[i] += (slopT[i] - slop[i]) * std::min(1.0f, dt * 3.0f);
            }
            else slop[i] = 0.0f;
            float semis = (float)pv[fr_[i]] + (float)(pv[fr_[i] + 1] - 50) * 0.01f + glide[i] + bend + slop[i]
                          + 0.5f * (m[D_O1F + i] + m[D_OAF]);
            if (bent && i < 2) semis += tPitch;
            dtOsc[i] = std::min(0.45f, noteHz(semis) / sr);
        }
        glideInit = true;

        // shapes / levels
        auto lvl = [&](int p, int d) { return clampf((float)pv[p] + m[d] + m[D_OAL], 0.0f, 100.0f) * 0.01f; };
        // osc morph: fades the analog pair out towards one end and the digital pair out towards the other
        const float bal = clampf((float)(pv[P_OSCMORPH] - 100) + m[D_OMORPH], -100.0f, 100.0f) * 0.01f;
        const float ga = bal > 0.0f ? 1.0f - bal : 1.0f, gd = bal < 0.0f ? 1.0f + bal : 1.0f;
        const float lv[4] = {lvl(P_O1LEVEL, D_O1L) * ga, lvl(P_O2LEVEL, D_O2L) * ga, lvl(P_O3LEVEL, D_O3L) * gd, lvl(P_O4LEVEL, D_O4L) * gd};
        const int sh1 = pv[P_O1SHAPE], sh2 = pv[P_O2SHAPE];
        const float pw1 = sh1 >= 3 ? clampf((float)(sh1 - 3) + m[D_PW1] + m[D_PWA], 0.0f, 99.0f) * 0.01f : 0.5f;
        const float pw2 = sh2 >= 3 ? clampf((float)(sh2 - 3) + m[D_PW2] + m[D_PWA], 0.0f, 99.0f) * 0.01f : 0.5f;
        int wv3 = pv[P_O3SHAPE], wv4 = pv[P_O4SHAPE];
        if (sq && pv[P_O3SEQ] > 0) wv3 = std::max(0, (int)sq->val[pv[P_O3SEQ] - 1] - 1);
        if (sq && pv[P_O4SEQ] > 0) wv4 = std::max(0, (int)sq->val[pv[P_O4SEQ] - 1] - 1);
        // wave morph: wave A (Shape, or the sequenced wave) towards wave B, straight or scanning the waves between
        const float* WA[2];
        const float* WB[2];
        float mixT[2];
        {
            const int wa[2] = {std::min(127, wv3), std::min(127, wv4)};
            static const int wbp[2] = {P_O3WAVEB, P_O4WAVEB}, mp[2] = {P_O3MORPH, P_O4MORPH}, sp[2] = {P_O3SCAN, P_O4SCAN};
            for (int k = 0; k < 2; ++k)
            {
                float f = clampf((float)pv[mp[k]] + m[D_WM3 + k] + m[D_WMA], 0.0f, 100.0f) * 0.01f;
                int ia = wa[k], ib = pv[wbp[k]];
                if (pv[sp[k]] && ia != ib)
                {
                    const float pos = (float)ia + f * (float)(ib - ia);
                    const int lo = std::max(0, std::min(126, (int)std::floor(pos)));
                    f = clampf(pos - (float)lo, 0.0f, 1.0f);
                    ia = lo; ib = lo + 1;
                }
                if (ia != wmA[k] || ib != wmB[k]) { wmPrev[k] = f; wmA[k] = ia; wmB[k] = ib; }   // new pair: no ramp
                WA[k] = wb.w[ia]; WB[k] = wb.w[ib]; mixT[k] = f;
            }
        }
        const bool morph3 = mixT[0] != 0.0f || wmPrev[0] != 0.0f, morph4 = mixT[1] != 0.0f || wmPrev[1] != 0.0f;
        const float fm43 = clampf((float)pv[P_FM43] + m[D_FM43], 0.0f, 100.0f) * 0.03f;
        const float fm34 = clampf((float)pv[P_FM34] + m[D_FM34], 0.0f, 100.0f) * 0.03f;
        const float rm43 = clampf((float)pv[P_RM43] + m[D_RM43], 0.0f, 100.0f) * 0.01f * gd;
        const float rm34 = clampf((float)pv[P_RM34] + m[D_RM34], 0.0f, 100.0f) * 0.01f * gd;
        const float nz = clampf((float)pv[P_NOISE] + m[D_NOISE], 0.0f, 100.0f) * 0.01f;
        const bool sync = pv[P_SYNC] != 0;

        // ----- lowpass
        const bool four = pv[P_POLES] != 0;
        const float fenvAmt = ((float)(pv[P_LPENV] - 99) + m[D_E1A] + m[D_EAA]) * fe * velScale(pv[P_LPVEL], vel);
        const float key = note >= 0 ? (float)note + (gl[0] < 200 ? glide[0] - keyNote : 0.0f) : 0.0f;   // glided (osc 1)
        const float cut = (float)pv[P_LPFREQ] + m[D_LP] + key * (float)pv[P_LPKEY] * (1.0f / 72.0f) + fenvAmt + ctl.bright;
        const float split = clampf((float)pv[P_LPSPLIT] + m[D_SPLIT], 0.0f, 100.0f) * 0.36f;
        const float nyq = 0.45f * sr;
        auto gOf = [&](float nt) { return fastTan(kPi * std::min(noteHz(clampf(nt, 0.0f, 150.0f)), nyq) / sr); };
        const float gL = gOf(cut + split + m[D_LPL]), gR = gOf(cut - split + m[D_LPR]);
        const float resB = (float)pv[P_LPRES] + m[D_RES];
        const float kmax = four ? 4.25f : 1.9f;
        const float kL = clampf((resB + m[D_RESL]) * 0.01f, 0.0f, 1.0f) * kmax;
        const float kR = clampf((resB + m[D_RESR]) * 0.01f, 0.0f, 1.0f) * kmax;
        const float amod = clampf((float)pv[P_LPAMOD], 0.0f, 100.0f) * (0.48f / 12.0f);   // 100 = +-48 semitones
        const float comp = 1.0f + (four ? 0.35f : 0.15f) * (kL + kR) * 0.5f;

        // ----- amp, pan
        const float vca = clampf((float)pv[P_VCALVL] + m[D_VCA]
                                 + ae * ((float)pv[P_VCAENV] + m[D_E2A] + m[D_EAA]) * velScale(pv[P_VCAVEL], vel), 0.0f, 100.0f) * 0.01f;
        // output pan, as the instrument's firmware does it: each setting is a fixed (pa, pb) gain pair, pa = how much
        // of the left channel (osc 1 / 3) goes left and of the right channel (osc 2 / 4) goes right, pb the crossfeed;
        // modulation adds to pa and takes the same off pb (78.5 at full = 0.785 of full scale, about 4.7 positions)
        static const float kPanA[7] = {1.0f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f, 0.0f};
        const float pa = clampf(kPanA[std::min(std::max(pv[P_PAN], 0), 6)] + m[D_PAN] * 0.01f, 0.0f, 1.0f), pb = 1.0f - pa;

        // ----- highpass (post only: the Poly Evolver's pre position filters the external input, which an MPC
        //       instrument does not have)
        const bool hpOn = pv[P_HPF] > 0 && !pv[P_HPPRE];
        float hg = 0.0f;
        if (hpOn) hg = fastTan(kPi * std::min(hpHz(clampf((float)pv[P_HPF] + m[D_HP], 0.0f, 99.0f)), nyq) / sr);

        // ----- tuned feedback
        const float fbHz = noteHz(24.0f + (float)pv[P_FBFREQ] + 0.5f * m[D_FBF]);
        const float fbPerT = clampf(sr / fbHz, 2.0f, 4000.0f);
        const float fbLv = clampf((float)pv[P_FBLEVEL] + m[D_FBA], 0.0f, 100.0f) * 0.01f;
        const bool grunge = pv[P_GRUNGE] != 0;

        // ----- distortion
        // the instrument's gain table into a hard clip at full scale; modulation adds to the gain (2 per step). Setting 1
        // is the noise gate alone. Makeup (not on the instrument, where the clipped signal is much louder than the clean
        // one): 1 / gain up to 2, then fixed, so a program's peak stays near its clean level as the knob turns and only
        // the clipped, squarer sound grows.
        const bool distOn = pv[P_DIST] > 0 && !pv[P_DISTPRE];
        const float dGain = clampf(distGain((float)pv[P_DIST]) + 2.0f * m[D_DIST], 1.0f, 2000.0f);
        const float dOut = 1.0f / std::min(dGain, 2.0f);
        // noise gate times at 48 kHz on the instrument
        const int gateHoldN = (int)(2048.0f * sr / 48000.0f);
        const float gateFadeN = 8192.0f * sr / 48000.0f;

        // ----- delay
        float tgt[3], amt[3];
        static const int dtp[3] = {P_D1TIME, P_D2TIME, P_D3TIME}, dap[3] = {P_D1AMT, P_D2AMT, P_D3AMT};
        for (int i = 0; i < 3; ++i)
        {
            const int t = pv[dtp[i]];
            float sec;
            if (t > 150)
            {
                sec = (float)(kDlySyncSteps[std::min(15, t - 151)] * stepSec);
                while (sec > 1.0f) sec *= 0.5f;
            }
            else sec = delaySeconds((float)t + m[D_DT1 + i] + m[D_DTA]);
            tgt[i] = clampf(sec * sr, 1.0f, (float)dly.size() - 4.0f);
            amt[i] = clampf((float)pv[dap[i]] + m[D_DA1 + i] + m[D_DAA], 0.0f, 100.0f) * 0.01f;
        }
        const float dfb1 = clampf((float)pv[P_DFB1] + m[D_DFB1], 0.0f, 100.0f) * 0.0099f;
        const float dfb2 = clampf((float)pv[P_DFB2] + m[D_DFB2], 0.0f, 100.0f) * 0.0099f;
        const bool dlyOn = amt[0] + amt[1] + amt[2] > 0.0f || tapSum != 0.0f;

        // ----- hack, volume
        const int hack = pv[P_HACK];
        // the instrument masks the 16-bit output word: hack h keeps 16 - h bits of full scale kDspFS
        const float hq = hack > 0 ? (float)(1 << (15 - hack)) / kDspFS : 0.0f;
        const float pvol = (float)pv[P_PROGVOL] * 0.01f;

        // ----- audio
        const float inv = 1.0f / (float)n;
        const float hR2a = 1.847759f, hR2b = 0.765367f;
        const int dsz = (int)dly.size();
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float)(i + 1) * inv;
            float d[4];
            for (int k = 0; k < 4; ++k) d[k] = dtPrev[k] + (dtOsc[k] - dtPrev[k]) * t;
            // oscillators: 2 (master) before 1 (slave)
            bool w2, w1; float f2 = 0.0f, f1 = 0.0f;
            if (bent && xt > 0.0f) d[1] = clampf(d[1] * (1.0f + xt * bxs1), 1e-6f, 0.45f);
            const float s2 = a2.tick(d[1], sh2 < 3 ? sh2 : 3, pw2, w2, f2);
            if (bent && xt > 0.0f) d[0] = clampf(d[0] * (1.0f + xt * s2), 1e-6f, 0.45f);
            const float s1 = a1.tick(d[0], sh1 < 3 ? sh1 : 3, pw1, w1, f1, (sync && w2) ? f2 : -1.0f);
            bxs1 = s1;
            float s3, s4;
            if (bent && rom > 0)
            {
                s3 = morph3 ? w3.tick2Rom(WA[0], WB[0], wmPrev[0] + (mixT[0] - wmPrev[0]) * t, d[2] * (1.0f + fm43 * o4), rom)
                            : w3.tickRom(WA[0], d[2] * (1.0f + fm43 * o4), rom);
                s4 = morph4 ? w4.tick2Rom(WA[1], WB[1], wmPrev[1] + (mixT[1] - wmPrev[1]) * t, d[3] * (1.0f + fm34 * o3), rom)
                            : w4.tickRom(WA[1], d[3] * (1.0f + fm34 * o3), rom);
            }
            else
            {
                s3 = morph3 ? w3.tick2(WA[0], WB[0], wmPrev[0] + (mixT[0] - wmPrev[0]) * t, d[2] * (1.0f + fm43 * o4))
                            : w3.tick(WA[0], d[2] * (1.0f + fm43 * o4));
                s4 = morph4 ? w4.tick2(WA[1], WB[1], wmPrev[1] + (mixT[1] - wmPrev[1]) * t, d[3] * (1.0f + fm34 * o3))
                            : w4.tick(WA[1], d[3] * (1.0f + fm34 * o3));
            }
            if (bent && (dMask != 0 || dGl > 0.0f))
            {
                // the wave ROM's data bus: a 12-bit word with some lines shorted, and now and then a high bit flipped
                auto bus = [&](float x) {
                    int u = (int)(clampf(x, -1.0f, 1.0f) * 2047.0f) + 2048;
                    u ^= dMask;
                    if (brng.unit() < dGl) u ^= 0x100 << ((brng.next() >> 9) & 3);
                    return (float)((u & 4095) - 2048) * (1.0f / 2047.0f);
                };
                s3 = bus(s3);
                s4 = bus(s4);
            }
            const float l1 = lvPrev[0] + (lv[0] - lvPrev[0]) * t, l2 = lvPrev[1] + (lv[1] - lvPrev[1]) * t;
            const float l3 = lvPrev[2] + (lv[2] - lvPrev[2]) * t, l4 = lvPrev[3] + (lv[3] - lvPrev[3]) * t;
            o3 = s3; o4 = s4;
            const float noise = nz != 0.0f ? rng.bipolar() * nz : 0.0f;
            // tuned feedback read (fractional)
            fbPer += (fbPerT - fbPer) * 0.002f;
            float rp = (float)fbW - fbPer;
            if (rp < 0.0f) rp += 4096.0f;
            int ri = (int)rp; float rf = rp - (float)ri;
            const float fbrL = fbL[ri & 4095] + (fbL[(ri + 1) & 4095] - fbL[ri & 4095]) * rf;
            const float fbrR = fbR[ri & 4095] + (fbR[(ri + 1) & 4095] - fbR[ri & 4095]) * rf;
            // digital mixer: osc 3 / 4, ring mod, tuned feedback and delay feedback 2 summed at full scale kMixFS;
            // it saturates there (the feedback softly), or with Grunge on the sum wraps round (integer overflow)
            const float dfb = dfb2 * tapSum;
            float digL, digR;
            if (grunge)
            {
                auto wrap = [](float x) { return x - 2.0f * kMixFS * std::floor((x + kMixFS) * (0.5f / kMixFS)); };
                digL = wrap(s3 * l3 + s3 * s4 * rm43 + fbrL * fbLv * 1.75f + dfb);
                digR = wrap(s4 * l4 + s4 * s3 * rm34 + fbrR * fbLv * 1.75f + dfb);
            }
            else
            {
                digL = clampf(s3 * l3 + s3 * s4 * rm43 + fastTanh(fbrL * fbLv * 1.75f) + dfb, -kMixFS, kMixFS);
                digR = clampf(s4 * l4 + s4 * s3 * rm34 + fastTanh(fbrR * fbLv * 1.75f) + dfb, -kMixFS, kMixFS);
            }
            if (bent && clkStep < 1.0f)
            {
                bClk += clkStep;
                if (bClk >= 1.0f) { bClk -= 1.0f; bHoldL = digL; bHoldR = digR; }
                digL = bHoldL; digR = bHoldR;
            }
            float inL = s1 * l1 + noise + digL;
            float inR = s2 * l2 + noise + digR;
            if (bent && humAmt > 0.0f)
            {
                // mains hum picked up by the finger: a buzzy 50 Hz (rectified, so 100 Hz rich)
                bHumPh2 += 50.0f / sr;
                if (bHumPh2 >= 1.0f) bHumPh2 -= 1.0f;
                const float x = 2.0f * bHumPh2 - 1.0f;
                const float hum = humAmt * (1.0f - 2.0f * x * x);
                inL += hum; inR += hum;
            }
            // lowpass
            float gl_ = gPrevL + (gL - gPrevL) * t, gr_ = gPrevR + (gR - gPrevR) * t;
            if (amod != 0.0f)
            {
                gl_ = std::min(gl_ * fastExp2(amod * s1), 8.0f);
                gr_ = std::min(gr_ * fastExp2(amod * s2), 8.0f);
            }
            float yL = fl.run(inL * 0.7f, gl_, kL, four) * comp;
            float yR = fr.run(inR * 0.7f, gr_, kR, four) * comp;
            // VCA, pan
            const float g = vcaPrev + (vca - vcaPrev) * t;
            yL *= g; yR *= g;
            float L = pa * yL + pb * yR, R = pb * yL + pa * yR;
            // highpass
            if (hpOn)
            {
                L = h2l.run(h1l.run(L, hg, hR2a), hg, hR2b);
                R = h2r.run(h1r.run(R, hg, hR2a), hg, hR2b);
            }
            // tuned feedback write
            fbL[fbW] = L; fbR[fbW] = R;
            fbW = (fbW + 1) & 4095;
            // distortion + gate
            if (distOn)
            {
                // noise gate, keyed from the left channel before the distortion (the instrument's): open while a sample
                // reaches 122/32768 of full scale, held 2048 samples after the last one, then shut at once, or, if the
                // loudest sample since it opened stayed under 409/32768, faded out over 8192 samples
                const float a = std::fabs(L) * (32768.0f / kDspFS);
                if (a > gatePeak) gatePeak = a;
                if (a >= 122.0f) { gateState = 1; gateHold = 0; gateGain = 1.0f; }
                else if (gateState == 1 && ++gateHold >= gateHoldN)
                {
                    if (gatePeak <= 409.0f)
                    {
                        gateState = 2; gateFade = gateFadeN;
                        gateFrom = std::min(1.0f, (55.0f * gatePeak + 1792.0f) * (1.0f / 32768.0f));
                        gateGain = gateFrom;
                    }
                    else { gateState = 0; gateGain = 0.0f; gatePeak = 0.0f; }
                }
                else if (gateState == 2)
                {
                    gateFade -= 1.0f;
                    gateGain = gateFade > 0.0f ? gateFrom * gateFade / gateFadeN : 0.0f;
                    if (gateFade <= 0.0f) { gateState = 0; gatePeak = 0.0f; }
                }
                if (dGain > 1.0f)
                {
                    L = clampf(L * dGain, -kDspFS, kDspFS) * dOut;
                    R = clampf(R * dGain, -kDspFS, kDspFS) * dOut;
                }
                L *= gateGain; R *= gateGain;
            }
            // delay
            if (dlyOn)
            {
                float in = 0.5f * (L + R) + dfb1 * tapSum;
                in = fastTanh(in);
                if (!ramStall) dly[dW] = in;
                float sum = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    dT[k] += (tgt[k] - dT[k]) * 0.0015f;
                    if (amt[k] == 0.0f) continue;
                    float p = (float)dW - dT[k];
                    if (p < 0.0f) p += (float)dsz;
                    int pi = (int)p; float pf = p - (float)pi;
                    if (ramMask) { pi ^= ramMask; while (pi >= dsz) pi -= dsz; }
                    const int pj = pi + 1 < dsz ? pi + 1 : 0;
                    sum += amt[k] * (dly[pi] + (dly[pj] - dly[pi]) * pf);
                }
                if (++dW >= dsz) dW = 0;
                tapSum = std::fabs(sum) < 1e-9f ? 0.0f : sum;
                L += sum; R += sum;
            }
            // hack
            if (hack > 0)
            {
                L = std::floor(clampf(L, -1.0f, 1.0f) * hq + 0.5f) / hq;
                R = std::floor(clampf(R, -1.0f, 1.0f) * hq + 0.5f) / hq;
            }
            L *= pvol; R *= pvol;
            // AC coupling, like the original's outputs (about 8 Hz)
            dcxL += 0.0011f * (L - dcxL); dcxR += 0.0011f * (R - dcxR);
            L -= dcxL; R -= dcxR;
            outL[i] += L; outR[i] += R;
            const float a = std::fabs(L) + std::fabs(R);
            peak = a > peak ? a : peak;
        }
        for (int k = 0; k < 4; ++k) { dtPrev[k] = dtOsc[k]; lvPrev[k] = lv[k]; }
        wmPrev[0] = mixT[0]; wmPrev[1] = mixT[1];
        gPrevL = gL; gPrevR = gR; vcaPrev = vca;
        std::copy(m, m + D_NUM, mdPrev);
        // a voice stays active while its envelope runs, while it drones (VCA level), or while it still sounds
        if (!aenv.idle() || vca > 0.0f || peak > 1e-5f) quietSec = 0.0f;
        else quietSec += dt;
        if (quietSec > 0.25f && !held && !seq.running) active = false;
    }

    static inline int lfoOff(int i)       // parameter offset of LFO i's block from LFO 1's
    {
        static const int off[4] = {0, P_L2FREQ - P_L1FREQ, P_L3FREQ - P_L1FREQ, P_L4FREQ - P_L1FREQ};
        return off[i];
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Synth: key modes, voice assignment, sequencer clocking
// ---------------------------------------------------------------------------------------------------------------
class Synth
{
public:
    static constexpr int kMaxVoices = 8;
    Controllers ctl;
    double hostBpm = 120.0;
    bool hostBpmValid = false;

    void prepare(float sr)
    {
        sr_ = sr;
        for (int i = 0; i < kMaxVoices; ++i) v_[i].prepare(sr, (uint32_t)i + 1);
        builtinWaves(waves_[0]);
        wb_.store(&waves_[0]);
    }

    void reset()
    {
        for (auto& v : v_) v.reset();
        master_.stop();
        nheld_ = 0;
    }

    // Wave bank swap (from the worker): the bank not in use is filled, then published.
    WaveBank& spareWaves() { return waves_[wb_.load() == &waves_[0] ? 1 : 0]; }
    void publishWaves(WaveBank& b) { wb_.store(&b); }
    const WaveBank& waves() const { return *wb_.load(); }

    int activeVoices() const { int c = 0; for (auto& v : v_) c += v.active ? 1 : 0; return c; }
    bool seqRunning() const { return master_.running; }

    // effective trigger mode: the external-input modes act on the keyboard (an MPC instrument has no audio input)
    static int trigMode(const int* pv)
    {
        static const int map[14] = {0, 1, 2, 3, 4, 5, 2, 3, 4, 5, 10, 11, 13, 13};
        return map[std::min(13, std::max(0, pv[P_TRIGGER]))];
    }
    static bool autoMode(int t) { return t == 4 || t == 5 || t == 10 || t == 11 || t == 13; }

    void setSeqRun(const int* pv, bool run)
    {
        if (run && !master_.running)
        {
            master_.once = false;
            master_.start(pv, true);
            masterGate(pv, true);
        }
        else if (!run && master_.running) { master_.stop(); masterGate(pv, false); }
    }
    void seqReset(const int* pv) { master_.resetPos(); if (master_.running) { master_.start(pv, true); masterGate(pv, true); } }

    void noteOn(const int* pv, int note, int velocity)
    {
        const float vel = (float)velocity / 127.0f;
        const int grp = pv[P_KEYGRP], t = trigMode(pv);
        const int nv = std::max(1, std::min(kMaxVoices, pv[P_VOICES]));
        if (grp == 0)
        {
            const int first = (master_.running && (t == 0 || t == 1) && nv > 1) ? 1 : 0;
            Voice& v = v_[alloc(first, nv, note)];
            v.note = note; v.vel = vel; v.held = true; v.sustained = false; v.legato = false; v.detune = 0.0f;
            v.age = ++clock_;
            startVoice(pv, v, t, vel);
        }
        else
        {
            // mono / unison: note stack with priority
            if (nheld_ < 32) { held_[nheld_] = note; hvel_[nheld_] = vel; ++nheld_; }
            const int pick = pickNote(pv);
            const bool wasHeld = nheld_ > 1;
            const int prio = pv[P_KEYPRIO];
            const bool retrig = (prio & 1) || !wasHeld;
            monoTo(pv, pick, vel, retrig, wasHeld, t, nv, grp);
        }
        if (t == 3 && master_.running) seqReset(pv);
    }

    void noteOff(const int* pv, int note)
    {
        const int grp = pv[P_KEYGRP], t = trigMode(pv);
        const int nv = std::max(1, std::min(kMaxVoices, pv[P_VOICES]));
        if (grp == 0)
        {
            for (auto& v : v_)
                if (v.held && v.note == note)
                {
                    v.held = false;
                    if (ctl.sustain) v.sustained = true;
                    else endVoice(v, t);
                }
            return;
        }
        int k = 0;
        for (int i = 0; i < nheld_; ++i) if (held_[i] != note) { held_[k] = held_[i]; hvel_[k] = hvel_[i]; ++k; }
        nheld_ = k;
        if (nheld_ > 0)
        {
            const int pick = pickNote(pv);
            if (pick != v_[0].note) monoTo(pv, pick, hvel_[nheld_ - 1], (pv[P_KEYPRIO] & 1) != 0, true, t, nv, grp);
            return;
        }
        const int n = grp == 1 ? 1 : nv;
        for (int i = 0; i < n; ++i)
        {
            v_[i].held = false;
            if (ctl.sustain) v_[i].sustained = true;
            else endVoice(v_[i], t);
        }
    }

    void sustain(const int* pv, bool on)
    {
        ctl.sustain = on;
        if (on) return;
        for (auto& v : v_) if (v.sustained) { v.sustained = false; if (!v.held) endVoice(v, trigMode(pv)); }
    }

    void allNotesOff()
    {
        for (auto& v : v_) { v.held = v.sustained = false; v.release(); v.seq.stop(); }
        nheld_ = 0;
    }

    void render(const int* pv, float* L, float* R, int n)
    {
        const int nv = std::max(1, std::min(kMaxVoices, pv[P_VOICES]));
        const int t = trigMode(pv);
        const int grp = pv[P_KEYGRP];
        const double bpm = (pv[P_SEQCLOCK] > 0 && hostBpmValid) ? hostBpm : (double)pv[P_BPM];
        const int div = std::min(12, std::max(0, pv[P_CLKDIV]));
        const WaveBank& wb = *wb_.load();
        for (int start = 0; start < n; start += kCtl)
        {
            const int m = std::min(kCtl, n - start);
            const double dt = (double)m / sr_;
            // ----- sequencer clock
            double step = 60.0 / std::max(1.0, bpm) / kClockMult[div];
            const double stepPlain = step;
            for (int s = 0; s < 4; ++s)
                if (pv[P_S1DEST + s] == kSeqClockDest && master_.running) step *= std::max(1.0f, master_.val[s]) / 40.0;
            bool on, off;
            master_.advance(pv, dt, std::max(60.0 / 250.0 / kClockMult[div], step), kClockSwing[div], on, off);
            if (off) masterGate(pv, false);
            if (on) masterGate(pv, true);
            for (int i = 0; i < kMaxVoices; ++i)
            {
                Voice& v = v_[i];
                if (!v.seq.running) continue;
                double vstep = stepPlain;
                for (int s = 0; s < 4; ++s)
                    if (pv[P_S1DEST + s] == kSeqClockDest) vstep *= std::max(1.0f, v.seq.val[s]) / 40.0;
                bool von, voff;
                v.seq.advance(pv, dt, std::max(60.0 / 250.0 / kClockMult[div], vstep), kClockSwing[div], von, voff);
                if (voff && t != 13) v.release();
                if (von) v.trigger(pv, sr_);
                if (!v.seq.running && !v.held) v.release();
            }
            // ----- voices
            for (int i = 0; i < kMaxVoices; ++i)
            {
                Voice& v = v_[i];
                if (!v.active) continue;
                const SeqRunner* sq = nullptr;
                if (v.seq.running || (autoMode(t) && v.seq.stepNo > 0)) sq = &v.seq;
                else if (master_.running || master_.stepNo > 0)
                {
                    const bool target = grp != 0 ? i < (grp == 1 ? 1 : nv) : i == 0;
                    if (target) sq = &master_;
                }
                v.render(pv, wb, ctl, sq, stepPlain, sr_, L + start, R + start, m);
            }
        }
    }

private:
    int alloc(int first, int nv, int note)
    {
        (void)note;
        // a free voice, round robin from the last one; else steal the oldest
        for (int k = 0; k < nv; ++k)
        {
            int i = first + (rr_ + k) % std::max(1, nv - first);
            if (i >= nv) continue;
            if (!v_[i].held && !v_[i].sustained && (v_[i].aenv.st == Env::Idle || v_[i].aenv.st == Env::Release) && !v_[i].seq.running)
            { rr_ = (i - first + 1); return i; }
        }
        int best = first;
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = first; i < nv; ++i) if (v_[i].age < oldest) { oldest = v_[i].age; best = i; }
        return best;
    }

    void startVoice(const int* pv, Voice& v, int t, float vel)
    {
        v.vel = vel;
        v.active = true;
        if (autoMode(t))
        {
            v.seq.once = t == 10 || t == 11;
            if (t == 13)                                  // one step per key
            {
                if (!v.seq.running) { v.seq.resetPos(); }
                v.seq.running = false;
                v.seq.gate = v.seq.takeStep(pv);
                if (v.seq.gate) v.trigger(pv, sr_);
                v.seq.stepNo = std::max(1, v.seq.stepNo);
                return;
            }
            const bool fromTop = t == 5 || t == 11 || !v.seq.running || v.seq.stepNo == 0 || t == 10;
            if (t == 10 && v.seq.running) return;          // plays once; not restarted until it has finished
            v.seq.start(pv, fromTop);
            if (v.seq.gate) v.trigger(pv, sr_);
            return;
        }
        if (t != 1) v.trigger(pv, sr_);                    // "Seq Only": keys set pitch, the sequencer triggers
        else v.active = true;
    }

    void endVoice(Voice& v, int t)
    {
        if (autoMode(t) && t != 10 && t != 11) v.seq.stop();
        if (t == 10 || t == 11) return;                     // once modes play to the end
        v.release();
    }

    int pickNote(const int* pv) const
    {
        const int prio = pv[P_KEYPRIO] >> 1;              // 0 low, 1 high, 2 last
        int n = held_[nheld_ - 1];
        if (prio == 0) for (int i = 0; i < nheld_; ++i) n = std::min(n, held_[i]);
        else if (prio == 1) for (int i = 0; i < nheld_; ++i) n = std::max(n, held_[i]);
        return n;
    }

    void monoTo(const int* pv, int note, float vel, bool retrig, bool legato, int t, int nv, int grp)
    {
        const int n = grp == 1 ? 1 : nv;
        for (int i = 0; i < n; ++i)
        {
            Voice& v = v_[i];
            v.note = note; v.held = true; v.sustained = false; v.legato = legato;
            // unison detune: the instrument's fixed cents per voice (kUnisonCents), voices 5-8 repeat 1-4
            v.detune = (grp == 2 || grp == 3) && n > 1 ? kUnisonCents[grp - 2][i & 3] * 0.01f : 0.0f;
            v.age = ++clock_;
            if (retrig || !v.active || v.aenv.idle()) startVoice(pv, v, t, vel);
            else v.active = true;
        }
    }

    void masterGate(const int* pv, bool on)
    {
        const int t = trigMode(pv);
        if (!(t == 0 || t == 1)) return;                 // only these let the free-running sequencer trigger
        const int grp = pv[P_KEYGRP];
        const int nv = std::max(1, std::min(kMaxVoices, pv[P_VOICES]));
        const int n = grp == 0 ? 1 : (grp == 1 ? 1 : nv);
        for (int i = 0; i < n; ++i)
        {
            Voice& v = v_[i];
            if (on) { v.trigger(pv, sr_); v.active = true; }
            else if (!(grp != 0 && v.held && t == 0)) v.release();
        }
    }

    float sr_ = 44100.0f;
    Voice v_[kMaxVoices];
    SeqRunner master_;
    WaveBank waves_[2];
    std::atomic<WaveBank*> wb_{nullptr};
    uint32_t clock_ = 0;
    int rr_ = 0;
    int held_[32] = {0};
    float hvel_[32] = {0};
    int nheld_ = 0;
};

} // namespace rv
