# Troubleshooting

## Which plug-in is open?

**I installed the release but cannot find the keyboard or presets.** The 1.0.0 download is **Morph**, the original two-result processor. The separate **Morph Instrument** development target has the keyboard, editable envelope and preset browser. See [building from source](development.md#build-the-current-source).

**The instrument is silent.** Load a source, wait for analysis and press the on-screen keyboard. If that works but the DAW track stays silent, put Morph Instrument in an instrument slot, route MIDI to that track and check monitoring. Audio sidechain sends are not sources. A patch selected for browser preview is not loaded until you choose **Load**.

**The instrument does not sound identical to the recording at 0% or 100%.** Compare Original and Resynth in the source editor. With traits linked and the same playback settings, the ends select the source reconstructions. Check Root on each source when a blend sounds unexpectedly transposed; noise and chords may not have a single detectable root.

**My instrument patch opens without a source on another computer.** Portable presets carry decoded audio. Embedded project state also carries the audio when saved; compact project state needs its local project audio cache. Restore the cache from a backup or use the portable preset. See [project recall](instrument-manual.md#project-recall-and-portability).

**My instrument export does not contain the whole MIDI part.** Export WAV renders the example note with the current velocity and gate. Bounce the instrument track in your DAW to record your performance.

## Released Morph 1.0.0

**Morph is missing from the host.** Confirm your platform and architecture, and that the host supports the format you installed. See the [installation paths](updates.md). Quit and reopen the host after installation, then rescan.

**The installer is blocked.** Check that the download is from the project release and that its SHA-256 matches. The installers are unsigned; the macOS package is not notarized. Do not disable system-wide security. If your system requires signed software, use the browser preview or build from corresponding source.

**The lengths do not fit.** Stretch is designed for guide-to-primary duration ratios from 1:4 to 4:1 at nonzero Morph. Use Loop to repeat a short guide or trim a long one.

**A restored source is missing.** Use Relink on that input. Host projects store local paths, not copies of your recordings.

**An export does not match preview loudness.** Output adjusts preview volume. The exported WAV contains the rendered signal unaffected by that control.
