# Getting started

This page installs **Morph 1.0.0**, the released plug-in with two directional renders. To play a hybrid patch with MIDI, see [Morph 1.1.0 quick start](instrument-quick-start.md); that instrument is not included in the installers below.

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

Next: [Inputs and timing](inputs-and-timing.md) | [Controls and export](controls-and-export.md).

If you used an earlier 1.1 preview, close your host and move only the superseded `Morph Instrument.vst3` or `Morph Instrument.component` outside all scan folders before installing the renamed build. Keep the original Morph 1.0 bundles and your presets. See the [preview update and migration guide](https://github.com/QenTerra/morph/blob/main/docs/updates.md#earlier-11-development-builds).
