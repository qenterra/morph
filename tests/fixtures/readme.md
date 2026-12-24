# Codec fixtures

These quarter-second calibration signals were made for Morph's automated tests.
They contain no performances, sample-library material, speech or field recordings.

- `stereo48.wav`: 24-bit / 48 kHz reference; left 311 Hz, right 619 Hz.
  `stereo48.flac`, `stereo48.ogg`, and `stereo48.mp3` are encodings of that same reference.
- `lossless.wv` and `float.wv`: WavPack lossless encodings of the stereo reference
  from integer and floating-point PCM respectively.
- `corrected.wv` and `corrected.wvc`: WavPack hybrid core and matching correction stream.
  `core.wv` is an identical copy of the core without a named companion, testing the lossy fallback.
- `mono44.aiff` and `mono44-vbr.mp3`: one 311 Hz channel at 44.1 kHz.
- `wide96.flac`: a mono 96 kHz signal with 1 kHz and 40 kHz components for resampler tests.

FLAC/AIFF/MP3 versions were encoded with FFmpeg, Ogg Vorbis with libsndfile, and
WavPack with the reference encoder. None of those command-line tools is required
to run the tests. The release installer contains none of these fixture files.
