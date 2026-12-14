# Building and integrating SINTEZ

[Back to SINTEZ](README.md)

To play SINTEZ in a DAW, [download the free VST3, AU or CLAP plugin](https://github.com/vsemirniy/sintez/releases/latest). This guide covers the C++17 engine and developer tools.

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
- Save a separate preset using `./sintez save "$bank" 0 edit.fxp --set 103=0.45`. Choose a fresh output path. Use the extension `.aupreset` to export an Audio Unit preset instead.

## Preset compatibility

**Retrowave playback test, December 14, 2026.** We built the public C++17 renderer on Intel macOS and opened the Laniakea Sounds Retrowave SWZIP. All 30 named patches (indices 0–29) loaded and rendered four seconds of finite, non-silent stereo audio at 48 kHz, 100 BPM and MIDI velocity 108. We used bass lines, melodies and chords. Blank and initialization slots were excluded. This checks playback in the engine only. It does not measure agreement with Spire or cover other banks or DAW hosts. The test bank is not included.

The reader accepts supported variants of SWZIP, SBF, SPF, FXP, FXB and AU presets. Binary AU property lists require CoreFoundation. Export saves one patch at a time as FXP or an XML AU preset. Keep the original file when moving sounds between instruments.

The engine uses additive oscillator models and fitted control curves. Development included measuring sound and parameter behavior for compatibility with Spire 1.5.10. The source includes the parameter names, defaults and file format metadata needed to interpret presets. Oscillator cycles are generated during preparation. Some custom waveforms, unison voicings, modulation and effect settings can sound different. Empty entries and unsupported settings may occur. Use `./sintez list "$bank" --json` for line-delimited JSON diagnostics. To report a mismatch, include the format, preset name, MIDI notes, velocity, BPM and sample rate. Please keep commercial banks private.

## Live MIDI example for macOS

This optional example uses Core Audio and Core MIDI. Set `bank` as shown in [Try a preset](#try-a-preset) before launching it.

```sh
clang++ -std=c++17 -O3 -ffp-contract=off sintez_live.cpp -lz -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -framework CoreMIDI -o sintez_live
./sintez_live "$bank" 0
```

Play a connected MIDI keyboard or type `note 60 90`, then `off 60`. Use `list`, `select 1`, `stats` and `quit` to navigate the session. The player listens to MIDI sources and uses your default audio output.
