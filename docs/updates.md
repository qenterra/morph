# Install, update and remove Morph

Download the installer and its SHA-256 checksum from the [release](https://github.com/QenTerra/morph/releases). The arm64 package targets macOS 12 or newer and installs for all users. It requires administrator approval.

- **Plug-in:** `/Library/Audio/Plug-Ins/VST3/Morph.vst3`
- **Licenses and notices:** `/Library/Documentation/QenTerra/Morph/`
- **User-owned drag exports:** `~/Library/Application Support/QenTerra/Morph/Drag Exports/`

Close your DAW before updating. The installer replaces the bundle at its destination. If an earlier build matters to a session, back up that bundle and bounce important results first. Reopen the host and refresh its VST3 list; an open instance can otherwise keep the old code in memory.

To uninstall, quit your host, move the plug-in bundle to the Trash and rescan. Documentation can be removed separately. Keep source recordings, saved WAVs and any drag exports your sessions reference. To roll back, restore your previous known-good VST3 and rescan.
