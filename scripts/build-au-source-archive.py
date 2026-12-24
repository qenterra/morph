#!/usr/bin/env python3
"""Build full AU + branded macOS installer corresponding source, carrying forward the verified upstream sources; no network."""
import argparse, gzip, hashlib, io, subprocess, tarfile
from pathlib import Path, PurePosixPath
BASE='56ee48170105b4431d0337b119a2c102cf264883'
BASE_SHA='fca16af801c115c814fe44eb05b9dc42d62227514691088b2d312f9958dd6987'
TOP='morph-1.0.0'
FILES=('CMakeLists.txt','THIRD_PARTY_NOTICES.md','packaging/macos/formats/distribution.xml','packaging/macos/formats/installer-pages.swift','packaging/macos/formats/qenterra-wordmark.svg','scripts/build-au-source-archive.py','scripts/build-macos-formats-installer.sh','scripts/verify-macos-formats-installer.py','tests/au-bundle-tests.mm')
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repo',type=Path);parser.add_argument('stock_source',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--ref',default='HEAD');a=parser.parse_args()
    def git(*args):return subprocess.check_output(['git','-C',str(a.repo),*args])
    sha=git('rev-parse',a.ref+'^{commit}').decode().strip()
    if hashlib.sha256(a.stock_source.read_bytes()).hexdigest()!=BASE_SHA: raise ValueError('Wrong source archive for the original v1.0.0')
    files = set(git('diff','--name-only',BASE,sha).decode().splitlines())
    if files != set(FILES): raise ValueError(f'The candidate differs outside the reviewed release set: {files ^ set(FILES)}')
    overlay={name:(git('show',sha+':'+name),0o755 if name.startswith('scripts/') else 0o644) for name in FILES}
    overlay['source-origin.txt']=(f'Morph 1.0.0 Audio Unit and macOS installer\nBase: {BASE}\nCandidate: {sha}\nOriginal VST3 binary still corresponds to source at base. This supplemental archive contains all derived sources and pinned dependencies for the Audio Unit and the macOS installer.\n'.encode(),0o644)
    overlay['offline-build.txt']=(INSTRUCTIONS.encode(),0o644)
    def write(out,name,data,mode):
        i=tarfile.TarInfo(TOP+'/'+name);i.size=len(data);i.mtime=0;i.mode=mode;out.addfile(i,io.BytesIO(data))
    with a.output.open('xb') as f, gzip.GzipFile(filename='',mode='wb',fileobj=f,mtime=0) as gz, tarfile.open(fileobj=gz,mode='w|') as out, tarfile.open(a.stock_source,mode='r:*') as inp:
        for i in inp:
            if i.isdir(): continue
            if not i.isfile() or not i.name.startswith(TOP+'/') or '..' in PurePosixPath(i.name).parts: raise ValueError('Unexpected archive member')
            name=i.name[len(TOP)+1:]
            if name in overlay:continue
            write(out,name,inp.extractfile(i).read(),i.mode)
        for key,(data,mode) in sorted(overlay.items()): write(out,key,data,mode)
    print(hashlib.sha256(a.output.read_bytes()).hexdigest(),a.output)
INSTRUCTIONS="""Morph 1.0.0, Apple Silicon macOS 12+. Offline AU and installer build.
Use Apple Command Line Tools (clang, Swift, pkgbuild, productbuild), Python 3 and CMake >= 3.24. Source includes pinned JUCE 8.0.8 and WavPack 5.8.1 build sources. No plug-in installation is required.

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_JUCE="$PWD/dependencies/juce" -DFETCHCONTENT_SOURCE_DIR_WAVPACK="$PWD/dependencies/wavpack"
cmake --build build --config Release --target Morph_AU Morph_VST3 morph-codec-tests morph-interface-tests morph-signal-tests --parallel 2
ctest --test-dir build -C Release --output-on-failure
xcrun clang++ -std=c++20 -fobjc-arc -framework AppKit -framework AudioToolbox tests/au-bundle-tests.mm -o build/au-bundle-tests
build/au-bundle-tests "$PWD/build/Morph_artefacts/Release/AU/Morph.component"
scripts/build-macos-formats-installer.sh "$PWD/build/Morph_artefacts/Release/VST3/Morph.vst3" "$PWD/build/Morph_artefacts/Release/AU/Morph.component" dist

For the distributed package the first argument is the EXACT Morph.vst3 extracted from the original morph-1.0.0-macos-arm64.pkg, SHA256 3aff9923190f44f0d57e5804a10a55419f9a30902544a18c0b558523002e800b. Reusing the public original rather than rebuilding retains its bit-identical VST3 bundle. pkgutil --expand-full may extract this under morph-vst3.pkg/Payload/Library/Audio/Plug-Ins/VST3. The second argument is the newly built AU. The build performs ad-hoc signing and validates contents after expanding the non-installing product archive. A different toolchain can produce different binary bytes. The SDK and frameworks supplied by Apple are not packaged. See THIRD_PARTY_NOTICES.md and docs/licenses/.
"""
if __name__=='__main__':main()
