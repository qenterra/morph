# Signal paths

## Morph 1.0.0: render two directional files

Morph is a file processor inside a compatible VST3 or AU host. Its AU format registers as an Audio Unit generator. Its two inputs are **files**, not sidechain buses. One stereo host output carries whichever original or result you preview.

1. The loader decodes a mono or stereo file to a stereo 48 kHz working buffer. It keeps the original path for project recall.
2. The renderer makes A → B with A as primary, then B → A with B as primary. The guide is stretched or looped to the primary’s time span. Spectral processing changes the primary’s tone; its samples are not crossfaded with the guide. At 0% the decoded primary is copied.
3. The processor publishes complete results to the editor. A superseded or incomplete render cannot be dragged as though it were current.
4. Save and drag export the selected direction. Preview gain changes listening level, not the WAV sample values.

The project restores the selected files by path rather than embedding them. Moving a source requires relinking. Keep drag-exported WAVs if the host references them externally.


## Morph Instrument 1.1.0: play one reconstructed sound

The instrument loads files, not audio buses. MIDI note events reach its voice engine in real time; decoding a file, analyzing either source and preparing an export do not run as work inside the note renderer.

1. [Analysis](../src/instrument/analysis.cpp) measures the tonal partials, stereo noise bands and short attack material of each recording. Root confidence distinguishes a tonal note from an ambiguous phrase or an unpitched recording. **Original** plays the decoded signal; **Resynth** auditions the measured representation. Neither changes the source file.
2. [Hybrid synthesis](../src/instrument/hybrid.cpp) combines properties of the measured sources into one note. Seven linked or independent balances govern pitch, timbre, texture, timing, attack, dynamics and stereo blend. Aligning the source timelines is separate from deciding when a played note releases. The linked extremes select reconstructed A and B; they are not lossless bypasses.
3. The [voice engine](../src/instrument/voice-engine.cpp) responds to note-on/off, pitch bend and sustain. Each voice has its own pitch, amplitude envelope and optional morph motion. A maximum of 16 voices feeds the stereo output. The performance output level also affects the example-note WAV, unlike the preview-only gain on the original effect.
4. [Preset storage](../src/instrument/presets/) keeps decoded sources separate from how they are played. Portable patches and banks carry their source samples; changing the library entry does not change a patch already loaded in a DAW session.

The original generator (`Qm01`) and MIDI instrument (`QmI1`) have separate host identities. The latter is not an in-place replacement for the former. See the [instrument manual](instrument-manual.md) for what the controls do by ear.
