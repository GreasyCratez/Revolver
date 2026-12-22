// Revolver.cpp - Revolver: a four-voice analog/digital hybrid for standalone MPCs after the Dave Smith Instruments
// Poly Evolver Keyboard.
//
// SPDX-License-Identifier: MIT
//
// Engine: src/rv_synth.h (voices, modulation, sequencer, key modes). Parameters (tools/spec.py, generated into
// src/rv_params.h) hold the Poly Evolver's own program values, so an Evolver / Poly Evolver program dump loads
// 1:1 and the original's MIDI CC map drives them. The digital oscillators play Revolver's own waves until the user
// imports their Prophet VS firmware (src/rv_store.h), which gives the 95 VS waves bit for bit.
//
// Threads: process() reads parameters, plays notes and renders; it never allocates, locks or touches files. A
// low-priority worker thread does everything else: importing, scanning files, loading a program into the
// parameters (Bank/Program, step keys, the MPC's preset menu), writing preset files and telling the host about values
// it changed.

#include "mpc_plugin.h"
#include "mpc_cc_map.h"
#include "rv_params.h"
// Windows desktop test builds only (host_sim on Windows): zig 0.17.1 / clang 22's x86-64 instruction selection crashes
// on rv::Voice::render at -O2 for x86_64-windows-gnu, so the engine is compiled unoptimised there. Never applies to
// the MPC (arm32 / arm64 Linux) or Linux / macOS builds.
#if defined(_WIN32) && defined(__clang__)
#pragma clang optimize off
#endif
#include "rv_synth.h"
#if defined(_WIN32) && defined(__clang__)
#pragma clang optimize on
#endif
#include "rv_store.h"
#include "rv_factory.h"
#include "rv_presets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

using namespace rv;

class Revolver : public mpc::Plugin
{
public:
    Revolver() : mpc::Plugin(makeInfo())
    {
        ccMap_.setCcEnabled(false);
        for (int i = 0; i < kNumParams; ++i)
        {
            const ParamDef& d = kParams[i];
            mpc::Param p;
            if (d.kind == Kind::Choice)
            {
                std::vector<std::string> ch;
                for (int c = 0; c < d.nchoices; ++c) ch.push_back(d.choices[c]);
                p = mpc::choiceParam(d.id, d.name, ch, d.def);
            }
            else if (d.kind == Kind::Bool) p = mpc::boolParam(d.id, d.name, d.def != 0);
            else p = mpc::intParam(d.id, d.name, d.lo, d.hi, d.def);
            p.automatable = d.automatable;
            addParam(p);
        }
        // not mpc::pluginFolder(): its function-local static outlives a dlclose with the zig build (HyperNova lesson)
        pluginDir_ = mpc::detail::computePluginFolder();
        storeDir_ = driveOf(pluginDir_) + "/ROMs/Revolver";
        presetDir_ = driveOf(pluginDir_) + "/MPC Documents/Plugin Presets/Instruments/" + mpc::detail::baseNameOf(pluginDir_);
        loadLibrary(storeDir_ + "/programs.dat", lib_);
        loaded_.reset(new WaveBank());
        haveWaves_ = loadWaves(storeDir_ + "/waves.dat", *loaded_);
        // the host's preset list: built-in programs, then the imported ones
        for (int f = 0; f < flatCount(); ++f)
        {
            int b, p;
            flatToBankProg(f, b, p);
            addProgram(programLabel(b, p).c_str(), {});
        }
        files_ = scanFiles(pluginDir_);
        updateStatus("");
        startedAt_ = now();
        worker_ = std::thread([this] { workerLoop(); });
    }

    ~Revolver() override
    {
        { std::lock_guard<std::mutex> lk(wm_); quit_ = true; }
        wcv_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sr_ = (float)sampleRate;
        synth_.prepare(sr_);
        std::lock_guard<std::mutex> lk(txt_);
        if (haveWaves_)
        {
            WaveBank& w = synth_.spareWaves();
            w = *loaded_;
            synth_.publishWaves(w);
        }
    }

