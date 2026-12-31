# Testing

Configure an out-of-tree [development build](development.md) with tests enabled, then run:

```sh
cmake --build .build/native --config Release
ctest --test-dir .build/native -C Release --output-on-failure
python3 scripts/qenterra-repository-check.py audit --root .
```

The suite includes source analysis, hybrid render and timing, voice handling, plug-in state, editor interactions and presets. Use `ctest --test-dir .build/native -N` to see the registered tests for your configuration. The repository audit checks files and metadata; it does not load a plug-in.

## Instrument: listening and host checks

Use your own recordings or synthetic mono and stereo fixtures. Keep format, rate, level and MIDI note fixed when comparing renders.

1. Load a short attack into A and a sustaining tone into B. In each source editor compare Original and Resynth first. With all traits linked, compare the two ends of Morph against the respective reconstructed source at the same note, velocity and gate. They are not dry bypasses. Then vary a single unlinked trait at a time.
2. Check both the source timing modes (Stretch, Loop, Free) and the note playback modes (Gate, One-shot, Sustain Loop). Exercise repeated notes, sustain, pitch bend, mono glide and a host transport/reset while a note or source audition is sounding. Check the release and the absence of stuck notes.
3. Save a patch and a two-patch bank. Import them into a clean library, check that selecting a patch does not change the active sound, and reopen an embedded DAW state with the original samples temporarily unavailable.
4. Save an example-note WAV and render a short MIDI performance through the host. The former contains one note, not the whole performance. Change Output before rendering to confirm the instrument’s output gain is reflected. Test a dense chord at the target session rate and buffer size; a functional pass does not measure real-time headroom.

## Original effect: export and recall

A host-level check must use the final bundle for the target platform and format: open two redistributable or owner-authorized recordings, preview A and B, and compare the two directional WAVs from **Save WAV** and drag. At zero Morph each export must recover the corresponding decoded primary. Also exercise silence, a short transient, different file lengths and relinking after a source moves.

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
