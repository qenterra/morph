# Morph 1.1.0 for Windows x64

Morph is a VST3 MIDI instrument by Nikita Melnychenko (QenTerra).
Load it on an instrument track, load two local sounds, and play the result with MIDI.
The installed bundle is named `Morph 1.1.vst3`; keep the original `Morph.vst3` if you use it in existing projects.

An earlier instrument preview named `Morph Instrument.vst3` has the same plug-in identity.
Close your DAW and move that preview bundle outside **all** plug-in scan folders before installation.
The installer checks the standard system and current-account VST3 locations; it cannot check custom directories or other accounts. Rescan plug-ins in the DAW after installation.

## Licenses

Morph's original source code is licensed under the [MIT License](LICENSE).
The combined binary is not MIT-only: it includes [JUCE](licenses/juce-framework.txt) under [AGPLv3](licenses/agpl-3.0.txt) and JUCE's bundled [VST3 SDK](licenses/vst3-sdk.txt) under [GPLv3](licenses/gpl-3.0.txt).
VST is a trademark of Steinberg Media Technologies GmbH.

The licenses for [WavPack](licenses/wavpack.txt), [minimp3](licenses/minimp3-cc0.txt), [FLAC](licenses/flac.txt), [Ogg and Vorbis](licenses/ogg-vorbis.txt), [HarfBuzz](licenses/harfbuzz.txt), [SheenBidi](licenses/sheenbidi.txt), [JPEG](licenses/jpeg.txt), [PNG](licenses/libpng.txt), [zlib](licenses/zlib.txt) and the [NSIS installer](licenses/nsis.txt) accompany this package.

[Project source](https://github.com/qenterra/morph). A public binary distribution must include access to its matching complete corresponding source, not a source archive for an earlier release.
