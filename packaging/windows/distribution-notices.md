# Morph 1.0.0 · Windows x64 notices

Copyright © 2026 Nikita Melnychenko (QenTerra).

Original Morph source code is licensed under the [MIT License](LICENSE). The combined VST3 binary is not MIT-only: it includes [JUCE 8.0.8](https://github.com/juce-framework/JUCE/tree/8.0.8) under AGPLv3 and the VST3 SDK bundled by JUCE under GPLv3. Section 13 of these licenses permits their combination; their respective requirements still apply to the parts they cover. VST is a trademark of Steinberg Media Technologies GmbH.

The [complete corresponding Windows source](https://github.com/qenterra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-source.tar.gz) accompanies the Windows installer and portable ZIP in the same [1.0.0 release](https://github.com/qenterra/morph/releases/tag/v1.0.0), free of charge. It includes Morph's source, pinned JUCE and WavPack sources, build and installer scripts, and offline build instructions. The GitHub-generated repository snapshot and the original macOS source archive are not substitutes. See the alongside Windows provenance and checksums for the exact revision and binary digests.

The installer puts the VST3 bundle in the system Common Files VST3 directory. This notice, the first-party license and the upstream license texts are placed in the system Program Files directory under `QenTerra\Morph`; the portable ZIP carries the same notices at its top level.

## Components and licenses

- JUCE: [framework notice](docs/licenses/juce-framework.txt), [AGPLv3](docs/licenses/agpl-3.0.txt).
- VST3 SDK bundled with JUCE: [SDK notice](docs/licenses/vst3-sdk.txt), [GPLv3](docs/licenses/gpl-3.0.txt).
- [WavPack 5.8.1](https://github.com/dbry/WavPack/tree/5.8.1): [BSD 3-Clause](docs/licenses/wavpack.txt).
- [minimp3](https://github.com/lieff/minimp3/tree/8e80fbdd10970cdb93afc9d0f7ce6631537ee787): [CC0](docs/licenses/minimp3-cc0.txt).
- FLAC, Ogg and Vorbis: [FLAC](docs/licenses/flac.txt) and [Ogg/Vorbis](docs/licenses/ogg-vorbis.txt).
- HarfBuzz and SheenBidi: [HarfBuzz](docs/licenses/harfbuzz.txt) and [SheenBidi](docs/licenses/sheenbidi.txt).
- IJG JPEG, libpng and zlib: [JPEG](docs/licenses/jpeg.txt), [PNG](docs/licenses/libpng.txt), [zlib](docs/licenses/zlib.txt).
- Installer: [NSIS 3.10](https://github.com/NSIS-dev/nsis/tree/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c), Modern UI and its zlib compression module. [Upstream notice](docs/licenses/nsis.txt).

The Windows platform libraries are provided by the operating system. No DAW, sample library, validator, compiler or source from a commercial sample pack is installed. Morph's artwork depicts the original QenTerra design; no Blender installation is required.
