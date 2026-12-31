// rv_store.h - Revolver's files: importing the user's own Prophet VS firmware (the 95 ROM waves) and Evolver /
// Poly Evolver program dumps (.syx), storing them on the MPC drive, decoding a program record into parameters.
//
// SPDX-License-Identifier: MIT
//
// Nothing here ships Sequential or DSI data. The user copies their own files onto the MPC; Import reads them there
// and writes <drive>/ROMs/Revolver/waves.dat and programs.dat (outside the plugin folder, so plugin updates keep
// them). File access uses only fopen/fread/opendir/readdir/mkdir (no stat: its arm32 ABI broke DualBank).
//
// Program record = the Poly Evolver's 192 program bytes: 128 parameter bytes (manual p. 66) + 64 sequence bytes.
// SysEx (manual pp. 54-60): F0 01 20 01 <cmd> ... F7, 0x20 = Evolver ID (the Poly Evolver uses it too; 0x21 is
// accepted). 0x02 program (bank, number, 220 packed bytes), 0x03 edit buffer (220 packed), 0x11 program name (bank,
// number, 16 chars), 0x0A waveshape (number, 293 packed = 128 16-bit words LS/MS). Packed: 8-byte packets, the
// first byte holds bit 7 of the next seven (bit 0 = first).
#pragma once
#include "rv_params.h"
#include "rv_waves.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#else
#include "win_files.h"
#endif

namespace rv {
#if defined(_WIN32)
using namespace winfs;
#endif

constexpr int kRecSize = 192, kNameLen = 16, kUserBanks = 4, kProgs = 128;

// ---------------------------------------------------------------------------------------------------------------
// Inflate (RFC 1951, raw deflate as used in .zip). Written for this project; small and allocation-free per call
// except for the output vector.
// ---------------------------------------------------------------------------------------------------------------
class Inflater
{
public:
    static bool run(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out, size_t expect)
    {
        Inflater s(src, srcLen, out);
        out.clear();
        out.reserve(expect);
        int last;
        do
        {
            last = s.bits(1);
            int type = s.bits(2);
            int err = type == 0 ? s.stored() : (type == 1 ? s.fixed() : (type == 2 ? s.dynamic() : -1));
            if (err != 0 || s.bad_) return false;
        } while (!last);
        return expect == 0 || out.size() == expect;
    }

private:
    struct Huff { short count[16]; short symbol[320]; };
    const uint8_t* in_;
    size_t inLen_, inPos_ = 0;
    std::vector<uint8_t>& out_;
    uint32_t bitBuf_ = 0;
    int bitCnt_ = 0;
    bool bad_ = false;

    Inflater(const uint8_t* s, size_t n, std::vector<uint8_t>& o) : in_(s), inLen_(n), out_(o) {}

    int bits(int need)
    {
        uint32_t val = bitBuf_;
        while (bitCnt_ < need)
        {
            if (inPos_ >= inLen_) { bad_ = true; return 0; }
            val |= (uint32_t)in_[inPos_++] << bitCnt_;
            bitCnt_ += 8;
        }
        bitBuf_ = val >> need;
        bitCnt_ -= need;
        return (int)(val & ((1u << need) - 1));
    }

    int stored()
    {
        bitBuf_ = 0; bitCnt_ = 0;
        if (inPos_ + 4 > inLen_) return -1;
        unsigned len = in_[inPos_] | (in_[inPos_ + 1] << 8);
        unsigned nlen = in_[inPos_ + 2] | (in_[inPos_ + 3] << 8);
        inPos_ += 4;
        if (len != (~nlen & 0xFFFFu) || inPos_ + len > inLen_) return -1;
        out_.insert(out_.end(), in_ + inPos_, in_ + inPos_ + len);
        inPos_ += len;
        return 0;
    }

