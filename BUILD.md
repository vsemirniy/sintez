# Building and integrating SINTEZ

[Back to SINTEZ](README.md)

To play SINTEZ in a DAW, [download the free VST3, AU or CLAP plugin](https://github.com/vsemirniy/sintez/releases/latest). To compile VST3 and CLAP on Linux x86-64, follow the [Linux plug-in build guide](LINUX.md). The sections below cover the C++17 engine and developer tools.

- **Build an app, game or instrument** with the [engine](#embed-the-engine). Your host handles audio output and MIDI input.
- **Browse banks and render WAV files** with the [command-line tool](#build-the-renderer). This works offline without an audio device.
- **Explore a live MIDI host** with the [optional player example](#live-midi-example-for-macos).

## Embed the engine

Add [sintez.hpp](sintez.hpp) to your project, enable C++17 and link zlib for your target architecture. On Apple platforms, also link CoreFoundation for binary property lists. The C++ namespace is `spirebridge`. With GCC or Clang, use `-ffp-contract=off` and avoid fast-math to keep DSP calculations consistent.

1. Load a bank or preset with `formats::readPath`. Check the selected entry for unsupported settings. See [sintez.cpp](sintez.cpp) for a complete example.
2. Prepare the player and its waveforms outside the audio callback. Use the actual output sample rate of your host.
3. Pass note events from your keyboard, sequencer or touch controls to the player. Send the stereo output to your audio device or mixer. [sintez_live.cpp](sintez_live.cpp) illustrates the separation between the player and the platform audio layer.

| Target | Integration path |
| --- | --- |
| Desktop | Use the engine from a C++ application and connect it to your audio and MIDI backend. |
| Android | Compile the engine with the NDK and link zlib. Connect your native audio callback and forward input events from the app. |
| iOS | Compile the engine in a C++ or Objective-C++ target. Link zlib and CoreFoundation. Connect the player to your app’s audio session and controls. |
| Game engines and other devices | Build the engine into a native module. Match the host’s buffer layout and sample rate. Measure CPU use with the intended voice count on the target device. |

## Build the renderer

Use a C++17 compiler and the zlib development headers and library. Run the command for your toolchain from the repository root. The renderer does not depend on the live MIDI host.

### Linux and other Unix systems with GCC or Clang

```sh
c++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -o sintez
```

### Windows with MinGW-w64

Use a MinGW-w64 shell with GCC and a matching zlib package available on the compiler’s search path. Run the examples below in that shell with `./sintez.exe`.

```sh
g++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -o sintez.exe
```

### macOS with Xcode Command Line Tools

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez.cpp -lz -framework CoreFoundation -o sintez
```

The renderer and live example have been built on macOS. The other targets are integration guidance. Native builds on those targets have yet to be verified.

## Try a preset

Use a trusted sound bank you own.

```sh
bank="/path/to/your/bank.swzip"
./sintez list "$bank"
./sintez render "$bank" 0 preview.wav --notes 45,52,60 --bpm 100 --seconds 3 --release 2
```

Replace `0` with a supported preset number from the list or an exact name in quotes. The stereo WAV contains floating-point samples. Start playback at low volume as patches can have very different output levels.

## Edit and export

- Inspect normalized parameter values with `./sintez params "$bank" 0`.
- Try an edit without changing the bank using `./sintez render "$bank" 0 edit.wav --set 103=0.45`. Parameter 103 controls the first filter cutoff.
- Save an edit with `./sintez save "$bank" 0 edit.sintez --set 103=0.45`. Choose a fresh output path. Spire formats are read-only.

## Open preset format

A `.sintez` file is plain UTF-8 JSON. A single patch has four fields.

| Field | Value |
| --- | --- |
| `format` | `"SINTEZ"` |
| `version` | Integer `1` |
| `name` | Nonempty string up to 255 UTF-8 bytes |
| `parameters` | Object keyed by the exact control names in `schema::parameters` in [sintez.hpp](sintez.hpp). Each value is a finite number from 0 to 1. Include all 725 keys, or the first 714 for a legacy voice. |

A bank uses the same format and version, a nonempty string `bank` and an ordered `presets` array of 1–256 objects, each with `name` and `parameters`. The file limit is 8 MiB. Duplicate fields, unknown controls, missing values and unsupported versions are rejected. Control order is flexible. For a first edit, save a copy, change `flt1_cut` to `0.45` in a text editor and reopen the file. The file stores sound settings only. It contains no sample data, library path or proprietary preset container.

## Preset compatibility

**Version 1.1.0 playback check.** We scanned 1,028 SBF bank files with the public C++17 reader. In each file we selected the first readable, named entry whose name did not begin with Init or init. Three files had no such entry. The 1,025 selected sounds all produced finite stereo output with a peak above 0.00001 on at least one channel. We rendered MIDI notes 48, 55 and 60 for one second at 48 kHz, velocity 108 and 110 BPM. The reader also reported 808 diagnostics across the collection. This test covers one sound per eligible bank. It does not certify every entry.

**Earlier engine comparison.** On November 17, 2026, we compared a development engine with Spire across 131,584 SBF slots. 130,110 slots had relative L2 error below 0.01, 355 exceeded the threshold and 1,119 did not load. The released instrument uses revised oscillator models. The creator's estimate of 99% similarity by ear applies to the sounds they auditioned. It is a subjective impression, independent of those error measurements.

The reader accepts supported variants of SWZIP, SBF, SPF, FXP, FXB and AU presets. Binary AU property lists require CoreFoundation.

The engine uses additive oscillator models and fitted control curves. Development included measuring sound and parameter behavior for compatibility with Spire 1.5.10. The source includes the parameter names, defaults and file format metadata needed to interpret presets. Oscillator cycles are generated during preparation. Some custom waveforms, unison voicings, modulation and effect settings can sound different. Empty entries and unsupported settings may occur. Use `./sintez list "$bank" --json` for line-delimited JSON diagnostics. To report a mismatch, include the format, preset name, MIDI notes, velocity, BPM and sample rate. Please keep commercial banks private.

## Live MIDI example for macOS

This optional example uses Core Audio and Core MIDI. Set `bank` as shown in [Try a preset](#try-a-preset) before launching it.

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez_live.cpp -lz -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -framework CoreMIDI -o sintez_live
./sintez_live "$bank" 0
```

Play a connected MIDI keyboard or type `note 60 90`, then `off 60`. Use `list`, `select 1`, `stats` and `quit` to navigate the session. The player listens to MIDI sources and uses your default audio output.
