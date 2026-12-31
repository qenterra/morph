# Architecture

Both plug-ins read audio files locally and decode at 48 kHz. Their outputs serve different purposes.

## Morph Instrument 1.1.0

A source is analyzed into tracked tonal components, short attack residues and stereo noise bands. The instrument prepares the source pair outside the audio callback. MIDI notes then drive voices that synthesize one hybrid using the selected [blend traits](instrument-blend.md), timing, root assignments and [note envelope](instrument-performance.md).

With all traits linked, 0% and 100% select the **reconstructions** of A and B. Neither end is a bypass to the original recording. Compare a source's **Original** and **Resynth** auditions before judging the blend: a dense chord, room tail or unvoiced phrase need not survive the analysis unchanged. No model is trained, the tool does not separate stems, and A/B do not take live sidechain inputs.

The instrument has its own VST3 instrument and AU MusicDevice identities. It accepts MIDI input; it does not turn a recording into MIDI notes for other instruments. See the [instrument source](https://github.com/QenTerra/morph/tree/main/src/instrument) and [instrument manual](https://github.com/QenTerra/morph/blob/main/docs/instrument-manual.md).

## Morph 1.0.0

The released effect takes one recording as primary, fits the other as its guide and transfers spectral character. It computes a second result with those roles reversed. Each keeps the length of its primary. At zero, that result is the decoded primary. The host plays the selected preview through stereo output; exporting uses the full rendered result before monitor gain.

Read [Inputs and timing](inputs-and-timing.md) for the directional convention. The [browser preview](browser-preview.md) uses that workflow with the browser's decoder and its own file limits.
