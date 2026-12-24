# Getting started

## Install on macOS

Morph 1.0.0 needs an Apple silicon Mac, macOS 12 or later and a host that loads VST3 plug-ins. This release has no standalone app, Audio Unit, Intel or Windows build.

1. Save your session and quit the host. If you rely on an earlier Morph build, export any irreplaceable results and back up that build before you update.
2. Get the [arm64 installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-arm64.pkg) from the [1.0.0 release](https://github.com/QenTerra/morph/releases/tag/v1.0.0). To check the download, run `shasum -a 256 morph-1.0.0-macos-arm64.pkg` in the folder containing it and compare the result with the installer entry in the release’s `sha256sums.txt`. Do not install a file with a different checksum.
3. Open the package and approve installation if you trust it. It installs `/Library/Audio/Plug-Ins/VST3/Morph.vst3` for all users and replaces a previous bundle at that path. The installer is **unsigned and not notarized**. The plug-in bundle is ad-hoc signed, not Developer ID signed. If macOS blocks it, review [Apple’s guidance](https://support.apple.com/en-us/102445); do not disable Gatekeeper. If your Mac requires notarized software, use the browser preview instead.
4. Reopen your host and rescan its plug-ins. In FL Studio, open **Options → Manage plugins**, enable **Verify plugins**, then start the scan. Look for **Morph** by **QenTerra**. See [Image-Line’s installation guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm) for the controls in your version.

## Make your first morph

1. Drop a recording on the upper **A** display. Drop a different recording on **B**, or use each slot’s **Load** button. Play the originals with their own **Play** buttons.
2. With **Stretch** selected, set **Morph** to **0%**. When the status reads **Ready**, audition the lower **A → B** result: you are hearing A. Compare it with the lower **B → A** result: this is B.
3. Turn **Morph** up to about **70%** and let both results update. Listen again. The first keeps A’s length but borrows tone from B; the second keeps B’s length and borrows tone from A. If the files have very different lengths, switch to **Loop**.
4. Drag the lower waveform you want into your session when it says **Drag waveform**, or press **Save WAV** on that result. The two directions are separate files. Export both if you want both.

Next: [Inputs and timing](inputs-and-timing.md) · [Controls and export](controls-and-export.md).
