# Revolver manual

Revolver is a Poly Evolver-style four-voice analog/digital hybrid synthesizer for standalone Akai MPCs (MPC OS 3.10.1
or later). This manual is for version 0.6.0.

## 1. How Revolver works

### 1.1 Signal flow (one voice)

1. Oscillators 1 and 3 make the left channel. Oscillators 2 and 4 make the right channel. Noise goes to both.
2. The two channels go through two lowpass filters (left and right). The filters move together.
3. The VCA sets the level of each channel.
4. After the VCA, the signal goes through the highpass filter, the tuned feedback, the distortion, the delay, the
   output hack and the voice volume, in this order.
5. Output Pan sets where the left and right channels go in the stereo output.

### 1.2 Values

- Most controls show the value that the original instrument stores in its program. A `.syx` program dump of the
  original loads with the same values.
- Amounts with a sign go from -99 to +99. The middle position is 0.
- Every control is a plugin parameter. You can automate it and map it to MIDI.
- Touch a control to put its Q-Link bank on the Q-Links. Double-tap a knob to open the large editor.

### 1.3 Menus

Three controls are menus: Input Mode (FX > FB/DIST), Clock (SEQ > SETUP) and Key Mode priority (PROGRAM). They show a
box with a small arrow.

1. Touch the menu box. The list opens over the page.
2. Touch a name to select it. The list closes.
3. To keep the old value, touch **Close** or touch the dimmed page.

## 2. Pages

There are six function keys: OSC, FILTER, FX, MOD, SEQ and PROGRAM. Push a key again to go to its next page.

**Q-Link banks.** On most pages a bank is one **row**: Q-Link knobs 1-4 of the bank turn the controls from left to
right. The banks follow from top to bottom. On MOD > LFOs and MOD > MODS, a bank is one **column**: the Q-Link knobs
turn the controls from top to bottom. The page sections below say which.

### 2.1 OSC > ANALOG (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Osc 1 Frequency, Fine, Shape/PW, Level |
| 2 | Osc 2 Frequency, Fine, Shape/PW, Level |
| 3 | Osc 1 Glide, Osc 2 Glide, Noise Level, Osc Slop |

| Control | Range | What it does |
|---|---|---|
| Frequency | C -2 to C 8 (0-120, semitones) | The pitch of the oscillator. |
| Fine | -50 to +50 cents | Fine tuning. |
| Shape/PW | Saw, Tri, Saw/Tri, Pulse 0-99 | The wave. Pulse 0 and Pulse 99 are silent, as on the original. |
| Level | 0-100 | The level of the oscillator. |
| Glide | Off, 1-100, Finger 2-100, Key Off | Glide time. Finger: glide only on legato notes. Key Off: the keyboard does not change the pitch. |
| Noise Level | 0-100 | White noise into both channels. |
| Osc Slop | 0-5 | Slow random pitch drift, about 3 cents a step. |
| Sync 2->1 (touch key) | Off, On | Oscillator 2 restarts oscillator 1. |

### 2.2 OSC > DIGITAL (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Osc 3 Frequency, Fine, Shape/PW, Level |
| 2 | Osc 3 FM, Ring Mod, Shape Seq, Glide |
| 3 | Osc 4 Frequency, Fine, Shape/PW, Level |
| 4 | Osc 4 FM, Ring Mod, Shape Seq, Glide |

| Control | Range | What it does |
|---|---|---|
| Frequency, Fine, Level, Glide | as on ANALOG | As on ANALOG. |
| Shape/PW (Wave) | 1-128 | The wave. 1-95: the VS waves (imported, see section 4). 96: Revolver's own wave. 97-128: user waves. Without imported waves, 1-95 play Revolver's own wave set. |
| FM | 0-100 | Frequency modulation from the other digital oscillator (FM 4>3 on osc 3, FM 3>4 on osc 4). |
| Ring Mod | 0-100 | Ring modulation with the other digital oscillator. |
| Shape Seq | Off, Seq 1-4 | The wave follows the steps of this sequence. |

### 2.3 OSC > MORPH (rows)

