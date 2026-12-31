# Morph 1.1.0 for Linux x86-64

Morph is a VST3 MIDI instrument by QenTerra. Load two sounds, blend their characteristics, and play the result from a MIDI track.

## Install

1. Close your DAW. Extract the archive and keep the **whole** `Morph 1.1.vst3` folder, not just its shared library.
2. Place the bundle in `~/.vst3/` for the current user, or in your host's configured VST3 directory. If you already have this instrument, move the previous copy outside all scan directories first. Do the same for any earlier preview named `Morph Instrument.vst3`; it registers the same instrument ID. Keep the original `Morph.vst3` effect if you use it.
3. Rescan VST3 plug-ins in the DAW. Add **Morph** as an instrument on a MIDI track. Import source A and source B, then play a note.

To uninstall, remove only `Morph 1.1.vst3`. Your presets and DAW projects are separate. No installer process, system-wide package or root permissions are required for per-user installation.

## Compatibility

This is an x86-64 ELF VST3; it is not an ARM, LV2 or CLAP build. Use a 64-bit Linux VST3 host with a working X11 or XWayland display. See `build-info.json` for the build system, actually required versioned glibc/libstdc++ symbols and linked libraries. Meeting those symbol versions alone does not guarantee a particular distro, display stack or DAW will work.

## Source and notices

The matching source and pinned JUCE/WavPack dependency archives accompany the binary in the build artifact. The original source is [MIT-licensed](LICENSE); that does not make the combined VST3 binary MIT-only. The accompanying `licenses/` directory contains the upstream notices, including JUCE’s AGPLv3 and the bundled Steinberg VST3 SDK’s GPLv3. VST is a trademark of Steinberg Media Technologies GmbH.
