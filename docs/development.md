# Development

Build from the root of the tagged source with a macOS C++20 toolchain and CMake 3.24 or newer. Use an out-of-tree directory. For an Apple silicon release:

```sh
cmake -S . -B /tmp/morph-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build /tmp/morph-build --config Release --target Morph_VST3
```

The VST3 does not install itself during this build. The release installer installs the bundle separately. For offline rebuilding, use the matching `morph-1.0.0-source.tar.gz` release asset; point CMake’s `FETCHCONTENT_SOURCE_DIR_JUCE` and `FETCHCONTENT_SOURCE_DIR_WAVPACK` at the included source directories. See [Dependencies](dependencies.md) and [Testing](testing.md).

## Product website

The static site and browser-local processor live in `website/`. The `website/instrument/` component recreates the native Morph interface using the released cabinet, screen and control artwork, with real browser controls. No build tool or application server is needed. Serve that directory over HTTP (see [Testing](testing.md)); a filesystem URL cannot reliably start the module worker. The `website/dsp/` implementation is a JavaScript port of the regular Morph DSP. Browser codecs replace the native decoder, and the website deliberately caps inputs at 60 seconds and 32 MiB. WAV and MP3 are recommended in the browser; WavPack is supported by the native plug-in only. The native plug-in remains a separate release artifact with its 120-second input limit.

GitHub Pages packages only `website/` from protected `main` after the website checks pass. `python3 scripts/build-website.py --output /tmp/morph-website` produces the deployment artifact: its root HTML refers to one immutable content-addressed `revision/<sha256>/` directory. Every asset, nested module, worker and CSS-relative URL stays in that directory, so an older browser cache cannot mix files from different revisions. The deployment retains up to three prior versioned snapshots for in-flight cached pages without exposing unversioned asset aliases. The `v1.0.0` tag and native download remain independent of website updates.

The optional listening comparisons use HLS streams on Mux. Only six explicit public playback IDs are in the website source; there are no audio files, master/download URLs, tokens or Mux credentials in the repository. Hls.js is vendored at a verified version and loaded only for comparison playback in browsers that need it. The [Mux playback CSP guidance](https://www.mux.com/docs/core/content-security-policy) recommends allowing rotating delivery subdomains. This site permits only the verified HTTPS playback origin `stream.mux.com` and regional delivery suffix `*.edgemv.mux.com` in media/connect directives, keeps scripts and workers self-hosted and does not allow other analytics or upload origins. If Mux changes its delivery domains, verify the new destinations before updating the policy. Local instrument decoding and DSP continue to run in the browser without network access to selected recordings.
