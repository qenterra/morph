<p align="center">
  <img src="docs/images/morph-icon.png" width="128" height="128" alt="Morph plug-in icon">
</p>

# Morph

<p align="center">A free audio plug-in for creating new sounds from two samples.</p>

<p align="center">
  <a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/license-MIT-f2f2f2"></a>
  <img alt="macOS, Windows or Linux" src="https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-f2f2f2">
  <img alt="C++ / JUCE" src="https://img.shields.io/badge/C%2B%2B-JUCE-f2f2f2">
  <img alt="Version 1.0.0" src="https://img.shields.io/badge/version-1.0.0-f2f2f2">
</p>

<p align="center">
  <strong><a href="https://github.com/QenTerra/morph/releases/tag/v1.0.0">Download Morph 1.0.0</a></strong>
  &nbsp; | &nbsp; <a href="https://qenterra.com/morph/">Try 1.0 in your browser</a>
  &nbsp; | &nbsp; <a href="https://github.com/QenTerra/morph/wiki">Wiki</a>
</p>

## Status

Morph is a free, local audio plug-in by QenTerra. It started as a two-way spectral sample processor; the new version is a MIDI instrument built around one playable hybrid sound.

> [!IMPORTANT]
> **Morph 1.0.0 is the current public release.** Morph 1.1.0 is on the main branch and has not been released as a public binary. The new product renders and User Guides describe the 1.1.0 instrument. The downloads and browser preview still use the 1.0.0 workflow.

## Interface

![Blender render of Morph 1.1.0, with two source displays, one result display, linked blend controls and a piano keyboard](docs/assets/morph-1-1-hero.webp)

*The 1.1.0 interface, rendered in Blender with synthetic demonstration sounds.*

[See the original 1.0.0 interface](docs/assets/morph-front.png)

## Features

### Morph 1.1.0

Morph analyzes two recordings and resynthesizes their characteristics into a single instrument. Load a pluck and a bass, for example. Use the main Morph control to move between them, or combine the pluck's attack with the bass's tone. Play the result on a MIDI keyboard without adding the two original recordings together.

- **Seven blend controls:** pitch, timbre, texture, timing, attack, dynamics and stereo blend. Link them to the main Morph dial or set each independently.
- **Source shaping:** compare the original recording with its reconstruction, correct the root note, edit pitch and dynamics, and adjust attacks.
- **Performance:** play up to 16 voices or use mono with glide; shape the amplitude envelope (AHDSR) and modulate the morph over note time, velocity or MIDI note number.
- **Portable presets:** save both sounds and their settings, audition them in the preset browser, and share patches or banks. Render a single note to WAV or bounce a MIDI performance in your DAW.

![Close-up Blender render of the editable amplitude envelope over the result display and physical Morph controls](docs/assets/morph-1-1-envelope.webp)

Everything runs locally. File analysis prepares the sound model; MIDI notes are synthesized in real time. There is no model download, cloud account or live audio-send input. See the [interface screenshots and control reference](docs/instrument-manual.md) or start with the [illustrated User Guide](docs/guides/readme.md).

### Morph 1.0.0

The released effect lets you borrow spectral character in either direction and export two separate WAVs. It has Stretch and Loop alignment, built-in playback and drag-to-DAW export.

[Read the 1.0.0 manual](docs/user-manual.md) | [Try 1.0 in your browser](https://qenterra.com/morph/)

Both versions appear as **Morph** in the host, with distinct plug-in identities and bundle filenames. Keep the 1.0.0 effect installed for sessions that use it; installing the instrument does not convert an old project.

## Requirements

| Platform | Architecture | 1.0.0 download | 1.1.0 source target |
| --- | --- | --- | --- |
| macOS 12 or later | Apple silicon (arm64) | VST3, AU generator | VST3, AU Music Device |
| Windows | x64 | VST3 | VST3 instrument |
| Linux | x86-64 | Not available | VST3 instrument |

Use a host that supports the appropriate format and plug-in category. The Linux 1.1.0 build has been verified on Ubuntu 24.04 x86-64; see the [Linux development guide](docs/development.md#linux-110-development-target) for requirements and compatibility details.

Native Morph inputs may be mono or stereo WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack, up to 120 seconds per file. The native audio pipeline operates at 48 kHz internally.

## Install

1. Close your DAW. From the [1.0.0 release](https://github.com/QenTerra/morph/releases/tag/v1.0.0), download the [macOS PKG](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) or [Windows x64 installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe). A [Windows portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip) is also available.
2. Follow the [installation and verification guide](docs/updates.md). Both installers are unsigned; the macOS package is not notarized and its plug-in bundles are ad-hoc signed.
3. Rescan the installed format in your DAW and look for **Morph** by **QenTerra**.

To try the 1.1.0 instrument from source instead, see the [build guide](docs/development.md#build-the-current-source).

## Documentation

Read the [documentation index](docs/readme.md) or the illustrated 1.1.0 User Guide in [English (PDF)](docs/guides/morph-1-1-user-guide-en.pdf) or [Русский (PDF)](docs/guides/morph-1-1-user-guide-ru.pdf). The [Wiki](https://github.com/QenTerra/morph/wiki) has task-based guides.

| For musicians | For developers |
| --- | --- |
| [User Guide: English / Русский](docs/guides/readme.md) | [Build from source](docs/development.md) |
| [First MIDI patch](docs/instrument-manual.md#first-sound) | [Signal paths and architecture](docs/architecture.md) |
| [Preset library and sharing](docs/instrument-manual.md#presets) | [Testing and host validation](docs/testing.md) |
| [Installing and updating](docs/updates.md) | [Release process and corresponding sources](docs/releasing.md) |
| [Troubleshooting](docs/troubleshooting.md) | [Changelog](CHANGELOG.md) |

## Privacy and security

Neither plug-in uploads audio. The 1.0.0 effect saves source paths; the instrument embeds its source audio in DAW state by default. A portable instrument preset includes shareable recordings, not just settings. Read [Privacy](PRIVACY.md) and [Terms of Use](TERMS_OF_USE.md) before sharing projects or presets.

## Contact

- Product support, product help, and technical questions: [support@qenterra.com](mailto:support@qenterra.com).
- Proposals, general enquiries, and commercial matters: [contact@qenterra.com](mailto:contact@qenterra.com).
- Vulnerabilities: follow the private reporting process in [SECURITY.md](SECURITY.md).

## License

Original Morph code is [MIT-licensed](LICENSE). The compiled plug-in also contains JUCE and the VST3 SDK; the combined binary is **not MIT-only**. [Third-party notices](THIRD_PARTY_NOTICES.md) explain the applicable terms and where to get the matching buildable source.

Copyright © 2026 Nikita Melnychenko (QenTerra).
