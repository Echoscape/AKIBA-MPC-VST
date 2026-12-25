# AKIBA — ECHOSCAPE

**A creative multi-effects rack for the Akai MPC, with a neon Tokyo look.** Stack up to 8 effects, randomize them, set them moving together, and sequence each one on and off in time.

![AKIBA on the MPC, PLAY page](docs/images/play.png)

<img src="docs/images/tile.png" width="270" alt="AKIBA tile for the MPC browser">

By **ECHOSCAPE** · [www.thumpermusic.us](https://www.thumpermusic.us)

---

## What it does

- **8 slots × 26 original effects:** drive, crush, fold, tape, pitch, freq shift, ring mod, stutter, reverse, varispeed, chopper, filter, comb, formant, resonator, chorus, flanger, phaser, tremolo, echo, grain delay, hall, shimmer, compressor, transient shaper and utility.
- **8 × 16 FX sequencer:** tap a cell to let a slot through on that step. LENGTH, RATE, SWING and DICE SEQ.
- **8 × 8 modulation matrix:** LFO 1, LFO 2, GEN, RANDOM, ENV, PAD X, PAD Y and MACRO, each with a depth knob on every slot.
- **One-tap ideas:**
  - **ANIMATE** wires every slot's most musical control to the modulators.
  - **RANDOMIZE** picks new settings and keeps feedback out of runaway levels.
  - **NEW RACK** picks new effects, then randomizes, animates and sequences them.
- **Performance:** XY pad, MACRO knob, serial or parallel routing, and a master section (mix, glue, tone, limiter, output).
- **16 original presets:** Neon Init, Shibuya Crossing, Akiba Arcade, Midnight Train, Glitch Kanji, Vapor Mall, Hyperpop Sparkle, Rain on Neon, Kawaii Crush, Drift Drive, Shimmer Shrine, Bullet Train, Lofi Ramen, Pachinko Gates, Tokyo Tower and Empty Rack.

### Hear it

Demos rendered by the plugin: [Akiba Arcade](docs/audio/akiba-arcade.mp3) · [Shibuya Crossing](docs/audio/shibuya-crossing.mp3) · [Glitch Kanji](docs/audio/glitch-kanji.mp3) · [Hyperpop Sparkle](docs/audio/hyperpop-sparkle.mp3) · [Pachinko Gates](docs/audio/pachinko-gates.mp3) · [Vapor Mall](docs/audio/vapor-mall.mp3)

## Pages

| RACK 1-4 | SEQ |
|---|---|
| ![RACK page](docs/images/rack.png) | ![SEQ page](docs/images/seq.png) |

| MATRIX |
|---|
| ![MATRIX page](docs/images/matrix.png) |

The full page-by-page guide is in [`mpc/README-MPC.md`](mpc/README-MPC.md).

## Install on the MPC

AKIBA is built with the [MPC Plugin Builder SDK](https://github.com/Echoscape/mpc-plugin-builder-sdk):

```sh
cp -r mpc <sdk>/plugins/akiba
cd <sdk>
python3 tools/build.py plugins/akiba
```

Copy the built `ECHOSCAPE - VST - Akiba` folder into `VST2 Plugins/` on the MPC drive, then load AKIBA as an insert effect on a track, program or the master bus.

## Store images

| File | Size | For |
|---|---|---|
| [`thumbnails/plugin-manager-1280x628.png`](thumbnails/plugin-manager-1280x628.png) | 1280 × 628 | Plugin Manager catalog screenshot |
| [`thumbnails/mpc-tile-270x110.png`](thumbnails/mpc-tile-270x110.png) | 270 × 110 | MPC browser tile |

The screenshots are drawn from the plugin's real skin (`mpc/skins/TUI.json`). Every value in them comes from the plugin itself (Akiba Arcade preset, playing a test loop).

## Notes

- **Original design.** AKIBA is an original ECHOSCAPE design, inspired by the workflow of creative multi-FX racks such as Phase Fiasco's KAZU. It doesn't use their code, effects or artwork.
- **Original artwork.** The neon signs (音楽, 夜, 電気街, ネオン, アキバ, 東京) are drawn in code.
- **Licence:** MIT (see [LICENSE](LICENSE)). The plugin is built on the MIT-licensed MPC Plugin Builder SDK, © inMusic Brands, Inc. MPC is a trademark of inMusic Brands, Inc.

## Support ECHOSCAPE

If you enjoy this, you can support ECHOSCAPE and find more music and plugins here:

- **Website:** [www.thumpermusic.us](https://www.thumpermusic.us)
- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

## Downloads (version 1.0.0)

- [`ECHOSCAPE-Akiba-v1.0.0-MPC-Gen1.zip`](dist/ECHOSCAPE-Akiba-v1.0.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-Akiba-v1.0.0-MPC-Gen2.zip`](dist/ECHOSCAPE-Akiba-v1.0.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit)
- [`ECHOSCAPE-Akiba-v1.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-Akiba-v1.0.0-Windows-CLAP.zip): Windows 64-bit CLAP
- [`ECHOSCAPE-Akiba-v1.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-Akiba-v1.0.0-Windows-VST3.zip): Windows 64-bit VST3

Install: copy the plugin folder from the MPC zip into a `VST2 Plugins` folder at the top of your MPC drive (see INSTALL.txt in each zip).