    int decode(const Huff& h)
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len)
        {
            code |= bits(1);
            if (bad_) return -1;
            int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count; first += count; first <<= 1; code <<= 1;
        }
        return -1;
    }

    static int construct(Huff& h, const short* length, int n)
    {
        for (int len = 0; len < 16; ++len) h.count[len] = 0;
        for (int s = 0; s < n; ++s) h.count[length[s]]++;
        if (h.count[0] == n) return 0;
        int left = 1;
        for (int len = 1; len < 16; ++len) { left <<= 1; left -= h.count[len]; if (left < 0) return left; }
        short offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = (short)(offs[len] + h.count[len]);
        for (int s = 0; s < n; ++s) if (length[s] != 0) h.symbol[offs[length[s]]++] = (short)s;
        return left;
    }

    int codes(const Huff& lencode, const Huff& distcode)
    {
        static const short lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const short dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;)
        {
            int sym = decode(lencode);
            if (sym < 0) return -1;
            if (sym < 256) { out_.push_back((uint8_t)sym); continue; }
            if (sym == 256) return 0;
            sym -= 257;
            if (sym >= 29) return -1;
            int len = lbase[sym] + bits(lext[sym]);
            int ds = decode(distcode);
            if (ds < 0 || ds >= 30) return -1;
            size_t dist = (size_t)(dbase[ds] + bits(dext[ds]));
            if (bad_ || dist > out_.size()) return -1;
            size_t from = out_.size() - dist;
            for (int i = 0; i < len; ++i) out_.push_back(out_[from + (size_t)i]);
        }
    }

    int fixed()
    {
        static Huff lc, dc;
        static bool built = false;
        if (!built)
        {
            short len[288];
            int s = 0;
            for (; s < 144; ++s) len[s] = 8;
            for (; s < 256; ++s) len[s] = 9;
            for (; s < 280; ++s) len[s] = 7;
            for (; s < 288; ++s) len[s] = 8;
            construct(lc, len, 288);
            for (s = 0; s < 30; ++s) len[s] = 5;
            construct(dc, len, 30);
            built = true;
        }
        return codes(lc, dc);
    }

    int dynamic()
    {
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
        if (bad_ || nlen > 286 || ndist > 30) return -1;
        short lengths[320];
        int index;
        for (index = 0; index < ncode; ++index) lengths[order[index]] = (short)bits(3);
        for (; index < 19; ++index) lengths[order[index]] = 0;
        Huff lencode, distcode;
        if (construct(lencode, lengths, 19) != 0) return -1;
        index = 0;
        while (index < nlen + ndist)
        {
            int sym = decode(lencode);
            if (sym < 0) return -1;
            if (sym < 16) { lengths[index++] = (short)sym; continue; }
            short len = 0;
            int rep;
            if (sym == 16) { if (index == 0) return -1; len = lengths[index - 1]; rep = 3 + bits(2); }
            else if (sym == 17) rep = 3 + bits(3);
            else rep = 11 + bits(7);
            if (index + rep > nlen + ndist) return -1;
            while (rep--) lengths[index++] = len;
        }
        if (lengths[256] == 0) return -1;
        int err = construct(lencode, lengths, nlen);
        if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1)) return -1;
        err = construct(distcode, lengths + nlen, ndist);
        if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1)) return -1;
        return codes(lencode, distcode);
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Zip: list the entries and extract them (stored or deflated; no zip64, no encryption)
// ---------------------------------------------------------------------------------------------------------------
struct ZipEntry { std::string name; uint32_t method = 0, csize = 0, usize = 0, localOff = 0; };