    void reset() override { synth_.reset(); }

    void process(mpc::ProcessContext& ctx) override
    {
        ccMap_.flush(*this);
        int pv[kNumParams];
        for (int i = 0; i < kNumParams; ++i) pv[i] = getInt(i);
        synth_.hostBpmValid = ctx.transport.tempoValid;
        if (ctx.transport.tempoValid) synth_.hostBpm = ctx.transport.bpm;
        // sequencer start / stop: the Start/Stop key, or the MPC's transport with Seq Clock = MPC Play
        const bool playing = ctx.transport.valid && ctx.transport.playing;
        const bool want = pv[P_SEQCLOCK] == 2 ? playing : pv[P_SEQRUN] != 0;
        if (want != seqWant_) { synth_.setSeqRun(pv, want); seqWant_ = want; }
        if (pv[P_SEQRESET] && !resetSeen_) { synth_.seqReset(pv); resetSeen_ = true; }
        if (!pv[P_SEQRESET]) resetSeen_ = false;

        float* L = ctx.outputs[0];
        float* R = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        const int n = ctx.numFrames;
        std::fill(L, L + n, 0.0f);
        if (R != L) std::fill(R, R + n, 0.0f);
        int ev = 0;
        const int sub = 32;
        for (int start = 0; start < n; start += sub)
        {
            const int m = std::min(sub, n - start);
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset < start + m) handleMidi(pv, ctx.midi[ev++]);
            if (R != L) synth_.render(pv, L + start, R + start, m);
            else { float tmp[32] = {0}; synth_.render(pv, L + start, tmp, m); for (int i = 0; i < m; ++i) L[start + i] = 0.5f * (L[start + i] + tmp[i]); }
        }
        while (ev < ctx.numMidiEvents) handleMidi(pv, ctx.midi[ev++]);
        const float vol = (float)pv[P_VOLUME] / 100.0f;
        const float g = vol * vol * 0.5f * synth_.ctl.ccVolume;
        for (int i = 0; i < n; ++i)
        {
            L[i] = softLimit(L[i] * g);
            if (R != L) R[i] = softLimit(R[i] * g);
        }
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        const ParamDef& d = kParams[index];
        const int v = (int)std::lround(plain);
        char buf[64];
        static const char* nn[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        switch (d.disp)
        {
            case Disp::Bipolar:
                if (v == 99) out = "0"; else { std::snprintf(buf, sizeof(buf), "%+d", v - 99); out = buf; }
                return true;
            case Disp::Note:
                std::snprintf(buf, sizeof(buf), "%s %d", nn[v % 12], v / 12 - 2); out = buf; return true;
            case Disp::FbNote:
                std::snprintf(buf, sizeof(buf), "%s %d", nn[(v + 24) % 12], (v + 24) / 12 - 2); out = buf; return true;
            case Disp::Fine:
                if (v == 50) out = "0"; else { std::snprintf(buf, sizeof(buf), "%+d", v - 50); out = buf; }
                return true;
            case Disp::AShape:
                if (v == 0) out = "Saw"; else if (v == 1) out = "Tri"; else if (v == 2) out = "Saw/Tri";
                else { std::snprintf(buf, sizeof(buf), "Pulse %d", v - 3); out = buf; }
                return true;
            case Disp::Wave:
                if (v < 95 && wavesFromRom_.load()) std::snprintf(buf, sizeof(buf), "%d  VS %d", v + 1, v + 32);
                else if (v >= 96) std::snprintf(buf, sizeof(buf), "%d  user", v + 1);
                else std::snprintf(buf, sizeof(buf), "%d", v + 1);
                out = buf;
                return true;
            case Disp::DTime:
                if (v > 150) { out = kDlySyncNames[std::min(15, v - 151)]; return true; }
                {
                    const float ms = delaySeconds((float)v) * 1000.0f;
                    if (ms >= 1000.0f) std::snprintf(buf, sizeof(buf), "%d  1.00 s", v);
                    else if (ms >= 10.0f) std::snprintf(buf, sizeof(buf), "%d  %.0f ms", v, ms);
                    else std::snprintf(buf, sizeof(buf), "%d  %.1f ms", v, ms);
                }
                out = buf;
                return true;
            case Disp::LFreq:
                if (v > 150) { out = kLfoSyncNames[std::min(9, v - 151)]; return true; }
                {
                    const float hz = lfoHz((float)v);
                    if (hz < 1.0f) std::snprintf(buf, sizeof(buf), "%d  %.2f Hz", v, hz);
                    else std::snprintf(buf, sizeof(buf), "%d  %.1f Hz", v, hz);
                }
                out = buf;
                return true;
            case Disp::OMorph:
                if (v == 100) out = "Both";
                else if (v == 0) out = "Analog only";
                else if (v == 200) out = "Digital only";
                else { std::snprintf(buf, sizeof(buf), v < 100 ? "Analog %d" : "Digital %d", v < 100 ? 100 - v : v - 100); out = buf; }
                return true;
            case Disp::Xpose:
                if (v == 0) out = "Key Off"; else if (v == 37) out = "0"; else { std::snprintf(buf, sizeof(buf), "%+d", v - 37); out = buf; }
                return true;
            case Disp::Glide:
                if (v == 0) out = "Off";
                else if (v <= 100) { std::snprintf(buf, sizeof(buf), "%d", v); out = buf; }
                else if (v < 200) { std::snprintf(buf, sizeof(buf), "Finger %d", v - 99); out = buf; }
                else out = "Key Off";
                return true;
            case Disp::Step:
            {
                if (v == 101) { out = "Reset"; return true; }
                if (v == 102) { out = "Rest"; return true; }
                const int s = (index - P_S1_1) / 16;
                const int dest = getInt(P_S1DEST + s);
                if (dest >= 1 && dest <= 5)                 // pitch: half semitones, shown as a note
                {
                    const int semi = v / 2;
                    std::snprintf(buf, sizeof(buf), "%s%d%s", nn[semi % 12], semi / 12, (v & 1) ? "+" : "");
                }
                else std::snprintf(buf, sizeof(buf), "%d", v);
                out = buf;
                return true;
            }
            case Disp::Program:
            {
                std::lock_guard<std::mutex> lk(txt_);
                out = programLabel(getInt(P_BANK), v);
                if (out.size() > 31) out.resize(31);
                return true;
            }
            case Disp::File:
            {
                std::lock_guard<std::mutex> lk(txt_);
                if (v < (int)files_.size())
                {
                    const std::string& p = files_[(size_t)v];
                    size_t k = p.find_last_of('/');
                    out = k == std::string::npos ? p : p.substr(k + 1);
                    if (out.size() > 31) out = out.substr(0, 29) + "..";
                }
                else out = files_.empty() ? "(no .zip / .syx / .bin found)" : "-";
                return true;
            }
            case Disp::Status:
            {
                std::lock_guard<std::mutex> lk(txt_);
                out = status_;
                return true;
            }
            default:
                return false;
        }
    }

    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.push_back(1);
        out.push_back((uint8_t)loadedBank_.load());
        out.push_back((uint8_t)loadedProg_.load());
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (size >= 3 && data[0] == 1) { loadedBank_.store(data[1]); loadedProg_.store(data[2]); }
        else { loadedBank_.store(getInt(P_BANK)); loadedProg_.store(getInt(P_PROG)); }
        quietUntil_.store(now() + 1500);
        closeLists_.store(true);                      // a project or preset never opens with a pick-list showing
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Revolver";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('R', 'v', 'l', 'v');
        // 0.3.0: wave morph, osc morph (0.2.0: mod on/off keys, modulators 5-8); in the preset files. 0.3.1 keeps 3:
        // it only added Open List, a plugin parameter that is not part of a program or preset (state is stored by id).
        // 0.6.0: the BENT parameters (part of a program, so in the preset files) and the Bent programs -> 4
        i.version = 4;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 0;
        return i;
    }

    static inline float softLimit(float x)
    {
        float a = std::fabs(x);
        if (a < 0.7f) return x;
        float y = 0.7f + 0.3f * fastTanh((a - 0.7f) / 0.3f);
        return x < 0.0f ? -y : y;
    }

    static int64_t now()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // ----- programs: flat list = built-in, then imported banks 1..4 in order
    int flatCount() const { return kFactoryCount + lib_.count(); }
    bool flatToBankProg(int f, int& bank, int& prog) const
    {
        if (f < 0) return false;
        if (f < kFactoryCount) { bank = 0; prog = f; return true; }
        f -= kFactoryCount;
        for (int b = 0; b < kUserBanks; ++b)
            for (int p = 0; p < kProgs; ++p)
                if (lib_.used[b][p] && f-- == 0) { bank = b + 1; prog = p; return true; }
        return false;
    }
    int toFlat(int bank, int prog) const
    {
        if (bank == 0) return prog < kFactoryCount ? prog : -1;
        int f = kFactoryCount;
        for (int b = 0; b < kUserBanks; ++b)
            for (int p = 0; p < kProgs; ++p)
                if (lib_.used[b][p]) { if (b + 1 == bank && p == prog) return f; ++f; }
        return -1;
    }
    bool hasProgram(int bank, int prog) const
    {
        if (bank == 0) return prog >= 0 && prog < kFactoryCount;
        return bank >= 1 && bank <= kUserBanks && prog >= 0 && prog < kProgs && lib_.used[bank - 1][prog];
    }
    std::string programLabel(int bank, int prog) const
    {
        char buf[48];
        if (bank == 0 && prog < kFactoryCount) std::snprintf(buf, sizeof(buf), "B%03d %s", prog + 1, kFactoryNames[prog]);
        else if (hasProgram(bank, prog)) std::snprintf(buf, sizeof(buf), "%d-%03d %s", bank, prog + 1, slotName(lib_.slot[bank - 1][prog]).c_str());
        else std::snprintf(buf, sizeof(buf), "%s %03d (empty)", bank == 0 ? "B" : kCh_bank[std::min(4, bank)], prog + 1);
        return buf;
    }

    mpc::CcMap ccMap_;   // hardware controller map, NRPN only: the CC half would clash with this plugin's own CC chart (SDK docs/roto-control.md)

    void handleMidi(const int* pv, const mpc::MidiEvent& e)
    {
        if (ccMap_.handle(*this, e))   // a mapped controller knob: the worker tick tells the host
        {
            const int i = ccMap_.lastParam();
            if (i >= 0 && i < kNumParams) ccDirty_[i].store(true);
            return;
        }
        if (e.isNoteOn()) synth_.noteOn(pv, e.note(), e.velocity());
        else if (e.isNoteOff()) synth_.noteOff(pv, e.note());
        else if (e.isPitchBend()) synth_.ctl.bend = (float)e.pitchBend() / 8192.0f;
        else if (e.isAftertouch()) synth_.ctl.pressure = (float)e.data[1] / 127.0f;
        else if (e.status() == 0xA0) synth_.ctl.pressure = (float)e.data[2] / 127.0f;
        else if (e.status() == 0xC0) { pendingPc_.store(e.data[1] & 127); }
        else if (e.isController())
        {
            const int cc = e.controller(), val = e.controllerValue();
            const float f = (float)val / 127.0f;
            switch (cc)
            {
                case 1: synth_.ctl.wheel = f; return;
                case 2: synth_.ctl.breath = f; return;
                case 3: case 4: synth_.ctl.foot = f; return;
                case 7: synth_.ctl.ccVolume = f; return;
                case 11: synth_.ctl.expr = f; return;
                case 32: if (val <= 3) pendingBank_.store(val + 1); return;
                case 64: synth_.sustain(pv, val >= 64); return;
                case 74: synth_.ctl.bright = f * 164.0f; return;
                case 120: case 123: case 125: synth_.allNotesOff(); return;
                case 121: synth_.ctl = Controllers(); return;
                default: break;
            }
            if (kCcParam[cc] >= 0)
            {
                const int pi = kCcParam[cc];
                const ParamDef& d = kParams[pi];
                const int v = d.lo + (int)std::lround(f * (float)(d.hi - d.lo));
                set(pi, (float)v);
                ccDirty_[pi].store(true);
            }
        }
    }

    // the host shows at most 31 characters of a parameter's text
    void updateStatus(const std::string& msg)
    {
        std::lock_guard<std::mutex> lk(txt_);
        if (!msg.empty()) status_ = msg;
        else
        {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s, %d programs", haveWaves_ && loaded_->fromRom ? "VS waves" : "Own waves", flatCount());
            status_ = buf;
        }
        wavesFromRom_.store(haveWaves_ && loaded_->fromRom);
        if (status_.size() > 31) status_.resize(31);
    }

    // ----- worker ----------------------------------------------------------------------------------------------
    void workerLoop()
    {
#if defined(__linux__)
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
        int64_t lastScan = now();
        std::unique_lock<std::mutex> lk(wm_);
        while (!quit_)
        {
            wcv_.wait_for(lk, std::chrono::milliseconds(25));
            if (quit_) break;
            lk.unlock();
            workerTick(lastScan);
            lk.lock();
        }
    }

    void workerTick(int64_t& lastScan)
    {
        const int64_t t = now();
        for (int i = 0; i < kNumParams; ++i)
            if (ccDirty_[i].exchange(false)) notifyHostParameterChanged(i);
        // pick-lists (drawn by the skin while Open List says which): close the list once its parameter was set
        // from it (or by anything else), and whenever a project or preset was loaded
        {
            const int open = getInt(P_UIOPEN);
            const bool forced = closeLists_.exchange(false);
            if (open != 0 && (forced || (open == uiSeen_ && getInt(kMenuParam[open - 1]) != uiValue_)))
            {
                set(P_UIOPEN, 0.0f);
                notifyHostParameterChanged(P_UIOPEN);
                uiSeen_ = 0;
            }
            else if (open != uiSeen_)
            {
                uiSeen_ = open;
                if (open > 0) uiValue_ = getInt(kMenuParam[open - 1]);
            }
        }
        if (getInt(P_SEQRESET) && ++resetHold_ > 4) { set(P_SEQRESET, 0.0f); notifyHostParameterChanged(P_SEQRESET); resetHold_ = 0; }
        if (getInt(P_IMPORT)) doImport(), lastScan = 0;
        if (t - lastScan > 4000)
        {
            lastScan = t;
            auto files = scanFiles(pluginDir_);
            bool changed;
            { std::lock_guard<std::mutex> lk(txt_); changed = files != files_; files_ = files; }
            if (changed) notifyHostParameterChanged(P_ROMFILE);
        }
        const bool quiet = t < startedAt_ + 1500 || t < quietUntil_.load();
        if (!presetsChecked_ && !quiet)
        {
            presetsChecked_ = true;
            if (!presetsPresent()) { updateStatus(writePresets()); notifyHostParameterChanged(P_ROMSTAT); }
        }
        // the MPC's preset menu picked a program
        const int cur = currentProgram();
        if (cur != lastHostProgram_)
        {
            lastHostProgram_ = cur;
            int b = 0, p = 0;
            if (!quiet && flatToBankProg(cur, b, p))
            {
                set(P_BANK, (float)b); set(P_PROG, (float)p);
                notifyHostParameterChanged(P_BANK); notifyHostParameterChanged(P_PROG);
            }
        }
        // MIDI bank select / program change
        const int pb = pendingBank_.exchange(-1);
        if (pb >= 0) { set(P_BANK, (float)pb); notifyHostParameterChanged(P_BANK); }
        const int pc = pendingPc_.exchange(-1);
        if (pc >= 0 && !quiet) { set(P_PROG, (float)pc); loadProgram(getInt(P_BANK), pc); }
        stepButton(P_PROGDN, -1, false, quiet);
        stepButton(P_PROGUP, +1, false, quiet);
        stepButton(P_BANKDN, -1, true, quiet);
        stepButton(P_BANKUP, +1, true, quiet);
        // Bank / Program moved some other way (touch, data wheel, automation): load once the value has settled
        const int bank = getInt(P_BANK), prog = getInt(P_PROG);
        if (bank != loadedBank_.load() || prog != loadedProg_.load())
        {
            if (quiet) { loadedBank_.store(bank); loadedProg_.store(prog); }
            else if (bank != pendBank_ || prog != pendProg_) { pendBank_ = bank; pendProg_ = prog; pendSince_ = t; }
            else if (t - pendSince_ >= 150) loadProgram(bank, prog);
        }
    }

    void doImport()
    {
        std::string msg, path;
        const int idx = getInt(P_ROMFILE);
        { std::lock_guard<std::mutex> lk(txt_); if (idx < (int)files_.size()) path = files_[(size_t)idx]; }
        if (path.empty()) msg = "Pick a file first";
        else
        {
            updateStatus("Importing...");
            notifyHostParameterChanged(P_ROMSTAT);
            Library nl;
            std::unique_ptr<WaveBank> nw(new WaveBank());
            {
                std::lock_guard<std::mutex> lk(txt_);
                nl = lib_;
                if (haveWaves_) *nw = *loaded_; else builtinWaves(*nw);
            }
            bool wc = false, pc = false;
            msg = importFile(path, nl, *nw, wc, pc);
            const bool dirs = makeDir(driveOf(pluginDir_) + "/ROMs") && makeDir(storeDir_);
            if (wc)
            {
                if (!(dirs && saveWaves(storeDir_ + "/waves.dat", *nw))) msg = "Imported, waves.dat not saved";
                {
                    std::lock_guard<std::mutex> lk(txt_);
                    *loaded_ = *nw;
                    haveWaves_ = true;
                }
                // hand the new waves to the audio thread: fill the bank it is not reading, then publish
                WaveBank& spare = synth_.spareWaves();
                spare = *nw;
                synth_.publishWaves(spare);
            }
            if (pc)
            {
                if (!(dirs && saveLibrary(storeDir_ + "/programs.dat", nl))) msg = "Imported, programs.dat not saved";
                { std::lock_guard<std::mutex> lk(txt_); lib_ = nl; }
                updateStatus(msg);
                notifyHostParameterChanged(P_ROMSTAT);
#if !defined(_WIN32)
                const std::string pm = writePresets();
                if (pm.rfind("Presets", 0) == 0) msg = pm;          // an error writing the preset files
                else if (msg.size() + 10 <= 31) msg += " + presets";
#endif
            }
        }
        updateStatus(msg);
        set(P_IMPORT, 0.0f);
        notifyHostParameterChanged(P_IMPORT);
        notifyHostParameterChanged(P_ROMSTAT);
        notifyHostParameterChanged(P_PROG);
        for (int s = 0; s < 2; ++s) notifyHostParameterChanged(s == 0 ? P_O3SHAPE : P_O4SHAPE);
    }

    void stepButton(int param, int dir, bool bankStep, bool quiet)
    {
        if (!getInt(param)) return;
        set(param, 0.0f);
        notifyHostParameterChanged(param);
        if (quiet) return;
        int bank = getInt(P_BANK), prog = getInt(P_PROG);
        if (bankStep)
        {
            for (int k = 1; k <= 5; ++k)
            {
                const int b = ((bank + dir * k) % 5 + 5) % 5;
                bool any = false;
                for (int p = 0; p < kProgs && !any; ++p) any = hasProgram(b, p);
                if (any) { bank = b; break; }
            }
            if (!hasProgram(bank, prog)) for (prog = 0; prog < kProgs && !hasProgram(bank, prog); ++prog) {}
        }
        else
        {
            const int total = flatCount();
            int f = toFlat(bank, prog);
            f = f < 0 ? 0 : ((f + dir) % total + total) % total;
            flatToBankProg(f, bank, prog);
        }
        set(P_BANK, (float)bank);
        set(P_PROG, (float)prog);
        notifyHostParameterChanged(P_BANK);
        loadProgram(bank, prog);
    }

    bool presetsPresent() const
    {
#if defined(_WIN32)
        return true;                                                 // .xpl preset files are for the MPC only
#else
        std::FILE* f = std::fopen((presetDir_ + "/.revolver-presets").c_str(), "rb");
        if (!f) return false;
        int n = 0, ver = 0;
        bool ok = std::fscanf(f, "%d %d", &n, &ver) == 2 && n == flatCount() && ver == makeInfo().version;
        std::fclose(f);
        return ok;
#endif
    }

    std::string writePresets()
    {
        const std::string docs = driveOf(pluginDir_) + "/MPC Documents";
        if (!(makeDir(docs) && makeDir(docs + "/Plugin Presets") && makeDir(docs + "/Plugin Presets/Instruments") && makeDir(presetDir_)))
            return "Presets: no MPC Documents";
        PresetTarget t;
        t.name = makeInfo().name;
        t.manufacturer = makeInfo().vendor;
        t.category = "Synth";
        t.libraryFile = mpc::detail::libraryPath();
        t.uid = makeInfo().uniqueId;
        t.version = makeInfo().version;
        t.numPrograms = flatCount();
        t.numOutputs = 2;
        std::string err;
        Library copy;
        { std::lock_guard<std::mutex> lk(txt_); copy = lib_; }
        const int n = writePresetFolders(copy, presetDir_, t, err);
        if (err.empty())
            if (std::FILE* f = std::fopen((presetDir_ + "/.revolver-presets").c_str(), "wb")) { std::fprintf(f, "%d %d\n", n, makeInfo().version); std::fclose(f); }
        char buf[48];
        if (!err.empty()) std::snprintf(buf, sizeof(buf), "Presets stopped at %d (disk?)", n);
        else std::snprintf(buf, sizeof(buf), "%d programs + presets", n);
        return buf;
    }

    void loadProgram(int bank, int prog)
    {
        loadedBank_.store(bank);
        loadedProg_.store(prog);
        int vals[kNumParams];
        std::string name;
        bool ok;
        { std::lock_guard<std::mutex> lk(txt_); ok = programValues(lib_, bank, prog, vals, name); }
        if (ok)
            for (int i = 0; i < kNumParams; ++i)
                if (!kParams[i].plugin && getInt(i) != vals[i]) { set(i, (float)vals[i]); notifyHostParameterChanged(i); }
        notifyHostParameterChanged(P_PROG);
    }

    float sr_ = 44100.0f;
    Synth synth_;
    bool seqWant_ = false, resetSeen_ = false;
    int resetHold_ = 0;

    Library lib_;
    std::unique_ptr<WaveBank> loaded_;
    bool haveWaves_ = false;
    std::atomic<bool> wavesFromRom_{false};
    std::string pluginDir_, storeDir_, presetDir_;
    bool presetsChecked_ = false;
    std::vector<std::string> files_;
    std::string status_;
    std::mutex txt_;
    std::atomic<int> loadedBank_{0}, loadedProg_{0};
    std::atomic<int> pendingPc_{-1}, pendingBank_{-1};
    std::atomic<int64_t> quietUntil_{0};
    int64_t startedAt_ = 0;
    int lastHostProgram_ = 0;
    int pendBank_ = -1, pendProg_ = -1;
    int64_t pendSince_ = 0;
    std::atomic<bool> ccDirty_[kNumParams] = {};
    std::atomic<bool> closeLists_{true};              // put Open List back to 0 (set on load)
    int uiSeen_ = 0, uiValue_ = 0;                    // the pick-list that is open and the value it opened on

    std::thread worker_;
    std::mutex wm_;
    std::condition_variable wcv_;
    bool quit_ = false;
};

MPC_PLUGIN_ENTRY(Revolver)
