# Release process

The public release is Morph 1.0.0. The 1.1.0 MIDI instrument on main is not included in the installers below. The forthcoming 1.1.0 release targets macOS VST3/AU, Windows x64 VST3 and Linux x86-64 VST3. There is no public 1.1.0 download yet.

## Corresponding source

The original 1.0.0 tag and VST3-only installer remain immutable. Additional 1.0.0 format builds have dedicated complete corresponding-source archives. The supplemental archives contain their actual build recipe, exact source revision and pinned dependency sources; GitHub's automatically generated source snapshots are not substitutes. The original VST3 corresponds to `56ee48170105b4431d0337b119a2c102cf264883`; the AU and combined installer source corresponds to `3ccc831a9a583ac08a151a5f9dca1469f8fcd15a`; the Windows build corresponds to `00818925ddfc7187621ab845d81064696d23beb6`. Later integration on `main` does not change those artifact identities.

| Distributed format | Complete corresponding source |
| --- | --- |
| [Original macOS VST3 package](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-arm64.pkg) | [Original source](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-source.tar.gz) |
| [macOS selectable VST3/AU package](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) | [Original VST3 source](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-source.tar.gz) and [AU and combined installer source](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-au-source.tar.gz) |
| [Windows x64 VST3 installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe) and [portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip) | [Windows x64 source](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-source.tar.gz) |

The [release](https://github.com/QenTerra/morph/releases/tag/v1.0.0) also provides the associated dependency inventories (SBOMs) and build provenance. Verify downloads against the [original checksums](https://github.com/QenTerra/morph/releases/download/v1.0.0/sha256sums.txt), [combined macOS checksums](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-formats-sha256sums.txt) or [Windows x64 checksums](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-sha256sums.txt) as applicable. The original checksum manifest and all its files remain unchanged.

## Maintainer checklist

1. Confirm the model-free Morph signal path, product version and stable plug-in identity. Review the exact build source, pinned dependencies, applicable licenses and redistributable artwork for each target.
2. Build in clean external directories, run the [native and host tests](testing.md), verify each plug-in format and bundle identity, architecture and version. Keep Apple signature, installer signature and notarization distinct; do not describe ad-hoc signing as Apple Developer ID signing or notarization.
3. Build the installer and complete corresponding source. Check macOS package choice/payload and licenses without installing to the development Mac. Test Windows setup, installed plug-in validation and removal in an isolated Windows environment. Confirm offline corresponding-source builds use the recorded dependency sources.
4. Create SHA-256 digests, SBOMs and provenance for the final artifacts. Publish only verified downloads and their matching source together. Never replace the tag or change an existing release file silently. Read back the live release, assets, documentation and download links.

The original 1.0.0 macOS VST3 packaging scripts remain in the tagged source:

```sh
./scripts/build-installer.sh "$MORPH_VST3" . "$RELEASE_OUTPUT"
./scripts/build-source-archive.py . "$JUCE_TAG_ARCHIVE" "$WAVPACK_TAG_ARCHIVE" "$RELEASE_OUTPUT"
```

For supplemental formats, use the exact packaging/build instructions included in their corresponding-source archives. The historical AU source archive generator `scripts/build-au-source-archive.py` expects the reviewed AU source revision via `--ref 3ccc831a9a583ac08a151a5f9dca1469f8fcd15a`, not a later `HEAD`. In a working checkout, keep build output under ignored `.build/` and distribution bundles under ignored `dist/`, never in the tracked source tree.
