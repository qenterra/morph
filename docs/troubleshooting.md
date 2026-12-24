# Troubleshooting

**Morph is missing from the host.** Confirm your platform and architecture, and that the host supports the format you installed. See the [installation paths](updates.md). Quit and reopen the host after installation, then rescan.

**The installer is blocked.** Check that the download is from the project release and that its SHA-256 matches. The installers are unsigned; the macOS package is not notarized. Do not disable system-wide security. If your system requires signed software, use the browser preview or build from corresponding source.

**The lengths do not fit.** Stretch is designed for guide-to-primary duration ratios from 1:4 to 4:1 at nonzero Morph. Use Loop to repeat a short guide or trim a long one.

**A restored source is missing.** Use Relink on that input. Host projects store local paths, not copies of your recordings.

**An export does not match preview loudness.** Output adjusts preview volume. The exported WAV contains the rendered signal unaffected by that control.
