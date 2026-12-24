# Signal path

Morph is a file processor inside a compatible VST3 or AU host. Its AU format registers as an Audio Unit generator. Its two inputs are **files**, not sidechain buses. One stereo host output carries whichever original or result you preview.

1. The loader decodes a mono or stereo file to a stereo 48 kHz working buffer. It keeps the original path for project recall.
2. The renderer makes A → B with A as primary, then B → A with B as primary. The guide is stretched or looped to the primary’s time span. Spectral processing changes the primary’s tone; its samples are not crossfaded with the guide. At 0% the decoded primary is copied.
3. The processor publishes complete results to the editor. A superseded or incomplete render cannot be dragged as though it were current.
4. Save and drag export the selected direction. Preview gain changes listening level, not the WAV sample values.

The project restores the selected files by path rather than embedding them. Moving a source requires relinking. Keep drag-exported WAVs if the host references them externally.
