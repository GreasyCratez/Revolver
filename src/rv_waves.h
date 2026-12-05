// rv_waves.h - the 128 waveshapes of the digital oscillators.
//
// SPDX-License-Identifier: MIT
//
// The Poly Evolver's waveshapes 1-95 are the Prophet VS ROM waves 32-126 (12-bit), 96 is a wave of its own, and
// 97-128 are user waves (shipped as copies of 1-32). Revolver ships no Sequential data: until you import your own
// Prophet VS firmware EPROMs, waves 1-94 are Revolver's own additive designs and 95 is the blank wave. Import
// (rv_store.h) puts the 95 VS waves into 1-95 bit for bit; a Waveshape Data dump (.syx) fills 97-128.
//
// VS firmware layout (found in v1.1, docs/VS-WAVES.md): 95 records of 192 bytes in the interleaved 64 KB image,
// each = 128 high bytes (signed, sample order) + 64 bytes holding the low 4 bits of two samples (high nibble =
// even sample). The record start is found by the first wave, a 12-bit cosine starting 7F 7F 7F 7E 7D 7C 7A 78.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "rv_dsp.h"

namespace rv {

constexpr int kWaveLen = 128, kNumWaves = 128, kVsWaves = 95, kVsRec = 192;

struct WaveBank
{
    float w[kNumWaves][kWaveLen];
    uint8_t fromRom = 0;          // 1 = waves 1-95 came from the user's VS firmware
};

inline void normaliseWave(float* w)
{
    float mean = 0.0f;
    for (int i = 0; i < kWaveLen; ++i) mean += w[i];
    mean /= kWaveLen;
    float pk = 1e-9f;
    for (int i = 0; i < kWaveLen; ++i)
    {
        w[i] -= mean;
        pk = std::fmax(pk, std::fabs(w[i]));
    }
    for (int i = 0; i < kWaveLen; ++i) w[i] /= pk;
}

// Revolver's own wave set (no Sequential data): eight additive families, each in twelve variations.
inline void builtinWave(int k, float* w)        // k = 0..127 (waveshape k + 1)
{
    if (k >= 96) k -= 96;                       // user waves start as copies of 1-32
    if (k == 94) { std::memset(w, 0, sizeof(float) * kWaveLen); return; }   // 95: blank, as on the original
    double amp[64] = {0}, phs[64] = {0};
    uint32_t seed = 0x2545F491u * (uint32_t)(k + 7);
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (double)(seed & 0xFFFF) / 65535.0; };
    const int fam = k % 8, var = k / 8;         // var 0..11
    if (k == 0) amp[1] = 1.0;                   // 1: sine
    else if (k == 95)                           // 96: Revolver's own "evolver" wave: a bright Fibonacci stack
    {
        const int h[] = {1, 2, 3, 5, 8, 13, 21, 34};
        for (int i = 0; i < 8; ++i) amp[h[i]] = 1.0 / std::sqrt((double)h[i]);
    }
    else
        switch (fam)
        {
            case 0:                                                                                       // saws
                for (int n = 1; n < 2 + var * 5 && n < 64; ++n) amp[n] = 1.0 / n;
                break;
            case 1:                                                                                       // odd
                for (int n = 1; n < 64; n += 2) amp[n] = std::pow((double)n, -(0.6 + 0.12 * var));
                break;
            case 2:                                                                                       // formant
            {
                double c = 2.0 + var * 2.6, bw = 1.2 + 0.25 * var;
                for (int n = 1; n < 64; ++n) amp[n] = 0.25 / n + std::exp(-0.5 * ((n - c) / bw) * ((n - c) / bw));
                break;
            }
            case 3:                                                                                       // vowels
            {
                double c1 = 2.0 + var * 0.7, c2 = 7.0 + var * 2.1;
                for (int n = 1; n < 64; ++n)
                    amp[n] = std::exp(-0.5 * (n - c1) * (n - c1)) + 0.6 * std::exp(-0.5 * ((n - c2) / 1.8) * ((n - c2) / 1.8));
                break;
            }
            case 4:                                                                                       // pulses
            {
                double d = 0.04 + 0.035 * var;
                for (int n = 1; n < 64; ++n) amp[n] = std::fabs(std::sin(kPi * n * d)) / n;
                break;
            }
            case 5:                                                                                       // random
                for (int n = 1; n < 64; ++n) { amp[n] = rnd() * std::pow((double)n, -(0.5 + 0.1 * var)); phs[n] = rnd() * 6.2832; }
                break;
            case 6:                                                                                       // sparse
            {
                const int step = 2 + var % 4, start = 1 + var / 4;
                for (int n = start; n < 64; n += step) amp[n] = 1.0 / std::sqrt((double)n);
                amp[1] = 1.0;
                break;
            }
            default: break;                                                                               // 7: PD
        }
    for (int i = 0; i < kWaveLen; ++i)
    {
        double p = (double)i / kWaveLen, s = 0.0;
        if (fam == 7 && k != 0 && k != 95)
        {
            double d = 0.08 + 0.07 * var;
            s = std::sin(6.283185307 * (p + d * std::sin(6.283185307 * p * (1 + var % 3))));
        }
        else
            for (int n = 1; n < 64; ++n)
                if (amp[n] != 0.0) s += amp[n] * std::sin(6.283185307 * n * p + phs[n]);
        w[i] = (float)s;
    }
    normaliseWave(w);
}

