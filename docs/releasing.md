# Release process

1. Set the project version in `CMakeLists.txt`, update the changelog and confirm the current commit contains only redistributable source and artwork.
2. Build the arm64 VST3 in a clean external directory and run the [native and host tests](testing.md). Inspect the bundle identifier and extension, architectures, version and code signature.
3. Build the macOS package and corresponding-source archive. Expand the finished package to check its installed paths, payload and licenses. Confirm the source archive rebuilds without network access using the documented local dependency overrides.
4. Create SHA-256 digests of the final assets. Attach the package, source archive and checksums to the same versioned release. Read back the tag, release and assets after publishing.

The application signature, installer signature and notarization are separate checks. Do not describe ad-hoc signing as Apple Developer ID signing or notarization.

For 1.0.0, use the repository’s packaging scripts:

```sh
./scripts/build-installer.sh "$MORPH_VST3" . "$RELEASE_OUTPUT"
./scripts/build-source-archive.py . "$JUCE_TAG_ARCHIVE" "$WAVPACK_TAG_ARCHIVE" "$RELEASE_OUTPUT"
```

Set `MORPH_VST3` to the freshly built bundle; the two archive variables identify the exact upstream tags pinned by CMake. Keep `RELEASE_OUTPUT` outside the checkout.
