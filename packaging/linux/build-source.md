# Build the matching Linux source

This archive contains the exact Morph source revision, JUCE 8.0.8 and WavPack 5.8.1. For the licenses and notices specific to this instrument, read `packaging/linux/readme.md` and `docs/licenses/` in the source tree. Historical notices for previously released versions do not identify the source of this binary. The revision is also recorded in the binary archive's build-info.json. No installed copy of JUCE, external plug-in or sample library is needed.

On Ubuntu 24.04 x86-64, use Clang 18, Ninja, CMake 3.24 or newer, the JUCE Linux development packages and Xvfb (the exact packages are listed in the included Linux workflow). From the extracted source package:

```sh
mkdir src juce wavpack
tar -xzf morph-src.tar.gz -C src
tar -xzf juce-8.0.8.tar.gz --strip-components=1 -C juce
tar -xzf wavpack-5.8.1.tar.gz --strip-components=1 -C wavpack
CC=clang-18 CXX=clang++-18 cmake -S src -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
  -DFETCHCONTENT_SOURCE_DIR_JUCE="$PWD/juce" -DFETCHCONTENT_SOURCE_DIR_WAVPACK="$PWD/wavpack"
xvfb-run -a cmake --build build --parallel 2 --target MorphInstrument_VST3
```

The Linux bundle `Morph 1-1.vst3` (shown as **Morph** in the DAW) is in `build/src/instrument/MorphInstrument_artefacts/Release/VST3/`. The Linux workflow includes the complete validation and packaging steps.