These controls are Revolver's own. The original does not have them.

| Bank | Q-Link order |
|---|---|
| 1 | Osc 3 Wave A, Wave B, Morph |
| 2 | Osc 4 Wave A, Wave B, Morph |
| 3 | Osc Morph |

| Control | Range | What it does |
|---|---|---|
| Wave A | 1-128 | The same control as Shape/PW on DIGITAL. |
| Wave B | 1-128 | The second wave. |
| Morph | 0-100 | Fades from Wave A (0) to Wave B (100). |
| Scan (touch key) | A > B, Scan | A > B: a straight crossfade. Scan: Morph passes through every wave between A and B. |
| Osc Morph | Analog only, Analog 99-1, Both, Digital 1-99, Digital only | Fades between the analog pair (osc 1/2) and the digital pair (osc 3/4). Both = no fade. |

Wave Morph 3, Wave Morph 4, Wave Morph All and Osc Morph are also modulation destinations. Programs B031 Wave Morph
Pad and B096 Analog > Digital use them. (The HOW TO USE note on this page gives their old numbers, B017 and B018.)

### 2.4 FILTER > LOWPASS (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Frequency, Resonance, Env Amount, Velocity |
| 2 | Attack, Decay, Sustain, Release |
| 3 | Key Amount, Audio Mod, L/R Split |

| Control | Range | What it does |
|---|---|---|
| Frequency | 0-164 (semitones) | The cutoff. 0 = 8.2 Hz. |
| Resonance | 0-100 | In 4-pole mode the filter self-oscillates near 100. |
| Env Amount | -99 to +99 | How much the filter envelope moves the cutoff. |
| Velocity | 0-100 | How much key velocity scales the envelope amount. |
| Attack, Decay, Release | 0-110 | Envelope times. Attack: 1 ms at 0, 10 s at 100, 44.7 s at 110. |
| Sustain | 0-100 | Envelope sustain level. |
| Key Amount | 0-100 | Key tracking. 72 = one semitone per key. |
| Audio Mod | 0-100 | Osc 1 modulates the left filter, osc 2 the right filter. |
| L/R Split | 0-100 | Moves the left and right cutoffs apart. |
| 4/2 Pole (touch key) | 2 Pole, 4 Pole | Lit: 4-pole. The 2-pole filter does not self-oscillate. |

### 2.5 FILTER > AMP (rows)

| Bank | Q-Link order |
|---|---|
| 1 | VCA Level, Env Amount, Velocity, Output Pan |
| 2 | Attack, Decay, Sustain, Release |
| 3 | Voice Volume (Level), Master Volume |

| Control | Range | What it does |
|---|---|---|
| VCA Level | 0-100 | Opens the VCA without the envelope. Use it for drones. |
| Env Amount | 0-100 | How much the amp envelope opens the VCA. |
| Velocity | 0-100 | How much key velocity scales the amp envelope. |
| Output Pan | L....R st 1, .L..R. st 2, ..LR.. st 3, Mono, ..RL.. rev 1, .R..L. rev 2, R....L rev 3 | Where the left and right channels go. Setting 1 keeps them hard apart. A program that uses one side only must use Mono. |
| Attack, Decay, Sustain, Release | 0-110 (sustain 0-100) | The amp envelope. |
| Voice Volume | 0-100 | The program's level. It is part of the program. |
| Master Volume | 0-100 | Revolver's output level. It is not part of a program. |
| Env Shape (touch key) | Exponential, Linear | Lit: all three envelopes are linear. |

### 2.6 FX > FB/DIST (rows)

| Bank | Q-Link order |
|---|---|
| 1 | HP Frequency, Fdbk Frequency, Fdbk Level, Distortion |
| 2 | Output Hack, Voice Volume |

