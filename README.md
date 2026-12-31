<p align="center">
  <img src="docs/images/morph-icon.png" width="128" height="128" alt="Morph plug-in icon">
</p>

# Morph

<p align="center">Turn two local recordings into a sound of your own.</p>

<p align="center">
  <strong><a href="https://github.com/QenTerra/morph/releases/tag/v1.0.0">Download Morph 1.0.0</a></strong>
  &nbsp; | &nbsp; <a href="https://qenterra.com/morph/">Try it in your browser</a>
  &nbsp; | &nbsp; <a href="docs/readme.md">Documentation</a>
  &nbsp; | &nbsp; <a href="https://github.com/QenTerra/morph/wiki">Wiki</a>
</p>

## Status

| | What you get | Where to start |
| --- | --- | --- |
| **Morph 1.1.0** (in development) | One hybrid patch you can play over MIDI, edit and save with its samples. | [Instrument manual](docs/instrument-manual.md) or [build from source](docs/development.md#build-the-current-source) |
| **Morph 1.0.0** (current download) | Two directional WAVs: one following A’s timing and the other following B’s. | [Effect manual](docs/user-manual.md) or [installation](#install) |

Both versions use the name **Morph**, but the 1.1.0 MIDI instrument has a different plug-in identity from the 1.0.0 effect. Use the instrument track for new patches; keep the original effect available to reopen older sessions. The build uses versioned bundle filenames so it can coexist with the old effect. The public installers and the browser preview offer the original two-result workflow.

## Morph 1.1.0

![Morph 1.1.0 showing a pluck and a bass feeding one playable result, with its amplitude envelope open](docs/assets/morph-instrument-envelope.webp)

*Native 1.1.0 development interface with two synthetic test sounds, not a factory preset.*

Load a pluck into A and a sustained chord into B. Play a note and turn **Morph** to hear the rebuilt sound change between them. To keep the pluck’s attack while borrowing the chord’s texture, unlink **Attack** and **Texture**, turn one toward A and the other toward B. The remaining traits still follow the main knob.

- **Shape the blend.** Control Pitch, Timbre, Texture, Timing, Attack, Dynamics and Stereo Blend separately. Compare the original with its reconstruction in either source editor before blending.
- **Play the patch.** Use the on-screen keyboard or send MIDI notes from your host. Set the note envelope on the result display; use elapsed time, velocity or MIDI note number to move the morph. Choose mono with glide or polyphony up to 16 voices.
- **Keep the sound.** A portable preset stores the source audio and settings together. Audition patches in the browser without replacing the current one. Export a bank to move several patches, or render one example note as a WAV.

Morph analyzes files locally; MIDI plays the resulting instrument in real time. Its sources are recordings you load, not live audio sends. No model download or cloud account is required.

## Morph 1.0.0

![Blender front render of Morph 1.0.0 with two source screens above two result screens](docs/assets/morph-front.png)

*The released Morph 1.0.0 interface, rendered in [Blender](artwork/readme.md).*

Load A and B, choose **Stretch** or **Loop**, then audition either lower screen. A → B borrows B’s spectral character but keeps A’s duration; B → A does the reverse. At zero Morph each export is its own decoded source. Drag the chosen WAV into your session or use **Save WAV**.

## Requirements

These are the available **1.0.0** downloads:

| Platform | Architecture | Formats |
| --- | --- | --- |
| macOS 12 or later | Apple silicon (arm64) | VST3, AU generator |
| Windows | x64 | VST3 |

For **Morph 1.1.0**, VST3 on Linux is planned alongside the existing macOS VST3/AU and Windows VST3 targets. There is no public Linux installer in 1.0.0. See the [build guide](docs/development.md#build-the-current-source) for the development source and the [Linux preview packaging guide](packaging/linux/readme.md) for the x86-64 target.

Select a host that supports your format. Native inputs can be mono or stereo WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack, up to 120 seconds each. The native tools work with stereo 48 kHz audio internally.

## Install

1. Close your DAW. Download the [macOS PKG](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) or [Windows x64 installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe); there is also a [Windows portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip).
2. Follow the [installation and verification guide](docs/updates.md). Both installers are unsigned; the macOS package is not notarized and its plug-in bundles are ad-hoc signed.
3. Rescan the installed format in your DAW and look for **Morph** by **QenTerra**. The 1.1.0 MIDI instrument is a separate development target and is not included in those installers.

## Privacy and security

No audio is uploaded by either plug-in. The original effect saves source paths; the instrument embeds its source audio in DAW state by default. A portable instrument preset contains shareable audio, not just knob settings. See [Privacy](PRIVACY.md) before sharing projects or presets.

## Development

- [Build the effect and instrument](docs/development.md)
- [Follow the signal paths](docs/architecture.md)
- [Run tests and validate a host build](docs/testing.md)
- [Read the changelog](CHANGELOG.md) or find [matching source for a released binary](docs/releasing.md#corresponding-source)

## Contact

- Product support, product help, and technical questions: [support@qenterra.com](mailto:support@qenterra.com).
- Proposals, general enquiries, and commercial matters: [contact@qenterra.com](mailto:contact@qenterra.com).
- Vulnerabilities: follow the private reporting process in [SECURITY.md](SECURITY.md).

## License

Original Morph code is [MIT-licensed](LICENSE). The compiled plug-in also contains JUCE and the VST3 SDK; the combined binary is **not MIT-only**. [Third-party notices](THIRD_PARTY_NOTICES.md) explain the applicable terms and where to get the matching buildable source.

Copyright © 2026 Nikita Melnychenko (QenTerra).
