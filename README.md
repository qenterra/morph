# Morph

Morph lends the spectral character of one file to the other without mixing their waveforms. The A → B result follows A’s timing and duration; B → A follows B’s. Audition either result and drag the WAV into your session.

[Product website and browser preview](https://qenterra.com/morph/) · [Download for Apple silicon](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-arm64.pkg) · [Full corresponding source](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-source.tar.gz) · [User manual](docs/user-manual.md) · [Wiki](https://github.com/QenTerra/morph/wiki)

![Front view of the Morph enclosure, four CRT windows and physical controls](docs/assets/morph-front.png)

## Status

Version **1.0.0** is a local, file-based VST3 for macOS on Apple silicon. The regular Morph algorithm is the only signal path. There is no model download, MIDI mapping or live audio input. The installer is **unsigned and not notarized**; the plug-in has an ad-hoc signature. Check the current [release notes](https://github.com/QenTerra/morph/releases/tag/v1.0.0) before installing.

## Use Morph

1. **Load A and B.** Drop one file on each upper display, or press its load button. Preview the originals to hear what each one brings.
2. **Turn Morph.** At zero, each result is its own decoded source. More Morph borrows more of the other recording’s tone: 100% is not a swap. **Stretch** fits the other file to the first; **Loop** repeats or trims it instead.
3. **Choose a direction.** Play either lower waveform. Drag it into your DAW or use **Save WAV**. Output sets preview volume without altering either exported file.

![Angled Blender detail of the Morph hardware-inspired controls and display glass](docs/assets/morph-detail.png)

*Rendered in Blender, not a DAW session. [Explore the editable scenes and render the artwork.](artwork/readme.md)*

## Requirements

Apple silicon, macOS 12 or later (minimum deployment target), and a VST3-capable host. Each mono or stereo input can be up to 120 seconds long, sampled at 8–192 kHz. Read WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack; both directions export as stereo 48 kHz WAV. Intel, Windows and Audio Unit packages are not provided.

## Install

1. Close your DAW and open the [Mac installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-arm64.pkg).
2. Review the destination. It installs `Morph.vst3` in `/Library/Audio/Plug-Ins/VST3/` for all users. An existing plug-in at that path will be replaced; back it up first if your old sessions need its exact sound.
3. Reopen your DAW and refresh its VST3 list. Select **Morph** by **QenTerra**. See [updates and removal](docs/updates.md) if you have an older build or decide to uninstall.

## Privacy and security

Morph reads the files you select. Audio processing and WAV export happen on the Mac; no login or cloud service is required. Host projects can contain the file paths of your original recordings. See [Privacy](PRIVACY.md) for drag exports and retention.

## Development

[Build the VST3](docs/development.md) · [Signal path](docs/architecture.md) · [Tests](docs/testing.md) · [Changelog](CHANGELOG.md)

## Contact

- Product support, product help, and technical questions: [support@qenterra.com](mailto:support@qenterra.com).
- Proposals, general enquiries, and commercial matters: [contact@qenterra.com](mailto:contact@qenterra.com).
- Vulnerabilities: follow the private reporting process in [SECURITY.md](SECURITY.md).

## License

Original Morph code is [MIT-licensed](LICENSE). The compiled plug-in also contains JUCE and the VST3 SDK; the combined binary is **not MIT-only**. [Third-party notices](THIRD_PARTY_NOTICES.md) explain the applicable terms and where to get the matching buildable source.

Copyright © 2026 Nikita Melnychenko (QenTerra).
