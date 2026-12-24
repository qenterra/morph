# Troubleshooting

**Morph is missing from the host.** Confirm the host is running on Apple silicon, supports VST3, and scans `/Library/Audio/Plug-Ins/VST3/`. Quit and reopen it after an installation. The package does not provide an Audio Unit or Windows build.

**The installer is blocked.** Check that the download is from the project release and that its SHA-256 matches. The package is not notarized. Do not disable system-wide security; if your Mac requires notarized software, build from source or wait for a signed distribution.

**The lengths do not fit.** Stretch is designed for guide-to-primary duration ratios from 1:4 to 4:1 at nonzero Morph. Use Loop to repeat a short guide or trim a long one.

**A restored source is missing.** Use Relink on that input. Host projects store local paths, not copies of your recordings.

**An export does not match preview loudness.** Output adjusts preview volume. The exported WAV contains the rendered signal unaffected by that control.
