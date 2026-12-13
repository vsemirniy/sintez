# SINTEZ · СИНТЕЗ

**A free C++17 polyphonic synthesizer for playing Spire presets and sound banks.**

Turn a bank of patches into WAV previews, play your sounds from a MIDI keyboard on macOS, or embed the synthesis engine in your own audio application. SINTEZ generates sound in real time from oscillator, filter, modulation and effect settings. The Spire plug-in is not required.

| File | What you can do |
| --- | --- |
| [sintez.hpp](sintez.hpp) | Load banks, process MIDI events and synthesize stereo audio in C++17 |
| [sintez.cpp](sintez.cpp) | Browse presets, render WAV files and save edits |
| [sintez_live.cpp](sintez_live.cpp) | Play from a MIDI keyboard or the terminal using Core Audio on macOS |

## Try a preset

On macOS, install the Xcode command line tools. From the repository root, build the command-line renderer and point it at a trusted bank you own.

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -framework CoreFoundation -o sintez
bank="/path/to/your/bank.swzip"
./sintez list "$bank"
./sintez render "$bank" 0 preview.wav --notes 45,52,60 --bpm 100 --seconds 3 --release 2
afplay preview.wav
```

Replace `0` with a supported preset number from the list or an exact name in quotes. The stereo WAV contains floating-point samples. Start playback at low volume as patches can have very different output levels.

## Play live on macOS

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez_live.cpp -lz -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -framework CoreMIDI -o sintez_live
./sintez_live "$bank" 0
```

Play a connected MIDI keyboard or type `note 60 90`, then `off 60`. Use `list`, `select 1`, `stats` and `quit` to navigate the session. The player listens to MIDI sources and uses your default audio output.

## Edit, export and integrate

- Inspect normalized parameter values with `./sintez params "$bank" 0`.
- Try an edit without changing the bank using `./sintez render "$bank" 0 edit.wav --set 103=0.45`. Parameter 103 controls the first filter cutoff.
- Save a separate preset using `./sintez save "$bank" 0 edit.fxp --set 103=0.45`. Choose a fresh output path.
- Include [sintez.hpp](sintez.hpp) for the engine. See [sintez.cpp](sintez.cpp) for preset decoding, MIDI events with sample offsets and offline rendering. [sintez_live.cpp](sintez_live.cpp) shows how to keep loading and preparation outside the audio callback. The C++ namespace is `spirebridge`.

## Compatibility

This source release includes a synthesis engine, command-line tools and a macOS MIDI host. There is no graphical editor or packaged VST/AU plug-in. Bring your own presets. The reader handles variants of SWZIP, SBF, SPF, FXP, FXB and AU preset files. A successful load means that the engine accepts the settings. It does not certify identical sound.

The engine uses additive oscillator models and fitted control curves. Development included measuring sound and parameter behavior for compatibility with Spire 1.5.10. The source includes the parameter names, defaults and file format metadata needed to interpret presets. Oscillator cycles are generated during preparation. Some custom waveforms, unison voicings, modulation and effect settings can sound different. Empty entries and unsupported settings may occur. Use `./sintez list "$bank" --json` for machine-readable diagnostics. To report a mismatch, include the format, preset name, MIDI notes, velocity, BPM and sample rate. Please keep commercial banks private.

SINTEZ is an independent project with no affiliation to Reveal Sound. Spire is mentioned for preset compatibility. No third-party plug-ins or sound banks are included.

[MIT license](LICENSE)