| Control | Range | What it does |
|---|---|---|
| HP Frequency | 0-99 | Highpass filter, 4-pole. 0 = off. One semitone a step; 99 = 21.5 kHz. |
| Fdbk Frequency | C 0 to C 4 (0-48) | The pitch of the tuned feedback. |
| Fdbk Level | 0-100 | The level of the tuned feedback. |
| Distortion | 0-99 | Hard clip with gain up to 64 dB. 1 = noise gate only. |
| Output Hack | 0-14 | Bit reduction. 1-14 = 15 bits down to 2 bits. |
| Pre/Post (touch keys) | Post, Pre | Pre puts the highpass or the distortion before the filter, on the external input only. It has no effect in Revolver. |
| Grunge (touch key) | Off, On | The digital mixer wraps round when it overloads. Gives nasty feedback at high levels. |
| Ext In Level, Input Hack, Input Mode (touch) | 0-100, 0-14, 4 modes | Kept for program compatibility. An MPC instrument has no audio input, so they have no effect. |

### 2.7 FX > DELAY (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Time 1, Time 2, Time 3, Feedback 1 |
| 2 | Amount 1, Amount 2, Amount 3, Feedback 2 |

| Control | Range | What it does |
|---|---|---|
| Time 1-3 | 0-166 | The time of each tap, up to 1 s at 150. 22-94 are tuned semitones (C7 down to C1). 151-166 are synced to the sequencer step. |
| Amount 1-3 | 0-100 | The level of each tap. |
| Feedback 1 | 0-100 | Feedback into the delay. |
| Feedback 2 | 0-100 | Feedback into the filter. |

### 2.8 FX > BENT (rows)

The page shows a voice board after a circuit bender changed it. **Bend** switches all bends on. When Bend is off,
Revolver ignores every bend and the output is the same as without the page. The bends are part of a program. They
have no MIDI CC.

| Bank | Q-Link order |
|---|---|
| 1 | Data Bus, DSP Clk, Touch, X-Talk |
| 2 | Seq Slip, Dly RAM, ROM, Bend |

| Control | Range | What it does |
|---|---|---|
| Data Bus | 0-100 | Shorts data lines of the wave ROM. Osc 3 and 4 lose bits and glitch. |
| DSP Clk | 0-100 | Slows the DSP clock. The digital mixer is sample-and-held, down to 1/32 of the rate. |
| Touch | 0-100 | A finger on the VCO timing caps. Osc 1 and 2 drift up to 2.5 semitones, with a 50 Hz wobble and hum. |
| X-Talk | 0-100 | Osc 1 and 2 frequency-modulate each other. |
| Seq Slip | 0-100 | Sequencer steps repeat, or the sequences jump to a random step. |
| Dly RAM | 0-100 | The delay taps jump in the memory and writes stop. Needs a delay amount. |
| ROM | Stock, Swap, Stuck | Swap: address lines A0/A2 and A1/A3 are crossed. Stuck: A5 is held high. |
| Bend | Off, On | The master switch. Off = stock sound. |

### 2.9 MOD > ENV 3 (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Destination, Amount, Velocity, Delay |
| 2 | Attack, Decay, Sustain, Release |

| Control | Range | What it does |
|---|---|---|
| Destination | 73 destinations | What envelope 3 moves. |
| Amount | -99 to +99 | How much it moves it. |
| Velocity | 0-100 | How much key velocity scales the level. |
| Delay | 0-100 | Holds the envelope off after the key, up to 18 s. |
| Attack, Decay, Sustain, Release | 0-110 (sustain 0-100) | The envelope. |

### 2.10 MOD > LFOs (columns)

Bank n is LFO n, read top to bottom.

| Control | Range | What it does |
|---|---|---|
| Frequency | 0-160 | 0-89: 0.033 Hz to 7.7 Hz. 90 = 8.2 Hz, then semitones up to 261.6 Hz at 150. 151-160: synced to the sequencer step. |
| Amount | 0-100 | The depth. Small amounts give a fine vibrato. |
| Shape | Triangle, Rev Saw, Sawtooth, Square, Random | The wave. |
| Destination | 73 destinations | What the LFO moves. |
| Key Sync (touch key) | Off, On | The LFO restarts on every key. |

### 2.11 MOD > MODS 1-4 and MODS 5-8 (columns)

Bank n is one modulator, read top to bottom. Modulators 5-8 are Revolver's own.