inline uint32_t rd16(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
inline uint32_t rd32(const uint8_t* p) { return rd16(p) | (rd16(p + 2) << 16); }

inline bool zipList(const std::vector<uint8_t>& z, std::vector<ZipEntry>& out)
{
    out.clear();
    if (z.size() < 22) return false;
    size_t eocd = 0;
    bool found = false;
    for (size_t i = z.size() - 22 + 1; i-- > 0 && z.size() - i < 66000;)
        if (rd32(&z[i]) == 0x06054b50u) { eocd = i; found = true; break; }
    if (!found) return false;
    uint32_t count = rd16(&z[eocd + 10]), cdOff = rd32(&z[eocd + 16]);
    size_t p = cdOff;
    for (uint32_t k = 0; k < count; ++k)
    {
        if (p + 46 > z.size() || rd32(&z[p]) != 0x02014b50u) return false;
        ZipEntry e;
        e.method = rd16(&z[p + 10]);
        e.csize = rd32(&z[p + 20]);
        e.usize = rd32(&z[p + 24]);
        uint32_t nl = rd16(&z[p + 28]), xl = rd16(&z[p + 30]), cl = rd16(&z[p + 32]);
        e.localOff = rd32(&z[p + 42]);
        if (p + 46 + nl > z.size()) return false;
        e.name.assign((const char*)&z[p + 46], nl);
        out.push_back(e);
        p += 46 + nl + xl + cl;
    }
    return true;
}

inline bool zipExtract(const std::vector<uint8_t>& z, const ZipEntry& e, std::vector<uint8_t>& out)
{
    size_t p = e.localOff;
    if (p + 30 > z.size() || rd32(&z[p]) != 0x04034b50u) return false;
    size_t data = p + 30 + rd16(&z[p + 26]) + rd16(&z[p + 28]);
    if (data + e.csize > z.size()) return false;
    if (e.method == 0) { out.assign(z.begin() + (long)data, z.begin() + (long)(data + e.csize)); return out.size() == e.usize; }
    if (e.method == 8) return Inflater::run(&z[data], e.csize, out, e.usize);
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// Programs
// ---------------------------------------------------------------------------------------------------------------
struct Slot
{
    uint8_t rec[kRecSize];
    char name[kNameLen];
};

inline std::string slotName(const Slot& s)
{
    std::string n(s.name, s.name + kNameLen);
    for (auto& c : n) if ((unsigned char)c < 32 || (unsigned char)c > 126) c = ' ';
    while (!n.empty() && n.back() == ' ') n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(n.begin());
    return n.empty() ? std::string("(no name)") : n;
}

// Decode a program record into parameter values (only the program parameters are written).
inline void decodeProgram(const uint8_t* rec, int* out)
{
    for (int i = 0; i < kNumParams; ++i)
    {
        const ParamDef& d = kParams[i];
        if (d.src == Src::None) continue;
        const int b = d.src == Src::Seq ? rec[128 + d.off] : rec[d.off];
        int v = b;
        switch (d.src)
        {
            case Src::LfoAmt: v = b > 100 ? b - 100 : b; break;
            case Src::LfoSync: v = b > 100 ? 1 : 0; break;
            case Src::Low100: v = b % 100; break;
            case Src::High100: v = b >= 100 ? 1 : 0; break;
            case Src::KeyGroup: v = b / 6; break;
            case Src::KeyPrio: v = b % 6; break;
            default: break;
        }
        out[i] = v < d.lo ? d.lo : (v > d.hi ? d.hi : v);
    }
}

// The inverse (parameter values -> record), for writing presets and dumps.
inline void encodeProgram(const int* in, uint8_t* rec)
{
    std::memset(rec, 0, kRecSize);
    for (int i = 0; i < kNumParams; ++i)
    {
        const ParamDef& d = kParams[i];
        const int v = in[i];
        switch (d.src)
        {
            case Src::None: break;
            case Src::Seq: rec[128 + d.off] = (uint8_t)v; break;
            case Src::E: rec[d.off] = (uint8_t)v; break;
            // split bytes: the first part comes earlier in the parameter list (amount before key sync, level before
            // pre/post, group before priority), so the second part adds to what the first wrote
            case Src::LfoAmt: rec[d.off] = (uint8_t)v; break;
            case Src::LfoSync: if (v && rec[d.off] > 0) rec[d.off] = (uint8_t)(rec[d.off] + 100); break;
            case Src::Low100: rec[d.off] = (uint8_t)v; break;
            case Src::High100: if (v) rec[d.off] = (uint8_t)(rec[d.off] + 100); break;
            case Src::KeyGroup: rec[d.off] = (uint8_t)(v * 6); break;
            case Src::KeyPrio: rec[d.off] = (uint8_t)(rec[d.off] + v); break;
        }
    }
}

// Built-in + imported banks. Bank 0 = built-in (rv_factory.h), 1..4 = Bank 1..4 from dumps.
struct Library
{
    Slot slot[kUserBanks][kProgs];
    uint8_t used[kUserBanks][kProgs];
    Library() { std::memset(slot, 0, sizeof(slot)); std::memset(used, 0, sizeof(used)); }
    int count() const { int n = 0; for (int b = 0; b < kUserBanks; ++b) for (int p = 0; p < kProgs; ++p) n += used[b][p]; return n; }
    bool any() const { return count() > 0; }
};

inline bool saveLibrary(const std::string& path, const Library& L)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite("RVPG\x01\0\0\0", 1, 8, f) == 8;
    for (int b = 0; b < kUserBanks; ++b)
        for (int p = 0; p < kProgs; ++p)
        {
            ok = ok && std::fputc(L.used[b][p], f) != EOF;
            ok = ok && std::fwrite(L.slot[b][p].name, 1, kNameLen, f) == (size_t)kNameLen;
            ok = ok && std::fwrite(L.slot[b][p].rec, 1, kRecSize, f) == (size_t)kRecSize;
        }
    ok = std::fclose(f) == 0 && ok;
    return ok;
}

inline bool loadLibrary(const std::string& path, Library& L)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char hdr[8];
    bool ok = std::fread(hdr, 1, 8, f) == 8 && std::memcmp(hdr, "RVPG\x01", 5) == 0;
    Library t;
    for (int b = 0; ok && b < kUserBanks; ++b)
        for (int p = 0; ok && p < kProgs; ++p)
        {
            int u = std::fgetc(f);
            ok = u != EOF && std::fread(t.slot[b][p].name, 1, kNameLen, f) == (size_t)kNameLen
                 && std::fread(t.slot[b][p].rec, 1, kRecSize, f) == (size_t)kRecSize;
            t.used[b][p] = (uint8_t)(u == 1);
        }
    std::fclose(f);
    if (ok) L = t;
    return ok;
}

