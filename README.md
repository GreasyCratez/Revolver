# Revolver

Revolver is a Poly Evolver-style four-voice analog/digital hybrid synthesizer for standalone Akai MPCs.

![Revolver, OSC > ANALOG page](docs/screenshots/revolver.png)

Each voice has two analog oscillators, two digital wave oscillators, noise, a stereo 2/4-pole lowpass filter, a VCA,
a highpass filter, tuned feedback, distortion, a three-tap delay and an output hack. Modulation has three envelopes,
four LFOs, eight modulators and fixed controller routes. A 4 x 16 step sequencer is built in. Revolver has 106
built-in programs. The full manual is [docs/MANUAL.md](docs/MANUAL.md).

Not affiliated with or endorsed by the makers of the original hardware.

## Requirements

- An MPC standalone with MPC OS 3.10.1 or later.
- On the MPC: Preferences > Enhancements (Beta) > turn on **Enable Enhancements** and **External Plugin Support**.

Revolver is an instrument. Does not run on the MPC Sample.

## Install

1. Get `Revolver-<version>-mpc-sdk.zip` from the GitHub release, or install Revolver with the OpenMPC Plugin Manager.
2. Unzip it. Copy the folder `GreasyCratez - VST - Revolver` into `VST2 Plugins` at the root of an MPC drive.
3. Restart the MPC.
4. Add Revolver to a plugin track.

## Your own wave and program files (optional)

Revolver ships no ROM data. Without your files, the digital oscillators play Revolver's own waves.

1. Copy your files onto the MPC drive: the drive root, its `ROMs` folder, or `ROM/` in the plugin folder.
   - Or use `Content/Banks` in the plugin folder. Updating the plugin replaces that folder, so keep a copy of your files.
   - VS firmware EPROM images that you own (the `.zip`, or the two 32 KB `.bin` halves). They give waves 1-95.
   - Program dumps of the original instrument (`.syx`, or a `.zip` of them). They go to Bank 1-4.
2. Open PROGRAM > ROM.
3. Turn **File** to the file.
4. Push **Import**.

**Revolver writes outside its own folder.** It keeps the imported data in `ROMs/Revolver/` on the same drive
(`waves.dat`, `programs.dat`). It writes every program as an MPC preset in
`MPC Documents/Plugin Presets/Instruments/GreasyCratez - VST - Revolver/`.

## Pages and Q-Links

There are six function keys. Push a key again to go to its next page. Touch a control to put its bank on the
Q-Links. Most pages have their Q-Link banks in **rows**: a bank is one row, read left to right, and the banks follow
from top to bottom. MOD > LFOs and MOD > MODS have their banks in **columns**: a bank is one column, read top to
bottom. The tables in [docs/MANUAL.md](docs/MANUAL.md) give every control.

| Key | Page | Bank 1 | Bank 2 | Bank 3 | Bank 4 |
|---|---|---|---|---|---|
| OSC | ANALOG (rows) | Osc 1: Frequency, Fine, Shape/PW, Level | Osc 2: the same | Osc 1 Glide, Osc 2 Glide, Noise, Osc Slop | - |
| OSC | DIGITAL (rows) | Osc 3: Frequency, Fine, Shape/PW, Level | Osc 3: FM, Ring Mod, Shape Seq, Glide | Osc 4: Frequency, Fine, Shape/PW, Level | Osc 4: FM, Ring Mod, Shape Seq, Glide |
| OSC | MORPH (rows) | Osc 3: Wave A, Wave B, Morph | Osc 4: Wave A, Wave B, Morph | Osc Morph | - |
| FILTER | LOWPASS (rows) | Frequency, Resonance, Env Amount, Velocity | Attack, Decay, Sustain, Release | Key Amount, Audio Mod, L/R Split | - |
| FILTER | AMP (rows) | VCA Level, Env Amount, Velocity, Output Pan | Attack, Decay, Sustain, Release | Voice Level, Master Volume | - |
| FX | FB/DIST (rows) | HP Frequency, Fdbk Frequency, Fdbk Level, Distortion | Output Hack, Voice Level | - | - |
| FX | DELAY (rows) | Time 1, Time 2, Time 3, Feedback 1 | Amount 1, Amount 2, Amount 3, Feedback 2 | - | - |
| FX | BENT (rows) | Data Bus, DSP Clk, Touch, X-Talk | Seq Slip, Dly RAM, ROM, Bend | - | - |
| MOD | ENV 3 (rows) | Destination, Amount, Velocity, Delay | Attack, Decay, Sustain, Release | - | - |
| MOD | LFOs (columns) | LFO 1: Frequency, Amount, Shape, Destination | LFO 2 | LFO 3 | LFO 4 |
| MOD | MODS 1-4, MODS 5-8 (columns) | Mod 1 (or 5): Source, Destination, Amount | Mod 2 (6) | Mod 3 (7) | Mod 4 (8) |
| MOD | CTRL (rows) | Amounts: Velocity, Mod Wheel, Pressure, Breath | Destinations of the same | Amounts: Foot, In Peak, In Env Follower | Destinations of the same |
| SEQ | SEQ 1 to SEQ 4 (rows) | Steps 1-4 | Steps 5-8 | Steps 9-12 | Steps 13-16 |
| SEQ | SETUP (rows) | BPM, Clock Divide, Trigger Select | Seq 1-4 Destination | - | - |
| PROGRAM | PROGRAM (rows) | Master Volume, Voice Volume, Polyphony | Key Off/Xpose, Pitch Wheel Range, Osc Slop | - | - |
| PROGRAM | ROM (rows) | File, Master Volume | - | - | - |