| Control | Range | What it does |
|---|---|---|
| Source | 25 sources | Sequences, LFOs, envelopes, external input, pitch bend, controllers, velocity, key number, noise, osc 3, osc 4. |
| Destination | 73 destinations | What the modulator moves. |
| Amount | -99 to +99 | How much. |
| On (touch key) | Off, On | Off turns the route off and keeps its settings. |

### 2.12 MOD > CTRL (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Amount: Velocity, Mod Wheel, Pressure, Breath |
| 2 | Destination: Velocity, Mod Wheel, Pressure, Breath |
| 3 | Amount: Foot Controller, In Peak, In Env Follower |
| 4 | Destination: Foot Controller, In Peak, In Env Follower |

Amounts are -99 to +99. Destinations are the 73 destinations. Breath is CC 2. Foot Controller is CC 4. In Peak and
In Env Follower need an audio input, so they have no effect in Revolver.

### 2.13 SEQ > SEQ 1 to SEQ 4 (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Steps 1-4 |
| 2 | Steps 5-8 |
| 3 | Steps 9-12 |
| 4 | Steps 13-16 |

| Control | Range | What it does |
|---|---|---|
| Step | 0-100, Reset (101), Rest (102, sequence 1 only) | The step value. Reset ends the sequence there (it sets the length). Rest plays no note. With a pitch destination, one step is a half semitone and the value shows as a note. |
| Destination (touch knob) | 80 destinations | What the sequence moves. The same control as on SETUP. |
| Start/Stop, Reset (touch keys) | | Start or stop the sequencer. Go back to step 1. |

### 2.14 SEQ > SETUP (rows)

| Bank | Q-Link order |
|---|---|
| 1 | BPM, Clock Divide, Trigger Select |
| 2 | Seq 1, Seq 2, Seq 3, Seq 4 Destination |

| Control | Range | What it does |
|---|---|---|
| BPM | 30-250 | The program's tempo, used when Clock is Program BPM. |
| Clock Divide | Half to 64th Trip (13 values) | Steps per beat, with swing and triplet values. |
| Trigger Select | 14 modes | How keys start, gate, reset or step the sequences. Key Gates Seq and the other auto modes play a sequence for each key; no start is needed. |
| Seq 1-4 Destination | 80 destinations | The 73 destinations plus Seq Clock, the MIDI-out destinations (no effect: the MPC drops plugin MIDI out) and Revolver's morph destinations. |
| Clock (touch menu) | Program BPM, MPC Tempo, MPC Play | MPC Tempo follows the MPC's tempo. MPC Play also runs with the MPC's transport. |

### 2.15 PROGRAM > PROGRAM (rows)

| Bank | Q-Link order |
|---|---|
| 1 | Master Volume, Voice Volume, Polyphony |
| 2 | Key Off/Xpose, Pitch Wheel Range, Osc Slop |

| Control | Range | What it does |
|---|---|---|
| Polyphony | 1-8 voices | The original has 4. When all voices play, Revolver takes the oldest note. |
| Key Off/Xpose | Key Off, -36 to +36 semitones | Transposes the keyboard. Key Off: the keys do not change the pitch. |
| Pitch Wheel Range | 0-12 semitones | The pitch bend range. |
| Bank -/+, Program -/+ (touch keys) | | Step through the banks and programs. |
| Key Mode (touch keys) | Poly, Mono, Unison 1, Unison 2 | Unison 2 detunes more than Unison 1. |
| Key Mode priority (touch menu) | Low Note, Low Retrig, High Note, High Retrig, Last Note, Last Retrig | Note priority in Mono and Unison. |
| Env Shape (touch key) | Exponential, Linear | The same control as on AMP. |

You can also select a program in the MPC's preset menu or preset browser.

### 2.16 PROGRAM > ROM (rows)

| Bank | Q-Link order |
|---|---|
| 1 | File, Master Volume |

| Control | What it does |
|---|---|
| File | Selects a file to import. The full name shows beside it. |
| Import (touch key) | Imports the selected file. |
| Status | Shows what Revolver has imported. |

### 2.17 Program Mode Q-Links

