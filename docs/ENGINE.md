# Revolver engine notes: what comes from the manual, what is estimated

Sources: Poly Evolver Keyboard Operation Manual 1.4 (Oct 2009), and since 0.4.0 the instrument's firmware as sd88me
decoded and measured it for Morpho-PE (https://github.com/sd88me/mpc-vst-morpho-PE, docs/FIRMWARE.md, section numbers
below). "Manual" = a number stated there; "firmware" = a value from that write-up (Revolver uses the measured numbers
only; its code is its own, and Morpho-PE's GPL code is not used); "estimate" = chosen to sound and feel right because
neither gives a number. Check estimates first if a dumped program sounds off.

| Item | Value | Source |
|---|---|---|
| Program record | 128 parameter bytes + 64 sequence bytes, order and ranges of pp. 66-74 | manual |
| SysEx | F0 01 20 01, cmds 02/03/11/0A, packed MS-bit format | manual pp. 54-60 |
| Osc frequency | 0-120 semitones, value = MIDI note when key is off (8 Hz-8 kHz); key adds note + transpose | manual (key reference: estimate) |
| Pulse width | 0-99, silent at the extremes | manual |
| VS waves | 1-95 = VS 32-126, 12-bit two's complement | manual; layout in the firmware: docs/VS-WAVES.md |
| Filter key amount | 72 = one semitone per key, uses osc 1's glided key | manual |
| Filter frequency | 0-164 semitones, value = MIDI note (8.18 Hz at 0), capped at 0.45 x sample rate | estimate |
| Filter resonance | 4-pole self-oscillates near 100; 2-pole peaks, never oscillates | manual (behaviour), estimate (curve) |
| Envelope attack | linear ramp of round millisecond counts: 1 ms at 0, 10 s at 100, 44.7 s at 110; the exponential shape plays the ramp through (1 - e^(-1.3x)) / (1 - e^(-1.3)); a retrigger carries on from the current level | firmware s. 6-7 |
| Envelope decay / release | exponential: time constant 0.28 ms at 0 .. 9.3 s at 110 towards the sustain level, release 4x slower; linear shape: full scale in the attack's time, release 4x | firmware s. 6-7 |
| Env 3 delay | 0-100: table counts x 24.5 ms: 24.5 ms at 1, 2.45 s at 40, 18 s at 100 (assumes a 40 MHz voice CPU) | firmware s. 10 |
| LFO frequency | 0-89 round decimal frequencies (0.0333 Hz, 1 Hz at 31, 2 Hz at 46, 7.7 Hz at 89), 90 = 8.18 Hz, then semitones to 150 = 261.6 Hz; 151-160 synced | manual + firmware s. 3 |
| LFO amount | 0-100; the original's 101-200 = key sync on | manual |
| Delay time | 22 = C7 period, 94 = C1 period, semitones between, to 1 s at 150; 151-166 synced, halved until <= 1 s | manual |
| Tuned feedback | 0-48 = C0-C4 (32.7-523 Hz, the oscillators' octave naming) | manual range, Hz naming estimate |
| Highpass | 1-99: one semitone a step, 99 = 21.55 kHz (1 = about 75 Hz), capped at 0.45 x sample rate; 4-pole Butterworth; 0 = off | firmware s. 3 |
| Distortion | hard clip at full scale (1.0) after a gain of 2.3 at 3, 32 at 20, 1659 (64 dB) at 99; 1 = noise gate only; modulation adds 2 to the gain per step. Makeup 1 / min(gain, 2) (Revolver's, to keep the level steady) | firmware s. 9 (makeup: Revolver) |
| Noise gate | keyed from the left channel before the distortion: open at 122/32768 of full scale, held 2048 samples (at 48 kHz), then shut, or faded over 8192 samples from (55 x peak + 1792) / 32768 when the peak since opening stayed under 409/32768 | firmware s. 9 |
| Grunge | the digital mixer (osc 3/4, ring mod, tuned feedback, delay feedback 2, full scale 2.0) wraps round instead of saturating | firmware s. 9 (full scale: Revolver) |
| Output pan | osc 1 / 3 are the left channel, osc 2 / 4 the right (manual pp. 21-25). Settings 0-6 are fixed gain pairs: the left channel goes 1.0 / 0.7 / 0.6 / 0.5 / 0.4 / 0.3 / 0 to the left output and the rest to the right, the right channel mirrored; modulation adds to the left channel's left gain and takes it off its right gain (0.785 at full, about 4.7 positions), so from setting 0 a positive amount does nothing. A program using one side only plays from one speaker at setting 0, as on the instrument: set Mono (3) | manual pp. 21-27, 55; firmware s. 11 (since 0.5.1) |
| Output hack | 1-14 = 15 .. 2 bits of full scale 1.0 (the DSP ANDs the word with a mask), rounded | firmware s. 6 |
| Modulation depth | a full source at full amount moves: pitch and feedback frequency 50 semitones, levels / FM / ring / delay levels / delay feedback 1 / VCA 78.5 steps, pulse width 155, LFO rate and amount, resonance, delay feedback 2 100, highpass 50, delay times and envelope rates 50 the other way (a positive amount shortens), pan 4.7 positions, lowpass 56 semitones (estimate); split and Revolver's morph destinations 100 (`kDepth` in src/rv_synth.h) | firmware s. 6, 11 |
| Modulation amounts | LFO amount 0-100: gentle below 16 (amount 5 = 1.2 %), then linear to 100 %; -99..+99 amounts: 1 % a step to 72, then 2 % a step (126 % at 99). Sequencer destinations still move in the destination's own steps (oscillators: half semitones, manual p. 38) | firmware s. 6 |
| LFO / noise / pitch bend | bipolar -1..+1; envelopes, wheel, pressure, velocity, sequences 0..1 | estimate |
| Unison detune | per voice, in cents: unison 1 -1 +1 -3 +3, unison 2 -3 +3 -8 +8 (voices 5-8 repeat) | firmware s. 12 |
| Glide | constant speed in semitones: about 6 ms an octave at 1-2, 0.78 s at 99, 1.6 s at 100 (the table really dips at 10-11; assumes a 40 MHz voice CPU) | firmware s. 8 |
| Osc slop | up to about 3 cents of slow drift per step | estimate |
| Swing | half swing 7:5, full swing 2:1 alternate step lengths | estimate |
| Gate length | half a step | manual |
| Clock-mod destination | step 40 = normal speed, 20 = twice as fast; BPM limits 30-250 | manual |
| Voice stealing | oldest note; envelopes restart from their current level (no click) | manual (oldest), estimate (restart) |
| CC map | manual pp. 50-51, values scaled to each range; CC 13 = highpass (manual also lists it as expression), CC 11 = expression | manual / decision |
| BENT (0.6.0) | not on the instrument: Revolver's circuit bends, all ignored while Bend is off (stock output bit-identical, tested). Data Bus: osc 3 / 4 as a 12-bit offset-binary word XORed with a growing mask (0x001 .. 0xFDB), plus random flips of bits 8-11 (up to 0.2 % of samples). DSP Clk: digital mixer sample-and-held at 1 / (1 + 31 c^2) of the rate. Touch: random pitch target to +-2.5 st (c^2), 50 Hz pitch wobble 0.15 c st, 50 Hz hum 0.08 c^2 into both filter inputs. X-Talk: osc 1 / 2 cross-FM, d *= 1 + 1.4 c^2 x other. Seq Slip: per step, chance 0.5 c of repeat or random jump. Dly RAM: read index XOR 256-16384 now and then, writes stall for 4-128 blocks. ROM: sample address A0<>A2, A1<>A3 (Swap) or A5 = 1 (Stuck) | Revolver |

CPU (x86, zig -O2): 8 voices with every block busy = 5 % of one core; the default 4 voices about half that (unchanged by
the 0.4.0 curves); 5.7 % with all 8 voices fully bent (0.6.0).
Not yet measured on the Key 61.
