# Inputs and timing

This page describes the two-direction engine in **Morph 1.0.0**. For the MIDI instrument’s three alignment modes and one result, see [Blend controls](instrument-blend.md).

The top displays are source files, not live audio or sidechain inputs. Open one file per slot. **Replace** changes the file in that slot; **Clear** removes it from Morph without deleting it from disk.

| Native input | Supported |
| --- | --- |
| Formats | WAV, AIFF, FLAC, MP3, Ogg Vorbis, WavPack (`.wv`) |
| Channels | Mono or stereo |
| Sample rate | 8–192 kHz |
| Per-file limits | 120 seconds; 256 MiB encoded |

Morph decodes to stereo at 48 kHz; a mono source is copied to both channels. A hybrid WavPack file can play from its lossy core. To use the lossless version, keep the matching `.wvc` beside the `.wv` and reload the `.wv`. WavPack DSD is not supported.

## Choose a direction

Read each arrow from left to right: **the first letter owns the time, the second lends the tone**.

| Result | Timing and duration | Spectral guide |
| --- | --- | --- |
| A → B | A | B |
| B → A | B | A |

With A at two seconds and B at six, **A → B is two seconds** and **B → A is six seconds**. The setting changes which part of the guide meets the primary sound, not the length of the result:

- **Stretch** fits the entire guide to the primary. In this example, A → B fits six seconds of B into two. At nonzero Morph the longer file may be no more than four times the length of the shorter one.
- **Loop** repeats a short guide or trims a long one. Here, A → B uses the beginning of B; B → A repeats A across six seconds. Choose this for widely differing lengths or when you prefer repetition to stretching.

Neither mode aligns notes or detects BPM. Loop describes how the guide is read during rendering, not looping a finished WAV on your timeline.

Next: [Controls and export](controls-and-export.md).