Program Mode Q-Links 1-16: LP Frequency, Resonance, Env Amount, LP Decay; Amp Attack, Decay, Sustain, Release;
Osc 3 Wave, Osc 4 Wave, FM 4>3, Distortion; Delay 1 Amount, Delay Feedback 1, Fdbk Level, LFO 1 Amount.

## Gallery

| | |
|---|---|
| ![PROGRAM](docs/skin-preview/Revolver%20-%20PROGRAM%20PROGRAM.png) | ![DIGITAL](docs/skin-preview/Revolver%20-%20OSC%20DIGITAL.png) |
| ![LOWPASS](docs/skin-preview/Revolver%20-%20FILTER%20LOWPASS.png) | ![LFOs](docs/skin-preview/Revolver%20-%20MOD%20LFOs.png) |
| ![SEQ 1](docs/skin-preview/Revolver%20-%20SEQ%20SEQ%201.png) | ![BENT](docs/skin-preview/Revolver%20-%20FX%20BENT.png) |

## Tested on

From [tested.json](tested.json):

| Version | Device | Firmware | Date |
|---|---|---|---|
| 0.6.0 | MPC Key 61 | 3.10.1.12 | 2026-12-05 |
| 0.6.1 | MPC Key 61 | 3.10.1.12 | 2026-12-13 |
| 0.6.2 | MPC Key 61 | 3.10.1.12 | 2026-12-14 |

0.6.3 only adds the Sounds mode tile and Track Edit icon to 0.6.2 and has not been on an MPC itself. No other device was tested. A 64-bit MPC was not tested.

## Build from source

Clone [Akai's MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk), then clone this repo into
`plugins/Revolver`. Run `python tools/build_all.py` (Python with Pillow). See [docs/RELEASING.md](docs/RELEASING.md).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence and credits

MIT, see [LICENSE](LICENSE). The DSP code is original. Revolver ships no firmware, ROM or factory data. Its built-in
programs and its own waves are original.

The envelope, glide, LFO, highpass, distortion, noise gate, grunge, unison and modulation curves use numbers that
sd88me measured in the original instrument's firmware for
[Morpho-PE](https://github.com/sd88me/mpc-vst-morpho-PE) (its `docs/FIRMWARE.md`). Revolver uses those numbers only.
It uses no Morpho-PE code (GPL-3.0). [docs/ENGINE.md](docs/ENGINE.md) gives each number and its source.

Skin fonts: Barlow Semi Condensed, Montserrat and Sedgwick Ave, all SIL Open Font License (licence files in
[tools/fonts/](tools/fonts/)). Built with Akai's MPC Plugin SDK. Product names are trademarks of their owners.

## Changes

- **0.6.4** (2026-12-31): the ROM page also lists files in `Content/Banks` in the plugin folder, and Import is on a Q-Link too, so it works without a touch screen. Tested on the MPC Key 61 (MPC OS 3.11.0.12).
- **0.6.3** (2026-12-21): Sounds mode tile and Track Edit icon added. Sound, parameters and Q-Links unchanged. 0.6.3 only adds the tile and icon to 0.6.2, which was tested on the MPC Key 61.
- **0.6.2** (2026-12-14): skin only: the Greasy.wtf mark on the panel and the BENT board. Sound, parameters and programs unchanged.
- **0.6.1** (tested on the MPC Key 61): A hardware MIDI controller can set any parameter with NRPN messages: NRPN
  number N sets parameter N, at 14-bit resolution, with no MIDI Learn on the MPC. The screen and the Q-Links follow.
  Revolver's own MIDI CC chart is unchanged. Nothing else changes: sound, programs and projects are as in 0.6.0.
- **0.6.0** (tested on the MPC Key 61): Walnut end cheeks on every page. The panel keys light blue. New page
  FX > BENT with eight new parameters at the end of the list: Data Bus, DSP Clk, Touch, X-Talk, Seq Slip, Dly RAM,
  ROM and Bend. With Bend off, the sound is the same as 0.5.1. Six new programs in the Bent category (B101-B106).
  The preset format is now version 4. A ':' in a program name becomes " -" in its preset file name. Projects and
  presets from 0.5.x load without changes.
- **0.5.1**: Built-in programs that played mostly from the left speaker now use Mono or a wider pan setting. Output
  Pan settings 1, 2, 4 and 5 use the gain pairs of the original instrument. Pan modulation follows the original:
  a positive amount moves the left channel to the left. Program volumes were matched again.
- **0.5.0**: 100 built-in programs in 11 categories (from 18). One MPC preset folder for each category. Program
  volumes are matched by measurement.
- **0.4.0**: Envelopes, Env 3 delay, glide, LFO rates, highpass, distortion, noise gate, grunge, unison detune and
  modulation depths follow the measured firmware numbers. Programs that use these features sound closer to the
  original.
- **0.3.1**: Menus open as pick-lists drawn by the skin, because the MPC's own menu overlay shows empty rows for a
  third-party plugin. New parameter "Open List" at the end of the list.