inline void builtinWaves(WaveBank& b)
{
    for (int k = 0; k < kNumWaves; ++k) builtinWave(k, b.w[k]);
    b.fromRom = 0;
}

// Find the wave table in an interleaved 64 KB Prophet VS firmware image; -1 if it is not there.
inline int findVsWaves(const std::vector<uint8_t>& img)
{
    static const uint8_t head[8] = {0x7F, 0x7F, 0x7F, 0x7E, 0x7D, 0x7C, 0x7A, 0x78};
    if (img.size() < (size_t)kVsWaves * kVsRec) return -1;
    for (size_t o = 0; o + (size_t)kVsWaves * kVsRec <= img.size(); ++o)
    {
        if (std::memcmp(&img[o], head, 8) != 0) continue;
        // the first wave must be a full cosine: last high byte back near the top, midpoint at the bottom
        if (img[o + 127] >= 0x78 && img[o + 127] <= 0x7F && img[o + 64] == 0x80) return (int)o;
    }
    return -1;
}

// 12-bit sample i of VS record r (signed, -2048..2047)
inline int vsSample(const uint8_t* rec, int i)
{
    const int hi = (int)(int8_t)rec[i];
    const uint8_t lo = rec[128 + i / 2];
    return hi * 16 + ((i & 1) ? (lo & 15) : (lo >> 4));
}

// Decode the 95 VS waves into waves 1-95 (and their copies 97-128 for 1-32). Returns false if not a VS image.
inline bool loadVsWaves(const std::vector<uint8_t>& img, WaveBank& b)
{
    const int at = findVsWaves(img);
    if (at < 0) return false;
    for (int k = 0; k < kVsWaves; ++k)
        for (int i = 0; i < kWaveLen; ++i)
            b.w[k][i] = (float)vsSample(&img[(size_t)at + (size_t)k * kVsRec], i) * (1.0f / 2048.0f);
    for (int k = 96; k < kNumWaves; ++k) std::memcpy(b.w[k], b.w[k - 96], sizeof(b.w[k]));
    b.fromRom = 1;
    return true;
}

// The two 32 KB EPROMs (MSB = even bytes, LSB = odd bytes) -> one 64 KB image.
inline std::vector<uint8_t> interleave(const std::vector<uint8_t>& msb, const std::vector<uint8_t>& lsb)
{
    std::vector<uint8_t> o(msb.size() * 2);
    for (size_t i = 0; i < msb.size(); ++i) { o[2 * i] = msb[i]; o[2 * i + 1] = lsb[i]; }
    return o;
}

} // namespace rv
