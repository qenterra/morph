#!/usr/bin/env python3
"""Bundle one audited Git commit plus pinned, build-relevant dependency sources (no sample libraries)."""
import argparse
import gzip
import hashlib
import io
import os
from pathlib import Path, PurePosixPath
import subprocess
import tarfile
import tempfile

UPSTREAM = {
    "juce": ("08abd711eb0345972974d589648f5c8829cb478bc513ddb34836664b0b36d152",
             {"CMakeLists.txt", "LICENSE.md", "README.md", "BREAKING_CHANGES.md", "CHANGE_LIST.md"},
             ("modules/", "extras/Build/"), "JUCE-8.0.8"),
    "wavpack": ("1228dda992cf70ddda278d0a7ead410cfa8ea7f29ba23da7c6fdcbefb74ca363",
                {"CMakeLists.txt", "AUTHORS", "COPYING", "license.txt", "README.md", "ChangeLog",
                 "configure.ac", "wavpack-config.cmake.in", "wavpack.pc.in"}, ("src/", "cmake/", "include/", "cli/"), "WavPack-5.8.1"),
}
BLOCKED = {".wav", ".mp3", ".aif", ".aiff", ".ogg", ".wv", ".flac", ".m4a", ".mid", ".midi",
           ".onnx", ".npz", ".wvc", ".safetensors", ".pth", ".pt", ".pkg", ".dylib", ".p12", ".pfx", ".key"}
# These pre-existing 0.25 s nonmusical codec calibration assets are the only allowed audio.
FIXTURES = {
    'tests/fixtures/core.wv': '090c983a1840c9fa914907954347c75fc46da5c24f2e0bff2057c8209aeafeb0',
    'tests/fixtures/corrected.wv': '090c983a1840c9fa914907954347c75fc46da5c24f2e0bff2057c8209aeafeb0',
    'tests/fixtures/corrected.wvc': 'aed7819aca7b6cba5c29ad010fb79924590f0e63d0fc689d01ea3d3ea9a0060b',
    'tests/fixtures/float.wv': 'ec85af99df3097a0d332543cfdf5b2cf9d2cfebe3af60214b96ca45f3e0b9ed4',
    'tests/fixtures/lossless.wv': '7a50882298e5fdb7839428fea02a7c5f7ed99dafb11f6f80fa632f35531754b4',
    'tests/fixtures/mono44-vbr.mp3': '993f90f6dc134ebb6d3b9972ffb0dde64b097aa511ba167b37beba4298009fe9',
    'tests/fixtures/mono44.aiff': 'c9fb08a4f1e923cbaf3b1488528abc493dcc7a09a6bafb3311ca77cc0642a849',
    'tests/fixtures/stereo48.flac': '075ed59e4d55bb6609016b0e3e54daa74d627ff4cfeb746c78241343cc13b085',
    'tests/fixtures/stereo48.mp3': '69cafa8d156bc082eda2e973c7995e86040a0d74470791ca6b7cb9080c94ba80',
    'tests/fixtures/stereo48.ogg': 'ef871f84b5a40ab59759cf3a84a337e107577b66cdde11287defaf74a8a06335',
    'tests/fixtures/stereo48.wav': 'ad7507a4222081a5717d8fbcf95caf4253184e0652422343e3fc9fc7f546f8bf',
    'tests/fixtures/wide96.flac': '654da2c79249700523590695e66c4950f34f528696c26eb2cb00987a0638a168',
}
TOP = "morph-1.0.0"

