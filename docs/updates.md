# Install, update and remove Morph

Use the [1.0.0 release](https://github.com/QenTerra/morph/releases/tag/v1.0.0) to download the correct installer and its SHA-256 checksum. Close your DAW before installing or updating. Keep a backup of any previous bundle if a session needs its exact sound.

## macOS (Apple silicon, macOS 12 or later)

The [combined package](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-plugins-macos-arm64.pkg) installs for all users and requires administrator approval. Choose VST3, AU or both; AU is not selected by default. A selected format is replaced at its destination. The unselected format is not removed.

- **VST3:** `/Library/Audio/Plug-Ins/VST3/Morph.vst3`
- **AU:** `/Library/Audio/Plug-Ins/Components/Morph.component`
- **Licenses and notices:** `/Library/Documentation/QenTerra/Morph/` (AU notices in its `AU/` subfolder)
- **Drag exports:** `~/Library/Application Support/QenTerra/Morph/Drag Exports/`

The installer is unsigned and not notarized. The plug-in bundles are ad-hoc signed. The [original VST3-only package](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-macos-arm64.pkg) remains available.

To uninstall, quit your host, move the plug-in bundle(s) you no longer want to the Trash, then reopen the host and rescan. Keep any selected format you still use.

## Windows (x64)

Run the [installer](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64-setup.exe) or extract the [portable ZIP](https://github.com/QenTerra/morph/releases/download/v1.0.0/morph-1.0.0-windows-x64.zip). The installer is unsigned, installs for all users and requires administrator approval.

- **VST3:** `%CommonProgramFiles%\VST3\Morph.vst3`
- **Licenses and uninstall program:** `%ProgramFiles%\QenTerra\Morph\`
- **Drag exports:** `%APPDATA%\QenTerra\Morph\Drag Exports`

For a manual installation, close your host and copy the whole `Morph.vst3` directory from the ZIP into the common VST3 directory. Do not copy only its inner binary. Keep the included licenses and notices. To remove an installer-managed copy, use Windows **Settings → Apps → Installed apps → Morph (VST3 x64)**, then rescan. For a manually copied bundle, remove only that bundle and rescan.

## Morph 1.1.0 development builds

The released packages above install **Morph 1.0.0**. The 1.1.0 build is also called **Morph**, but accepts MIDI and has its own plug-in identity; it will not open in place of the 1.0.0 effect in old sessions. To keep both on the same machine, preserve the original `Morph.vst3` or `Morph.component`. The development build’s separate `Morph 1.1.vst3` (macOS and Windows), `Morph 1.1.component` (macOS) and `Morph 1-1.vst3` (Linux) bundle filenames are for coexistence, not a second product name. Linux uses a dash in the technical filename because its VST3 module loader treats an additional dot as an extension. For a development build, follow the [build guide](development.md#build-the-current-source). To archive a patch, [save a portable preset or embed its audio in the DAW project](instrument-manual.md#project-recall-and-portability) before removing the development build or its local cache.

### Earlier 1.1 development builds

An earlier private preview used `Morph Instrument.vst3` or `Morph Instrument.component`. It has the same 1.1 plug-in identity as the renamed build, so leaving both on the scan path can produce duplicate entries or unpredictable recall. Close your DAW and move **only** the superseded preview bundle to a backup outside all plug-in scan folders before installing the new 1.1 bundle. Do not remove the released `Morph.vst3` or `Morph.component`, your presets, or project cache.

- macOS: check `/Library/Audio/Plug-Ins/VST3/` and `/Library/Audio/Plug-Ins/Components/`, and the corresponding folders under `~/Library/Audio/Plug-Ins/`.
- Windows: check `%CommonProgramFiles%\VST3\` and `%LOCALAPPDATA%\Programs\Common\VST3\`.
- Linux development builds: check the VST3 locations your host scans, including any manually configured folders.

The macOS preview installer checks the standard system-level paths on its target volume; the Windows preview installer also checks the standard current-user VST3 path. They refuse a detected obsolete bundle instead of deleting it. Check any other users' or custom scan locations yourself, then reopen the host and rescan. Future maintenance of the 1.1 class should update its existing bundle location rather than creating further duplicate paths.

There is no Linux download for 1.0.0. For the 1.1.0 Linux x86-64 target, follow the [development build instructions](development.md#linux-110-development-target) and install the complete `Morph 1-1.vst3` bundle in a host-scanned folder. The 1.1.0 public binaries are not available yet. Read the [illustrated User Guide](guides/readme.md) for the new instrument workflow.

## Protect existing projects

Reopen your host and rescan the relevant format after any install or update; an open instance can otherwise keep old code in memory. An AU and a VST3 instance have different format identities. Do not assume one can replace the other in an existing session.

Removing Morph does not remove source recordings, WAV exports or DAW projects. Collect referenced drag exports into your session before clearing the export folder. If necessary, restore your previous known-good bundle and rescan.
