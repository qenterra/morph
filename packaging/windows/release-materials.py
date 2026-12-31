"""Reproduce the Windows VST3 inputs and bind verified output to its build revision."""
import argparse
import datetime
import gzip
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import subprocess
import tarfile

BASE = "morph-1.0.0-windows-x64"
ROOT = Path(__file__).resolve().parents[2]
UPSTREAM_SOURCE = "fca16af801c115c814fe44eb05b9dc42d62227514691088b2d312f9958dd6987"
UPSTREAM_SBOM = "ea0221d70f62b0e96cf0dcb81fa5d6f253cf24fc77e4edf62f6079ebfef699bd"
UPSTREAM_VALIDATOR = "c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab"
PREFIX = "morph-1.0.0/"
BUILD = """Morph 1.0.0 Windows x64, offline build from this directory
Requirements: Windows x64, Visual Studio 2022 C++ tools, its LLVM (clang-cl) toolset and Windows SDK, CMake 3.24+, PowerShell.
In PowerShell:
$d=(Resolve-Path dependencies).Path.Replace('\\','/')
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DMORPH_BUILD_TESTS=ON -DFETCHCONTENT_FULLY_DISCONNECTED=ON "-DFETCHCONTENT_SOURCE_DIR_JUCE=$d/juce" "-DFETCHCONTENT_SOURCE_DIR_WAVPACK=$d/wavpack" "-DCMAKE_CXX_FLAGS=/utf-8 /EHsc" -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_CONFIGURATION_TYPES=Release
cmake --build build --config Release --parallel 3
ctest --test-dir build -C Release --output-on-failure --timeout 120
For package assembly, see .github/workflows/windows-preview.yml and packaging/windows/.
Official NSIS 3.10 builder source: https://github.com/nsis-dev/nsis/tree/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c
The compiler, operating system and validator are build/test tools; they are not shipped with the VST3.
"""


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def check(path, expected):
    if digest(path) != expected:
        raise ValueError(f"Unverified input: {path.name}")


def put(archive, name, data, prefix=PREFIX):
    if PurePosixPath(name).is_absolute() or ".." in PurePosixPath(name).parts:
        raise ValueError("Unsafe member")
    item = tarfile.TarInfo(prefix + name)
    item.size = len(data)
    item.mode = 0o644
    item.mtime = 0
    archive.addfile(item, io.BytesIO(data))


def source(inputs, out, rev, instrument=False):
    base = "morph-1.1.0-windows-x64" if instrument else BASE
    prefix = "morph-1.1.0/" if instrument else PREFIX
    original = inputs / "source.tgz"
    check(original, UPSTREAM_SOURCE)
    paths = ["CMakeLists.txt", "LICENSE", "THIRD_PARTY_NOTICES.md", "src", "tests",
             "docs/licenses", "website/assets/qenterra-touch-icon.png",
             "docs/images/morph-icon.png", "packaging/assets/morph.ico", "packaging/assets/morph.icns",
             "packaging/windows", ".github/workflows/windows-preview.yml"]
    snapshot = git("archive", "--format=tar", rev, "--", *paths)
    with tarfile.open(original, "r:gz") as dep, tarfile.open(fileobj=io.BytesIO(snapshot)) as project:
        fixtures = {m.name[len(PREFIX):]: hashlib.sha256(dep.extractfile(m).read()).hexdigest()
                    for m in dep if m.isfile() and m.name.startswith(PREFIX + "tests/fixtures/")}
        with (out / (base + "-source.tar.gz")).open("wb") as file, gzip.GzipFile(
                fileobj=file, filename="", mode="wb", mtime=0) as gz, tarfile.open(fileobj=gz, mode="w|") as dst:
            for m in sorted(project.getmembers(), key=lambda x: x.name):
                if m.isdir() or m.name.startswith("tests/browser/"):
                    continue
                if not m.isfile():
                    raise ValueError("Unexpected project file type")
                data = project.extractfile(m).read()
                if m.name.startswith("tests/fixtures/") and hashlib.sha256(data).hexdigest() != fixtures.get(m.name):
                    raise ValueError("Unexpected fixture " + m.name)
                # This is the Windows-specific corresponding source, not a macOS package.
                if m.name == "THIRD_PARTY_NOTICES.md":
                    if instrument:
                        notice = project.extractfile("packaging/windows/instrument/notices.md").read().decode("utf-8")
                        notice = notice.replace("(licenses/", "(docs/licenses/")
                        notice += "\nThis archive is the matching complete corresponding source of the Morph 1.1.0 development preview. It is not a published 1.1.0 release.\n"
                        data = notice.encode("utf-8")
                    else:
                        data = project.extractfile("packaging/windows/distribution-notices.md").read()
                put(dst, m.name, data, prefix)
                if m.name == "packaging/windows/nsis-license.txt":
                    put(dst, "docs/licenses/nsis.txt", data, prefix)
            for m in dep:
                if not m.name.startswith(PREFIX + "dependencies/") or m.isdir():
                    continue
                if not m.isfile():
                    raise ValueError("Unexpected upstream member")
                put(dst, m.name[len(PREFIX):], dep.extractfile(m).read(), prefix)
            instructions = BUILD
            version = "Morph 1.0.0"
            if instrument:
                version = "Morph 1.1.0 development preview"
                instructions = BUILD.replace("Morph 1.0.0 Windows x64", "Morph 1.1.0 Windows x64 development preview") + (
                    "\nThe separate MIDI instrument target is MorphInstrument_VST3.\n"
                    "The output bundle is Morph 1.1.vst3. For the installer, run Python\n"
                    "packaging/windows/instrument/build.py with that complete bundle and a new output directory.\n"
                    "The archived source also builds the original effect; preserve its original bundle.\n")
            put(dst, "offline-build-windows.txt", instructions.encode(), prefix)
            put(dst, "source-origin.txt", (version + "\nGit commit " + rev + "\n").encode(), prefix)
    print(digest(out / (base + "-source.tar.gz")), base + "-source.tar.gz")


