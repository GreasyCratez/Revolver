// rv_dsp.h - Revolver DSP building blocks: fast maths, value -> time / frequency maps of the Poly Evolver's
// parameters, and the per-voice audio blocks (analog oscillator, wavetable oscillator, lowpass ladder, highpass,
// envelope, LFO).
//
// SPDX-License-Identifier: MIT
//
// The value maps follow the Poly Evolver Keyboard manual where it gives numbers (oscillator 0..120 = 8 Hz..8 kHz in
// semitones, LFO 90 = 8 Hz and 150 = 261 Hz in semitones, delay 22 = C7 and 94 = C1 in semitones up to 1 s, filter
// key amount 72 = one semitone per note). Envelope timing, Env 3 delay, glide, LFO rates below 90, highpass, distortion
// gain and the modulation amount curves are the instrument's own as sd88me measured them in its firmware (Morpho-PE,
// docs/FIRMWARE.md, https://github.com/sd88me/mpc-vst-morpho-PE); only those measured values are used here, the code
// is Revolver's own. docs/ENGINE.md lists every curve and where it comes from.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rv {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;
constexpr int kCtl = 16;          // control block (modulation, envelopes, LFOs) in samples

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline float fastExp2(float x)
{
    x = clampf(x, -30.0f, 30.0f);
    float fl = std::floor(x);
    float f = x - fl;
    float p = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    union { float f; int32_t i; } u;
    u.i = ((int32_t)fl + 127) << 23;
    return p * u.f;
}

inline float fastTan(float x) { float x2 = x * x; return x * (15.0f - x2) / (15.0f - 6.0f * x2); }

inline float fastTanh(float x)
{
    x = clampf(x, -4.5f, 4.5f);
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bipolar() { return (float)(int32_t)next() * (1.0f / 2147483648.0f); }
    float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
};

inline float polyBlep(float t, float dt)
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// ---------------------------------------------------------------------------------------------------------------
// value maps
// ---------------------------------------------------------------------------------------------------------------
inline float noteHz(float note) { return 8.1757989f * fastExp2(note * (1.0f / 12.0f)); }    // MIDI note -> Hz

// Breakpoint lists {x, y}: straight lines between the points, or straight lines in log(y) (for times and gains).
inline float bpLinear(const float (*bp)[2], int n, float x)
{
    if (x <= bp[0][0]) return bp[0][1];
    for (int i = 1; i < n; ++i)
        if (x <= bp[i][0])
            return bp[i - 1][1] + (x - bp[i - 1][0]) * (bp[i][1] - bp[i - 1][1]) / (bp[i][0] - bp[i - 1][0]);
    return bp[n - 1][1];
}
inline float bpLog(const float (*bp)[2], int n, float x)
{
    if (x <= bp[0][0]) return bp[0][1];
    for (int i = 1; i < n; ++i)
        if (x <= bp[i][0])
        {
            const float t = (x - bp[i - 1][0]) / (bp[i][0] - bp[i - 1][0]);
            return bp[i - 1][1] * std::pow(bp[i][1] / bp[i - 1][1], t);
        }
    return bp[n - 1][1];
}

