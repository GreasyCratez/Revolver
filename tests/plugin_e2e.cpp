// End-to-end check of the REAL Revolver library, driven through the VST2 interface the way the MPC drives it:
//   * parameter layout and value texts, notes sounding, the Poly Evolver CC map,
//   * built-in programs from Bank/Program and the step keys, the host's preset list,
//   * importing the user's Prophet VS firmware zip (waves) and a .syx program dump (programs) from a drive laid out
//     like the MPC's, files written to <drive>/ROMs/Revolver, MPC preset files written,
//   * a restored project is not overwritten, and host notifications never come from the audio thread.
//   g++ -std=c++17 -O2 -I<sdk>/framework -Isrc tests/plugin_e2e.cpp -ldl -lpthread -o plugin_e2e
//   RV_VS_ZIP=<your VS firmware zip> ./plugin_e2e <revolver.so>   (the zip is copied to a temp drive and removed)
#include "mpc_vst2_abi.h"
#include "rv_params.h"
#include "rv_store.h"
#include "rv_factory.h"
#include "rv_presets.h"
#include <dlfcn.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace rv;

static std::atomic<int> automates{0}, automatesOnAudio{0};
static std::thread::id audioThread;

static VstIntPtr host(AEffect*, VstInt32 op, VstInt32 index, VstIntPtr, void*, float)
{
    if (op == audioMasterAutomate && index >= 0 && index < kNumParams)
    {
        ++automates;
        if (std::this_thread::get_id() == audioThread) ++automatesOnAudio;
    }
    return op == 1 ? 2400 : 0;
}

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static void settle(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

typedef AEffect* (*Main)(audioMasterCallback);
static Main entryFn = nullptr;
static AEffect* e = nullptr;
static std::vector<float> bufL(256), bufR(256);

static float peakOf(int blocks, const std::vector<std::vector<uint8_t>>& midi = {})
{
    float pk = 0.0f;
    for (int b = 0; b < blocks; ++b)
    {
        static VstMidiEvent ev[16];
        static struct { VstInt32 numEvents; VstIntPtr reserved; VstEvent* events[16]; } list;
        list.numEvents = b == 0 ? (VstInt32)midi.size() : 0;
        for (size_t i = 0; b == 0 && i < midi.size() && i < 16; ++i)
        {
            std::memset(&ev[i], 0, sizeof(ev[i]));
            ev[i].type = kVstMidiType; ev[i].byteSize = sizeof(VstMidiEvent);
            for (size_t k = 0; k < 3 && k < midi[i].size(); ++k) ev[i].midiData[k] = (char)midi[i][k];
            list.events[i] = (VstEvent*)&ev[i];
        }
        e->dispatcher(e, effProcessEvents, 0, 0, &list, 0);
        float* io[2] = {bufL.data(), bufR.data()};
        e->processReplacing(e, io, io, 256);
        for (int i = 0; i < 256; ++i) pk = std::max(pk, std::max(std::fabs(bufL[i]), std::fabs(bufR[i])));
    }
    return pk;
}

static std::string display(int i) { char buf[256] = {}; e->dispatcher(e, effGetParamDisplay, i, 0, buf, 0); return buf; }
static std::string pname(int i) { char buf[256] = {}; e->dispatcher(e, effGetParamName, i, 0, buf, 0); return buf; }
static float normOf(int i, int v) { const ParamDef& d = kParams[i]; return d.hi == d.lo ? 0.0f : (float)(v - d.lo) / (float)(d.hi - d.lo); }
static int plainOf(int i) { const ParamDef& d = kParams[i]; return (int)std::lround(d.lo + e->getParameter(e, i) * (d.hi - d.lo)); }
static void setp(int i, int v) { e->setParameter(e, i, normOf(i, v)); }

static AEffect* openOne()
{
    AEffect* a = entryFn(host);
    a->dispatcher(a, effOpen, 0, 0, nullptr, 0);
    a->dispatcher(a, effSetSampleRate, 0, 0, nullptr, 44100.0f);
    a->dispatcher(a, effSetBlockSize, 0, 256, nullptr, 0);
    a->dispatcher(a, effMainsChanged, 0, 1, nullptr, 0);
    return a;
}
static void closeOne(AEffect* a) { a->dispatcher(a, effMainsChanged, 0, 0, nullptr, 0); a->dispatcher(a, effClose, 0, 0, nullptr, 0); }

template <class F> static bool waitFor(int ms, F cond)
{
    for (int t = 0; t < ms; t += 50) { if (cond()) return true; settle(50); }
    return cond();
}

static bool pickFile(const std::string& name)
{
    for (int i = 0; i < 16; ++i) { setp(P_ROMFILE, i); if (display(P_ROMFILE) == name) return true; }
    return false;
}

// a built-in program by name (the bank is in category order, so never by number)
static int fac(const char* name)
{
    for (int k = 0; k < kFactoryCount; ++k)
        if (std::strcmp(kFactoryNames[k], name) == 0) return k;
    std::printf("FATAL: no built-in program \"%s\"\n", name);
    std::exit(2);
}

static std::string progText(int k)
{
    char b[48];
    std::snprintf(b, sizeof(b), "B%03d %s", k + 1, kFactoryNames[k]);
    return b;
}

static int differing(const uint8_t* rec)
{
    int want[kNumParams];
    for (int i = 0; i < kNumParams; ++i) want[i] = kParams[i].def;
    decodeProgram(rec, want);
    int bad = 0;
    for (int i = 0; i < kNumParams; ++i)
        if (!kParams[i].plugin && plainOf(i) != want[i]) { if (bad < 4) std::printf("  %s: %d, want %d\n", kParams[i].id, plainOf(i), want[i]); ++bad; }
    return bad;
}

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

int main(int argc, char** argv)
{
    if (argc < 2) { std::printf("usage: plugin_e2e <revolver.so>\n"); return 2; }
    audioThread = std::this_thread::get_id();
    const char* zip = std::getenv("RV_VS_ZIP");
    const std::string root = "/tmp/rv_e2e", drive = root + "/drive";
    const std::string tmp = drive + "/VST2 Plugins/GreasyCratez - VST - Revolver";
    const std::string store = drive + "/ROMs/Revolver";
    const std::string pdir = drive + "/MPC Documents/Plugin Presets/Instruments/GreasyCratez - VST - Revolver";
    if (std::system(("rm -rf '" + root + "' && mkdir -p '" + tmp + "' '" + drive + "/ROMs'").c_str())) {}
    // as an earlier version left it: a generated preset in the old Built-in folder, beside one the user saved there
    if (std::system(("mkdir -p '" + pdir + "/Built-in' && echo old > '" + pdir + "/Built-in/B007 Grunge Bass.xpl'"
                     " && echo mine > '" + pdir + "/Built-in/My Sound.xpl'").c_str())) {}
    setenv("MPC_PLUGIN_FOLDER", tmp.c_str(), 1);

    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::printf("dlopen: %s\n", dlerror()); return 2; }
    entryFn = (Main)dlsym(lib, "VSTPluginMain");
    e = openOne();
    CHECK(e->numParams == kNumParams, "parameter count %d", e->numParams);
    for (int i = 0; i < kNumParams; ++i) CHECK(pname(i) == kParams[i].name, "param %d name %s", i, pname(i).c_str());
    CHECK(e->numPrograms == kFactoryCount, "built-in programs listed (%d)", e->numPrograms);
    CHECK(display(P_ROMSTAT) == "Own waves, " + std::to_string(kFactoryCount) + " programs", "status '%s'", display(P_ROMSTAT).c_str());
    CHECK(display(P_O1FREQ) == "C 0" && display(P_LPENV) == "+30" && display(P_XPOSE) == "-24" && display(P_O1SHAPE) == "Saw"
          && display(P_O1GLIDE) == "Off" && display(P_O3SHAPE) == "1", "value texts: '%s' '%s' '%s' '%s' '%s' '%s'",
          display(P_O1FREQ).c_str(), display(P_LPENV).c_str(), display(P_XPOSE).c_str(), display(P_O1SHAPE).c_str(),
          display(P_O1GLIDE).c_str(), display(P_O3SHAPE).c_str());
    setp(P_D1TIME, 160); setp(P_L1FREQ, 156);
    CHECK(display(P_D1TIME) == "1/16 Step" && display(P_L1FREQ) == "1 Step", "sync texts '%s' '%s'", display(P_D1TIME).c_str(), display(P_L1FREQ).c_str());
    setp(P_S1DEST, 5); setp(P_S1_1, 25); setp(P_S1_2, 101);
    CHECK(display(P_S1_1) == "C1+" && display(P_S1_2) == "Reset", "step texts '%s' '%s'", display(P_S1_1).c_str(), display(P_S1_2).c_str());
    float pk = peakOf(60, {{0x90, 60, 100}, {0x90, 64, 100}, {0x90, 67, 100}});
    CHECK(pk > 0.02f && pk <= 1.0f, "notes sound and stay under full scale (peak %.3f)", pk);
    peakOf(4, {{0x80, 60, 0}, {0x80, 64, 0}, {0x80, 67, 0}});
    // the Poly Evolver CC map, scaled to each parameter's range
    peakOf(1, {{0xB0, 52, 127}, {0xB0, 53, 64}, {0xB0, 105, 127}});
    CHECK(plainOf(P_LPFREQ) == 164 && plainOf(P_LPRES) == 50 && plainOf(P_D1AMT) == 100, "CC52/53/105 -> %d %d %d",
          plainOf(P_LPFREQ), plainOf(P_LPRES), plainOf(P_D1AMT));
    settle(200);
    CHECK(automates.load() > 0, "CC changes announced to the host");

    // ----- pick-lists (drawn by the skin): Open List says which is showing; choosing closes it, and so does a load
    {
        // Open List stays parameter 240 (0.3.1); the BENT parameters (0.6.0) follow it, program parameters, Bend last
        CHECK(P_UIOPEN == 240 && kParams[P_UIOPEN].nchoices == kNumMenus + 1 && kParams[P_UIOPEN].plugin,
              "Open List is parameter 240, one value per menu (%d, %d)", (int)P_UIOPEN, kParams[P_UIOPEN].nchoices);
        CHECK(P_B_DATA == 241 && P_B_BEND == kNumParams - 1 && !kParams[P_B_DATA].plugin && !kParams[P_B_BEND].plugin
              && kParams[P_B_BEND].def == 0, "BENT parameters 241-248, part of a program, Bend off by default");
        int kIn = -1, kClock = -1, kPrio = -1;
        for (int k = 0; k < kNumMenus; ++k)
        {
            CHECK(kParams[kMenuParam[k]].kind == Kind::Choice, "menu %d is not a choice", k);
            if (kMenuParam[k] == P_INMODE) kIn = k + 1;
            if (kMenuParam[k] == P_SEQCLOCK) kClock = k + 1;
            if (kMenuParam[k] == P_KEYPRIO) kPrio = k + 1;
        }
        CHECK(kIn > 0 && kClock > 0 && kPrio > 0, "input mode, seq clock and key priority have lists");
        CHECK(plainOf(P_UIOPEN) == 0 && display(P_UIOPEN) == "Closed", "a list is open at the start (%d '%s')", plainOf(P_UIOPEN), display(P_UIOPEN).c_str());
        setp(P_UIOPEN, kPrio);                                                 // the key priority box was touched
        settle(150);
        CHECK(plainOf(P_UIOPEN) == kPrio && display(P_UIOPEN) == "Key Priority", "the list closed by itself (%d '%s')", plainOf(P_UIOPEN), display(P_UIOPEN).c_str());
        setp(P_SEQCLOCK, 2);                                                   // another menu's parameter moves: stays open
        setp(P_LPRES, 40);
        settle(150);
        CHECK(plainOf(P_UIOPEN) == kPrio, "the key priority list closed on a seq clock change (%d)", plainOf(P_UIOPEN));
        const int before = automates.load();
        setp(P_KEYPRIO, 1);                                                    // a name in the list was touched
        CHECK(waitFor(1000, [] { return plainOf(P_UIOPEN) == 0; }), "the list stays open after a choice (%d)", plainOf(P_UIOPEN));
        CHECK(automates.load() > before, "the host was not told that the list closed");
        CHECK(plainOf(P_KEYPRIO) == 1 && display(P_KEYPRIO) == "Low Retrig", "the choice itself: %d '%s'", plainOf(P_KEYPRIO), display(P_KEYPRIO).c_str());
        // straight from one list to another; the Close key and the dimmed page set 0 themselves
        setp(P_UIOPEN, kIn); settle(100);
        setp(P_UIOPEN, kClock); settle(100);
        setp(P_INMODE, 2);
        settle(200);
        CHECK(plainOf(P_UIOPEN) == kClock, "the seq clock list closed on an input mode change (%d)", plainOf(P_UIOPEN));
        setp(P_SEQCLOCK, 0);
        CHECK(waitFor(1000, [] { return plainOf(P_UIOPEN) == 0; }), "the seq clock list stays open (%d)", plainOf(P_UIOPEN));
        setp(P_UIOPEN, kIn); settle(100);
        setp(P_UIOPEN, 0); settle(150);                                        // Close key
        CHECK(plainOf(P_UIOPEN) == 0 && plainOf(P_INMODE) == 2, "closing without choosing changed something (%d, %d)", plainOf(P_UIOPEN), plainOf(P_INMODE));
        setp(P_INMODE, 0); settle(150);                                        // ... and the closed list does not come back
        CHECK(plainOf(P_UIOPEN) == 0, "a closed list reopened (%d)", plainOf(P_UIOPEN));
        // saved with a list open: the project comes back with it closed, everything else as saved
        setp(P_UIOPEN, kPrio); settle(100);
        void* chunk = nullptr;
        const VstIntPtr len = e->dispatcher(e, effGetChunk, 0, 0, &chunk, 0);
        std::vector<uint8_t> saved((uint8_t*)chunk, (uint8_t*)chunk + len);
        setp(P_UIOPEN, 0); setp(P_KEYPRIO, 5); settle(100);
        e->dispatcher(e, effSetChunk, 0, (VstIntPtr)saved.size(), saved.data(), 0);
        CHECK(waitFor(1000, [] { return plainOf(P_UIOPEN) == 0; }), "a project opened with a pick-list showing (%d)", plainOf(P_UIOPEN));
        CHECK(plainOf(P_KEYPRIO) == 1 && plainOf(P_SEQCLOCK) == 0, "the restored choices (%d, %d)", plainOf(P_KEYPRIO), plainOf(P_SEQCLOCK));
        setp(P_KEYPRIO, 4); setp(P_SEQCLOCK, 1); setp(P_LPRES, 50);
        settle(1600);                                                          // past the guard a load starts
    }

    // built-in programs with the Program knob (after the start-up guard)
    settle(1500);
    const int gb = fac("Grunge Bass"), fm = fac("FM Bells"), wm = fac("Wave Morph Pad"), sb = fac("Stereo Brass");
    setp(P_BANK, 0); setp(P_PROG, gb);
    settle(400);
    CHECK(differing(kFactory[gb]) == 0, "Grunge Bass loaded into every program parameter");
    CHECK(display(P_PROG) == progText(gb), "program text '%s'", display(P_PROG).c_str());
    setp(P_PROGUP, 1); settle(300);
    CHECK(plainOf(P_PROG) == gb + 1 && plainOf(P_PROGUP) == 0 && differing(kFactory[gb + 1]) == 0, "PROG + -> next program, key released");
    setp(P_PROG, fm); settle(400);
    pk = peakOf(60, {{0x90, 60, 110}});
    CHECK(pk > 0.02f, "FM Bells sounds (%.3f)", pk);
    peakOf(2, {{0x80, 60, 0}});
    // a built-in program with Revolver's extension parameters (wave morph) loads them, and the next one clears them
    setp(P_PROG, wm); settle(400);
    CHECK(plainOf(P_O3WAVEB) == 30 && plainOf(P_O3SCAN) == 1 && plainOf(P_O3MORPH) == 50 && display(P_PROG) == progText(wm),
          "Wave Morph Pad: wave B %d scan %d morph %d '%s'", plainOf(P_O3WAVEB), plainOf(P_O3SCAN), plainOf(P_O3MORPH), display(P_PROG).c_str());
    setp(P_OSCMORPH, 40);
    CHECK(display(P_OSCMORPH) == "Analog 60", "osc morph text '%s'", display(P_OSCMORPH).c_str());
    setp(P_PROG, fm); settle(400);
    CHECK(plainOf(P_O3MORPH) == 0 && plainOf(P_OSCMORPH) == 100 && differing(kFactory[fm]) == 0, "an original-style program clears the extras");
    // presets written at start for the built-in bank: one folder per category; the old Built-in folder's generated
    // presets are gone (made before the first start, with a file of the user's that must stay)
    CHECK(waitFor(8000, [&] { return std::system(("test $(ls '" + pdir + "'/Factory\\ -\\ */*.xpl | wc -l) -eq "
                                                   + std::to_string(kFactoryCount)).c_str()) == 0; }),
          "%d built-in presets in the category folders", kFactoryCount);
    CHECK(std::system(("test -f '" + pdir + "/Factory - Bass/" + progText(gb) + ".xpl'").c_str()) == 0, "Grunge Bass in Factory - Bass");
    {
        // 0.6.0: the Bent programs, with ':' made file-safe ("Bent: ROM Rot" -> "B101 Bent - ROM Rot.xpl")
        char bn[32];
        std::snprintf(bn, sizeof(bn), "B%03d Bent - ROM Rot", fac("Bent: ROM Rot") + 1);
        CHECK(std::system(("test -f '" + pdir + "/Factory - Bent/" + bn + ".xpl'").c_str()) == 0, "%s in Factory - Bent", bn);
    }
    CHECK(std::system(("test ! -e '" + pdir + "/Built-in/B007 Grunge Bass.xpl' && test -f '" + pdir + "/Built-in/My Sound.xpl'").c_str()) == 0,
          "old generated Built-in preset removed, the user's file kept");

    // the sequencer: Seq Bassline plays on a key (key gates seq) and the free-running start key works
    setp(P_PROG, fac("Seq Bassline")); settle(400);
    pk = peakOf(200, {{0x90, 48, 100}});
    CHECK(pk > 0.02f, "Seq Bassline gated by a key (%.3f)", pk);
    peakOf(2, {{0x80, 48, 0}});
    setp(P_TRIGGER, 0); setp(P_SEQCLOCK, 0); setp(P_SEQRUN, 1);
    pk = peakOf(200);
    CHECK(pk > 0.02f, "free-running sequence plays with Start (%.3f)", pk);
    setp(P_SEQRUN, 0);
    peakOf(100);

    // ----- import: a .syx dump (two programs with names) and, if given, the user's VS firmware zip
    {
        std::vector<uint8_t> syx;
        auto msg = [&](uint8_t cmd, const std::vector<uint8_t>& body) {
            syx.insert(syx.end(), {0xF0, 0x01, 0x20, 0x01, cmd});
            syx.insert(syx.end(), body.begin(), body.end());
            syx.push_back(0xF7);
        };
        const int at[2][3] = {{0, 0, 2}, {2, 9, 5}};       // bank, program, built-in record to use
        for (auto& a : at)
        {
            std::vector<uint8_t> b = {(uint8_t)a[0], (uint8_t)a[1]};
            auto pk2 = packMs(kFactory[a[2]], kRecSize);
            b.insert(b.end(), pk2.begin(), pk2.end());
            msg(0x02, b);
            std::vector<uint8_t> nm = {(uint8_t)a[0], (uint8_t)a[1]};
            std::string n = a[0] == 0 ? "Dumped Pad      " : "Dumped Lead     ";
            for (char c : n) nm.push_back((uint8_t)c);
            msg(0x11, nm);
        }
        std::FILE* f = std::fopen((drive + "/ROMs/mydump.syx").c_str(), "wb");
        std::fwrite(syx.data(), 1, syx.size(), f);
        std::fclose(f);
    }
    CHECK(waitFor(6000, [] { return pickFile("mydump.syx"); }), "ROM page lists mydump.syx");
    setp(P_IMPORT, 1);
    CHECK(waitFor(20000, [] { return display(P_ROMSTAT) == "Imported 2 programs + presets"; }), "syx imported: '%s'", display(P_ROMSTAT).c_str());
    CHECK(plainOf(P_IMPORT) == 0, "Import key released by the plugin");
    {
        Library L;
        CHECK(loadLibrary(store + "/programs.dat", L) && L.count() == 2 && L.used[0][0] && L.used[2][9]
              && slotName(L.slot[2][9]) == "Dumped Lead", "programs.dat on the drive with both programs");
        CHECK(std::system(("test -f '" + pdir + "/Bank 1/1-001 Dumped Pad.xpl' && test -f '" + pdir + "/Bank 3/3-010 Dumped Lead.xpl'").c_str()) == 0,
              "preset files for the imported programs");
    }
    setp(P_BANK, 3); setp(P_PROG, 9); settle(400);
    CHECK(differing(kFactory[5]) == 0 && display(P_PROG) == "3-010 Dumped Lead", "imported program loads ('%s')", display(P_PROG).c_str());
    // preset file -> effSetChunk sets that program and keeps the user's volume
    {
        std::ifstream xf(pdir + "/Factory - Keys & Poly/" + progText(sb) + ".xpl");
        std::stringstream ss; ss << xf.rdbuf();
        const std::string x = ss.str();
        CHECK(x.find("<preset>" + progText(sb) + "</preset>") != std::string::npos && x.find("uid=\"52766c76\"") != std::string::npos
              && x.find("manufacturer=\"GreasyCratez\"") != std::string::npos, "preset XML like the MPC's own");
        size_t a = x.find("<state>"), z = x.find("</state>");
        std::vector<uint8_t> st;
        if (a != std::string::npos && z != std::string::npos && juceBase64Decode(x.substr(a + 7, z - a - 7), st) && st.size() > 160)
        {
            setp(P_VOLUME, 66);
            e->dispatcher(e, effSetChunk, 0, (VstIntPtr)(st.size() - 160), st.data() + 160, 0);
            settle(2000);
            CHECK(differing(kFactory[sb]) == 0 && plainOf(P_BANK) == 0 && plainOf(P_PROG) == sb, "preset file loads Stereo Brass");
            CHECK(plainOf(P_VOLUME) == 66, "a preset keeps the user's volume (%d)", plainOf(P_VOLUME));
        }
        else CHECK(false, "preset state does not decode");
    }
    if (zip && *zip)
    {
        if (std::system(("cp '" + std::string(zip) + "' '" + drive + "/ROMs/vs.zip'").c_str())) {}
        CHECK(waitFor(6000, [] { return pickFile("vs.zip"); }), "ROM page lists vs.zip");
        setp(P_IMPORT, 1);
        CHECK(waitFor(20000, [] { return display(P_ROMSTAT) == "Imported 95 Prophet VS waves"; }), "VS import: '%s'", display(P_ROMSTAT).c_str());
        WaveBank* w = new WaveBank();
        CHECK(loadWaves(store + "/waves.dat", *w) && w->fromRom == 1, "waves.dat on the drive");
        delete w;
        setp(P_O3SHAPE, 4);
        CHECK(display(P_O3SHAPE) == "5  VS 36", "wave text after import '%s'", display(P_O3SHAPE).c_str());
    }
    else std::printf("  (RV_VS_ZIP not set: VS wave import skipped)\n");

    // state: edit, save, load another program, restore -> the edit comes back
    setp(P_BANK, 0); setp(P_PROG, 1); settle(400);
    setp(P_LPFREQ, 11);
    void* chunk = nullptr;
    VstIntPtr len = e->dispatcher(e, effGetChunk, 0, 0, &chunk, 0);
    std::vector<uint8_t> saved((uint8_t*)chunk, (uint8_t*)chunk + len);
    setp(P_PROG, 3); settle(400);
    e->dispatcher(e, effSetChunk, 0, (VstIntPtr)saved.size(), saved.data(), 0);
    settle(2000);
    CHECK(plainOf(P_PROG) == 1 && plainOf(P_LPFREQ) == 11, "restored state kept (prog %d, freq %d)", plainOf(P_PROG), plainOf(P_LPFREQ));
    closeOne(e);

    // a plugin update replaces the whole plugin folder: programs and waves survive on the drive
    if (std::system(("rm -rf '" + tmp + "' && mkdir -p '" + tmp + "'").c_str())) {}
    e = openOne();
    CHECK(e->numPrograms == kFactoryCount + 2, "new instance lists built-in + imported (%d)", e->numPrograms);
    char nm[64] = {};
    e->dispatcher(e, effGetProgramNameIndexed, kFactoryCount + 1, 0, nm, 0);
    CHECK(std::string(nm) == "3-010 Dumped Lead", "imported program name '%s'", nm);
    if (zip && *zip) CHECK(display(P_ROMSTAT) == "VS waves, " + std::to_string(kFactoryCount + 2) + " programs", "status after reload '%s'", display(P_ROMSTAT).c_str());
    settle(1700);
    e->dispatcher(e, effSetProgram, 0, kFactoryCount, nullptr, 0);
    settle(500);
    CHECK(plainOf(P_BANK) == 1 && plainOf(P_PROG) == 0 && differing(kFactory[2]) == 0, "host preset 16 -> Bank 1 / 1 (%d/%d)",
          plainOf(P_BANK), plainOf(P_PROG));
    CHECK(automatesOnAudio.load() == 0, "%d host notifications came from the audio thread", automatesOnAudio.load());
    closeOne(e);
    if (std::system(("rm -rf '" + root + "'").c_str())) {}
    if (fails) { std::printf("plugin_e2e: %d FAILED\n", fails); return 1; }
    std::printf("plugin_e2e: all passed\n");
    return 0;
}
