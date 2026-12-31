# Development

## Build the current source

The checkout builds two plug-ins from the same C++20 and CMake 3.24+ project. Configure once, then choose the target you need:

```sh
cmake -S . -B .build/native -DCMAKE_BUILD_TYPE=Release -DMORPH_BUILD_TESTS=ON
cmake --build .build/native --config Release --target MorphInstrument_VST3
```

| Target | Host role |
| --- | --- |
| `MorphInstrument_VST3` / `MorphInstrument_AU` | Morph 1.1.0 MIDI instrument. AU is a Music Device. |
| `Morph_VST3` / `Morph_AU` | Morph 1.0.0 file processor. AU is a generator. |

Both plug-ins are displayed as **Morph**. In the host, use the MIDI instrument category and version 1.1.0 for the new workflow. The legacy 1.0.0 effect retains its original plug-in identity. The AU targets exist only on macOS. For an Apple silicon macOS 12+ build, add `-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0` at configure time. The instrument bundles land beneath `.build/native/src/instrument/MorphInstrument_artefacts/`; the original bundles are under `.build/native/Morph_artefacts/`. The instrument uses the bundle filenames `Morph 1.1.vst3` (macOS and Windows), `Morph 1-1.vst3` (Linux) and `Morph 1.1.component` (macOS) so they can coexist with the original `Morph.vst3` and `Morph.component`. Both versions still appear as Morph in the host. The configuration/format subdirectories depend on the generator. Nothing is installed automatically. Keep local builds in the ignored `.build/` folder and distribution files in the ignored `dist/` folder.

The first configure retrieves the [pinned dependencies](dependencies.md) unless you supply local checkouts. Run the [test suite](testing.md) before loading a development bundle in a real project.

## Linux (1.1.0 development target)

Linux x86-64 VST3 is a tested 1.1.0 development target. There is no public Linux binary in the current 1.0.0 release. To build the development source on Linux, use a C++20 toolchain, CMake 3.24 or newer, and the system libraries listed in the [pinned JUCE 8.0.8 Linux build requirements](https://github.com/juce-framework/JUCE/blob/8.0.8/docs/Linux%20Dependencies.md). Run the `MorphInstrument_VST3` build above; AU is macOS-only. Build for the same architecture as the host and verify a local build in that host before relying on it.

The [Linux native CI run](https://github.com/qenterra/morph/actions/runs/52926843938) on Ubuntu 24.04.5 x86-64 passed 15 native tests, an independent VST3 host test covering fresh embedded-state restoration and MIDI playback, and pluginval strictness 10. The verified archive requires versioned symbols up to `GLIBC_2.38`, `GLIBCXX_3.4.32` and `CXXABI_1.3.13`. These symbol floors describe that build, not a guarantee of compatibility with every Linux distribution, display server, or DAW. A local rebuild can have different runtime requirements; for packaged builds, consult `build-info.json`.

For a manual local test, close your host, copy the complete instrument VST3 bundle (`Morph 1-1.vst3`, including all subdirectories) into a directory your host scans, such as `~/.vst3/`, and rescan. Do not copy only the inner shared object. The [Linux x86-64 preview packaging and host-validation procedure](../packaging/linux/readme.md) builds a separate archive with link-time ABI requirements and matching source. The public release will have its own downloads, platform requirements and checksums. The source-build procedure does not promise a public installer.

## Reproduce a 1.0.0 download

Use the [matching complete corresponding-source archive](releasing.md#corresponding-source) for the desired build, a C++20 toolchain and CMake 3.24 or newer. Use an out-of-tree directory. The original tagged Apple silicon VST3 source builds with:

```sh
cmake -S . -B /tmp/morph-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build /tmp/morph-build --config Release --target Morph_VST3
```

For macOS AU, use the supplemental AU archive with the same arm64 and deployment-target configuration, then build `Morph_AU`.

For Windows, use the Windows x64 source archive and a compatible MSVC C++20 toolchain. From PowerShell with Visual Studio 2022 C++ tools:

```powershell
cmake -S . -B ../morph-build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_CONFIGURATION_TYPES=Release "-DCMAKE_CXX_FLAGS=/utf-8 /EHsc" -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build ../morph-build-win --config Release --target Morph_VST3
```

Follow each archive’s exact offline-build instructions; point CMake’s `FETCHCONTENT_SOURCE_DIR_JUCE` and `FETCHCONTENT_SOURCE_DIR_WAVPACK` at the included source directories. Builds do not install themselves. See [Dependencies](dependencies.md) and [Testing](testing.md).

## Product website

The website demonstrates the released 1.0.0 two-result processor, not the 1.1.0 MIDI instrument. The static site and browser-local processor live in `website/`. The `website/instrument/` component recreates the native Morph interface using the released cabinet, screen and control artwork, with real browser controls. No build tool or application server is needed. Serve that directory over HTTP (see [Testing](testing.md)); a filesystem URL cannot reliably start the module worker. The `website/dsp/` implementation is a JavaScript port of the regular Morph DSP. Browser codecs replace the native decoder, and the website deliberately caps inputs at 60 seconds and 32 MiB. WAV and MP3 are recommended in the browser; WavPack is supported by the native plug-in only. The native plug-in remains a separate release artifact with its 120-second input limit.

GitHub Pages packages only `website/` from protected `main` after the website checks pass. `python3 scripts/build-website.py --output /tmp/morph-website` produces the deployment artifact: its root HTML refers to one immutable content-addressed `revision/<sha256>/` directory. Every asset, nested module, worker and CSS-relative URL stays in that directory, so an older browser cache cannot mix files from different revisions. The deployment retains up to three prior versioned snapshots for in-flight cached pages without exposing unversioned asset aliases. The `v1.0.0` tag and native downloads remain independent of website updates.

The download count sums downloads of published Morph installers and portable plug-ins, including superseded installer assets. It is not a count of installs or people. Source archives, checksums and other supporting files are excluded. The website workflow reads the paginated GitHub API and the repository star count at deployment and checks hourly for changes. Only the root HTML receives the checked numbers; the content-addressed assets stay unchanged. No metrics requests or credentials reach the visitor’s browser. If GitHub is unavailable, the previous deployment remains online.

The optional listening comparisons use HLS streams on Mux. Only six explicit public playback IDs are in the website source; there are no audio files, master/download URLs, tokens or Mux credentials in the repository. Hls.js is vendored at a verified version and loaded only for comparison playback in browsers that need it. The [Mux playback CSP guidance](https://www.mux.com/docs/core/content-security-policy) recommends allowing rotating delivery subdomains. This site permits only the verified HTTPS playback origin `stream.mux.com` and regional delivery suffix `*.edgemv.mux.com` in media/connect directives, keeps scripts and workers self-hosted and does not allow other analytics or upload origins. If Mux changes its delivery domains, verify the new destinations before updating the policy. Local instrument decoding and DSP continue to run in the browser without network access to selected recordings.
