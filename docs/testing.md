# Testing

Configure an out-of-tree [development build](development.md) with tests enabled, then run:

```sh
cmake --build /tmp/morph-build --config Release
ctest --test-dir /tmp/morph-build -C Release --output-on-failure
python3 scripts/qenterra-repository-check.py audit --root .
```

The repository audit does not load a VST. A host-level check must use the final signed bundle: open two redistributable or owner-authorized recordings, preview A and B, and compare the two directional WAVs from **Save WAV** and drag. At zero Morph each export must recover the corresponding decoded primary. Also exercise silence, a short transient, different file lengths and relinking after a source moves.

Validate the final bundle with pluginval at strictness 10. A validator pass is not FL Studio acceptance. A DAW check must cover scanning, editor opening, preview, export and project reopen in that specific host. Do not publish private host projects or source audio as test evidence.
