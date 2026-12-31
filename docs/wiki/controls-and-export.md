# Controls and export

These are the controls of **Morph 1.0.0**. For the MIDI instrument, see [Performance and WAV export](instrument-performance.md): there the waveform represents one result and Output also affects the export.

**Morph** sets how much of the guide’s spectral character the primary borrows. At **0%** each result is its own decoded source, not a byte-for-byte copy of the input file. At **100%** transfer is strongest; A does not turn into a copy of B. Similar-sounding files may yield a small difference. For comparison, listen to the original and the result with the same first letter.

**Output** is your monitor level. It affects previews of both originals and results but does not change the sample values in an exported WAV. Set final clip gain in your DAW.

**Play / Stop** auditions one source or result through Morph’s stereo host output. The two result displays are not two DAW output buses, and no MIDI notes are needed.

## Take a result into your session

Use **Save WAV** to choose a permanent destination, or drag the lower waveform when **Drag waveform** appears. Changing a file, Morph or the timing mode invalidates the old render. Wait for the new result rather than exporting the previous one.

Native exports are **stereo, 48 kHz WAV**, regardless of the host or inputs’ sample rates. Morph writes 24-bit PCM when the result fits full scale and switches to 32-bit floating point if it needs the extra headroom. It does not silently clip an over-range result to fit PCM; lower clip gain in your DAW if needed.

A saved host project remembers paths to the originals, not copies of their audio. If you move an original, choose **Relink** on its source display. A DAW may also reference a dragged WAV in Morph’s [drag exports folder](https://github.com/QenTerra/morph/blob/main/docs/updates.md). Collect those WAVs into your DAW project before clearing that folder or sending the session to someone else.

See also: [Troubleshooting](troubleshooting.md).
