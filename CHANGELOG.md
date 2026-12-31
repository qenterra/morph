# Changelog

## [Unreleased]

1.1.0 source targets: macOS VST3 and AU, Windows x64 VST3, and Linux x86-64 VST3. The current public binary release remains 1.0.0.

### Added

- Morph 1.1.0 is a MIDI instrument with a separate plug-in identity: blend two recordings into one playable patch, with independent control of pitch, timbre, texture, timing, attack, dynamics and stereo blend. Keep the 1.0.0 effect available to reopen its existing sessions.
- Compare each source recording with its reconstruction, correct its root note or mark it unpitched, and edit attack, pitch and dynamics. Choose Stretch, Loop or Free to align the sources.
- Shape each note with a five-stage AHDSR envelope. Play in mono with glide or with up to 16 voices, and drive the blend from note time, velocity or MIDI note number.
- Audition presets without replacing the current sound. Save, import or drag out a single patch or a bank, including its source audio. Instrument projects embed the sources by default.
- Build a development VST3 preview for Linux x86-64, with matching source and platform verification. Separate macOS and Windows 1.1 preview installers protect the original Morph 1.0 installation and refuse a detected obsolete instrument bundle.

### Changed

- Use Morph as the name in instrument hosts and upgrade paths while retaining distinct technical identities for 1.0 and 1.1.
- Include the product icon, editable 1.1 cabinet scene and illustrated English and Russian User Guides.

### Fixed

- A host reset now stops audition playback instead of leaving sound running.
- Correctly display punctuation in status messages, preset actions and library validation errors.
- Restoring a project handles source names containing control characters.
- Confirmed WAV saves no longer replace earlier pending saves. Attempts to export onto a source recording, including through a file alias, are rejected.

## [1.0.0] - 2026-12-24

### Added

- Load two local recordings and transfer their spectral character in either direction.
- Align unequal durations with Stretch or Loop, preview each result and export it as a separate WAV.
- Install the Apple silicon VST3 with a macOS package.
- Additional 1.0.0 downloads include an Apple silicon VST3/AU selectable installer and an x64 Windows VST3 installer and ZIP. Full matching sources, license notices and checksums accompany each format. The original VST3-only package and v1.0.0 tag are retained.

[Unreleased]: https://github.com/QenTerra/morph/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/QenTerra/morph/releases/tag/v1.0.0
