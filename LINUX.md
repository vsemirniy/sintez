# Build SINTEZ VST3 and CLAP on Linux x86-64

This builds both instruments from the C++17 engine in [sintez.hpp](sintez.hpp), the [plug-in and editor sources](plugin/) and the original SINTEZ Factory recipes. It uses the system compiler and glibc. You do not need Spire, a commercial sound bank, a DAW SDK or a prebuilt SINTEZ plug-in.

## 1. Install the dependencies

Use a native x86-64 system with glibc, Python 3.9 or later and a current GCC toolchain. Check with `uname -m`. The build can run without a display. The plug-in editor needs WebKitGTK 4.1 and X11 or an XWayland session with an X11-compatible host.

**Ubuntu 24.04 and Debian 12/13**

```sh
sudo apt update
sudo apt install build-essential python3 ca-certificates curl tar gzip libx11-dev libxext-dev libxcursor-dev libxrandr-dev zlib1g-dev libwebkit2gtk-4.1-0
```

On a minimal Wayland installation, add `sudo apt install xwayland` if XWayland is missing. Ubuntu may require the Universe repository. See the [Ubuntu](https://packages.ubuntu.com/noble/libwebkit2gtk-4.1-0) and [Debian](https://packages.debian.org/trixie/libwebkit2gtk-4.1-0) package pages.

**Arch Linux and Manjaro**

Run the following during a normal system update. Review the proposed upgrades before confirming.

```sh
sudo pacman -Syu --needed base-devel python ca-certificates curl tar gzip libx11 libxext libxcursor libxrandr zlib webkit2gtk-4.1
```

On Wayland, add `sudo pacman -S --needed xorg-xwayland` if necessary. Use the GTK 3 package [webkit2gtk-4.1](https://archlinux.org/packages/extra/x86_64/webkit2gtk-4.1/). The GTK 4 package has a different interface.

## 2. Build as your regular user

Download the [SINTEZ 1.2.0 source ZIP](https://github.com/vsemirniy/sintez/archive/refs/tags/v1.2.0.zip) for the released version or choose **Code → Download ZIP** on main for the latest sources. Extract the archive and open a terminal in the folder containing `build-linux.py`, `plugin/` and `sintez.hpp`. The original v1.1.0 tag predates these build files.

```sh
python3 build-linux.py
```

The first build downloads [DPF](https://github.com/DISTRHO/DPF/tree/4238e1c7f0351bbe488d79f0899c540543ac7583), [Pugl](https://github.com/DISTRHO/pugl/tree/5e2621d714ddf1cb0f86e852f8ba5dffe04aa3a3) and [Saira and its OFL license](https://github.com/google/fonts/tree/de113c576b6e9ad48ff147030e50a91a1c41e5f5/ofl/saira). The script checks the pinned SHA-256 digests before use. It generates 128 presets from `plugin/factory.txt`, `factory.py` and `factory-trims.json`. No package manager, root access or Python packages are needed for this step.

- For low-memory systems use `python3 build-linux.py -j 1`. The default is at most four concurrent compiler jobs.
- For a repeat build without network access use `python3 build-linux.py --offline`. Keep `build-linux/downloads/` for this option. A digest mismatch stops the build. Check the source of the download before retrying.
- The script builds both formats together and prints the output directory. It only writes generated output under `build-linux/`. Keep your own presets elsewhere.

```text
build-linux/dist/
├── SINTEZ.vst3/
│   └── Contents/
│       ├── x86_64-linux/SINTEZ.so
│       └── Resources/            (editor, font and factory bank)
├── SINTEZ.clap
├── SINTEZ-UI/                    (CLAP editor, font and factory bank)
└── NOTICES.txt
```

## 3. Install for the current user

Close the DAW. If you have an older version, move its bundle, CLAP file and UI directory outside the scan paths first. Check for system-wide installs too. Two copies of a plug-in with the same ID can make the DAW load the wrong one. These commands copy the new build to standard per-user paths. They can overwrite matching filenames.

```sh
mkdir -p "$HOME/.vst3" "$HOME/.clap"
cp -R build-linux/dist/SINTEZ.vst3 "$HOME/.vst3/"
cp -R build-linux/dist/SINTEZ.clap build-linux/dist/SINTEZ-UI "$HOME/.clap/"
```

Keep the entire VST3 bundle. Keep **SINTEZ.clap and SINTEZ-UI together** with the exact spelling and case shown above. If you distribute a build, include the notices and font license. Your system's compiler and libraries determine the minimum runtime versions for your build.

## 4. Check the editor and sound

1. Start a native Linux DAW that supports both formats, such as [Qtractor](https://qtractor.org/doc/Manual%20-%204%20Qtractor--An%20Overview.html). Add the two directories to its plug-in paths if needed and rescan.
2. On a MIDI track insert the **CLAP** instrument, route the track to a stereo output and open the plug-in's own editor. You should see the oscillator panels, filter graphs and keyboard. Allow a few seconds for the web process to start.
3. At a low monitoring level, click a key, then send MIDI note 60 from the track. Check the DAW's output meters and listen for the note and release. Click the preset name and select a SINTEZ Factory sound. Close and reopen the editor.
4. Remove the instrument and repeat with **VST3**. Check the format in the DAW so the same plug-in is not tested twice.

We tested both formats of the redesigned editor in Qtractor 1.5.4 on Debian 13. Host MIDI and the on-screen keyboard produced stereo audio at 48 kHz. We also resized the editor and reopened projects saved with 1.1.0. The earlier Linux source build was tested in Qtractor 1.7.1 on Arch. These checks used X11 and a virtual JACK device. Ubuntu, Manjaro and Wayland still need direct testing.

## Black window or missing editor

[Issue #1](https://github.com/vsemirniy/sintez/issues/1) reports an empty window with a scrollbar on Manjaro. We reproduced that symptom with both original v1.1.0 binaries on Debian with Qt WebEngine 5. The editor briefly showed `Object.hasOwn is not a function`. The compatible JavaScript in this tree restored both original editors in that test. The Linux build also selects the WebKitGTK backend consistently when Qt WebEngine is installed. The 1.2.0 installers include both fixes. We have not confirmed the result on Manjaro itself.

If the problem persists, run these checks from a terminal in the same graphical session as your DAW.

```sh
printf 'Session %s, DISPLAY %s\n' "$XDG_SESSION_TYPE" "$DISPLAY"
ls -l "$HOME/.clap/SINTEZ-UI/index.html" "$HOME/.vst3/SINTEZ.vst3/Contents/Resources/index.html"
ldd "$HOME/.clap/SINTEZ.clap"
ldd "$HOME/.vst3/SINTEZ.vst3/Contents/x86_64-linux/SINTEZ.so"
python3 -c 'import ctypes; ctypes.CDLL("libwebkit2gtk-4.1.so.0")'
```

- A missing HTML file usually means an incomplete install. Copy the full output again. Keep both copies of the editor up to date.
- An empty `DISPLAY` means the process lacks an X display. Check XWayland and the DAW's X11 support. For a Qt host such as Qtractor you can test with `QT_QPA_PLATFORM=xcb qtractor`.
- Check for `not found` in the library lists. DPF loads the web backend at runtime, so the separate Python check matters. A sandboxed DAW can have a different library set and file access from your terminal. Try a native package to isolate this.
- If the editor still fails, start the DAW in a terminal and report the distro, DAW and format, display session, WebKitGTK version, exact build commit and any error text in [#1](https://github.com/vsemirniy/sintez/issues/1). Remove personal paths and private bank names.

To uninstall, close the DAW and remove just the three installed entries above. Your own saved sounds and projects can stay where they are.
