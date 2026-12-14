# SINTEZ release notes

## 1.1.0 · Factory 128 and open presets · December 14, 2026

**128 new sounds.** Click the preset name and choose **SINTEZ Factory**. The bank includes 24 basses, 24 leads, 20 pads, 20 plucks, 16 keys, 16 arpeggios and 8 effects. The original Aurora Keys is still available separately. No third-party sound banks are bundled.

Try **BA Night Cab** low on the keyboard, hold a four-note chord on **PD Polar Night**, then play the same chord on **AR Midnight Run** with the host transport running. Each patch has assignments for brightness, width, movement and space.

**Save copy** now writes a new [open .sintez file](BUILD.md#open-preset-format). You can inspect and edit the UTF-8 JSON with a text editor. Use **Open bank** for both saved sounds and compatible Spire files. Spire formats are import-only. The command-line player and renderer use the same format.

**Upgrading from 1.0.0.** Close your DAW, install the same plug-in formats, then rescan. Existing FXP and AU preset files remain readable. Save a separate project copy before trying the new version. Plug-in IDs, host parameter order and synthesis algorithms are unchanged. Version 1.0.0 cannot read .sintez files.

**Validation.** All 128 factory sounds rendered stereo audio. We saved each sound as JSON and reloaded it. In a one-second MIDI test, all 128 renders matched their pre-save audio byte for byte. See [bank coverage and listening notes](BUILD.md#preset-compatibility) for the separate Spire checks.

## 1.0.0 · First plugin release

Released VST3 and CLAP on Windows, macOS and Linux, plus Audio Unit on macOS, with Aurora Keys, MIDI playback, bank import, 144 host automation controls and project recall.
