# Privacy

**Morph 1.0.0** processes audio locally. The plug-in does not ask for an account, send recordings to QenTerra, collect usage analytics or check for updates. Downloading the installer or visiting the repository is separate from using the plug-in.

- **Source files:** Morph opens only the paths you load or relink. It does not overwrite your recordings. The host can save their paths and Morph settings in its project; sharing that project may reveal filenames and folder names.
- **Outputs:** Save writes a WAV to the destination you choose. Dragging materializes a WAV under `~/Library/Application Support/QenTerra/Morph/Drag Exports/` on macOS or `%APPDATA%\QenTerra\Morph\Drag Exports` on Windows. Files handed to a host may be kept so reopened projects can still find them.
- **Removal:** To delete saved material, remove it from the relevant project or folder. Before clearing drag exports, consolidate or copy audio that your DAW may still reference. Removing the plug-in does not remove source recordings or exports.

For a privacy question, contact [Nikita Melnychenko (QenTerra)](mailto:contact@qenterra.com). See [Security](SECURITY.md) for the disclosure route.

## Morph Instrument (development version)

The instrument analyzes and plays recordings on your computer. A portable preset or bank includes its decoded source audio and patch metadata, including any author, tags or notes you enter. Sharing a preset shares those recordings, not just the settings. Portable files do not include original source paths.

The instrument embeds source audio in DAW state by default. Switching off **Embed source audio in DAW project** makes that state depend on a local audio cache. DAW state can also retain source relink information, so inspect projects before sharing them. Uninstalling the plug-in does not remove its user library or copies already stored in shared projects. See [preset and project recall](docs/instrument-manual.md#project-recall-and-portability).

## Product website and browser preview

The [Morph website](https://qenterra.com/morph/) is served through Cloudflare from GitHub Pages. Cloudflare receives the network information needed to deliver and protect the site. Its router does not forward visitor cookies, authorization headers or query strings to GitHub. See [Cloudflare’s privacy policy](https://www.cloudflare.com/privacypolicy/) and [GitHub's privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement).

The interactive instrument reads only the local files you select or drop. Decoding, processing and playback happen in your browser, without sending files to a server or collecting analytics about them. Selected audio, filenames and output buffers are held in memory while you use the tab, not persistent application storage. Downloading a result saves a WAV through the browser's own download mechanism; the site does not delete downloaded files. Navigating away or closing the tab releases the app's in-memory session. The linked native installers are distributed separately through GitHub Releases.

### Listening comparisons

The optional listening comparisons are preselected recordings delivered through Mux. Playback only requests a stream when you select Play. Mux receives the network information necessary to deliver the stream (for example, IP address, browser request information and the selected playback ID). See [Mux’s privacy notice](https://www.mux.com/privacy). The site does not embed a viewing-tracking SDK, use advertisements or send recordings from the interactive instrument to Mux. The comparison player does not offer a file download; a public stream can still be inspected or recorded. This is not a DRM or copy-protection system.