// Envelopes (measured): they update at 12 kHz. Attack is a linear ramp that takes a round number of milliseconds for
// 0..110 (1 ms at 0, 10 s at 100, 44.7 s at 110); the same time is the full-scale time of the linear-shape decay, and 4x
// it of the linear-shape release.
inline float envRampSeconds(float v)
{
    static const float bp[][2] = {{0, 1}, {1, 2}, {2, 3}, {4, 5}, {6, 7}, {9, 10}, {11, 14}, {15, 22}, {25, 52}, {35, 100},
        {40, 150}, {45, 200}, {49, 280}, {63, 680}, {72, 1100}, {76, 1500}, {81, 2000}, {86, 3000}, {91, 4000}, {96, 6000},
        {99, 8998}, {105, 16947}, {107, 23797}, {110, 44739}};
    return 0.001f * bpLog(bp, (int)(sizeof bp / sizeof bp[0]), clampf(v, 0.0f, 110.0f));
}
// Exponential-shape decay: the level closes on the sustain level with this time constant (0.28 ms at 0, 9.3 s at 110);
// the release does the same towards zero, 4x slower.
inline float envTauSeconds(float v)
{
    static const float bp[][2] = {{0, 0.2778f}, {1, 0.656f}, {5, 2.193f}, {9, 4.63f}, {12, 6.945f}, {16, 10.415f},
        {19, 16.65f}, {23, 25.05f}, {28, 36.9f}, {41, 80.3f}, {51, 113.8f}, {59, 170.65f}, {75, 291.25f}, {84, 466.05f},
        {91, 822.5f}, {104, 3107}, {106, 3994.5f}, {108, 5592.5f}, {110, 9320.5f}};
    return 0.001f * bpLog(bp, (int)(sizeof bp / sizeof bp[0]), clampf(v, 0.0f, 110.0f));
}
// Exponential-shape attack: the level is this curve of the linear ramp x (0..1), and its inverse (a retrigger carries on
// from the level the envelope is at).
constexpr float kEnvCurveK = 1.3f;
inline float envCurve(float x) { return (1.0f - std::exp(-kEnvCurveK * x)) * (1.0f / (1.0f - 0.27253179f)); }
inline float envCurveInv(float y) { return -std::log(std::max(1e-6f, 1.0f - y * (1.0f - 0.27253179f))) * (1.0f / kEnvCurveK); }

// Envelope 3 delay 0..100 (measured, voice CPU): a count from a table (1..10 = 1..10, 30 at 20, 100 at 40, 740 at 100)
// at 24.5 ms a count: 24.5 ms at 1, 18 s at 100. (The 24.5 ms assumes the voice CPU runs at 40 MHz.)
inline float envDelaySeconds(float v)
{
    static const float bp[][2] = {{0, 0}, {1, 1}, {10, 10}, {20, 30}, {30, 60}, {40, 100}, {50, 150}, {90, 550}, {100, 740}};
    return v < 0.5f ? 0.0f : 0.0245f * bpLinear(bp, (int)(sizeof bp / sizeof bp[0]), clampf(v, 0.0f, 100.0f));
}

// LFO frequency 0..150 (unsynced, measured): round decimal frequencies from 0.0333 Hz (30 s) to 7.7 Hz at 89, then
// semitones from 8.18 Hz (C-2) at 90 to 261.6 Hz at 150.
inline float lfoHz(float v)
{
    static const float bp[][2] = {{0, 0.0333f}, {1, 0.04f}, {13, 0.16f}, {14, 0.18f}, {15, 0.2f}, {16, 0.23f}, {17, 0.26f},
        {18, 0.3f}, {19, 0.35f}, {20, 0.4f}, {30, 0.9f}, {31, 1.0f}, {38, 1.35f}, {39, 1.45f}, {42, 1.6f}, {43, 1.7f},
        {46, 2.0f}, {76, 5.0f}, {86, 7.0f}, {87, 7.3f}, {88, 7.6f}, {89, 7.7f}, {90, 8.1757989f}};
    v = clampf(v, 0.0f, 150.0f);
    if (v >= 90.0f) return 8.1757989f * fastExp2((v - 90.0f) * (1.0f / 12.0f));
    return bpLinear(bp, (int)(sizeof bp / sizeof bp[0]), v);
}

// Glide 1..100 (measured, voice CPU): the pitch moves at a constant speed towards the note (linear in semitones), from
// about 6 ms an octave at 1-2 to 1.6 s an octave at 99. The table really does dip between 10 and 11. Returns semitones
// per second. (Times assume the voice CPU's 40 MHz clock.)
inline float glideSemisPerSec(float g)
{
    static const float bp[][2] = {{0, 255}, {2, 250}, {10, 170}, {11, 205}, {14, 190}, {21, 120}, {31, 90}, {51, 50}, {100, 1}};
    return 7.66f * bpLinear(bp, (int)(sizeof bp / sizeof bp[0]), clampf(g, 0.0f, 100.0f));
}

