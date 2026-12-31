# Morph 1.0.0 user manual

Looking for the keyboard and presets? Those belong to the separate [Morph Instrument development target](instrument-manual.md), not the released 1.0.0 plug-in.

Morph uses one recording to shape the tone of another. Load two files and it renders the pair in both directions. You choose which result to bring back to your session.

[macOS](#install-on-macos), [Windows](#install-on-windows), [First morph](#make-your-first-morph), [Timing](#choose-a-direction-and-timing), [Export](#save-a-result-and-reopen-a-project), [Browser](#try-it-in-the-browser), [Troubleshooting](#troubleshooting)

![Blender front render of the Morph enclosure with four waveform screens and two knobs](assets/morph-front.png)

*Blender render of the interface. The upper pair holds your recordings; the lower pair holds your results.*

## Install on macOS

Morph 1.0.0 needs an Apple silicon Mac, macOS 12 or later and a host that loads VST3 plug-ins or Audio Unit generators. Intel Mac builds are not provided.

1. Save your session and quit the host. If you rely on an earlier Morph build, export any irreplaceable results and back up that build before you update.
2. Get the [macOS installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) from the [1.0.0 release](https://github.com/QenTerra/morph/releases/tag/v1.0.0). To check the download, run `shasum -a 256 morph-1.0.0-plugins-macos-arm64.pkg` in the folder containing it and compare with the matching [checksums](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-formats-sha256sums.txt). Do not install a file with a different checksum.
3. Select VST3, AU or both. VST3 is selected by default; AU is optional. The installer is **unsigned and not notarized**. The plug-in bundles are ad-hoc signed, not Developer ID signed. If macOS blocks the installer, review [Apple’s guidance](https://support.apple.com/en-us/102445); do not disable Gatekeeper.
4. Reopen your host and rescan the installed format. Look for **Morph** by **QenTerra**. If your host requires notarized software, use the browser preview instead.

## Install on Windows

Morph provides an x64 VST3 for Windows. The host must support 64-bit VST3 plug-ins; there is no Windows ARM or AU build.

1. Save your session and quit the host. Back up an earlier Morph installation if necessary.
2. Get the [Windows installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe) or the [portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip). In PowerShell, check the downloaded file with `Get-FileHash -Algorithm SHA256 .\morph-1.0.0-windows-x64-setup.exe` (or use the ZIP filename) and compare with the [Windows checksums](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-sha256sums.txt).
3. Run the installer if you trust it. It installs `Morph.vst3` under `%CommonProgramFiles%\VST3\`. For manual installation, extract the **whole VST3 bundle**, not only its binary. Preserve directory structure and notices. The Windows installer and plug-in are unsigned. A separate Visual C++ Redistributable is not required by the released x64 VST3.
4. Reopen your host and rescan its 64-bit VST3 plug-ins. Look for **Morph** by **QenTerra**.

In FL Studio, open **Options → Manage plugins**, enable **Verify plugins**, then start the scan. See [Image-Line’s installation guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm) for controls in your version.

## Make your first morph

1. Drop a recording on the upper **A** display. Drop a different recording on **B**, or use each slot’s **Load** button. Play the originals with their own **Play** buttons.
2. With **Stretch** selected, set **Morph** to **0%**. When the status reads **Ready**, audition the lower **A → B** result: you are hearing A. Compare it with the lower **B → A** result: this is B.
3. Turn **Morph** up to about **70%** and let both results update. Listen again. The first keeps A’s length but borrows tone from B; the second keeps B’s length and borrows tone from A. If the files have very different lengths, switch to **Loop**.
4. Drag the lower waveform you want into your session when it says **Drag waveform**, or press **Save WAV** on that result. The two directions are separate files. Export both if you want both.

## Load source files

The top displays are source files, not live audio or sidechain inputs. Open one file per slot. **Replace** changes the file in that slot; **Clear** removes it from Morph without deleting it from disk.

| Native input | Supported |
| --- | --- |
| Formats | WAV, AIFF, FLAC, MP3, Ogg Vorbis, WavPack (`.wv`) |
| Channels | Mono or stereo |
| Sample rate | 8–192 kHz |
| Per-file limits | 120 seconds; 256 MiB encoded |

Morph decodes to stereo at 48 kHz; a mono source is copied to both channels. A hybrid WavPack file can play from its lossy core. To use the lossless version, keep the matching `.wvc` beside the `.wv` and reload the `.wv`. WavPack DSD is not supported.

## Choose a direction and timing

Read each arrow from left to right: **the first letter owns the time, the second lends the tone**.

| Result | Timing and duration | Spectral guide |
| --- | --- | --- |
| A → B | A | B |
| B → A | B | A |

With A at two seconds and B at six, **A → B is two seconds** and **B → A is six seconds**. The setting changes which part of the guide meets the primary sound, not the length of the result:

- **Stretch** fits the entire guide to the primary. In this example, A → B fits six seconds of B into two. At nonzero Morph the longer file may be no more than four times the length of the shorter one.
- **Loop** repeats a short guide or trims a long one. Here, A → B uses the beginning of B; B → A repeats A across six seconds. Choose this for widely differing lengths or when you prefer repetition to stretching.

Neither mode aligns notes or detects BPM. Loop describes how the guide is read during rendering, not looping a finished WAV on your timeline.

## Set the controls

**Morph** sets how much of the guide’s spectral character the primary borrows. At **0%** each result is its own decoded source, not a byte-for-byte copy of the input file. At **100%** transfer is strongest; A does not turn into a copy of B. Similar-sounding files may yield a small difference. For comparison, listen to the original and the result with the same first letter.

**Output** is your monitor level. It affects previews of both originals and results but does not change the sample values in an exported WAV. Set final clip gain in your DAW.

**Play / Stop** auditions one source or result through Morph’s stereo host output. The two result displays are not two DAW output buses, and no MIDI notes are needed.

## Save a result and reopen a project

Use **Save WAV** to choose a permanent destination, or drag the lower waveform when **Drag waveform** appears. Changing a file, Morph or the timing mode invalidates the old render. Wait for the new result rather than exporting the previous one.

Native exports are **stereo, 48 kHz WAV**, regardless of the host or inputs’ sample rates. Morph writes 24-bit PCM when the result fits full scale and switches to 32-bit floating point if it needs the extra headroom. It does not silently clip an over-range result to fit PCM; lower clip gain in your DAW if needed.

A saved host project remembers paths to the originals, not copies of their audio. If you move an original, choose **Relink** on its source display. A DAW may also reference a dragged WAV in Morph’s [drag exports folder](https://github.com/QenTerra/morph/blob/main/docs/updates.md). Collect those WAVs into your DAW project before clearing that folder or sending the session to someone else.

## Try it in the browser

Open the [Morph browser instrument](https://qenterra.com/morph/). It uses the two-source workflow, controls and artwork of the native plug-in, with a browser implementation of the processor. It is not a native plug-in running in a tab.

- Drop your own recording onto each upper display or click **Load**. Try mono or stereo **WAV** or **MP3**; PCM WAV is the safest choice if decoding fails. Use the native plug-in for WavPack.
- Each browser input can be up to **60 seconds** and **32 MiB**; the native plug-in accepts longer files. After changing a control, wait for both results before pressing **Play** or **Save WAV** on a lower display.
- Your files are processed in the tab, not uploaded. Save any results before you close or reload it.

The **listening comparisons** below the instrument are different: they are prerecorded examples using sounds by **Dropgun Samples**, streamed from Mux when you press Play. The comparison player has no download button. **Save WAV** belongs to the interactive instrument and saves its result from your own files.

## Troubleshooting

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

## Privacy and licensing

The native plug-in works locally: no login, model download, telemetry or update check. It leaves source recordings untouched. Saved DAW state can include source paths; exported WAVs remain where you or your host keep them.

The browser instrument processes selected files in memory. Visiting the site uses its hosting network; starting a comparison requests streamed media from Mux. Neither action uploads audio from the instrument. See the [privacy policy](https://github.com/QenTerra/morph/blob/main/PRIVACY.md).

The [MIT license](https://github.com/QenTerra/morph/blob/main/LICENSE) applies to original Morph code. The compiled plug-in also includes separately licensed dependencies: see [third-party notices](https://github.com/QenTerra/morph/blob/main/THIRD_PARTY_NOTICES.md) and the [matching source release](https://github.com/QenTerra/morph/releases/tag/v1.0.0). Your recordings and outputs do not become MIT-licensed by passing through Morph. Use and share them under the permissions that apply to the underlying audio. The comparison recordings are not part of the software license.

## Update or uninstall

Quit the host first. To update, run the new installer, reopen the host and rescan. To uninstall, remove the selected macOS plug-in bundle or use Windows’ installed-apps removal. Then rescan. Keep any source files and exported WAVs your projects still reference. See [installation paths and removal](updates.md).

[Browse the GitHub Wiki](https://github.com/QenTerra/morph/wiki), [Project documentation](readme.md), [Release notes](https://github.com/QenTerra/morph/releases/tag/v1.0.0)
