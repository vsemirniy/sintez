# SINTEZ — Play your Spire presets without Spire

**A free synthesizer plugin for Windows, macOS and Linux.** Open a Spire bank in your DAW, pick a sound and play it over MIDI. SINTEZ reads the patch settings and synthesizes each note in real time. Change the oscillators, automate the filter and save your sound with the track.

**Formats** · VST3 and CLAP on all three platforms · Audio Unit (AU) on Mac

**One preset is included** — Aurora Keys. Play it immediately or load your own Spire banks.

**Download SINTEZ 1.0.0** · [Windows x64](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-Windows-x64-Setup.exe) · [Mac Intel & Apple Silicon](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-macOS-Universal.pkg) · [Ubuntu / Debian](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/sintez-plugins_1.0.0-1_amd64.deb) · [Linux x86-64](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-Linux-x86_64.tar.gz)

[Installation](#install-the-plugin) · [Release notes and checksums](https://github.com/vsemirniy/sintez/releases/tag/v1.0.0) · [Русский](README.ru.md)

![SINTEZ synthesizer plugin with the Aurora Keys preset, oscillator, filters, modulation and keyboard](assets/sintez-aurora-keys.png)

## How close does it sound to Spire?

We tuned SINTEZ against Spire 1.5.10, measuring how the sound changes as you move the controls. In our playback test, **all 30 presets in Laniakea Sounds Retrowave** loaded and produced audio, from Bass - Classic to Pluck - Stable.

The test checks playback. You may hear differences from Spire, especially with custom waves, unison and effects. [Test method and compatibility](BUILD.md#preset-compatibility)

## Install the plugin

Close your DAW first. Pick one installer for your system.

| System | Formats | Installation |
| --- | --- | --- |
| Windows x64 | VST3, CLAP | Run the EXE and select the formats you want. The editor uses Microsoft Edge WebView2 Runtime. |
| macOS 12 or later, Intel and Apple Silicon | AU, VST3, CLAP | Open the universal PKG. For Logic Pro, select Audio Unit. |
| Ubuntu or Debian, amd64 | VST3, CLAP | Install the DEB with your package manager. |
| Other Linux desktops, x86-64 | VST3, CLAP | Extract the archive and run `./install.sh` without sudo. Keep `uninstall.sh` for removal. |

On Linux the editor needs X11 or XWayland and WebKitGTK 4.1 or 4.0. The binaries target glibc 2.31 or newer.

The Windows and Mac installers are unsigned. The Mac package is not notarized. Your OS may warn or block installation. All three plugin formats passed native tests on Intel macOS. Windows, Linux and Apple Silicon builds have passed packaging and architecture checks. DAW testing on those systems is still pending.

## Play your first sound

1. Reopen your DAW, rescan plugins and add **SINTEZ** to an instrument track.
2. Click the preset name, choose **Aurora Keys**, then play the on-screen keyboard or a MIDI controller.
3. Hold a chord and turn **Bright** and **Space**. Record the movement using DAW automation. SINTEZ exposes 144 controls and recalls the sound when you reopen the project.

## Can I use my Spire presets?

Click the preset name, choose **Open bank** and select your file. Pick a preset and play a few notes. Use **Save copy** to keep the original file intact.

| Action | Formats |
| --- | --- |
| Open a preset or sound bank | SWZIP, SBF, SPF, FXP, FXB, AU preset |
| Export one edited sound with **Save copy** | FXP, AU preset |

If a preset fails to load, [report a problem](https://github.com/vsemirniy/sintez/issues). Please keep commercial banks private.

## Open-source C++ synthesizer engine

The [MIT-licensed engine](sintez.hpp) can run in a desktop app, mobile instrument or game. The [source archive](https://github.com/vsemirniy/sintez/archive/refs/heads/main.zip) includes the C++17 engine, a command-line preset editor and WAV renderer, and a MIDI player example. For a ready-to-play DAW instrument, use the [plugin installers](https://github.com/vsemirniy/sintez/releases/latest).

[Build guide](BUILD.md) · [Embed the engine](BUILD.md#embed-the-engine) · [MIT license](LICENSE)

SINTEZ is an independent project with no affiliation to Reveal Sound.
