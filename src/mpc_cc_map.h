// mpc_cc_map.h - fixed MIDI CC / NRPN map so a hardware controller (e.g. Melbourne Instruments
// ROTO-CONTROL) can drive an instrument's parameters with no MIDI Learn on the MPC.
//
// SPDX-License-Identifier: MIT
//
// The map is the same for every plugin, so one generated controller setup per plugin
// (tools/roto_setup.py) always lines up with the code:
//
//   parameter 0..31   <- CC kSlotCc[index] on any channel (7-bit, 0..127 = whole range)
//   parameter N       <- NRPN address N (CC 99/98 select, CC 6 = MSB, CC 38 = LSB; 14-bit)
//
// The CC slots are the controllers the MIDI spec leaves undefined (20-31, 102-119, 14, 15),
// so they never collide with mod wheel, sustain, volume, pan, bank select or data entry.
// NRPN reaches every parameter at 14-bit resolution; CC is the simplest thing that works.
//
// Usage (instruments only: the MPC gives effects no MIDI, see docs/host-contract.md):
//   #include "mpc_cc_map.h"
//   mpc::CcMap ccMap_;                                  // member
//   process(): for each MidiEvent ev:
//                  if (ccMap_.handle(*this, ev)) continue;   // a mapped CC/NRPN: consumed
//                  ... your note / CC handling ...
//              at the end of process(): ccMap_.flush(*this);  // end of block bookkeeping
//
// handle() sets the parameter exactly as a screen or Q-Link change would (setNormalised, so
// parameterChanged() runs, and the plugin's skin, bound to the parameter, shows the new value).
// flush() clears the per-block bookkeeping. With setNotifyHost(true) it also reports each moved
// parameter to the host once per block (audioMasterAutomate), so automation can record the move;
// that is a host call from the audio thread, so it is off by default and needs a hardware check
// before a release turns it on. Realtime safe: no allocation, no locks.
//
// Choice and Bool parameters: a value v maps to v/127 of the range, so a stepped controller
// knob with N evenly spaced steps lands on choice 0..N-1 exactly.

#ifndef MPC_CC_MAP_H
#define MPC_CC_MAP_H

#include <cstdint>
#include "mpc_plugin.h"

namespace mpc {

class CcMap
{
public:
    static const int kNumSlots = 32;
    static const int kMaxParams = 1024;   // parameters above this are ignored by the NRPN path

    // CC number for parameter index i (0..31), or -1 if the parameter has no CC slot.
    static int ccForParam(int i)
    {
        static const uint8_t kSlotCc[kNumSlots] = {
            20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
            102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119,
            14, 15 };
        return (i >= 0 && i < kNumSlots) ? (int)kSlotCc[i] : -1;
    }
    // Parameter index for a CC number, or -1.
    static int paramForCc(int cc)
    {
        if (cc >= 20 && cc <= 31) return cc - 20;
        if (cc >= 102 && cc <= 119) return 12 + (cc - 102);
        if (cc == 14) return 30;
        if (cc == 15) return 31;
        return -1;
    }

    // Only listen on one MIDI channel (1..16); 0 = any channel (default: the MPC track already
    // decides which controller reaches this plugin).
    void setChannel(int channel1to16) { channel_ = (channel1to16 >= 1 && channel1to16 <= 16) ? channel1to16 : 0; }
    void setCcEnabled(bool on) { ccOn_ = on; }
    void setNrpnEnabled(bool on) { nrpnOn_ = on; }
    void setNotifyHost(bool on) { notify_ = on; }

    // Returns true if the event was a mapped CC or part of an NRPN message for this plugin.
    template <class PluginT>
    bool handle(PluginT& p, const MidiEvent& e)
    {
        last_ = -1;
        if (!e.isController()) return false;
        if (channel_ != 0 && e.channel() != channel_ - 1) return false;
        const int cc = e.controller();
        const int v = e.controllerValue();

        if (nrpnOn_)
        {
            switch (cc)
            {
                case 99: nrpnMsb_ = v; rpnActive_ = false; return true;          // NRPN address MSB
                case 98: nrpnLsb_ = v; rpnActive_ = false; return true;          // NRPN address LSB
                case 101: case 100: rpnActive_ = true; return false;             // RPN (bend range etc.)
                case 6:                                                          // data entry MSB
                {
                    if (rpnActive_ || nrpnMsb_ < 0 || nrpnLsb_ < 0) return false;
                    dataMsb_ = v;
                    // Coarse value now (7-bit NRPN senders stop here); CC 38 refines it.
                    apply(p, nrpnMsb_ * 128 + nrpnLsb_, (float)v / 127.0f);
                    return true;
                }
                case 38:                                                         // data entry LSB
                {
                    if (rpnActive_ || nrpnMsb_ < 0 || nrpnLsb_ < 0 || dataMsb_ < 0) return false;
                    apply(p, nrpnMsb_ * 128 + nrpnLsb_, (float)(dataMsb_ * 128 + v) / 16383.0f);
                    return true;
                }
                default: break;
            }
        }
        if (ccOn_)
        {
            const int idx = paramForCc(cc);
            if (idx >= 0 && idx < p.numParams()) { apply(p, idx, (float)v / 127.0f); return true; }
        }
        return false;
    }

    // Call once per process() (start or end): clears the block's bookkeeping, and with
    // setNotifyHost(true) reports moved parameters to the host.
    template <class PluginT>
    void flush(PluginT& p)
    {
        if (!anyDirty_) return;
        anyDirty_ = false;
        for (int w = 0; w < kMaxParams / 32; ++w)
        {
            uint32_t bits = dirty_[w];
            if (bits == 0) continue;
            dirty_[w] = 0;
            if (!notify_) continue;
            for (int b = 0; b < 32; ++b)
                if (bits & (1u << b)) p.notifyHostParameterChanged(w * 32 + b);
        }
    }

    // The parameter the last handle() call changed, or -1. Lets a plugin that announces changes from its
    // own worker thread (never from process()) flag it there: if (ccMap_.handle(*this, ev)) { int i =
    // ccMap_.lastParam(); if (i >= 0) dirty_[i].store(true); continue; }
    int lastParam() const { return last_; }

    void reset() { nrpnMsb_ = nrpnLsb_ = dataMsb_ = -1; rpnActive_ = false; }

private:
    template <class PluginT>
    void apply(PluginT& p, int index, float norm)
    {
        if (index < 0 || index >= p.numParams() || index >= kMaxParams) return;
        if (p.getNormalised(index) == norm) return;
        p.setNormalised(index, norm);
        last_ = index;
        dirty_[index >> 5] |= 1u << (index & 31);
        anyDirty_ = true;
    }

    int channel_ = 0;
    bool ccOn_ = true, nrpnOn_ = true, notify_ = false;
    int nrpnMsb_ = -1, nrpnLsb_ = -1, dataMsb_ = -1;
    bool rpnActive_ = false;
    int last_ = -1;
    uint32_t dirty_[kMaxParams / 32] = {};
    bool anyDirty_ = false;
};

} // namespace mpc

#endif
