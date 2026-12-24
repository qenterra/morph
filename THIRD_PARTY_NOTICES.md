# Third-party notices

## The source and the binary

Nikita Melnychenko (QenTerra) licenses original Morph code under the [MIT License](LICENSE). That grant does not change the licenses of upstream components. The same applies to copies of those components inside the installer or source package.

This release uses the open-source options of [JUCE 8.0.8](https://github.com/juce-framework/JUCE/blob/8.0.8/LICENSE.md) (GNU Affero General Public License, version 3) and [the Steinberg SDK embedded in that JUCE revision](https://github.com/juce-framework/JUCE/blob/8.0.8/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt) (GNU General Public License, version 3). Section 13 of each license permits the combination; the respective licenses continue to apply to their covered parts. You may copy, modify and redistribute the combined plug-in under the applicable conditions. It is not being offered as an MIT-only binary or under a proprietary JUCE or Steinberg agreement. Full license texts: [AGPLv3](docs/licenses/agpl-3.0.txt), [GPLv3](docs/licenses/gpl-3.0.txt).

The [complete corresponding source for v1.0.0](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-source.tar.gz) is available at the same release as the installer, at no charge. It includes the plug-in, build and installation scripts, and build dependencies for this release. The automatically generated GitHub source snapshots are not substitutes for that archive. The installer places the notices in `/Library/Documentation/QenTerra/Morph/`.

## Components

| Component | Origin and notice |
| --- | --- |
| JUCE framework and platform integration | [JUCE 8.0.8](https://github.com/juce-framework/JUCE/tree/8.0.8); [upstream notice](docs/licenses/juce-framework.txt) |
| Steinberg VST3 SDK | [Pinned SDK notice](docs/licenses/vst3-sdk.txt); GPLv3 option used for this release. VST is a trademark of Steinberg Media Technologies GmbH. |
| WavPack 5.8.1 | [David Bryant and contributors](https://github.com/dbry/WavPack/tree/5.8.1); [BSD 3-Clause](docs/licenses/wavpack.txt) |
| minimp3 | [Pinned upstream source](https://github.com/lieff/minimp3/tree/8e80fbdd10970cdb93afc9d0f7ce6631537ee787); [CC0 dedication](docs/licenses/minimp3-cc0.txt) |
| FLAC, Ogg/Vorbis | Included by JUCE; [FLAC](docs/licenses/flac.txt) and [Ogg/Vorbis](docs/licenses/ogg-vorbis.txt) notices |
| HarfBuzz and SheenBidi | [HarfBuzz](docs/licenses/harfbuzz.txt); [SheenBidi](docs/licenses/sheenbidi.txt) |
| IJG JPEG, libpng and zlib | [JPEG](docs/licenses/jpeg.txt), [PNG](docs/licenses/libpng.txt), [zlib](docs/licenses/zlib.txt) |
| Apple Audio Unit SDK | [Notice](docs/licenses/apple-audio-unit-sdk.txt) included for the upstream source dependency. This release does not install an AU. |

System frameworks and compilers are provided by Apple, not bundled with the installer. Morph’s cabinet and control artwork was rendered for the project in Blender. The documentation images depict the QenTerra design; no external font file, sample library or reference plug-in image is distributed as part of those renders.

## Website typography

The product website serves [Onest](https://github.com/googlefonts/onest) and [Tektur](https://github.com/hyvyys/Tektur) locally, under the SIL Open Font License 1.1. Their complete notices are included with the font files: [Onest](website/assets/onest-ofl.txt), [Tektur](website/assets/tektur-ofl.txt). They are not components of the compiled plug-in. The website uses only the project-owned QenTerra logo and Morph Blender renders; no private design document or audio library is deployed. The browser DSP is an MIT-licensed implementation of the original Morph signal path and calls platform-provided browser audio codecs.