inline bool saveWaves(const std::string& path, const WaveBank& w)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite("RVWV\x01\0\0\0", 1, 8, f) == 8 && std::fputc(w.fromRom, f) != EOF;
    ok = ok && std::fwrite(w.w, sizeof(float), (size_t)kNumWaves * kWaveLen, f) == (size_t)kNumWaves * kWaveLen;
    ok = std::fclose(f) == 0 && ok;
    return ok;
}

inline bool loadWaves(const std::string& path, WaveBank& w)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char hdr[8];
    bool ok = std::fread(hdr, 1, 8, f) == 8 && std::memcmp(hdr, "RVWV\x01", 5) == 0;
    int fr = ok ? std::fgetc(f) : EOF;
    ok = ok && fr != EOF && std::fread(w.w, sizeof(float), (size_t)kNumWaves * kWaveLen, f) == (size_t)kNumWaves * kWaveLen;
    std::fclose(f);
    if (ok) w.fromRom = (uint8_t)fr;
    for (int k = 0; ok && k < kNumWaves; ++k)
        for (int i = 0; i < kWaveLen; ++i)
            if (!(w.w[k][i] >= -2.0f && w.w[k][i] <= 2.0f)) { ok = false; break; }
    return ok;
}

// ---------------------------------------------------------------------------------------------------------------
// SysEx
// ---------------------------------------------------------------------------------------------------------------
inline std::vector<uint8_t> unpackMs(const uint8_t* p, size_t n)
{
    std::vector<uint8_t> out;
    for (size_t i = 0; i < n; i += 8)
    {
        const uint8_t ms = p[i];
        for (size_t k = 1; k < 8 && i + k < n; ++k) out.push_back((uint8_t)((p[i + k] & 0x7F) | (((ms >> (k - 1)) & 1) << 7)));
    }
    return out;
}