// Distortion 2..99 (measured): gain before a hard clip at full scale, 2.3 at 3, 32 at 20, 1659 (64 dB) at 99. Setting 1
// runs the noise gate only (gain 1).
inline float distGain(float p)
{
    static const float bp[][2] = {{1, 1}, {3, 2.312f}, {5, 3.688f}, {9, 7.812f}, {12, 12.375f}, {20, 32.44f}, {31, 84.81f},
        {44, 196.8f}, {59, 415}, {78, 868}, {99, 1659}};
    return bpLog(bp, (int)(sizeof bp / sizeof bp[0]), clampf(p, 1.0f, 99.0f));
}

// Modulation amount curves (measured), as a fraction of full depth. An LFO amount 0..100 is gentle below 16 (so small
// amounts give a fine vibrato), then linear to 1.0 at 100. A -99..+99 amount is linear to +-72 (0.72), then twice as
// steep, reaching 1.26 at 99.
inline float amtLfo(float a)
{
    static const float lo[17] = {0, 50, 100, 150, 200, 300, 400, 600, 800, 1100, 1500, 1900, 2300, 2800, 3300, 3700, 4096};
    a = clampf(a, 0.0f, 100.0f);
    if (a >= 16.0f) return a * 0.01f;
    const int i = (int)a;
    return (lo[i] + (a - (float)i) * (lo[i + 1] - lo[i])) * (1.0f / 25600.0f);
}
inline float amtS99(float a)
{
    const float m = std::min(99.0f, std::fabs(a));
    const float v = m <= 72.0f ? m * 0.01f : std::min(0.72f + (m - 72.0f) * 0.02f, 1.28f);
    return a < 0.0f ? -v : v;
}

// Delay time 0..150 in seconds: 0..22 linear to C7's period, 22..94 tuned semitones (C7 .. C1), 94..150 up to 1 s.
inline float delaySeconds(float v)
{
    v = clampf(v, 0.0f, 150.0f);
    if (v <= 22.0f) return (1.0f / 2093.005f) * v * (1.0f / 22.0f);
    if (v <= 94.0f) return (1.0f / 2093.005f) * fastExp2((v - 22.0f) * (1.0f / 12.0f));
    return 0.0305782f * fastExp2((v - 94.0f) * (4.9306f / 56.0f));           // 0.03058 * 32.70^((v-94)/56)
}

// Highpass 1..99 -> Hz (0 = off), measured: one semitone a step, 99 = 21.55 kHz (so 1 = about 75 Hz); the caller caps it
// below Nyquist.
inline float hpHz(float v) { return 21551.0f * fastExp2((v - 99.0f) * (1.0f / 12.0f)); }

// ---------------------------------------------------------------------------------------------------------------
// Analog oscillator (1 and 2): sawtooth, triangle, saw/tri mix, pulse 0..99 with PWM; hard sync slave input.
// ---------------------------------------------------------------------------------------------------------------
struct AnalogOsc
{
    float ph = 0.0f;
    float tri = 0.0f;

    // shape 0 saw, 1 tri, 2 saw+tri, 3.. pulse; pw 0..1; syncAt >= 0: reset at that fraction of this sample
    inline float tick(float dt, int shape, float pw, bool& wrapped, float& wrapFrac, float syncAt = -1.0f)
    {
        float p = ph + dt;
        wrapped = false;
        if (p >= 1.0f) { p -= 1.0f; wrapped = true; wrapFrac = dt > 0.0f ? p / dt : 0.0f; }
        float out;
        if (syncAt >= 0.0f)
        {
            // hard sync: restart at the master's wrap; the jump is smoothed with a BLEP of its size
            float before = naive(ph + dt * (1.0f - syncAt), shape, pw);
            p = dt * syncAt;
            float after = naive(p, shape, pw);
            out = naive(p, shape, pw) + (before - after) * 0.5f * polyBlep(p, dt);
            ph = p;
            return out;
        }
        ph = p;
        out = naive(p, shape, pw);
        if (shape == 0) out -= polyBlep(p, dt);
        else if (shape == 2) out -= 0.5f * polyBlep(p, dt);
        else if (shape >= 3)
        {
            out += polyBlep(p, dt);
            float q = p - pw;
            if (q < 0.0f) q += 1.0f;
            out -= polyBlep(q, dt);
        }
        return out;
    }

