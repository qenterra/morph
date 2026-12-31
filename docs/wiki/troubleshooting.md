# Troubleshooting

## Morph Instrument 1.1.0

| Symptom | Check |
| --- | --- |
| My DAW shows two lower waveform displays instead of a keyboard | You opened **Morph 1.0.0**, not **Morph Instrument**. The 1.0.0 installers do not contain the instrument. A build of the instrument appears separately in the host’s instrument list. |
| No sound from MIDI | Load at least one source, wait for analysis, and try the on-screen keyboard. If that works, check the DAW instrument track, incoming MIDI and its monitor settings. |
| The pitch is wrong; the ends do not sound like the files | Compare each source’s **Original** and **Resynth**. Check **Root** in both slots and compare with all traits linked, **Morph Mod** set to **Manual**, at the same MIDI note. Chords and noise may not have a meaningful single root. |
| Turning Morph does not move a trait | Close that trait’s chain to link it. If the main dial is not active, select **Manual** in **Morph Mod**. |
| A chord clips, or the WAV is louder than expected | Check the peak meter, lower **Output** and compare the same note, velocity and gate. Poly Headroom is not a limiter. |
| A preset or moved project is missing audio | For a portable patch, use a **.morphpreset** or **.morphbank**. A compact, non-embedded project needs its local cache. See [Presets and project recall](instrument-presets.md) before moving sessions. |
| An offline bounce ends with a long silence | A host may append the instrument’s maximum reported tail even for a short patch. Set the bounce range explicitly or trim the silence. |

## Morph 1.0.0 and browser preview

| What you see or hear | What to try |
| --- | --- |
| The host cannot find Morph | Confirm the platform, architecture and installed plug-in format match your host. Quit the host, verify the bundle exists in its [install location](https://github.com/QenTerra/morph/blob/main/docs/updates.md), reopen the host and rescan. |
| DAW playback or the keyboard produces no sound | Load files on the two upper screens. Use a **Play** button in Morph and check **Output** and the host’s channel level. Feeding it a track or sending MIDI is not the processing workflow. |
| The result barely changes at 100% | Compare A with A → B, not with B → A. Morph reshapes energy already present in the primary; it does not add in the other recording. Very similar tones can sound close, and a silent or near-silent input leaves the primary unchanged. Try the reverse direction or compare a contrasting pair. |
| **Stretch** reports a length mismatch | If the longer input exceeds four times the shorter input, choose **Loop** or trim the longer file in your editor. |
| Dragging is unavailable | Wait for **Drag waveform**. If the host or drag destination does not accept a file, use **Save WAV**, then import that WAV into the session. |
| A reopened project shows a missing source | Choose **Relink** and locate the original. If the DAW is missing an already-dragged clip, locate the exported WAV instead. |
| A saved WAV sounds louder than its preview | **Output** turns the monitor up or down; it is not render gain. Compare at matched levels and adjust the exported clip in the DAW. |
| A file will not open on the site | Check the browser limits, try **Load** rather than dropping the file, and try a short PCM WAV. For a longer clip or a WavPack library, use the native plug-in. |

For a reproducible problem, include the Morph version, OS, host or browser, input formats and durations, timing mode, and either the MIDI note and playback mode (instrument) or the failing direction (1.0.0). Use [Issues](https://github.com/QenTerra/morph/issues) or [product support](mailto:support@qenterra.com); do not attach private paths or commercial samples. For security reports, use the [private reporting route](https://github.com/QenTerra/morph/blob/main/SECURITY.md).
