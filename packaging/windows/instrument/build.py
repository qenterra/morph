"""Build the Morph 1.1 Windows x64 installer from a validated JUCE VST3 bundle."""
import argparse
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ICON = ROOT / "packaging/assets/morph.ico"
NAME = "Morph 1.1"
BUNDLE = NAME + ".vst3"
VERSION = "1.1.0"
SETUP = "morph-1.1.0-windows-x64-setup.exe"
EXE = Path("Contents/x86_64-win") / BUNDLE
MANIFEST = Path("Contents/Resources/moduleinfo.json")
CIDS = {
    "Audio Module Class": "ABCDEF019182FAEB51656E74516D4931",
    "Component Controller Class": "ABCDEF011234ABCD51656E74516D4931",
    "Plugin Compatibility Class": "ABCDEF01C0DEF00D51656E74516D4931",
}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def ensure_plain(path):
    info = path.lstat()
    require(not path.is_symlink() and not getattr(info, "st_file_attributes", 0)
            & stat.FILE_ATTRIBUTE_REPARSE_POINT, f"Unexpected link in payload: {path}")
    require(stat.S_ISREG(info.st_mode) or stat.S_ISDIR(info.st_mode),
            f"Not a regular file or directory: {path}")


def validate_bundle(bundle):
    ensure_plain(bundle)
    require(bundle.is_dir() and bundle.name == BUNDLE, f"Expected JUCE bundle {BUNDLE}")
    files = set()
    for path in bundle.rglob("*"):
        ensure_plain(path)
        if path.is_file():
            files.add(path.relative_to(bundle))
    # Do not silently drop novel plug-in resources or accidentally ship adjacent files.
    require({EXE, MANIFEST} <= files <= {EXE, MANIFEST, Path("desktop.ini"), Path("Plugin.ico")},
            f"Unexpected JUCE bundle contents: {files}")
    with (bundle / EXE).open("rb") as binary:
        header = binary.read(64)
        require(len(header) == 64 and header[:2] == b"MZ", "Missing DOS header")
        binary.seek(struct.unpack_from("<I", header, 60)[0])
        require(binary.read(6) == b"PE\0\0\x64\x86", "Not an x64 PE binary")
    # Steinberg's writer emits trailing commas. Keys and values below are exact.
    raw = (bundle / MANIFEST).read_text(encoding="utf-8-sig")
    data = json.loads(re.sub(r",\s*(?=[}\]])", "", raw))
    classes = data["Classes"]
    require(data["Name"] == NAME and data["Version"] == VERSION
            and data["Factory Info"]["Vendor"] == "QenTerra", "Wrong VST3 module")
    require(len(classes) == len(CIDS) and {c["Category"]: c["CID"] for c in classes} == CIDS,
            "Unexpected VST3 identity; refusing to package a different plugin")
    for item in classes:
        require(item["Name"] == "Morph" and item["Version"] == VERSION
                and item["Vendor"] == "QenTerra", "Wrong public class metadata")
        if item["Category"] == "Audio Module Class":
            require(item["Sub Categories"] == ["Instrument", "Synth"], "Not the Morph instrument")
    return sorted(files)


def nsis_literal(path):
    value = str(path)
    require(all(ord(ch) >= 32 and ch != '"' for ch in value), f"Invalid NSIS path: {value!r}")
    # Prevent preprocessor interpolation even if source files live under a dollar-named folder.
    require("$" not in value, "Use a build path without dollar signs")
    return value


def write_payload(bundle, work):
    items = [(bundle / p, "${PLUGIN}", p) for p in validate_bundle(bundle)]
    licenses = ROOT / "docs/licenses"
    text_licenses = sorted(licenses.glob("*.txt"))
    required = {"agpl-3.0.txt", "gpl-3.0.txt", "juce-framework.txt", "vst3-sdk.txt",
                "wavpack.txt", "minimp3-cc0.txt", "flac.txt", "ogg-vorbis.txt", "harfbuzz.txt",
                "sheenbidi.txt", "jpeg.txt", "libpng.txt", "zlib.txt"}
    require(required <= {p.name for p in text_licenses}, "Missing upstream licenses")
    items.extend([(ROOT / "LICENSE", "${DOCS}", Path("LICENSE")),
                  (HERE / "notices.md", "${DOCS}", Path("notices.md")),
                  (HERE.parent / "nsis-license.txt", "${DOCS}", Path("licenses/nsis.txt"))])
    items.extend((p, "${DOCS}", Path("licenses") / p.name) for p in text_licenses
                 if p.name not in {"nsis.txt", "apple-audio-unit-sdk.txt"})
    install, uninstall, dirs = [], [], set()
    guarded = {r"$COMMONFILES64\VST3", r"$PROGRAMFILES64\QenTerra", "${UNINSTALLER}"}
    for source, base, rel in items:
        ensure_plain(source)
        require(source.is_file(), f"Missing file: {source}")
        require(all(re.fullmatch(r"[a-zA-Z0-9._ -]+", part) and part not in {".", ".."}
                    for part in rel.parts), "Unexpected destination path")
        dest = "\\".join([base, *rel.parts[:-1]])
        install.extend([f'SetOutPath "{dest}"', f'File "/oname={rel.name}" "{nsis_literal(source)}"'])
        target = f"{dest}\\{rel.name}"
        guarded.add(target)
        uninstall.append(f'!insertmacro DeleteOwned "{target}"')
        for end in range(len(rel.parts)):
            dirs.add("\\".join([base, *rel.parts[:end]]))
    # The uninstaller lives in DOCS and explicitly removes itself last, outside this include.
    uninstall.extend(f'RMDir "{d}"' for d in sorted(dirs - {"${DOCS}"}, key=lambda d: (-d.count("\\"), d)))
    guards = [f'!insertmacro CheckDestination "{d}"' for d in sorted(guarded | dirs)]
    for name, instructions in [("install.nsh", install), ("uninstall.nsh", uninstall), ("guard.nsh", guards)]:
        (work / name).write_text("\n".join(instructions) + "\n", encoding="utf-8-sig")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("outdir", type=Path, help="New directory for the standalone installer")
    args = parser.parse_args()
    require(os.name == "nt", "Build the installer on 64-bit Windows with NSIS 3.10 and PowerShell")
    bundle = args.bundle.absolute()
    out = args.outdir.absolute()
    require(not out.exists(), "Use a new installer output directory")
    compiler = Path(os.environ["ProgramFiles(x86)"]) / "NSIS/makensis.exe"
    version = subprocess.check_output([compiler, "/VERSION"], text=True).strip()
    require(version in {"v3.10", "3.10"}, f"Expected NSIS 3.10, got {version}")
    ensure_plain(ICON)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as temp:
        work = Path(temp)
        write_payload(bundle, work)
        subprocess.run(["pwsh", "-NoProfile", "-File", str(HERE / "make-plate.ps1"),
                        "-Icon", str(ICON), "-Output", str(work / "plate.bmp")], check=True)
        subprocess.run([compiler, "/V3", "/DWORK=" + nsis_literal(work),
                        "/DPRODUCT_ICON=" + nsis_literal(ICON), str(HERE / "setup.nsi")], check=True)
        # Match the actual primary EXE resource to the approved eight-size Morph icon.
        subprocess.run([sys.executable, HERE.parent / "verify-installer-icon.py",
                        work / SETUP, ICON, work / "icon.png"], check=True)
        out.mkdir()
        (work / SETUP).rename(out / SETUP)
    print(out / SETUP)


if __name__ == "__main__":
    main()