    static inline float naive(float p, int shape, float pw)
    {
        if (p >= 1.0f) p -= 1.0f;
        switch (shape)
        {
            case 0: return 2.0f * p - 1.0f;
            case 1: return 1.0f - 4.0f * std::fabs(p - 0.5f);
            case 2: return 0.5f * (2.0f * p - 1.0f) + 0.5f * (1.0f - 4.0f * std::fabs(p - 0.5f));
            default:
                if (pw <= 0.004f || pw >= 0.996f) return 0.0f;                 // "turns off at the two extremes"
                return (p < pw ? 1.0f : -1.0f) - (2.0f * pw - 1.0f);            // AC coupled
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Wavetable oscillator (3 and 4): 128-sample single cycles like the Prophet VS; read with linear interpolation and
// no band limiting, so it gets "quite trashy at higher frequencies" as the manual says of the original.
// ---------------------------------------------------------------------------------------------------------------
// BENT (0.6.0) ROM bend: the wave ROM's 7 sample address lines rewired. 1 = Swap (A0<>A2 and A1<>A3 crossed: the
// wave's fine detail scrambled into grit), 2 = Stuck (A5 held high: two quarters of the wave read twice).
inline int romAddr(int i, int mode)
{
    return mode == 1 ? ((i & ~15) | ((i & 1) << 2) | ((i & 4) >> 2) | ((i & 2) << 2) | ((i & 8) >> 2)) : (i | 32);
}

struct WaveOsc
{
    float ph = 0.0f;
    // the same reads through a bent ROM (romAddr); used only while Bend is on and ROM is not Stock
    inline float tickRom(const float* w, float dt, int mode)
    {
        float p = ph + dt;
        p -= std::floor(p);
        ph = p;
        float x = p * 128.0f;
        int i = (int)x;
        float f = x - (float)i;
        i &= 127;
        const float a = w[romAddr(i, mode)], b = w[romAddr((i + 1) & 127, mode)];
        return a + (b - a) * f;
    }
    inline float tick2Rom(const float* a, const float* b, float mix, float dt, int mode)
    {
        float p = ph + dt;
        p -= std::floor(p);
        ph = p;
        float x = p * 128.0f;
        int i = (int)x;
        float f = x - (float)i;
        i &= 127;
        const int ri = romAddr(i, mode), rj = romAddr((i + 1) & 127, mode);
        const float ya = a[ri] + (a[rj] - a[ri]) * f, yb = b[ri] + (b[rj] - b[ri]) * f;
        return ya + (yb - ya) * mix;
    }
    inline float tick(const float* w, float dt)
    {
        float p = ph + dt;
        p -= std::floor(p);
        ph = p;
        float x = p * 128.0f;
        int i = (int)x;
        float f = x - (float)i;
        i &= 127;
        return w[i] + (w[(i + 1) & 127] - w[i]) * f;
    }
    // two waves crossfaded (wave morph): mix 0 = a, 1 = b
    inline float tick2(const float* a, const float* b, float mix, float dt)
    {
        float p = ph + dt;
        p -= std::floor(p);
        ph = p;
        float x = p * 128.0f;
        int i = (int)x;
        float f = x - (float)i;
        i &= 127;
        const int j = (i + 1) & 127;
        const float ya = a[i] + (a[j] - a[i]) * f, yb = b[i] + (b[j] - b[i]) * f;
        return ya + (yb - ya) * mix;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Lowpass: a 2/4-pole transistor-ladder style filter (zero-delay feedback, saturating input), one per channel like
// the Poly Evolver's two Curtis filters. 4-pole self-oscillates at high resonance; 2-pole does not.
// ---------------------------------------------------------------------------------------------------------------
struct Ladder
{
    float s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    void reset() { s1 = s2 = s3 = s4 = 0.0f; }

    inline float run(float u, float g, float k, bool four)
    {
        const float G = g / (1.0f + g), inv = 1.0f / (1.0f + g);
        const float S1 = s1 * inv, S2 = s2 * inv, S3 = s3 * inv, S4 = s4 * inv;
        float x0;
        if (four)
        {
            const float G2 = G * G, G4 = G2 * G2;
            const float y4 = (G4 * u + G2 * G * S1 + G2 * S2 + G * S3 + S4) / (1.0f + k * G4);
            x0 = fastTanh(u - k * y4);
        }
        else
        {
            const float y2 = (G * G * u + G * S1 + S2) / (1.0f + k * G * G);
            x0 = fastTanh(u - k * y2);
        }
        float v = (x0 - s1) * G; float y1 = v + s1; s1 = y1 + v;
        v = (y1 - s2) * G; float y2 = v + s2; s2 = y2 + v;
        if (!four) return y2;
        v = (y2 - s3) * G; float y3 = v + s3; s3 = y3 + v;
        v = (y3 - s4) * G; float y4 = v + s4; s4 = y4 + v;
        return y4;
    }
};

// 2-pole highpass (TPT state variable); two in series make the 4-pole highpass.
struct Hp2
{
    float a = 0, b = 0;
    void reset() { a = b = 0.0f; }
    inline float run(float x, float g, float R2)
    {
        const float hp = (x - (R2 + g) * a - b) / (1.0f + R2 * g + g * g);
        const float bp = g * hp + a; a = g * hp + bp;
        const float lp = g * bp + b; b = g * bp + lp;
        return hp;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// ADSR (run per control block), the instrument's own: the attack is a linear ramp x, heard as x (linear shape) or
// envCurve(x) (exponential shape); exponential decay / release close a fraction of the distance each tick (release 4x
// slower than decay), linear ones fall at a fixed slope. Output 0..1.
// ---------------------------------------------------------------------------------------------------------------
struct Env
{
    enum Stage : uint8_t { Idle, Delay, Attack, Decay, Sustain, Release };
    Stage st = Idle;
    float v = 0.0f, x = 0.0f, delayLeft = 0.0f;

    // a retrigger carries on from the current level (no click): the ramp starts where the level already is
    void gateOn(float delaySec, bool linear)
    {
        x = linear ? v : envCurveInv(v);
        if (delaySec > 0.0f) { st = Delay; delayLeft = delaySec; } else st = Attack;
    }
    void gateOff() { if (st != Idle) st = Release; }
    void kill() { st = Idle; v = 0.0f; x = 0.0f; }
    bool idle() const { return st == Idle; }

    // a, d, r: rate values 0..110 (parameter and modulation), s 0..1, dt = control block seconds
    inline float tick(float a, float d, float s, float r, bool linear, float dt)
    {
        switch (st)
        {
            case Idle: v = 0.0f; break;
            case Delay: delayLeft -= dt; if (delayLeft <= 0.0f) st = Attack; break;
            case Attack:
                x += dt / envRampSeconds(a);
                if (x >= 1.0f) { x = 1.0f; v = 1.0f; st = Decay; }
                else v = linear ? x : envCurve(x);
                break;
            case Decay:
                if (linear) { v -= dt / envRampSeconds(d); if (v <= s) { v = s; st = Sustain; } }
                else { v = s + (v - s) * std::exp(-dt / envTauSeconds(d)); if (std::fabs(v - s) < 1e-4f) { v = s; st = Sustain; } }
                break;
            case Sustain: v = s; break;
            case Release:
                if (linear) v -= dt / (4.0f * envRampSeconds(r));
                else v *= std::exp(-dt / (4.0f * envTauSeconds(r)));
                if (v <= 1e-4f) { v = 0.0f; x = 0.0f; st = Idle; }
                break;
        }
        return v;
    }
};

// LFO: triangle, reverse saw, saw, square, random (sample and hold); output -1..1.
struct Lfo
{
    float ph = 0.0f, held = 0.0f;
    inline float tick(float hz, int shape, float dt, Rng& rng)
    {
        ph += hz * dt;
        if (ph >= 1.0f) { ph -= std::floor(ph); held = rng.bipolar(); }
        switch (shape)
        {
            case 0: return ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f);
            case 1: return 1.0f - 2.0f * ph;
            case 2: return 2.0f * ph - 1.0f;
            case 3: return ph < 0.5f ? 1.0f : -1.0f;
            default: return held;
        }
    }
};

} // namespace rv
