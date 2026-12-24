# Testing

Configure an out-of-tree [development build](development.md) with tests enabled, then run:

```sh
cmake --build /tmp/morph-build --config Release
ctest --test-dir /tmp/morph-build -C Release --output-on-failure
python3 scripts/qenterra-repository-check.py audit --root .
```

The repository audit does not load a plug-in. A host-level check must use the final bundle for the target platform and format: open two redistributable or owner-authorized recordings, preview A and B, and compare the two directional WAVs from **Save WAV** and drag. At zero Morph each export must recover the corresponding decoded primary. Also exercise silence, a short transient, different file lengths and relinking after a source moves.

Validate VST3 bundles with pluginval at strictness 10 and the AU component with Apple’s Audio Unit validator. A DAW check must cover scanning, editor opening, preview, export and project reopen in that specific host. Do not publish private host projects or source audio as test evidence.

## Website

The static website can be checked from the repository root without installing the plug-in:

```sh
python3 scripts/check-website.py
python3 tests/browser/test-website-build.py
node tests/browser/verify.mjs . website/dsp
python3 -m http.server 8000 --directory website
```

Open `http://localhost:8000/` in a current desktop and mobile browser. Choose the existing test-only codec fixtures in the two input slots. Confirm that both result screens update after processing, play each direction, and verify that Save WAV yields stereo audio at 48 kHz. Repeat at zero Morph and with Loop timing. Changing Output must affect preview level only, not the WAV export. Confirm cleared or invalid files remove stale results, each rejected source displays its own error and recovery, and all browser instrument controls are keyboard-accessible. The browser accepts files up to 60 seconds and 32 MiB each; verify the duration and size boundaries, WAV and MP3 input, and that WavPack rejection directs visitors to the native plug-in. Inspect requests: before playing a listening comparison, only the static site and its same-origin worker resources should load. Playing a comparison may request Mux HLS manifests and segments, but selected local audio must never be transmitted. Verify all six comparison tracks, one playback at a time (including when switching to the interactive instrument), no autoplay or download control in the comparison player, and that stopping or leaving the page stops the stream. The native comparison checks the spectral DSP; browser codec and resampling behavior can vary by platform.
