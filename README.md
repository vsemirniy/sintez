# SINTEZ · Free synthesizer engine for Spire presets

**An open-source alternative to Spire for playing and editing your own sound banks.** Open a bank, play a chord over MIDI and save the sound you like. SINTEZ synthesizes each note in real time, without recorded samples or a Spire installation.

[Русский — бесплатный синтезатор для пресетов Spire](README.ru.md) · [Download source](https://github.com/vsemirniy/sintez/archive/refs/heads/main.zip) · [Build guide](BUILD.md)

## Can I play Spire presets without Spire?

Yes. SINTEZ reads supported banks and presets directly. For example, you can audition a bass from a sound bank, adjust the filter and save the result as a new patch without changing the original bank.

| What you want to do | Supported formats |
| --- | --- |
| Open a Spire bank or preset | SWZIP, SBF, SPF, FXP, FXB, AU presets |
| Save one edited preset for use in Spire | FXP or AU preset |
| Preview a melody or chord outside your DAW | Stereo WAV |

Bring your own banks. Some patches and format versions can sound different or fail to load. [Check preset compatibility](BUILD.md#preset-compatibility).

## What can I make with SINTEZ?

- **Synthwave bass** — shape the attack with a filter envelope and add movement with the arpeggiator.
- **Wide pads and leads** — layer oscillators in unison, then add chorus, delay or reverb.
- **Interactive music** — drive the synth from MIDI, touch controls or events in a game.

## What do I download?

The MIT-licensed source includes a cross-platform [C++17 engine](sintez.hpp), a preset editor and WAV renderer for the command line, and an example MIDI player. Build the tools or [embed the engine](BUILD.md#embed-the-engine) in a desktop app, mobile instrument or game. The download contains source code only. A ready-to-install VST or AU plug-in is not included.

[MIT license](LICENSE) · SINTEZ is an independent project with no affiliation to Reveal Sound.
