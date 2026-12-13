# SINTEZ · СИНТЕЗ

**A free, open-source, cross-platform synthesizer engine for Spire presets and sound banks.**

Bring your Spire sounds into a game, a mobile instrument or a desktop music app. SINTEZ reads your existing banks and synthesizes each note in real time, without recorded samples or a Spire installation.

[Get the source](https://github.com/vsemirniy/sintez/archive/refs/heads/main.zip) · [Build and integrate](BUILD.md) · [MIT license](LICENSE)

## Take your presets with you

Open a bank, choose a patch and shape the sound. Save your edits as a separate FXP or AU preset to use in Spire while keeping the original bank intact.

| Import | Export |
| --- | --- |
| SWZIP, SBF, SPF, FXP, FXB, AU presets | FXP and AU presets |

Compatibility varies by patch and format version. [See supported variants and known differences](BUILD.md#preset-compatibility).

## From a single note to a full arrangement

- **Shape the tone** with oscillators, unison, filters, envelopes and modulation.
- **Add movement and space** with the arpeggiator, chorus, phaser, delay and reverb.
- **Play and render** from MIDI events or turn patches into stereo WAV previews.

## Build your own instrument

The C++17 engine fits in a [single header](sintez.hpp). Connect it to your own audio output and controls, from a touchscreen keyboard to a game’s adaptive soundtrack. The [MIT license](LICENSE) allows personal and commercial use.

SINTEZ is an independent project with no affiliation to Reveal Sound. Bring your own presets and banks.