struct SyxResult { int programs = 0, names = 0, waves = 0, edit = 0; };

inline void defaultName(Slot& s, int bank, int prog)
{
    char nm[kNameLen + 1];
    std::snprintf(nm, sizeof(nm), "Prog %d-%03d", bank + 1, prog + 1);
    std::memset(s.name, ' ', kNameLen);
    std::memcpy(s.name, nm, std::strlen(nm));
}

inline SyxResult importSyx(const std::vector<uint8_t>& d, Library& L, WaveBank& w, bool& wavesChanged)
{
    SyxResult r;
    for (size_t i = 0; i + 5 < d.size(); ++i)
    {
        if (d[i] != 0xF0 || d[i + 1] != 0x01 || (d[i + 2] != 0x20 && d[i + 2] != 0x21) || d[i + 3] != 0x01) continue;
        size_t e = i + 4;
        while (e < d.size() && d[e] != 0xF7) ++e;
        if (e >= d.size()) break;
        const uint8_t cmd = d[i + 4];
        const uint8_t* p = &d[i + 5];
        const size_t n = e - (i + 5);
        if (cmd == 0x02 && n >= 2 + 220)
        {
            const int bank = p[0] & 3, prog = p[1] & 127;
            auto rec = unpackMs(p + 2, 220);
            if (rec.size() >= (size_t)kRecSize)
            {
                Slot& s = L.slot[bank][prog];
                std::memcpy(s.rec, rec.data(), kRecSize);
                if (!L.used[bank][prog]) defaultName(s, bank, prog);
                L.used[bank][prog] = 1;
                ++r.programs;
            }
        }
        else if (cmd == 0x03 && n >= 220)
        {
            auto rec = unpackMs(p, 220);
            for (int k = 0; k < kUserBanks * kProgs; ++k)
            {
                const int b = k / kProgs, q = k % kProgs;
                if (L.used[b][q]) continue;
                std::memcpy(L.slot[b][q].rec, rec.data(), kRecSize);
                std::memset(L.slot[b][q].name, ' ', kNameLen);
                std::memcpy(L.slot[b][q].name, "Edit Buffer", 11);
                L.used[b][q] = 1;
                ++r.edit;
                break;
            }
        }
        else if (cmd == 0x11 && n >= 2 + kNameLen)
        {
            const int bank = p[0] & 3, prog = p[1] & 127;
            for (int k = 0; k < kNameLen; ++k) L.slot[bank][prog].name[k] = (char)(p[2 + k] & 0x7F);
            ++r.names;
        }
        else if (cmd == 0x0A && n >= 1 + 293)
        {
            const int wn = p[0] & 127;
            auto raw = unpackMs(p + 1, 293);
            if (raw.size() >= 256)
            {
                for (int k = 0; k < kWaveLen; ++k)
                    w.w[wn][k] = (float)(int16_t)(raw[2 * k] | (raw[2 * k + 1] << 8)) * (1.0f / 32768.0f);
                wavesChanged = true;
                ++r.waves;
            }
        }
        i = e;
    }
    return r;
}

// ---------------------------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------------------------
inline bool endsWithCI(const std::string& s, const char* suf)
{
    size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
    {
        char a = s[s.size() - n + i], c = suf[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != c) return false;
    }
    return true;
}

inline std::string lowerOf(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; }

inline bool readFile(const std::string& path, std::vector<uint8_t>& out, size_t maxSize = 64u << 20)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz <= 0 || (size_t)sz > maxSize) { std::fclose(f); return false; }
    out.resize((size_t)sz);
    bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

