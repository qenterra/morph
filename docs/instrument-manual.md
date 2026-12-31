# Morph 1.1.0

Morph 1.1.0 takes two local recordings and builds **one playable result**. It is a MIDI instrument. Load it in an instrument slot, not a mixer effect slot. The 1.0.0 effect uses the same product name, but a different plug-in identifier and two directional outputs.

**Version:** 1.1.0, in development. The [public 1.0.0 download](https://github.com/QenTerra/morph/releases/tag/v1.0.0) is the original processor. For a build of this instrument see [Development](development.md#build-the-current-source).

For the illustrated, printable guide, choose [English (PDF)](guides/morph-1-1-user-guide-en.pdf) or [Russian / Русский (PDF)](guides/morph-1-1-user-guide-ru.pdf). The interface labels stay in English in both editions.

## First sound

1. In your DAW, add **Morph** (version 1.1.0) to an instrument track and route MIDI to it. Drop a sample on the upper-left display (A) and another on the upper-right (B). **Load** opens a file picker instead; **Replace** changes an occupied slot. You can play with only one input, too.
2. Start with **Morph Mod → Manual**. With the seven chain icons linked, turn **Morph** to A, the midpoint, then B while repeating the same note on the keyboard. You hear reconstructed A at one end and reconstructed B at the other. The central result is not a mix of the two recordings playing in parallel.
3. Try a pluck in A and a bass in B. Click the chain for **Attack** and turn it toward A; leave the other traits linked and move Morph toward B. Listen for the short attack against the bass body. Swap which trait you unlink to hear what each one contributes.
4. Under the result, choose **Envelope**. Drag the attack point right to soften the start. In **Gate** playback, hold a note and let go to hear Release. Click **Save** and give the patch a name to keep the result and both sources.

![Native instrument with two synthetic test sources and the editable note envelope over the result](assets/morph-instrument-envelope.webp)

*The lower display shapes the note you play; the two upper displays belong to the imported recordings.*

Inputs are mono or stereo WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack, at 8–192 kHz. Each file may be up to 120 seconds and 256 MiB encoded. Both files are read locally and analyzed at 48 kHz.

## Edit either source before blending

Click **Edit** under the relevant display. Use **Original** to hear the decoded file and **Resynth** to hear its reconstruction. Solo **Attack**, **Body** or **Noise** to isolate a measured component. A short or purely tonal sample may have little content in some layers.

| Source shaping | Change |
| --- | --- |
| **Pitch** | Drag a point to change the pitch correction in semitones over time. An offset of zero keeps the measured pitch. |
| **Dynamics** | Add or subtract gain at points in the recording. Zero means no correction, not silence. |
| **Attack** | Adjust the extracted attack level or use Fade-in to soften the onset. |

Use the fields below a curve to set the selected point precisely or **Reset lane** to undo changes to that lane. These edits affect the source’s resynthesis and the hybrid patch. **Original** stays unchanged and no edits are written back to the recording.

## Pitch

Open **Root** beside a source or use **Root note** in its editor:

1. Leave **Auto** selected for a pitched one-shot. If the detector is confident, the editor shows the detected note. A missing pitch trace means no trustworthy estimate was available.
2. If you know the original note, choose **Manual**, then set its note name and octave. For a bass recorded on C3, set C3: playing C3 should reproduce the reference pitch, while playing another key transposes the pitched components. If both sources are correctly tagged, playing one key maps them to a common note.
3. Choose **Unpitched** for a noise hit or other sound without a useful root. A root is one note, not a key signature. A chord or changing phrase can have no reliable single root; this is not chord recognition.

![Source editor showing an automatically detected C4 root, Original and Resynth auditions, and the pitch correction lane](assets/morph-instrument-source-root.webp)

## Timing and playing are separate

| Source alignment | What it changes |
|---|---|
| Stretch | Maps both source timelines into the blended duration. |
| Loop | Uses repeating source events where a shorter input runs out. The residual read head is corrected at its own source boundary without resetting the other source. |
| Free | Uses the recordings' own clocks. A shorter source can end before the other. |

**Playback** controls the life of each MIDI note independently of those source clocks:

| Playback | When you release the key |
| --- | --- |
| **Gate** | The envelope releases from its current level; a short source can finish first. |
| **One-shot** | The source plays out after note-off. Use it for hits that should not be cut short. |
| **Sustain loop** | The selected Start–End region repeats while you sustain the note. |

### Envelope and performance

Select **Envelope** underneath the central result screen to edit the amplitude envelope. Move its handles to set Attack (rise), Hold (time at peak), Decay (fall), Sustain (held **level**, not a duration) and Release (fade after note-off in Gate mode). **Wave** returns to the waveform without resetting the envelope. Source Dynamics and this envelope act at different stages: one edits the source recording’s measured shape, the other articulates each played note.

Choose **Poly** for chords (up to 16 voices) or **Mono** for a single voice with optional Glide. Pitch Bend sets the response to the MIDI bend wheel; **Velocity → Level** controls how much a harder strike increases the level. The sustain pedal holds eligible notes after key-up. Use the keyboard’s octave arrows to change the visible range.

## Control a hybrid

The large **Morph** knob beside the result sets the A/B blend. Each of the seven smaller controls follows it while its chain icon is linked. Click the chain to set a trait independently. Drag up or down (Shift for fine adjustment), double-click to return an independent dial to 50%, or reconnect the chain to follow Morph again.

| Section | Control | Listen for |
| --- | --- | --- |
| Tone | Pitch | Which source supplies the pitch movement. Root assignments affect what you hear. |
| Tone | Timbre | How energy is distributed among the tonal components. |
| Tone | Texture | The noisy or grainy part of the sound, distinct from the tonal body. |
| Articulation | Timing | How the source events unfold within the note. |
| Articulation | Attack | Which source supplies the onset character. |
| Articulation | Dynamics | Which source’s changes in loudness shape the body of the note. |
| Stereo | Blend | How the sources contribute to the stereo image. It is not a pan or output-gain control. |

In **Morph Mod**, leave **Manual** on for a fixed knob setting. **Time** sweeps the blend over a played note, **Velocity** responds to how hard you play and **Note** responds to the key you play. Set the range and curvature for the selected mode. Velocity-to-volume in Performance is independent of velocity-to-morph.

The endpoints use reconstructed sounds, not dry copies. A dense chord or a room tail may not survive reconstruction intact; compare **Original** and **Resynth** to hear what the analysis captures before changing the blend.

## Output, exports and recall

**Output** controls the instrument, its example note and that note's WAV export. The default is −9 dB. **Poly Headroom** reserves gain for newly triggered notes in a chord; it does not turn down notes already ringing or apply a limiter. Watch Peak/OVER and lower Output if polyphonic passages exceed 0 dBFS.

**Export WAV** writes the example note at 48 kHz stereo. In-range audio is 24-bit PCM; over-range output uses floating-point WAV to preserve peaks. To record a melody or chord progression, bounce the MIDI track in your DAW instead. The export destination must not be a source file. If the save queue is full, wait for an export to finish and retry the filename named in the message.

## Presets

### Find and audition a patch

Click the preset name in the header. Search names, authors or tags, choose Factory, User, Favorites or Recent, or narrow the list by bank, type and tag. **Init** is an empty instrument, not a demonstration sound.

Select a row to inspect it without replacing your current patch. Preview **A**, **B** or the hybrid **C**; then choose **Load preset** or press Enter. Leaving the browser stops its preview. At compact sizes, **Details** opens the selected patch’s metadata and previews.

![Preset browser with synthetic fixture entries, bank and type filters, and independent A, B and C preview controls](assets/morph-instrument-preset-browser.webp)

*Example library for this guide; the entries shown are not a bundled factory bank.*

### Save and revise

- **Save** updates an existing User patch. **Save as…** creates a separate patch. Enter its name, author, type, bank, tags and optional notes. Saving a Factory sound makes a User copy.
- An asterisk by the patch name means unsaved edits. When prompted, **Save** keeps them, **Discard** switches without saving and **Cancel** stays where you are.
- In the actions menu, use **Duplicate** for a variation, **Edit details / Rename** for metadata, or **Revert to saved** to reload a saved library revision. **Move to trash** is recoverable for User sounds; it does not delete the sound from a saved DAW project.
- If an entry is unavailable and a valid earlier revision exists, **Restore previous revision** repairs the library entry without changing your active sound. **Refresh library index** can recover a checked catalog copy when one exists; it does not guess membership from loose old revisions.

### Import and export

1. Drag a sound from the browser to a folder that accepts file drops, or export it from the actions menu. The resulting `.morphpreset` carries the decoded 48 kHz stereo samples for the loaded sources plus settings, source curves, preview note, velocity, gate and metadata. No original file paths or separate audio downloads are needed.
2. For a set, select several entries or export the filtered list as a `.morphbank`. Share samples only if you have permission to redistribute them.
3. On the other machine, drop the patch or bank into the browser or choose **Import**. Identical imports are skipped; for a different revision with the same identity, choose **Keep both** or **Replace**.

## Project recall and portability

A project saved immediately after replacing or clearing a source captures that change, even while the instrument is still analyzing the new sound. If a replacement cannot be read, the project keeps its local relink path and the other source. Reopen after restoring the file, or choose another file to relink. Portable presets do not contain these paths.

The actions menu option **Embed source audio in DAW project** defaults to on. With this enabled, saved host state includes the current loaded audio and unsaved sound edits. It can be restored without the original source files or the library preset, even on another machine with a compatible instrument version. Turning it off uses an immutable local project audio cache plus the current settings; this is smaller but cannot be moved on its own. If the cache is missing or damaged, compact recalls cannot reconstruct that audio. For portable sessions or archives, leave the option enabled; exporting a portable preset or audio render is another useful backup. Existing sessions using the older file-path state remain readable, but still need their referenced files when relinking.

Changing, renaming or deleting a library preset does not silently change the sound already loaded in an instrument or saved in a project. Analysis and note-preview rendering use a background worker; a validated preset publishes as a complete replacement, not one source at a time. An offline bounce following host recall waits for source analysis. No model is trained and neither source leaves the computer.

## About Morph

Click the Morph logo at the top left to see the creator, project website, version and license over the dimmed instrument. Press Escape, click the close icon, or click outside the information to return. Editing and audition controls below the overlay do not respond until it closes. The website link opens in your browser. The MIT license covers the original Morph code; see [third-party notices](../THIRD_PARTY_NOTICES.md) for the licensing of built plug-ins.

## Offline tail length

One Shot plays to the end of the source even after note-off. Morph reports a fixed, finite maximum tail of 120.003 seconds so hosts that cache this value before loading a preset do not cut off longer sounds. This does not lengthen individual notes. If your DAW appends the full tail as silence during a bounce, set the export range manually or trim the silence.
