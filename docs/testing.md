# Testing

Configure an out-of-tree [development build](development.md) with tests enabled, then run:

```sh
cmake --build /tmp/morph-build --config Release
ctest --test-dir /tmp/morph-build -C Release --output-on-failure
python3 scripts/qenterra-repository-check.py audit --root .
```

The repository audit does not load a VST. A host-level check must use the final signed bundle: open two redistributable or owner-authorized recordings, preview A and B, and compare the two directional WAVs from **Save WAV** and drag. At zero Morph each export must recover the corresponding decoded primary. Also exercise silence, a short transient, different file lengths and relinking after a source moves.

Validate the final bundle with pluginval at strictness 10. A validator pass is not FL Studio acceptance. A DAW check must cover scanning, editor opening, preview, export and project reopen in that specific host. Do not publish private host projects or source audio as test evidence.

## Website

The static website can be checked from the repository root without installing the plug-in:

```sh
python3 scripts/check-website.py
node tests/browser/verify.mjs . website/dsp
python3 -m http.server 8000 --directory website
```

Open `http://localhost:8000/` in a current desktop and mobile browser. Choose the existing test-only codec fixtures, render both directions, play the results and verify that the downloaded files are stereo WAV at 48 kHz. Repeat at zero Morph and with Loop timing. Confirm invalid files fail visibly and do not leave stale results. Inspect requests: only the initial static site and its same-origin worker resources should load, and selected audio must never be transmitted. The native comparison checks the spectral DSP; browser codec and resampling behavior can vary by platform.