| Q-Links | Controls |
|---|---|
| 1-4 | LP Frequency, LP Resonance, LP Env Amount, LP Decay |
| 5-8 | Amp Attack, Decay, Sustain, Release |
| 9-12 | Osc 3 Wave, Osc 4 Wave, FM 4>3, Distortion |
| 13-16 | Delay 1 Amount, Delay Feedback 1, Fdbk Level, LFO 1 Amount |

## 3. Programs

There are 106 built-in programs (B001-B106) in 12 categories. The digital oscillators of many programs use the VS
waves. Import them first (section 4). Without them, these programs sound different. Sequence programs play while you
hold a key. Drums are tuned at C4 (MIDI note 60).

| Category | Programs |
|---|---|
| Basics | B001 Init Revolver, B002 Basic Program, B003 Analog Template, B004 Digital Template |
| Bass | B005 Grunge Bass, B006 Fat Finger Bass, B007 Rubber Funk, B008 Acid Squelch, B009 808 Glide Sub, B010 Reese Bass, B011 Neuro Growl, B012 Hollow Sub, B013 Sync Bass, B014 Digi Pluck Bass, B015 Feedback Bass, B016 Techno Rumble |
| Lead | B017 Sync Screamer, B018 Unison Monster, B019 Mini Lead, B020 Square Whistle, B021 Synthwave Lead, B022 Hyper Lead, B023 Chip Lead, B024 Vocal Lead, B025 Feedback Scream, B026 West Coast Whine, B027 Dirty Saw Lead, B028 Ring Lead |
| Pad | B029 VS Glass Pad, B030 Split Filter Pad, B031 Wave Morph Pad, B032 Warm Poly Pad, B033 Neon Sweep, B034 Choir Pad, B035 Lofi Tape Pad, B036 Ambient Shimmer, B037 Dark Matter, B038 Evolving Pad, B039 String Machine, B040 Future Chords |
| Keys & Poly | B041 Stereo Brass, B042 Ring Tines, B043 Poly Brass, B044 Jump Brass, B045 Digital EP, B046 Drawbar Organ, B047 Clav Funk, B048 House Stab, B049 Lofi Keys, B050 Wurly Bark |
| Pluck & Mallet | B051 Feedback Pluck, B052 Harp Pluck, B053 Marimba, B054 Kalimba, B055 Pizz Strings, B056 Koto Pluck, B057 Synth Pluck, B058 Steel Drum |
| Bells & FM | B059 FM Bells, B060 Tubular Bell, B061 Crystal Bell, B062 Glass Harmonica, B063 Gamelan, B064 Metal Keys, B065 Music Box, B066 Celesta |
| Sequence & Arp | B067 Wave Sequencer, B068 Seq Bassline, B069 Echo Steps, B070 Hack Machine, B071 Berlin School, B072 Acid Line, B073 Techno Stab Seq, B074 Trance Gate, B075 Synthwave Arp, B076 Polyrhythm, B077 Glitch Seq, B078 Minimal Plucks |
| Drums & Perc | B079 Analog Kick, B080 808 Boom, B081 Snare Crack, B082 Hand Clap, B083 Closed Hat, B084 Open Hat, B085 Tom Drop, B086 Cowbell |
| FX & Texture | B087 Riser, B088 Laser Zap, B089 Space Wind, B090 Alarm, B091 Glitch Rain, B092 Radio Static, B093 Sonar Ping, B094 Robot Voice |
| Drones & Atmos | B095 Drone Machine, B096 Analog > Digital, B097 Feedback Drone, B098 Cathedral, B099 Deep Ocean, B100 Tension |
| Bent | B101 Bent: ROM Rot, B102 Bent: Slip Seq, B103 Bent: Finger, B104 Bent: Crushbox, B105 Bent: Crosstalk, B106 Bent: RAM Echo |

Revolver writes every program as an MPC preset in
`MPC Documents/Plugin Presets/Instruments/GreasyCratez - VST - Revolver/`: one folder for each built-in category,
and Bank 1-4 for imported programs. A preset holds only the sound. Master Volume and Polyphony do not change when
you load one. In preset file names, ':' becomes " -".

