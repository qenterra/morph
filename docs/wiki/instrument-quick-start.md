# Your first instrument patch

This guide is for the **Morph 1.1.0** development source. If your plug-in has four displays and two directional outputs, use the [1.0.0 guide](getting-started.md). The 1.0.0 installer does not install the MIDI instrument. Read the complete illustrated [User Guide (English)](https://github.com/QenTerra/morph/blob/main/docs/guides/morph-1-1-user-guide-en.pdf) or [Руководство на русском](https://github.com/QenTerra/morph/blob/main/docs/guides/morph-1-1-user-guide-ru.pdf) for screenshots and a reference to every control.

1. Add **Morph** (version 1.1.0) to an instrument track. Drop a recording onto **A** and another onto **B**, or choose **Load** on each display. Start with two pitched one-shots whose notes you know. Neither slot is an audio input from another track.
2. Open **Edit** beside a source. Listen to **Original**, then **Resynth**. Original is the file; Resynth is what the instrument rebuilt from it. Solo **Attack**, **Body** or **Noise** to hear individual parts.
3. Check **Root** for each source. **Auto** estimates a note when there is enough pitch evidence. If it is wrong, choose **Manual** and enter the actual note and octave of that recording. Use **Unpitched** for a hiss or hit with no meaningful note. A root is one note, not a key signature or chord detector.
4. Trigger a note from the on-screen keyboard or your DAW. With all seven traits linked and modulation set to **Manual**, sweep **Morph**. At 0% you hear reconstructed A; at 100%, reconstructed B. The middle is a hybrid, not necessarily a half-volume mix of the originals. A single loaded source is playable too.
5. For a first variation, leave **Morph** halfway, unlink **Attack** and turn it toward the source with the sharper onset. Play the same note again. [Blend controls](instrument-blend.md) explains the other six dials.

## Correct one source without changing its file

In **Edit**, use **Attack** to adjust the extracted transient level or the source fade-in. **Pitch** offsets tracked tones in semitones; **Dynamics** adjusts the gain over time in dB. A zero offset means no correction. Compare **Resynth** before and after the edit, and use **Reset lane** to undo just the selected curve. **Original** plays the unedited recording.

## Import limits

Each source can be mono or stereo WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack, at 8–192 kHz, up to 120 seconds and 256 MiB encoded. The instrument analyzes decoded audio at 48 kHz. A chord, noisy note or changing phrase may not have one reliable root. If pitched sources were recorded at different notes, assigning each its true root lets them meet on the same MIDI key.

If an earlier private preview is installed, [move only its old bundle outside your host’s scan paths first](https://github.com/QenTerra/morph/blob/main/docs/updates.md#earlier-11-development-builds). Keep Morph 1.0 and your preset library.

Next: [Performance and WAV export](instrument-performance.md) or [save the sound as a preset](instrument-presets.md).
