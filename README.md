# Morph

Morph lends the spectral character of one file to the other without mixing their waveforms. The A → B result follows A’s timing and duration; B → A follows B’s. Audition either result and drag the WAV into your session.

[Product website and browser preview](https://qenterra.com/morph/) · [Download for macOS](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) · [Download for Windows](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe) · [Corresponding sources](docs/releasing.md#corresponding-source) · [User manual](docs/user-manual.md) · [Wiki](https://github.com/QenTerra/morph/wiki)

![Front view of the Morph enclosure, four CRT windows and physical controls](docs/assets/morph-front.png)

## Status

Version **1.0.0** is a local, file-based plug-in available as VST3 and Audio Unit (AU) on macOS and VST3 on Windows. The regular Morph algorithm is the only signal path. There is no model download, MIDI mapping or live audio input. Both installers are unsigned; the macOS package is not notarized and its plug-in bundles are ad-hoc signed. Check the [release notes](https://github.com/QenTerra/morph/releases/tag/v1.0.0) before installing.

### Morph Instrument 1.1.0 (in development)

This branch also builds **Morph Instrument**, a MIDI instrument with a separate plug-in ID. Load two recordings, blend their sound into one playable patch and save it with its sources. Existing sessions continue to use the original Morph effect. The downloads above are still version 1.0.0.

Read the [instrument manual](docs/instrument-manual.md) for MIDI, source editing and portable presets. After the usual CMake configuration, build `MorphInstrument_VST3` or, on macOS, `MorphInstrument_AU`. The binaries are written under `src/instrument/MorphInstrument_artefacts/` in your build directory; nothing is installed automatically.

## Use Morph

1. **Load A and B.** Drop one file on each upper display, or press its load button. Preview the originals to hear what each one brings.
2. **Turn Morph.** At zero, each result is its own decoded source. More Morph borrows more of the other recording’s tone: 100% is not a swap. **Stretch** fits the other file to the first; **Loop** repeats or trims it instead.
3. **Choose a direction.** Play either lower waveform. Drag it into your DAW or use **Save WAV**. Output sets preview volume without altering either exported file.

![Angled Blender detail of the Morph hardware-inspired controls and display glass](docs/assets/morph-detail.png)

*Rendered in Blender, not a DAW session. [Explore the editable scenes and render the artwork.](artwork/readme.md)*

## Requirements

| Platform | Architecture | Formats |
| --- | --- | --- |
| macOS 12 or later | Apple silicon (arm64) | VST3, AU generator |
| Windows | x64 | VST3 |

Use a host supporting the selected format. Intel Mac and Windows ARM builds are not provided. Each mono or stereo input can be up to 120 seconds long, sampled at 8–192 kHz. Read WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack; both directions export as stereo 48 kHz WAV.

## Install

1. Close your DAW. Back up any existing Morph build if a session depends on its exact sound.
2. On macOS, open the [PKG installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) and choose VST3, AU or both. On Windows, run the [x64 installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe) or use the [portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip) for manual installation.
3. Reopen your DAW and rescan the selected plug-in format. Select **Morph** by **QenTerra**. See [installation, updates and removal](docs/updates.md) for precise file paths and verification.

## Privacy and security

Morph reads the files you select. Audio processing and WAV export happen on your computer; no login or cloud service is required. Host projects can contain the file paths of your original recordings. See [Privacy](PRIVACY.md) for drag exports and retention.

## Development

[Build Morph](docs/development.md) · [Signal path](docs/architecture.md) · [Tests](docs/testing.md) · [Changelog](CHANGELOG.md)

## Contact

- Product support, product help, and technical questions: [support@qenterra.com](mailto:support@qenterra.com).
- Proposals, general enquiries, and commercial matters: [contact@qenterra.com](mailto:contact@qenterra.com).
- Vulnerabilities: follow the private reporting process in [SECURITY.md](SECURITY.md).

## License

Original Morph code is [MIT-licensed](LICENSE). The compiled plug-in also contains JUCE and the VST3 SDK; the combined binary is **not MIT-only**. [Third-party notices](THIRD_PARTY_NOTICES.md) explain the applicable terms and where to get the matching buildable source.

Copyright © 2026 Nikita Melnychenko (QenTerra).
