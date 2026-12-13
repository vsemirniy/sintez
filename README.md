# SINTEZ · СИНТЕЗ

**A free, open-source, cross-platform C++17 synthesizer engine for Spire presets and sound banks.**

Open your existing Spire library directly in SINTEZ. Play patches, tweak parameters and save individual sounds back to Spire-compatible files. You can render stereo WAV previews or integrate real-time synthesis into your own desktop or mobile app. Running SINTEZ requires no Spire installation.

## Share presets between Spire and SINTEZ

| Workflow | Formats |
| --- | --- |
| Load your Spire banks and presets directly | `.swzip`, `.sbf`, `.spf`, `.fxp`, `.fxb`, `.aupreset` |
| Export a single edited patch for use in Spire | `.fxp`, `.aupreset` |

Keep the original bank and save edits to a new file. Preset exchange works for supported format variants. Compatibility depends on the patch and plug-in version. See [compatibility](#compatibility) for details.

## Source files

| File | What you can do |
| --- | --- |
| [sintez.hpp](sintez.hpp) | Load banks, process MIDI events and synthesize stereo audio in C++17 |
| [sintez.cpp](sintez.cpp) | Browse presets, render WAV files and save edits |
| [sintez_live.cpp](sintez_live.cpp) | Play from a MIDI keyboard or the terminal using Core Audio on macOS |

## Build the renderer

The engine and command-line renderer use C++17 and zlib. For real-time use, connect the engine to your platform’s MIDI and audio APIs. The included live player is a macOS example. Only Apple builds use CoreFoundation for binary property lists.

### Linux and other GCC or Clang environments with zlib

Install a C++17 compiler and the zlib development headers. Build from the repository root.

```sh
c++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -o sintez
```

### macOS with Xcode Command Line Tools

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -framework CoreFoundation -o sintez
```

## Try a preset

Use a trusted sound bank you own.

```sh
bank="/path/to/your/bank.swzip"
./sintez list "$bank"
./sintez render "$bank" 0 preview.wav --notes 45,52,60 --bpm 100 --seconds 3 --release 2
```

Replace `0` with a supported preset number from the list or an exact name in quotes. The stereo WAV contains floating-point samples. Start playback at low volume as patches can have very different output levels.

## Live MIDI example for macOS

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez_live.cpp -lz -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -framework CoreMIDI -o sintez_live
./sintez_live "$bank" 0
```

Play a connected MIDI keyboard or type `note 60 90`, then `off 60`. Use `list`, `select 1`, `stats` and `quit` to navigate the session. The player listens to MIDI sources and uses your default audio output.

## Edit, export and integrate

- Inspect normalized parameter values with `./sintez params "$bank" 0`.
- Try an edit without changing the bank using `./sintez render "$bank" 0 edit.wav --set 103=0.45`. Parameter 103 controls the first filter cutoff.
- Save a separate preset using `./sintez save "$bank" 0 edit.fxp --set 103=0.45`. Choose a fresh output path. Use the extension `.aupreset` to export an Audio Unit preset instead.
- Include [sintez.hpp](sintez.hpp) for the engine. See [sintez.cpp](sintez.cpp) for preset decoding, MIDI events with sample offsets and offline rendering. [sintez_live.cpp](sintez_live.cpp) shows how to keep loading and preparation outside the audio callback. The C++ namespace is `spirebridge`.

## Compatibility

This release provides source code. Bring your own presets and host integration. There is no graphical editor or packaged VST/AU plug-in. A patch can load successfully and still sound different. The macOS build has been tested. Other platforms may require compiler or host adjustments.

The engine uses additive oscillator models and fitted control curves. Development included measuring sound and parameter behavior for compatibility with Spire 1.5.10. The source includes the parameter names, defaults and file format metadata needed to interpret presets. Oscillator cycles are generated during preparation. Some custom waveforms, unison voicings, modulation and effect settings can sound different. Empty entries and unsupported settings may occur. Use `./sintez list "$bank" --json` for line-delimited JSON diagnostics. To report a mismatch, include the format, preset name, MIDI notes, velocity, BPM and sample rate. Please keep commercial banks private.

SINTEZ is an independent project with no affiliation to Reveal Sound. Spire is mentioned for preset compatibility. No third-party plug-ins or sound banks are included.

[MIT license](LICENSE)