## 4. Importing your own files

Revolver ships no ROM data. These files are optional.

| File | Result |
|---|---|
| VS firmware EPROM images that you own: the `.zip`, or the two 32 KB `.bin` halves side by side | Waves 1-95 become the VS waves (VS 32-126). Waves 97-128 become copies of them. The wave value then shows as "5  VS 36". |
| Program dumps of the original instrument (`.syx`, or a `.zip` of them) | Program dumps go to Bank 1-4 at the numbers in the dump, with their names. Edit-buffer dumps go to the first free slot. Waveshape dumps fill the user waves 97-128. |

To import a file:

1. Copy the file onto the MPC drive: the drive root, its `ROMs` folder, or `ROM/` in the plugin folder.
2. Open PROGRAM > ROM.
3. Turn **File** to the file.
4. Push **Import**.
5. Read the result in **Status**.

Revolver keeps the imported data in `ROMs/Revolver/` on the same drive (`waves.dat`, `programs.dat`), outside the
plugin folder. A plugin update keeps it. Nothing leaves your MPC.

## 5. Procedures

### 5.1 Make a drone

1. Select B001 Init Revolver.
2. Open FILTER > AMP. Set VCA Level to 100.
3. Open OSC > ANALOG. Set Level of osc 1 and osc 2.
4. Play one key. The sound continues after you release the key.

### 5.2 Hear a sound on both speakers

1. Open FILTER > AMP.
2. Turn Output Pan to Mono.
3. Play the program. Both speakers play both channels.

### 5.3 Sweep between two waves

1. Open OSC > MORPH.
2. Set Wave A and Wave B of osc 3.
3. Set Level of osc 3 on OSC > DIGITAL.
4. Turn Morph while you play.
5. To sweep with an LFO, open MOD > LFOs. Set Destination to Wave Morph 3. Set Amount.

### 5.4 Play a sequence with each key

1. Open SEQ > SETUP.
2. Set Trigger Select to Key Gates Seq.
3. Set Seq 1 Destination, for example Osc All Freq.
4. Open SEQ > SEQ 1. Set the steps. Put Reset on the step after the last step.
5. Hold a key. The sequence plays.

### 5.5 Sync the sequencer to the MPC

1. Open SEQ > SETUP.
2. Touch the Clock menu. Select MPC Tempo, or MPC Play to run with the MPC's transport.
3. Set Clock Divide.

### 5.6 Use the BENT page

1. Open FX > BENT.
2. Set Bend to On.
3. Turn one bend knob up slowly.
4. To go back to the stock sound, set Bend to Off.

## 6. Differences from the original

- An MPC instrument has no audio input. External input level, mode and hack, the In Peak and In Env Follower sources,
  the Pre positions of the highpass and distortion, and the external-trigger modes have no effect. The
  external-trigger modes act on the keyboard. These controls stay in programs.
- The analog parts are modelled, not sampled. The lowpass cutoff curve, its modulation depth, L/R Split, Audio Mod and
  key tracking are estimates. [ENGINE.md](ENGINE.md) gives the source of every value.
- The MIDI-out sequencer destinations have no effect. The MPC drops plugin MIDI out.
- In Program mode with the free-running sequencer, voice 1 plays the sequence. The other voices play the keys.
- Wave 96 is Revolver's own wave.
- There are no combos. Use more tracks for splits and layers.
- Revolver adds: modulators 5-8, an On key on each modulator, wave morph, osc morph, four extra destinations and
  polyphony up to 8. An imported `.syx` program has these at their default values.

## 7. Limits and CPU

- 1 to 8 voices. The default is 4.
- Measured on a desktop computer (x86): 8 voices, all busy = about 5 % of one core. 4 voices = about half of that.
  All 8 voices fully bent = about 5.7 %. CPU on the MPC was not measured.
- The MIDI CC map of the original controls the same parameters. CC 13 is the highpass. CC 11 is expression.
- Revolver writes files outside its folder: `ROMs/Revolver/` and the MPC presets (section 3 and 4).
