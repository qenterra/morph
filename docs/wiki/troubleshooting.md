# Troubleshooting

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

For a reproducible problem, include the Morph version, OS, host or browser, input formats and durations, timing mode and which direction fails. Use [Issues](https://github.com/QenTerra/morph/issues) or [product support](mailto:support@qenterra.com); do not attach private paths or commercial samples. For security reports, use the [private reporting route](https://github.com/QenTerra/morph/blob/main/SECURITY.md).
