# Privacy and licensing

Both native plug-ins read the recordings you select and process them on your computer. Neither needs a login or model download. Editing a source in Morph does not rewrite it on disk.

| What you share | What goes with it |
| --- | --- |
| Instrument preset or bank | Loaded sources as decoded stereo audio, patch settings and metadata such as the author and notes. Portable presets do not need original file paths. |
| Instrument DAW project | Embedding is on by default and includes loaded audio. With embedding off, recall depends on a local audio cache. An unresolved replacement can retain its path for relinking. |
| Original Morph 1.0.0 project | References to the source files, which can include local paths. A timeline may also reference an exported WAV. |
| WAV | Rendered audio, not an editable instrument or its two separate sources. |

The browser preview processes selected files in the tab. Visiting the site uses its hosting network; starting a listening comparison requests streamed media from Mux. Neither action uploads audio from the interactive instrument. See the [privacy policy](https://github.com/QenTerra/morph/blob/main/PRIVACY.md).

The [MIT license](https://github.com/QenTerra/morph/blob/main/LICENSE) applies to original Morph code. Built plug-ins also contain dependencies with their own terms; see [third-party notices](https://github.com/QenTerra/morph/blob/main/THIRD_PARTY_NOTICES.md). Your recordings and outputs do not become MIT-licensed by passing through Morph. A self-contained preset carries source audio, so check the source permissions before distributing it. The comparison recordings are not part of the software license.
