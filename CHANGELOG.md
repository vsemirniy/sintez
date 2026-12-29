# SINTEZ release notes

## 1.2.0 · Studio editor · December 29, 2026

### Editing sounds

- The overview puts the amp envelope, LFO and four macros next to each other. Updated type, value readouts, faders, meters and selection highlights make it easier to follow a patch.
- Use the magnifier by the logo to enlarge one of four sections. The keyboard stays in place as you switch sections. Esc returns to the full instrument.
- Search the library by bank or preset, filter by category and audition a highlighted result with Space. Enter or a single click loads the sound. A/B comparison remains available in the browser and enlarged views.
- Click a macro destination to jump to its Matrix slot. A marker next to the destination opens the list of sources. On Aurora Keys, try **Bright → F1 Cutoff**.
- In STEP and ARP, use the arrow keys to move between steps. Tab moves between ARP rows without losing the selected column.

### Fixes

- The EQ gives overlapping bands separate L, M and H handles. Selecting a band leaves its settings intact. Pressing Shift midway through a drag switches to fine control without a jump.
- Switching sections no longer moves the on-screen keys. Playing a note or dragging Cutoff updates only the affected parts of the display.
- Fixed preset and macro names on reopening matching patches in hosts that round automation values. This only changes the labels. Edited sounds keep their saved values.
- Legacy 714-field patches require **Extend copy** before adding macro sources. Undo returns to the original layout.
- Linux installers include the blank-editor fix for older Qt WebEngine setups and use WebKitGTK. The editor follows host resizing. See [Linux setup and troubleshooting](LINUX.md) and [issue #1](https://github.com/vsemirniy/sintez/issues/1).
- CLAP now reports its version to the host. The field was previously empty.

### Updating from 1.1.0

Close your DAW and install the same plug-in format. If you installed the Linux tar archive, run its original `./uninstall.sh` before using the new `./install.sh`. Keep your own presets outside plug-in folders. Rescan in the DAW.

The synthesis code, plug-in IDs, 144 automation parameters and their order, preset format, 128 factory sounds and Aurora Keys are unchanged. A/B comparison is local to the editing session.

We compared 1.1.0 and 1.2.0 state recall and audio in CLAP and AU on Intel macOS and ran VST3 through pluginval. Both Linux editors were tested with MIDI, project recall and window resizing in Qtractor on Debian 13 under X11 with virtual JACK audio. Windows x64 and Apple Silicon passed package and architecture checks. We have not run this release in a DAW on those two targets or on Manjaro.

## 1.1.0 · Factory 128 and open presets · December 14, 2026

**128 new sounds.** Click the preset name and choose **SINTEZ Factory**. The bank includes 24 basses, 24 leads, 20 pads, 20 plucks, 16 keys, 16 arpeggios and 8 effects. The original Aurora Keys is still available separately. No third-party sound banks are bundled.

Try **BA Night Cab** low on the keyboard, hold a four-note chord on **PD Polar Night**, then play the same chord on **AR Midnight Run** with the host transport running. Each patch has assignments for brightness, width, movement and space.

**Save copy** now writes a new [open .sintez file](BUILD.md#open-preset-format). You can inspect and edit the UTF-8 JSON with a text editor. Use **Open bank** for both saved sounds and compatible Spire files. Spire formats are import-only. The command-line player and renderer use the same format.

**Upgrading from 1.0.0.** Close your DAW, install the same plug-in formats, then rescan. Existing FXP and AU preset files remain readable. Save a separate project copy before trying the new version. Plug-in IDs, host parameter order and synthesis algorithms are unchanged. Version 1.0.0 cannot read .sintez files.

**Validation.** All 128 factory sounds rendered stereo audio. We saved each sound as JSON and reloaded it. In a one-second MIDI test, all 128 renders matched their pre-save audio byte for byte. See [bank coverage and listening notes](BUILD.md#preset-compatibility) for the separate Spire checks.

## 1.0.0 · First plugin release

Released VST3 and CLAP on Windows, macOS and Linux, plus Audio Unit on macOS, with Aurora Keys, MIDI playback, bank import, 144 host automation controls and project recall.
