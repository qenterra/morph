# Development

Build from the root of the tagged source with a macOS C++20 toolchain and CMake 3.24 or newer. Use an out-of-tree directory. For an Apple silicon release:

```sh
cmake -S . -B /tmp/morph-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build /tmp/morph-build --config Release --target Morph_VST3
```

The VST3 does not install itself during this build. The release installer installs the bundle separately. For offline rebuilding, use the matching `morph-1.0.0-source.tar.gz` release asset; point CMake’s `FETCHCONTENT_SOURCE_DIR_JUCE` and `FETCHCONTENT_SOURCE_DIR_WAVPACK` at the included source directories. See [Dependencies](dependencies.md) and [Testing](testing.md).

## Product website

The static site and browser-local processor live in `website/`. The `website/instrument/` component recreates the native Morph interface using the released cabinet, screen and control artwork, with real browser controls. No build tool or application server is needed. Serve that directory over HTTP (see [Testing](testing.md)); a filesystem URL cannot reliably start the module worker. The `website/dsp/` implementation is a JavaScript port of the regular Morph DSP. Browser codecs replace the native decoder, and the website deliberately caps inputs at 20 seconds and 12 MiB. The native plug-in remains a separate release artifact.

GitHub Pages deploys only `website/` from protected `main` after the website checks pass. The `v1.0.0` tag and native download remain independent of website updates.