inline long fileSize(const std::string& path)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return -1;
    std::fseek(f, 0, SEEK_END);
    long sz = std::ftell(f);
    std::fclose(f);
    return sz;
}

// Two 32 KB EPROM halves: try MSB/LSB by name, then both orders.
inline bool vsFromHalves(const std::string& nameA, const std::vector<uint8_t>& a, const std::string& nameB,
                         const std::vector<uint8_t>& b, WaveBank& w)
{
    const bool aIsLsb = lowerOf(nameA).find("lsb") != std::string::npos || lowerOf(nameB).find("msb") != std::string::npos;
    if (!aIsLsb && loadVsWaves(interleave(a, b), w)) return true;
    if (loadVsWaves(interleave(b, a), w)) return true;
    return aIsLsb && loadVsWaves(interleave(a, b), w);
}

// The partner of one EPROM half: "...msb..." <-> "...lsb..." in the same folder.
inline std::string partnerOf(const std::string& path)
{
    std::string low = lowerOf(path);
    size_t slash = low.find_last_of('/');
    size_t base = slash == std::string::npos ? 0 : slash + 1;
    for (const char* pr : {"msb", "lsb", "hi", "lo", "even", "odd"})
    {
        size_t k = low.find(pr, base);
        if (k == std::string::npos) continue;
        const char* other = !std::strcmp(pr, "msb") ? "lsb" : !std::strcmp(pr, "lsb") ? "msb" : !std::strcmp(pr, "hi") ? "lo"
                          : !std::strcmp(pr, "lo") ? "hi" : !std::strcmp(pr, "even") ? "odd" : "even";
        std::string p = path;
        p.replace(k, std::strlen(pr), other);
        return p;
    }
    return std::string();
}

// Import one file (zip, syx, bin). Waves go to 'w' (which starts as the current bank), programs to 'L'.
inline std::string importFile(const std::string& path, Library& L, WaveBank& w, bool& wavesChanged, bool& progsChanged)
{
    wavesChanged = progsChanged = false;
    std::vector<uint8_t> d;
    if (!readFile(path, d)) return "Cannot read the file";
    SyxResult total;
    bool vs = false;
    auto takeSyx = [&](const std::vector<uint8_t>& s) {
        SyxResult r = importSyx(s, L, w, wavesChanged);
        total.programs += r.programs; total.names += r.names; total.waves += r.waves; total.edit += r.edit;
    };
    if (endsWithCI(path, ".syx")) takeSyx(d);
    else if (endsWithCI(path, ".zip"))
    {
        std::vector<ZipEntry> es;
        if (!zipList(d, es)) return "Not a zip I can read";
        std::vector<std::pair<std::string, std::vector<uint8_t>>> halves;
        for (auto& e : es)
        {
            if (e.usize > (32u << 20)) continue;
            std::vector<uint8_t> x;
            if (endsWithCI(e.name, ".syx") || endsWithCI(e.name, ".bin") || endsWithCI(e.name, ".rom") || e.usize == 32768u || e.usize == 65536u)
            {
                if (!zipExtract(d, e, x)) continue;
                if (endsWithCI(e.name, ".syx")) takeSyx(x);
                else if (x.size() == 65536 && !vs) vs = loadVsWaves(x, w);
                else if (x.size() == 32768) halves.emplace_back(e.name, std::move(x));
            }
        }
        for (size_t i = 0; !vs && i < halves.size(); ++i)
            for (size_t k = i + 1; !vs && k < halves.size(); ++k)
                vs = vsFromHalves(halves[i].first, halves[i].second, halves[k].first, halves[k].second, w);
    }
    else
    {
        if (d.size() == 65536) vs = loadVsWaves(d, w);
        else if (d.size() == 32768)
        {
            std::string other = partnerOf(path);
            std::vector<uint8_t> o;
            if (other.empty() || !readFile(other, o) || o.size() != 32768) return "Need both EPROMs (msb + lsb)";
            vs = vsFromHalves(path, d, other, o, w);
        }
        else takeSyx(d);
    }
    if (vs) wavesChanged = true;
    progsChanged = total.programs + total.edit > 0 || total.names > 0;
    char buf[64];
    if (vs && progsChanged) std::snprintf(buf, sizeof(buf), "VS waves + %d programs", total.programs + total.edit);
    else if (vs) std::snprintf(buf, sizeof(buf), "Imported 95 Prophet VS waves");
    else if (progsChanged) std::snprintf(buf, sizeof(buf), "Imported %d programs", total.programs + total.edit);
    else if (total.waves) std::snprintf(buf, sizeof(buf), "Imported %d user waves", total.waves);
    else return "No VS waves or programs found";
    return buf;
}

