# Architecture

The native signal path has three steps:

1. Each loader decodes a selected recording into stereo 48 kHz audio.
2. The renderer takes one recording as primary, fits the other as its guide and transfers spectral character. It computes a second result with those roles reversed. Morph is not a two-track mixer.
3. The host plays the selected preview through a stereo output. Export takes the full rendered result before monitor gain. Changing a source or setting invalidates the previous result.

The browser implementation follows the same directional principle but uses the browser’s decoder and its own file limits. See the [native signal path](https://github.com/QenTerra/morph/blob/main/docs/architecture.md), [controls](controls-and-export.md) and [browser preview](browser-preview.md).
