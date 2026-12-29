#!/usr/bin/env python3
"""Build native SINTEZ plug-ins on x86-64 Linux, without installing them."""
import argparse
import concurrent.futures
import ctypes
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
SRC = ROOT / "plugin"
BUILD = ROOT / "build-linux"
CACHE = BUILD / "downloads"
DPF = "4238e1c7f0351bbe488d79f0899c540543ac7583"
PUGL = "5e2621d714ddf1cb0f86e852f8ba5dffe04aa3a3"
SAIRA = "https://raw.githubusercontent.com/google/fonts/de113c576b6e9ad48ff147030e50a91a1c41e5f5/ofl/saira/"
ASSETS = {
    "dpf.tar.gz": ("https://codeload.github.com/DISTRHO/DPF/tar.gz/" + DPF,
                   "8ed5d8e82c00575eca362d022858cd5d30883eccab9deac0b07bb481ca80088f"),
    "pugl.tar.gz": ("https://codeload.github.com/DISTRHO/pugl/tar.gz/" + PUGL,
                    "d4798e71e9da566ca6e22f47102e70595902313611ae6ca8c006a18a60e97bfc"),
    "Saira.ttf": (SAIRA + "Saira%5Bwdth,wght%5D.ttf",
                  "9d050fc5a01c85f74c4257c207d50b55d1e40c37308c642f974a2c5003231dde"),
    "Saira-OFL.txt": (SAIRA + "OFL.txt",
                      "f2665d4718b452b3818a877191355ac884a6b9b419d35408fe7ee487e9e8f30f"),
}
EDITOR = "index.html theme.css plugin.js schema.js drawing.js model.js panels.js editors.js actions.js input.js".split()


def run(*args):
    subprocess.run(args, check=True)


def fetch(name, offline):
    url, digest = ASSETS[name]
    dest = CACHE / name
    if not dest.exists():
        if offline:
            sys.exit(f"Offline build needs {dest}")
        print(f"Downloading {name}", flush=True)
        with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
            part = Path(tmp) / name
            run("curl", "-q", "--proto", "=https", "-fsSL", "--retry", "3", "-o", part, url)
            if hashlib.sha256(part.read_bytes()).hexdigest() != digest:
                sys.exit(f"Unexpected SHA-256 for {url}")
            part.replace(dest)
    if hashlib.sha256(dest.read_bytes()).hexdigest() != digest:
        sys.exit(f"Wrong SHA-256 for {dest}. Remove that cached file and retry.")


def dependencies(tmp):
    dpf = tmp / "dpf"
    pugl = dpf / "dgl/src/pugl-upstream"
    for name, folder in (("dpf", dpf), ("pugl", pugl)):
        folder.mkdir(parents=True, exist_ok=True)
        run("tar", "-xzf", CACHE / (name + ".tar.gz"), "--strip-components=1",
            "--no-same-owner", "-C", folder)
    # Use the same WebKitGTK bridge even on desktops with QtWebEngine installed.
    # Limit these adaptations to the verified temporary DPF tree.
    web = dpf / "distrho/extra/WebViewImpl.cpp"
    lines = web.read_text().splitlines(keepends=True)
    qt = [i for i, line in enumerate(lines) if "! qtwebengine(" in line]
    if len(qt) != 2 or qt[0] + 1 != qt[1] or "! gtk3(" not in lines[qt[1]+1]:
        sys.exit("Unexpected DPF backend selection")
    lines[qt[0]:qt[1]+2] = ["        if (" + lines[qt[1]+1].lstrip()]
    web.write_text("".join(lines))

    # Qtractor may omit the optional output automation queue. Keep DPF's
    # early return without logging an assertion on every audio callback.
    vst = dpf / "distrho/src/DistrhoPluginVST3.cpp"
    text = vst.read_text()
    guard = "DISTRHO_SAFE_ASSERT_RETURN(outparamsptr != nullptr,);"
    if text.count(guard) != 1:
        sys.exit("Unexpected DPF VST3 output parameter guard")
    vst.write_text(text.replace(guard, "if (outparamsptr == nullptr) return;"))
    # This DPF revision leaves the CLAP version blank. Match getVersion()
    # in plugin/Synth.hpp, without changing the plug-in ID or host parameters.
    clap = dpf / "distrho/src/DistrhoPluginCLAP.cpp"
    text = clap.read_text()
    blank_version = '// TODO version string\n        "",'
    if text.count(blank_version) != 1:
        sys.exit("Unexpected DPF CLAP descriptor")
    clap.write_text(text.replace(blank_version, '"1.2.0",'))
    return dpf