inline void listCandidates(const std::string& dir, std::vector<std::string>& out, size_t maxN)
{
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    while (dirent* e = readdir(d))
    {
        if (out.size() >= maxN) break;
        std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        if (!(endsWithCI(n, ".zip") || endsWithCI(n, ".bin") || endsWithCI(n, ".syx"))) continue;
        std::string full = dir + "/" + n;
        bool dup = false;
        for (auto& o : out) if (o == full) dup = true;
        if (!dup) out.push_back(full);
    }
    closedir(d);
}

// The drive a plugin folder sits on: <drive>/VST2 Plugins/<plugin folder>
inline std::string driveOf(const std::string& pluginFolder)
{
#if defined(_WIN32)
    (void)pluginFolder;
    return winfs::documents();                                       // Program Files cannot be written
#else
    std::string drive = pluginFolder;
    for (int up = 0; up < 2; ++up) { size_t k = drive.find_last_of('/'); if (k != std::string::npos && k > 0) drive.resize(k); }
    return drive;
#endif
}

inline std::vector<std::string> scanFiles(const std::string& pluginFolder, size_t maxN = 16)
{
    std::vector<std::string> out;
    const std::string drive = driveOf(pluginFolder);
    listCandidates(pluginFolder + "/ROM", out, 64);
    listCandidates(pluginFolder, out, 64);
#if !defined(_WIN32)                                                 // (Windows: only Documents/ROMs, not all of Documents)
    listCandidates(drive, out, 64);
#endif
    listCandidates(drive + "/ROMs", out, 64);
    listCandidates(drive + "/ROM", out, 64);
#if !defined(_WIN32)
    if (DIR* d = opendir("/media"))
    {
        while (dirent* e = readdir(d))
        {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            listCandidates("/media/" + n, out, 64);
            listCandidates("/media/" + n + "/ROMs", out, 64);
        }
        closedir(d);
    }
#endif
    listCandidates(pluginFolder + "/Content/Banks", out, 64);
    listCandidates(pluginFolder + "/Banks", out, 64);
    // keep likely files: zips and syx; .bin only at EPROM sizes (one of a 32 KB pair is enough to list)
    std::vector<std::string> keep;
    for (auto& p : out)
    {
        if (keep.size() >= maxN) break;
        if (endsWithCI(p, ".zip") || endsWithCI(p, ".syx")) { keep.push_back(p); continue; }
        const long sz = fileSize(p);
        if (sz == 65536) keep.push_back(p);
        else if (sz == 32768)
        {
            const std::string lp = lowerOf(p);
            if (lp.find("lsb") != std::string::npos || lp.find("odd") != std::string::npos) continue;   // list the pair once
            keep.push_back(p);
        }
    }
    return keep;
}

inline bool makeDir(const std::string& p)
{
    if (mkdir(p.c_str(), 0775) == 0) return true;
    if (DIR* d = opendir(p.c_str())) { closedir(d); return true; }
    return false;
}

} // namespace rv
