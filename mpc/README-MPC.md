# AKIBA for the MPC (standalone) by ECHOSCAPE

AKIBA is a creative multi-effects rack with a neon Tokyo look. It works as an insert effect.

## How it works

1. **Stack** up to 8 effects in the rack.
2. **Randomize** their settings to find new sounds, or tap **ANIMATE** to set them all moving together.
3. **Sequence** each slot on and off in time with an 8 × 16 grid.
4. **Perform** with the XY pad and the MACRO knob.

## Install

1. Run `python tools/build.py plugins/akiba` from the SDK folder.
2. Copy `ECHOSCAPE - VST - Akiba` into `VST2 Plugins` on the MPC drive.
3. Load AKIBA as an insert effect on a track, program or master bus.

## The 26 effects (all original)

| Category | Effects |
|---|---|
| DIST | DRIVE, CRUSH, FOLD (wavefolder), TAPE (saturation, wow and flutter) |
| PITCH | PITCH (shifter, ±12 st with feedback), FREQ SHIFT, RING MOD |
| TIME | STUTTER (beat repeat, decided every 1/8), REVERSE, VARISPEED (tape slow-down and catch-up), CHOPPER |
| FILTER | FILTER (low pass → band pass → high pass morph), COMB, FORMANT (vowels), RESONATOR (tuned chords) |
| MOD | CHORUS, FLANGER, PHASER, TREMOLO (tempo synced, auto-pan) |
| DELAY | ECHO (synced, ping-pong), GRAIN DELAY |
| VERB | HALL, SHIMMER |
| DYN | COMPRESS, TRANSIENT, UTILITY (width, pan, gain, low cut) |

**Slot controls:**
* **A–D:** every slot has four controls. Their names and values change with the effect, for example "Cutoff 62%", "Time 1/8" or "Pitch +7 st".
* **MIX** and **GAIN:** the slot's wet/dry balance and output level.
* **TARGET:** which of A–D the modulation matrix moves.

## Pages

### F1 PLAY
* **8 slot tiles:** each shows the slot's effect, an ON switch and a live activity bar.
* **XY pad:** PAD X and PAD Y are modulation sources.
* **MACRO** knob.
* **ANIMATE:** coordinated movement. It sets up the LFOs, GEN and RANDOM and wires each slot's most musical control to them.
* **RANDOMIZE:** new settings. Feedback controls are kept out of runaway levels.
* **NEW RACK:** picks new effects, then randomizes, animates and sequences them.
* **DICE SEQ** and **CLEAR MOD**.
* **SERIAL / PARALLEL** routing switch.
* **Master** MIX / GLUE / TONE / OUT, plus live meters for all 8 modulation sources.

### F2 RACK 1-4 / RACK 5-8
* Turn the small knob to change a slot's effect.
* Each slot also has its ON switch, A–D knobs with live labels, MOD TARGET A–D, MIX and GAIN.

### F3 SEQ
* **The grid:** 8 slots × 16 steps. Tap a cell to let that slot's effect through on that step, or tap it off to mute the effect on that step.
* **Playhead:** a column lights up as the sequence plays.
* **Controls:** LENGTH (1–16 steps), RATE (1 bar to 1/32), SWING and DICE SEQ.
* **When the MPC is stopped**, the gates stay open.

### F4 MATRIX
* **The grid:** 8 sources × 8 slots of depth knobs, from −100 to +100 %. Each knob drives that slot's TARGET control.
* **Sources:** LFO 1, LFO 2, GEN, RANDOM, ENV, PAD X, PAD Y and MACRO.
* **Depths add up:** one slot can follow several sources at once.
* There are TARGET buttons under every column, plus ANIMATE and CLEAR MOD.

### F5 Modulation and master settings
* **LFO 1 / LFO 2:** 6 shapes, tempo sync or free (Hz).
* **GEN:** a seeded step pattern. The same seed always gives the same pattern. Controls: RATE, LENGTH, FILL, SMOOTH and SEED.
* **RANDOM:** sample-and-hold on the beat grid, with smoothing.
* **ENV:** an input level follower.
* **MASTER:**
  * preset, routing, glue, tone, limiter and output
  * XY and MACRO
  * sequencer settings

### F6 SLOT 1–8
A full page of controls for each slot.

## Presets

All presets are original:

* Neon Init, Shibuya Crossing, Akiba Arcade, Midnight Train
* Glitch Kanji, Vapor Mall, Hyperpop Sparkle, Rain on Neon
* Kawaii Crush, Drift Drive, Shimmer Shrine, Bullet Train
* Lofi Ramen, Pachinko Gates, Tokyo Tower, Empty Rack

Your project saves everything: the rack, the knob settings, the sequencer grid, the modulation matrix and the master settings.

## Notes

* **Inspiration:** AKIBA is an original ECHOSCAPE design, inspired by the workflow of creative multi-FX racks such as Phase Fiasco's KAZU. It doesn't use their code, effects or artwork.
* **Master limiter:** sits at −0.3 dBFS and is on by default.
* **Signage:** the background's neon signs (音楽, 夜, 電気街, ネオン, アキバ, 東京) are original artwork drawn in code.
