# Third-party notices

## The source and the binary

Nikita Melnychenko (QenTerra) licenses original Morph code under the [MIT License](LICENSE). That grant does not change the licenses of upstream components. The same applies to copies of those components inside the installer or source package.

This release uses the open-source options of [JUCE 8.0.8](https://github.com/juce-framework/JUCE/blob/8.0.8/LICENSE.md) (GNU Affero General Public License, version 3) and [the Steinberg SDK embedded in that JUCE revision](https://github.com/juce-framework/JUCE/blob/8.0.8/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt) (GNU General Public License, version 3). Section 13 of each license permits the combination; the respective licenses continue to apply to their covered parts. You may copy, modify and redistribute the combined plug-in under the applicable conditions. It is not being offered as an MIT-only binary or under a proprietary JUCE or Steinberg agreement. Full license texts: [AGPLv3](docs/licenses/agpl-3.0.txt), [GPLv3](docs/licenses/gpl-3.0.txt).

Complete corresponding source for all v1.0.0 binaries is available at no charge in the same [release](https://github.com/QenTerra/morph/releases/tag/v1.0.0). Use the [format-to-source table](docs/releasing.md#corresponding-source) to select the matching archive with the build and installation scripts and pinned dependencies. The automatic GitHub source snapshots are not substitutes. macOS installers place VST3 notices in `/Library/Documentation/QenTerra/Morph/` and AU notices in its `AU/` subfolder. Windows packages include notices and license texts.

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
| Apple Audio Unit SDK | [Notice](docs/licenses/apple-audio-unit-sdk.txt) covers the SDK used by the optional Audio Unit. Audio Unit is a technology of Apple Inc. |

The Windows installer is built with [NSIS 3.10](https://github.com/NSIS-dev/nsis/tree/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c). Its [complete upstream license](https://github.com/NSIS-dev/nsis/blob/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c/COPYING) is included in the Windows package and corresponding source.

System frameworks and compilers are provided by the target platform, not bundled with the installer. Morph’s cabinet and control artwork was rendered for the project in Blender. The documentation images depict the QenTerra design; no external font file, sample library or reference plug-in image is distributed as part of those renders.

## Website typography

The product website serves [Onest](https://github.com/googlefonts/onest) locally under the SIL Open Font License 1.1. Its complete [notice](website/assets/onest-ofl.txt) is included with the font file. It is not a component of the compiled plug-in. The website uses the project-owned QenTerra logo and Morph Blender renders; no private design document or audio library files are included in Git or the Pages artifact. The browser DSP is an MIT-licensed implementation of the original Morph signal path and calls platform-provided browser audio codecs.

The GitHub navigation link uses the GitHub mark from [Bootstrap Icons 1.13.1](https://github.com/twbs/icons/blob/6945b7006285d444cc17ff2e22c7691719229526/icons/github.svg), with the original path geometry embedded locally. See the [Bootstrap Icons MIT notice](website/assets/bootstrap-icons-mit.txt). GitHub and the GitHub logo belong to GitHub; the mark identifies the repository link and does not imply affiliation or endorsement. The MIT notice for the icon source does not change GitHub’s trademark rights.

## Website listening comparisons

The site includes the unmodified light ES module distribution of [Hls.js 1.7.5](https://github.com/video-dev/hls.js/releases/tag/v1.7.5), licensed under Apache-2.0. See the [upstream copyright notice](website/comparisons/vendor/hls-js-license.txt), [full license](website/comparisons/vendor/apache-2-0-license.txt) and [distribution provenance](website/comparisons/vendor/source-notice.txt). Hls.js handles browser playback of Mux-delivered demonstrations; it is not part of the native Morph plug-in.

The listening comparisons use source sounds credited to **Dropgun Samples**, processed examples supplied by QenTerra, and public streaming playback authorized by the project owner. The recordings remain subject to their own rights and terms and are not licensed by Morph's MIT license. The repository and Pages artifact contain no comparison audio files. No affiliation, endorsement or copy-protection guarantee is implied.