def records(inputs, out, rev):
    template = inputs / "base-sbom.json"
    check(template, UPSTREAM_SBOM)
    sbom = json.loads(template.read_bytes())
    sbom["name"] = "Morph 1.0.0 Windows x64 VST3 and installer"
    sbom["documentNamespace"] = "https://github.com/qenterra/morph/sbom/windows-x64/" + rev
    sbom["creationInfo"]["created"] = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z")
    sbom["packages"] = [p for p in sbom["packages"] if p["SPDXID"] != "SPDXRef-AUSDK"]
    sbom["relationships"] = [r for r in sbom["relationships"] if r["relatedSpdxElement"] != "SPDXRef-AUSDK"]
    binary = out / "unpacked/Morph.vst3/Contents/x86_64-win/Morph.vst3"
    for p in sbom["packages"]:
        if p["SPDXID"] == "SPDXRef-Binary":
            p.update(name="Morph VST3 for Windows x64", comment="Combined binary, not MIT-only. Checksum identifies the native AMD64 PE.")
            p["checksums"][0]["checksumValue"] = digest(binary)
        if p["SPDXID"] == "SPDXRef-Morph":
            p["downloadLocation"] = "https://github.com/qenterra/morph/tree/" + rev
    setup = out / (BASE + "-setup.exe")
    sbom["packages"].append(dict(SPDXID="SPDXRef-Setup", name="Morph Windows installer", versionInfo="1.0.0",
        filesAnalyzed=False, downloadLocation="NOASSERTION", licenseConcluded="NOASSERTION", licenseDeclared="NOASSERTION",
        copyrightText="NOASSERTION", checksums=[dict(algorithm="SHA256", checksumValue=digest(setup))]))
    sbom["packages"].append(dict(SPDXID="SPDXRef-NSIS", name="NSIS installer stub and Modern UI", versionInfo="3.10",
        filesAnalyzed=False, downloadLocation="https://github.com/nsis-dev/nsis/tree/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c",
        licenseConcluded="Zlib", licenseDeclared="NOASSERTION", copyrightText="Copyright (C) 1999-2023 Contributors",
        comment="Zlib compressor; upstream full COPYING in packaging/windows/nsis-license.txt."))
    sbom["relationships"].extend(dict(spdxElementId=a, relationshipType=b, relatedSpdxElement=c) for a,b,c in [
        ("SPDXRef-DOCUMENT","DESCRIBES","SPDXRef-Setup"), ("SPDXRef-Setup","CONTAINS","SPDXRef-Binary"),
        ("SPDXRef-Setup","CONTAINS","SPDXRef-NSIS")])
    data = out / (BASE + "-sbom.spdx.json")
    data.write_text(json.dumps(sbom, indent=2) + "\n", encoding="utf-8")
    outputs = [setup, out / (BASE + ".zip"), out / (BASE + "-source.tar.gz"), data]
    provenance = out / (BASE + "-provenance.json")
    provenance.write_text(json.dumps({
        "version": "1.0.0", "platform": "Windows x64", "git_commit": rev,
        "release_tag_base": "56ee48170105b4431d0337b119a2c102cf264883",
        "workflow_run": "https://github.com/qenterra/morph/actions/runs/" + os.environ["GITHUB_RUN_ID"],
        "run_attempt": os.environ["GITHUB_RUN_ATTEMPT"], "runner_image": os.environ.get("ImageVersion", "unreported"),
        "generator": "Visual Studio 17 2022 x64", "compiler_runtime": "static MultiThreaded",
        "nsis": json.loads((out / "logs/installer-builder.json").read_text(encoding="utf-8-sig")),
        "base_source_sha256": UPSTREAM_SOURCE, "pluginval_1_0_4_windows_zip_sha256": UPSTREAM_VALIDATOR,
        "pe_sha256": digest(binary), "outputs": {p.name:digest(p) for p in outputs},
        "verification": ["4 native CTest suites", "pluginval strictness 10 on extracted ZIP",
                         "GUI install, byte verification, reinstall and uninstall on Windows Server 2022 CI"],
        "limitations": ["unsigned", "not manually tested in Windows FL Studio", "not a native ARM64 release"]
    }, indent=2) + "\n", encoding="utf-8")
    (out / (BASE + "-sha256sums.txt")).write_text(
        "".join(f"{digest(p)}  {p.name}\n" for p in outputs + [provenance]), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("step", choices=["source","instrument-source","records"])
    cli.add_argument("inputs", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    rev = git("rev-parse","HEAD").decode().strip()
    if args.step == "records":
        records(args.inputs, args.output, rev)
    else:
        source(args.inputs, args.output, rev, instrument=args.step == "instrument-source")
