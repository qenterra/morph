# Presets and project recall

A **Morph Instrument 1.1.0** preset is a playable patch. It stores the source audio that was loaded, the blend and performance settings, source edits, preview note settings and the patch's metadata. A WAV export is audio from one note; it cannot reopen the patch.

## Browse and save

1. Click the preset name in the header. Search by name or author, filter by type and tags, or open **Favorites** or **Recent**. **Init** starts an empty patch.
2. Select a row to inspect it. Audition **A**, **B** or **C** without replacing the active sound. On a smaller window, choose **Details** for source previews and metadata.
3. Click **Load**, or press Enter, to load that patch. An asterisk marks unsaved edits; if prompted, save them, discard them or cancel switching.
4. **Save** updates an existing User patch. **Save as…** creates a separate patch: set its name, author, type, bank, tags and optional notes. Saving changes to a Factory preset makes a User copy.

## Share a patch or bank

| What you need | How to take it with you |
| --- | --- |
| One playable patch | Export a **.morphpreset** from the actions menu, or drag the saved patch from the browser to a folder that accepts file drops. |
| A collection | Select rows or use the filtered list and export a **.morphbank**. |
| A rendered example | Use [Export WAV](instrument-performance.md) on the main instrument. |
| A complete DAW project | Leave **Embed source audio in DAW project** enabled and save the host project. |

Drop a preset or bank into the browser, or use **Import**. An identical imported preset is skipped; for a different revision with the same identity, choose **Keep both** or **Replace**. Portable files carry the decoded 48 kHz stereo audio, not the original WAV/FLAC containers or private paths. Only redistribute material you are allowed to share.

## Recall and recovery

Editing a library preset later does not rewrite a DAW session. With embedding on (the default), a saved instrument state includes the loaded audio, even for an unsaved sound. With embedding off, the state refers to the local audio cache; copying the project file alone to another computer is not sufficient. For an archive, save an embedded project or export a portable preset.

A damaged preset can be marked unavailable without blocking the rest of the library. If a valid earlier revision is available, choose **Restore previous revision**. Use **Refresh library index** to try a retained, validated catalog copy. Neither action reconstructs recordings that were never saved.

Original **Morph 1.0.0** sessions instead reference their source files by path and use a separate plug-in ID. See [1.0.0 controls and export](controls-and-export.md).
