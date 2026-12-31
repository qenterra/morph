"""Package an actual Linux x86-64 VST3 and verify every archive member after extraction."""
import argparse
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[2]
SLUG = "morph-1.1.0-linux-x86_64"
BUNDLE = "Morph 1.1.vst3"
BINARY = Path("Contents/x86_64-linux/Morph 1.1.so")
MODULE = Path("Contents/Resources/moduleinfo.json")
CIDS = {"Audio Module Class": "ABCDEF019182FAEB51656E74516D4931",
        "Component Controller Class": "ABCDEF011234ABCD51656E74516D4931",
        "Plugin Compatibility Class": "ABCDEF01C0DEF00D51656E74516D4931"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def cmd(*args):
    return subprocess.check_output(args, text=True, cwd=ROOT, env={**os.environ, "LC_ALL": "C"})


def verify_bundle(bundle):
    require(bundle.is_dir() and not bundle.is_symlink() and bundle.name == BUNDLE, "Wrong VST3 bundle")
    paths = sorted(bundle.rglob("*"))
    require(all(not p.is_symlink() and (p.is_dir() or p.is_file()) for p in paths), "Unsupported payload entry")
    files = [p for p in paths if p.is_file()]
    require({p.relative_to(bundle) for p in files} == {BINARY, MODULE}, "Unexpected or incomplete VST3 payload")
    binary = bundle / BINARY
    with binary.open("rb") as f:
        head = f.read(64)
    require(head[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<HH", head, 16) == (3, 62),
            "Expected an x86-64 ELF shared object")
    require(os.access(binary, os.X_OK), "VST3 binary must be executable")
    raw = (bundle / MODULE).read_text(encoding="utf-8-sig")
    info = json.loads(re.sub(r",\s*(?=[}\]])", "", raw))
    classes = info["Classes"]
    require(info["Name"] == "Morph 1.1" and info["Version"] == "1.1.0"
            and info["Factory Info"]["Vendor"] == "QenTerra", "Unexpected module info")
    require(len(classes) == 3 and {c["Category"]: c["CID"] for c in classes} == CIDS, "VST3 class ID mismatch")
    require(all(c["Name"] == "Morph" and c["Version"] == "1.1.0" and c["Vendor"] == "QenTerra"
                for c in classes), "Unexpected public class metadata")
    module = next(c for c in classes if c["Category"] == "Audio Module Class")
    require(module["Sub Categories"] == ["Instrument", "Synth"], "Not the Morph MIDI instrument")
    return files


def abi_info(binary):
    symbols = {row.split()[-1] for row in cmd("nm", "-D", "--defined-only", str(binary)).splitlines() if row.strip()}
    require(symbols == {"GetPluginFactory", "ModuleEntry", "ModuleExit"}, f"Unexpected ELF exports: {symbols}")
    dynamic = cmd("readelf", "-dW", str(binary))
    require("RPATH" not in dynamic and "RUNPATH" not in dynamic, "Unexpected embedded library search path")
    linked = cmd("ldd", "-r", str(binary))
    require("not found" not in linked and "undefined symbol:" not in linked, "Unresolved shared library or symbol")
    versions = cmd("readelf", "--version-info", "--wide", str(binary))
    def highest(prefix):
        matches = re.findall(r"\b" + prefix + r"_(\d+(?:\.\d+)+)\b", versions)
        return max(matches, key=lambda x: tuple(map(int, x.split(".")))) if matches else None
    floors = {s: highest(s) for s in ["GLIBC", "GLIBCXX", "CXXABI"]}
    require(floors["GLIBC"] and floors["GLIBCXX"], "Missing ELF ABI version requirements")
    return {"architecture":"x86_64", "requiredSymbolVersions":floors,
            "neededLibraries": re.findall(r"\(NEEDED\).*?\[(.*?)\]", dynamic),
            "hostLibc": cmd("getconf", "GNU_LIBC_VERSION").strip(),
            "hostOs": next((s.removeprefix("PRETTY_NAME=").strip('"') for s in
                            Path("/etc/os-release").read_text().splitlines() if s.startswith("PRETTY_NAME=")), "unknown")}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def archive(bundle, out, smoke):
    files = verify_bundle(bundle)
    evidence = abi_info(bundle / BINARY)
    evidence.update({"sourceRevision": cmd("git", "rev-parse", "HEAD").strip(), "version": "1.1.0"})
    payload = {f"{BUNDLE}/{f.relative_to(bundle).as_posix()}":(f.read_bytes(), 0o755 if f == bundle/BINARY else 0o644)
               for f in files}
    payload.update({"README.md": ((ROOT/"packaging/linux/readme.md").read_bytes(), 0o644),
                    "LICENSE": ((ROOT/"LICENSE").read_bytes(), 0o644),
                    "build-info.json": ((json.dumps(evidence, indent=2) + "\n").encode(), 0o644)})
    for name in ("juce-framework", "agpl-3.0", "vst3-sdk", "gpl-3.0", "wavpack", "minimp3-cc0",
                 "flac", "ogg-vorbis", "harfbuzz", "sheenbidi", "jpeg", "libpng", "zlib"):
        payload[f"licenses/{name}.txt"] = ((ROOT/f"docs/licenses/{name}.txt").read_bytes(), 0o644)
    out.mkdir(exist_ok=False)
    target = out / (SLUG + ".tar.gz")
    with target.open("xb") as dst, gzip.GzipFile(fileobj=dst, filename="", mode="wb", mtime=0) as gz, tarfile.open(fileobj=gz, mode="w") as tar:
        for name, (body, mode) in sorted(payload.items()):
            item = tarfile.TarInfo(SLUG + "/" + name)
            item.size, item.mode = len(body), mode
            tar.addfile(item, io.BytesIO(body))
    # Only extract entries present in our exact generated manifest. Do not execute anything from an unknown archive.
    smoke.mkdir(exist_ok=False)
    with tarfile.open(target, "r:gz") as tar:
        require(tar.getnames() == [SLUG + "/" + n for n in sorted(payload)], "Archive member mismatch")
        for entry in tar:
            name = entry.name.removeprefix(SLUG + "/")
            original, mode = payload[name]
            require(entry.isfile() and entry.mode == mode, "Archive type or mode mismatch")
            data = tar.extractfile(entry).read()
            require(digest(data) == digest(original), f"Archive verification failed: {name}")
            dest = smoke / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data); dest.chmod(mode)
    verify_bundle(smoke / BUNDLE)
    print(json.dumps(evidence, indent=2))
    print(digest(target.read_bytes()), target.name)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("bundle", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("smoke", type=Path, help="New directory for the exact archive contents tested by hosts")
    args = cli.parse_args()
    archive(args.bundle.absolute(), args.output.absolute(), args.smoke.absolute())