def add(out, name, data, mode=0o644):
    path = PurePosixPath(name)
    valid_fixture = name in FIXTURES and hashlib.sha256(data).hexdigest() == FIXTURES[name]
    if path.is_absolute() or ".." in path.parts or (path.suffix.lower() in BLOCKED and not valid_fixture):
        raise ValueError(f"Forbidden archive member: {name}")
    entry = tarfile.TarInfo(f"{TOP}/{name}")
    entry.size = len(data); entry.mtime = 0; entry.mode = mode
    out.addfile(entry, io.BytesIO(data))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("juce_archive", type=Path)
    parser.add_argument("wavpack_archive", type=Path)
    parser.add_argument("output_directory", type=Path)
    parser.add_argument("--ref", default="HEAD")
    args = parser.parse_args()
    args.output_directory.mkdir(parents=True, exist_ok=True)
    target = args.output_directory / f"{TOP}-source.tar.gz"
    if target.exists(): raise SystemExit(f"Refusing to overwrite {target}")
    def git(*cmd): return subprocess.check_output(["git","-C",str(args.repo),*cmd])
    commit = git("rev-parse","--verify",args.ref+"^{commit}").decode().strip()
    with tempfile.TemporaryDirectory(dir=args.output_directory) as work:
        candidate=Path(work)/target.name
        with candidate.open("wb") as raw, gzip.GzipFile(filename="",fileobj=raw,mode="wb",mtime=0,compresslevel=5) as gz, tarfile.open(fileobj=gz,mode="w|") as out:
            tracked=git("archive","--format=tar",commit)
            with tarfile.open(fileobj=io.BytesIO(tracked),mode="r:") as tree:
                files={x.name for x in tree if x.isfile()}
                required={"CMakeLists.txt","LICENSE","THIRD_PARTY_NOTICES.md","scripts/build-installer.sh"}
                if not required<=files: raise ValueError("Incomplete tracked release tree: "+str(required-files))
                if any(f.startswith(("dependencies/","build/","dist/")) or f in {"source-origin.txt","offline-build.txt"} for f in files):
                    raise ValueError("Source tree contains a reserved archive path or build output")
                for f in sorted(tree.getmembers(),key=lambda x:x.name):
                    if f.isdir(): continue
                    if not f.isfile(): raise ValueError(f"Unexpected tracked link: {f.name}")
                    add(out,f.name,tree.extractfile(f).read(),0o755 if f.mode&0o111 else 0o644)
            add(out,"source-origin.txt",f"Morph 1.0.0\nGit commit {commit}\n".encode())
            for key, archive in (("juce", args.juce_archive), ("wavpack", args.wavpack_archive)):
                digest, roots, folders, expected_root=UPSTREAM[key]
                if hashlib.sha256(archive.read_bytes()).hexdigest()!=digest:
                    raise ValueError(f"{key} source archive differs from the pinned upstream digest")
                with tarfile.open(archive,mode="r:*") as upstream:
                    for m in sorted(upstream.getmembers(),key=lambda x:x.name):
                        prefix, _, rel=m.name.partition("/")
                        if not rel or not (rel in roots or rel.startswith(folders)): continue
                        if prefix!=expected_root: raise ValueError(f"Unexpected upstream root {prefix}")
                        if m.isdir(): continue
                        if not m.isfile(): raise ValueError(f"Unexpected link {m.name}")
                        add(out,f"dependencies/{key}/{rel}",upstream.extractfile(m).read(),0o755 if m.mode&0o111 else 0o644)
            add(out,"offline-build.txt",OFFLINE.encode())
        os.link(candidate,target)
    print(hashlib.sha256(target.read_bytes()).hexdigest(),target,sep="  ")

OFFLINE = """Morph 1.0.0: offline source build on Apple Silicon
This is the corresponding source for the macOS VST3 release. Original Morph code is MIT. The combined binary is distributed with separate third-party terms; read THIRD_PARTY_NOTICES.md and docs/licenses/.
Use Xcode Command Line Tools, CMake 3.24 or newer, and Python 3 for packaging. From this directory:

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_JUCE="$PWD/dependencies/juce" -DFETCHCONTENT_SOURCE_DIR_WAVPACK="$PWD/dependencies/wavpack" -DMORPH_BUILD_TESTS=OFF
cmake --build build --config Release --target Morph_VST3 --parallel 2
./scripts/build-installer.sh "build/Morph_artefacts/Release/VST3/Morph.vst3" . dist

The software and license files used by the build are from the pinned unmodified JUCE 8.0.8 and WavPack 5.8.1 distributions (checksums in CMakeLists.txt). Their unrelated example applications, recordings and fuzz corpora are not build inputs and are not included. Dependencies are sources, not prebuilt binaries. The standard Apple toolchain and operating-system frameworks are not bundled. The script does not use administrator access, install plug-ins or start a DAW.
"""

if __name__=="__main__": main()
