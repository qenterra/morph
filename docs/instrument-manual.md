# Morph Instrument

Morph Instrument takes two local recordings and builds **one playable result**. It is a MIDI instrument. Load it in an instrument slot, not the mixer effect slot occupied by the original Morph. The existing effect uses a different plug-in identifier and retains its two directional outputs.

## First sound

1. Drop a sample on each upper display or use **Load**. A single loaded source can also be played. A failed import will not keep playing an old pair.
2. Click **Edit** beside a source. Compare **Original** (the decoded recording) with **Resynth** (the instrument's model of that recording). You can inspect the measured attack, tonal body and noise separately. A very short one-shot may have little or nothing in some layers.
3. Play the bottom keyboard, an external MIDI keyboard, or a note in your DAW. Turn **Morph** toward A or B. With the seven traits linked, the edges select the respective reconstructed source, not a bypass to the input file.
4. Choose **Envelope** beneath the result, then drag the points of the envelope on the lower result display. Set a note, velocity and gate length for the preview and WAV export. The preview is one example note, not a recording of your DAW's MIDI performance. WAV export waits for pending bounded audio through the note tail rather than stopping immediately at the gate length. Render the instrument track in the host to capture an entire performance.

**Example:** For a cello and a lead, start at 50%, then unlink **Attack** toward the cello and **Texture** toward the lead. Compare the changes at matching monitoring levels. For a vocal and choir, audition each reconstruction before judging whether a defect is in the source analysis or the blend.

Inputs are mono or stereo WAV, AIFF, FLAC, MP3, Ogg Vorbis or WavPack, at 8–192 kHz. Each file may be up to 120 seconds and 256 MiB encoded. Both files are read locally and analyzed at 48 kHz.

## Edit either source before blending

In the source **Edit** panel, the imported contour is a measurement, not a generic decorative curve. Change **Attack** to change the extracted transient level or the source fade-in. **Pitch** offsets tracked tonal components in semitones across the recording; **Dynamics** adjusts the gain over time in dB. The two middle panels are correction curves: zero means leave the recording as analyzed, not silence. The result and the source’s own Resynth audition use the edited model. Original always plays the unchanged file. No edits are written back to it. Missing fundamental information is shown as missing, not filled with a plausible-looking graph.

## Pitch

**Auto** estimates a root only when the evidence is sufficiently strong. Click **Root** beside the input to change its assignment. **Manual** identifies which original note the sample represents (pitch class plus octave); it does not force the resulting sound to that pitch for every MIDI note. **Unpitched** keeps the original unpitched spectral content rather than inventing a fundamental. Noise, chords and changing phrases can have no trustworthy single root. The root is a note, not a key signature. Two correctly tagged notes an octave apart may play at the *same* pitch when assigned to one keyboard key; use the same manual root on both to hear their original interval move through the blend. The pitch-family scaffold for recordings without a shared reliable fundamental matches compatible partials after root alignment instead of sliding between unrelated chord tones. Selecting the correct root still matters: the instrument does not identify a key or guarantee consonance between arbitrary chords. Within a reliably identified monophonic pitch family, Timbre can transfer measured harmonic energy onto the carrier selected by Pitch without introducing the donor note frequencies. With locally ambiguous or polyphonic material, the engine falls back conservatively instead of forcing a single harmonic ladder. This is a bounded enhancement, not general multi-pitch or chord-key reconstruction.

## Timing and playing are separate

| Source alignment | What it changes |
|---|---|
| Stretch | Maps both source timelines into the blended duration. |
| Loop | Uses repeating source events where a shorter input runs out. The residual read head is corrected at its own source boundary without resetting the other source. |
| Free | Uses the recordings' own clocks. A shorter source can end before the other. |

**Gate**, **One-shot** and **Sustain Loop** govern the life of each played note, not the alignment of the two recordings. Gate releases at note-off, subject to the source ending. One-shot plays out; Sustain Loop repeats the specified region while the note is sustained. The envelope shapes the model after its original dynamics: Attack, Hold, Decay, Sustain (a level) and Release, with release starting at the current gain. Play up to 16 notes; repeated notes and sustain pedal obey MIDI. Choose Mono/Poly on the front panel. Glide applies only to Mono; Poly notes use their own pitch without inheriting the last monophonic note or its glide. Set pitch-bend range and velocity-to-volume in the Performance controls above the keyboard. For very short source events, articulation and attack remain distinct from the pitch trajectory and source timing. Stretch can keep both sources on a common duration without obliging a pluck-like decay to become a long, sustained tone. When Morph Motion uses Time and Timing follows Morph, the voice plans its duration from the longest source span reachable within the chosen sweep range (not the length of the motion knob itself). Time-aligned source cursors advance monotonically; changing Timing does not wind a completed attack backward. Gate and note-off still determine when a held note releases.

## Control a hybrid

Below the result, the seven physical dials form one horizontal bank. **Tone** groups Pitch, Timbre and Texture. **Articulation** groups Timing, Attack and Dynamics. The last dial, **Blend** in the **Stereo Blend** section, sets the stereo balance between the sources, not the output level. Above the bank, turn **Morph** to the left of the central result CRT for the overall A/B balance. On its right, use **Align** to set the source timing, then set **Output** and watch the peak meter beneath it. The **Morph Mod**, **Playback** and **Performance** sections sit just above the keyboard. Digital choices highlight the active setting in colour. All seven traits follow the same A↔B balance while connected to Morph. Each trait has a chain icon: a closed lavender chain follows Morph; click it to switch to the neutral broken-chain state and adjust that dial independently. Click again to restore the link. Drag an unlinked dial up or down (Shift for precision), or double-click to return to 50%. A broken chain indicates that changing the main control no longer changes that trait. **Manual**, elapsed note **Time**, strike **Velocity** and MIDI **Note** can drive the balance; set limits and curvature. Velocity-to-volume is independent from velocity-to-morph. If a pair has no meaningful stereo differences, do not expect turning Stereo to create an artificial panorama.

The result is reconstructed locally from tracked partials, short measured attack residues and stereo noise bands. That representation does not preserve every phoneme, room tail or dense chord sample-for-sample. Morph is not an edit of the original files, a lossless sampler, a source separator or a clone of another synthesizer. **Original** remains the reference for how much a source changes under reconstruction.

## Output, exports and recall

The Output control affects the instrument, its example note and that note's WAV export. Its default is −9 dB. **Performance → Poly Headroom** is on by default. A lone note keeps its normal level. Notes beginning on the same MIDI sample share one gain budget: a 16-note chord starts every voice 12.04 dB lower. New notes layered on sustained or releasing voices get a smaller starting gain; existing voices keep their level when others start or stop. Switching the option affects newly triggered notes. This is not a compressor or limiter. Peak and OVER show actual output; notes add in the host's floating-point mix. If dense chords exceed 0 dBFS, lower Output. No hidden compressor is applied. WAV output is 48 kHz stereo; ordinary in-range performances are 24-bit PCM. Over-range performances use floating-point WAV to preserve peaks; lower the level before conversion to integer PCM. Residual-layer energy is measured at the source support actually being read, including transposed and looping grains, rather than amplified against an unrelated quiet frame. This corrects the normalization mismatch without adding a master limiter. It does not imply that dense polyphony can never exceed 0 dBFS.

## Presets

Click the preset name in the header to browse. **Init** is an empty instrument, not a demonstration sound. Choose All, Factory, User, Favorites or Recent, filter by type and tags, or search for a name/author. Selecting a row is not the same as loading it. Preview **A**, **B**, or the result **C** from the selection without replacing the active instrument. Click **Load**, or use Enter to load after confirming any unsaved changes. Closing the browser stops its preview. At compact sizes, **Details** opens the selected patch's metadata and source previews.

**Save** updates an existing User preset; **Save as…** creates a new identity. Enter the name, author, type, bank, tags and optional notes. Saving a Factory sound creates a User copy. An asterisk in the header identifies unsaved edits; when prompted, Save retains them, Discard switches without saving, and Cancel restores the current workflow. The actions menu also provides Duplicate, Edit details / Rename, Revert to saved, Init sound, and Move to trash for User sounds. Trash is recoverable storage, not a permanent-delete command. An unreadable library revision is identified as unavailable without hiding other sounds. When a previous working revision is retained, use Restore previous revision from its actions menu; this repairs the library entry without changing your active instrument. Refresh library index can recover a checked committed catalog copy, if present. It will not guess deleted membership from older loose revisions or silently discard a damaged catalog. Reverting uses the selected library revision; it does not revert other DAW plugins or project settings.

Portable **.morphpreset** files include both available sources, exact decoded stereo PCM at the internal 48 kHz rate, settings, source curves, preview note/velocity/gate and preset metadata. They are self-contained; they do not depend on original audio file paths, and they do not include the original encoded file containers or render C as a substitute for synthesis. Export a patch from the actions menu or drag it from the browser to a location accepting native file drops. Several selected rows, or the entire filtered list, can be exported as a **.morphbank**. Drop a preset or bank into the browser or select Import. An identical imported file is ignored; a different revision with the same identity prompts for Keep both or Replace. Use only material you are entitled to distribute.

## Project recall and portability

A project saved immediately after replacing or clearing a source captures that change, even while the instrument is still analyzing the new sound. If a replacement cannot be read, the project keeps its local relink path and the other source. Reopen after restoring the file, or choose another file to relink. Portable presets do not contain these paths.

The actions menu option **Embed source audio in DAW project** defaults to on. With this enabled, saved host state includes the current loaded audio and unsaved sound edits. It can be restored without the original source files or the library preset, even on another machine with a compatible instrument version. Turning it off uses an immutable local project audio cache plus the current settings; this is smaller but cannot be moved on its own. If the cache is missing or damaged, compact recalls cannot reconstruct that audio. For portable sessions or archives, leave the option enabled; exporting a portable preset or audio render is another useful backup. Existing sessions using the older file-path state remain readable, but still need their referenced files when relinking.

Changing, renaming or deleting a library preset does not silently change the sound already loaded in an instrument or saved in a project. Analysis and note-preview rendering use a background worker; a validated preset publishes as a complete replacement, not one source at a time. An offline bounce following host recall waits for source analysis. No model is trained and neither source leaves the computer.

## License

The MIT license covers the original Morph source. Built plug-ins also contain dependencies with their own license terms; see [third-party notices](../THIRD_PARTY_NOTICES.md).

## About Morph

Click the Morph logo at the top left to see the creator, project website, version and license over the dimmed instrument. Press Escape, click the close icon, or click outside the information to return. Editing and audition controls below the overlay do not respond until it closes. The website link opens in your browser.

## Offline tail length

One Shot plays to the end of the source even after note-off. Morph reports a fixed, finite maximum tail of 120.003 seconds so hosts that cache this value before loading a preset do not cut off longer sounds. This does not lengthen individual notes. If your DAW appends the full tail as silence during a bounce, set the export range manually or trim the silence.
