# Development

Build from the root of the tagged source with a macOS C++20 toolchain and CMake 3.24 or newer. Use an out-of-tree directory. For an Apple silicon release:

```sh
cmake -S . -B /tmp/morph-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build /tmp/morph-build --config Release --target Morph_VST3
```

The VST3 does not install itself during this build. The release installer installs the bundle separately. For offline rebuilding, use the matching `morph-1.0.0-source.tar.gz` release asset; point CMake’s `FETCHCONTENT_SOURCE_DIR_JUCE` and `FETCHCONTENT_SOURCE_DIR_WAVPACK` at the included source directories. See [Dependencies](dependencies.md) and [Testing](testing.md).