def compile_plugins(tmp, dpf, cxx, jobs):
    # The helper is started via the dynamic loader with this same module.
    # Scrt1.o supplies its ELF entry point, in addition to the DAW exports.
    startup = Path(subprocess.check_output([cxx, "-print-file-name=Scrt1.o"], text=True).strip())
    if not startup.is_file():
        sys.exit("Missing glibc development files (Scrt1.o)")
    dgl = dpf / "dgl"
    # Pugl detects these X11 extensions from headers on some distros.
    # Select and link them explicitly on every build.
    flags = ["-std=gnu++17", "-O2", "-fPIC", "-DNDEBUG", "-ffp-contract=off",
             "-fvisibility=hidden", "-fvisibility-inlines-hidden", "-DHAVE_X11",
             "-DHAVE_XCURSOR", "-DHAVE_XRANDR", "-DHAVE_XSYNC",
             "-DDGL_USE_FILE_BROWSER", "-DDGL_USE_WEB_VIEW",
             "-DDISTRHO_NAMESPACE=SintezDPF", "-DDGL_NAMESPACE=SintezDGL",
             f"-ffile-prefix-map={ROOT}=."]
    for path in (SRC, ROOT, dpf/"distrho", dgl, dgl/"src", dgl/"src/pugl-upstream/include"):
        flags += ["-I", path]
    plugin = ["-DDGL_EXTERNAL", "-DHAVE_DGL"]

    def compile_one(source, obj, extra):
        run(cxx, *flags, *extra, "-c", source, "-o", obj)
        return obj

    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        common = []
        for unit in ("Application ApplicationPrivateData Color EventHandlers Geometry ImageBase "
                     "ImageBaseWidgets Layout Resources SubWidget SubWidgetPrivateData TopLevelWidget "
                     "TopLevelWidgetPrivateData Widget WidgetPrivateData Window WindowPrivateData pugl Stub").split():
            common.append(pool.submit(compile_one, dgl/"src"/(unit+".cpp"), tmp/(unit+".o"),
                                      ["-DDONT_SET_USING_DGL_NAMESPACE"]))
        for unit in ("Synth", "View"):
            common.append(pool.submit(compile_one, SRC/(unit+".cpp"), tmp/(unit+".o"),
                                      plugin + (["-O3"] if unit == "Synth" else [])))
        wrappers = {}
        for fmt in ("VST3", "CLAP"):
            wrappers[fmt] = [pool.submit(compile_one, dpf/"distrho"/("Distrho"+role+"Main.cpp"),
                                         tmp/(fmt+role+".o"), plugin+["-DDISTRHO_PLUGIN_TARGET_"+fmt])
                             for role in ("Plugin", "UI")]
        for fmt, name in (("VST3", "SINTEZ.vst3/Contents/x86_64-linux/SINTEZ.so"), ("CLAP", "SINTEZ.clap")):
            module = tmp / "dist" / name
            module.parent.mkdir(parents=True, exist_ok=True)
            objects = [job.result() for job in common + wrappers[fmt]]
            run(cxx, "-shared", "-Wl,-z,defs,-e,_start", startup, *objects,
                "-lX11", "-lXext", "-lXcursor", "-lXrandr", "-lz", "-ldl", "-pthread", "-lrt", "-o", module)
            module.chmod(0o755)
            exports = subprocess.check_output(["nm", "-D", "--defined-only", module], text=True)
            symbol = "GetPluginFactory" if fmt == "VST3" else "clap_entry"
            if symbol not in exports.split():
                sys.exit(f"Missing {symbol} in {name}")
            print(f"Linked {name}")


def package(tmp, dpf):
    dist = tmp / "dist"
    ui = dist / "SINTEZ-UI"
    ui.mkdir()
    for name in EDITOR:
        shutil.copyfile(SRC/"ui"/name, ui/name)
    for name in ("Saira.ttf", "Saira-OFL.txt"):
        shutil.copyfile(CACHE/name, ui/name)
    run(sys.executable, SRC/"factory.py", ui)
    shutil.copytree(ui, dist/"SINTEZ.vst3/Contents/Resources")
    pugl = dpf/"dgl/src/pugl-upstream"
    copyrights = {line.strip(" /*") for p in (pugl/"src").rglob("*") if p.is_file()
                  for line in p.read_text(errors="ignore").splitlines()[:10] if "Copyright" in line}
    notices = ["SINTEZ", (ROOT/"LICENSE").read_text(), "DPF", (dpf/"LICENSE").read_text(),
               "travesty (ISC), Copyright (C) 2021-2022 Filipe Coelho",
               "CLAP (MIT), Copyright (C) 2014-2022 Alexandre Bique",
               "Pugl", *sorted(copyrights)]
    notices.extend(p.read_text() for p in sorted((pugl/"LICENSES").glob("*.txt")))
    notices.append((ui/"Saira-OFL.txt").read_text())
    (dist/"NOTICES.txt").write_text("\n".join(notices))
    # Replace only the named generated outputs, after both targets succeed.
    output = BUILD / "dist"
    if output.is_symlink():
        sys.exit(f"Refusing to replace files through symlink {output}")
    output.mkdir(exist_ok=True)
    for item in dist.iterdir():
        target = output / item.name
        if target.is_symlink():
            sys.exit(f"Unexpected symlink in build output: {target}")
        if item.is_dir():
            shutil.copytree(item, target, dirs_exist_ok=True)
        else:
            item.replace(target)
    print(f"Plug-ins ready in {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Use verified local downloads only")
    parser.add_argument("-j", "--jobs", type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args()
    if sys.version_info < (3, 9):
        sys.exit("Use Python 3.9 or newer")
    if sys.platform != "linux" or platform.machine() != "x86_64" or platform.libc_ver()[0] != "glibc":
        sys.exit("This build targets Linux x86-64 with glibc")
    if args.jobs < 1:
        parser.error("jobs must be positive")
    cxx = os.environ.get("CXX", "g++")
    for tool in (cxx, "tar", "nm") + (() if args.offline else ("curl",)):
        if not shutil.which(tool):
            sys.exit(f"Missing {tool}. See LINUX.md")
    try:
        ctypes.CDLL("libwebkit2gtk-4.1.so.0")
    except OSError as err:
        sys.exit(f"Editor needs WebKitGTK 4.1: {err}. See LINUX.md")
    if not (ROOT / "sintez.hpp").is_file() or not (SRC / "ui/index.html").is_file():
        sys.exit("Missing SINTEZ source files. Download the whole source archive including plugin/.")
    CACHE.mkdir(parents=True, exist_ok=True)
    for name in ASSETS:
        fetch(name, args.offline)
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        tmp = Path(folder)
        dpf = dependencies(tmp)
        print(f"Building with {cxx}, {args.jobs} jobs", flush=True)
        compile_plugins(tmp, dpf, cxx, args.jobs)
        package(tmp, dpf)


if __name__ == "__main__":
    main()
