# SINTEZ — Play your Spire presets without Spire

**A free synthesizer plugin for Windows, macOS and Linux.** Open a Spire bank in your DAW, pick a sound and play it over MIDI. SINTEZ reads the patch settings and synthesizes each note in real time. Change the oscillators, automate the filter and save your sound with the track.

**Formats** · VST3 and CLAP on all three platforms · Audio Unit (AU) on Mac

**128 original presets plus Aurora Keys.** Start with a bass, a wide pad or a tempo-synced arpeggio. Spire banks are optional and supplied by you.

**Download SINTEZ 1.2.0** · [Windows x64](https://github.com/vsemirniy/sintez/releases/download/v1.2.0/SINTEZ-1.2.0-Windows-x64-Setup.exe) · [Mac Intel & Apple Silicon](https://github.com/vsemirniy/sintez/releases/download/v1.2.0/SINTEZ-1.2.0-macOS-Universal.pkg) · [Ubuntu / Debian](https://github.com/vsemirniy/sintez/releases/download/v1.2.0/sintez-plugins_1.2.0-1_amd64.deb) · [Linux x86-64](https://github.com/vsemirniy/sintez/releases/download/v1.2.0/SINTEZ-1.2.0-Linux-x86_64.tar.gz)

[Installation](#install-the-plugin) · [Release notes and checksums](https://github.com/vsemirniy/sintez/releases/tag/v1.2.0) · [Русский](README.ru.md) · [Support SINTEZ on Ko-fi](https://ko-fi.com/vsmrny)

![SINTEZ 1.2.0 playing Aurora Keys with the output spectrum, amp envelope, LFO and macros in view](assets/sintez-aurora-keys.png)

## What's new in 1.2.0

- **Zoom in on one section.** Click the magnifier next to SINTEZ to enlarge the oscillators, filters and mixer, lower editor or macros. The keyboard stays in place. Press Esc to return to the overview.
- **Find a sound while you play.** Search presets and banks, use the arrow keys in the results, press Space to audition and Enter to load. A single click loads a sound immediately.
- **Follow a modulation.** Click a macro destination to open its slot in the Matrix. Click the marker beside a control to see what moves it.
- **Edit overlapping EQ bands.** Separate handles let you grab the right band. Hold Shift to fine-tune it.

The update also fixes a blank Linux editor on affected setups and restores the correct patch and macro names in matching projects. The sound engine, factory presets and 144 automation controls are unchanged. [All changes](CHANGELOG.md)

## How close does it sound to Spire?

Ivan, the creator of SINTEZ, rates the sounds he tried as **about 99% similar to Spire by ear**.

We measured how Spire 1.5.10 responds to its controls and tested SINTEZ across **1,028 banks**. In the 1.1.0 playback check, each of the 1,025 banks with an eligible patch produced sound. Three had no qualifying patch. The 99% figure is Ivan's listening impression. Individual patches can differ, especially with custom waves, unison or effects. [Test results and limits](BUILD.md#preset-compatibility)

## Install the plugin

Close your DAW first. Pick one installer for your system.

| System | Formats | Installation |
| --- | --- | --- |
| Windows x64 | VST3, CLAP | Run the EXE and select the formats you want. The editor uses Microsoft Edge WebView2 Runtime. |
| macOS 12 or later, Intel and Apple Silicon | AU, VST3, CLAP | Open the universal PKG. For Logic Pro, select Audio Unit. |
| Ubuntu or Debian, amd64 | VST3, CLAP | Install the DEB with your package manager. |
| Other Linux desktops, x86-64 | VST3, CLAP | Extract the archive and run `./install.sh` without sudo. Keep `uninstall.sh` for removal. |

**Upgrading a Linux tar install?** Run `./uninstall.sh` from the previous archive before installing the new one. Keep your own presets outside the plug-in folders.

The prebuilt Linux binaries target glibc 2.31 or newer and need X11 or XWayland and WebKitGTK 4.1 or 4.0.

[Build VST3 and CLAP from source on Linux x86-64](LINUX.md) · Ubuntu, Debian, Arch and Manjaro. Includes troubleshooting for the blank editor reported in [#1](https://github.com/vsemirniy/sintez/issues/1).

The Windows and Mac installers are unsigned. The Mac package is not notarized. Your OS may warn or block installation. All three plugin formats passed native tests on Intel macOS. We tested the redesigned VST3 and CLAP editors, MIDI, audio and project recall in Qtractor on Debian 13 with X11. Windows and Apple Silicon builds have passed packaging and architecture checks.

## Play your first sound

1. Reopen your DAW, rescan plugins and add **SINTEZ** to an instrument track.
2. Click the preset name, choose **SINTEZ Factory** and hold a chord on **PD Polar Night**. Try **AR Midnight Run** with the same notes.
3. Hold a chord and turn the first and fourth macro knobs. Record the movement using DAW automation. SINTEZ exposes 144 controls and recalls the sound when you reopen the project.

## Can I use my Spire presets?

Click the preset name, choose **Open bank** and select your file. Pick a preset and play a few notes. Use **Save copy** to keep the original file intact.

| Action | Formats |
| --- | --- |
| Open a preset or sound bank | .sintez, SWZIP, SBF, SPF, FXP, FXB, AU preset |
| Save one sound with **Save copy** | .sintez (open JSON) |

If a preset fails to load, [report a problem](https://github.com/vsemirniy/sintez/issues). Please keep commercial banks private.

## Open-source C++ synthesizer engine

The [MIT-licensed engine](sintez.hpp) can run in a desktop app, mobile instrument or game. The [source archive](https://github.com/vsemirniy/sintez/archive/refs/heads/main.zip) includes the C++17 engine, a command-line preset editor and WAV renderer, and a MIDI player example. For a ready-to-play DAW instrument, use the [plugin installers](https://github.com/vsemirniy/sintez/releases/latest).

[Build guide](BUILD.md) · [Embed the engine](BUILD.md#embed-the-engine) · [MIT license](LICENSE)

SINTEZ is an independent project with no affiliation to Reveal Sound.
