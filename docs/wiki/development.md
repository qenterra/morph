# Development

To reproduce a **released 1.0.0 binary**, download its matching full corresponding-source archive from the [release](https://github.com/QenTerra/morph/releases/tag/v1.0.0). The tagged tree and the supplemental AU and Windows source bundles are not interchangeable build snapshots. Use the archive identified for the format you need, with its pinned dependencies.

To work on **Morph 1.1.0**, build the current source, not a 1.0.0 archive. Follow the [build guide](https://github.com/QenTerra/morph/blob/main/docs/development.md) to configure CMake, then select the instrument target:

| Target | Output |
| --- | --- |
| `MorphInstrument_VST3` | VST3 instrument |
| `MorphInstrument_AU` (macOS) | AU MusicDevice instrument |

The instrument artifacts are written under `src/instrument/MorphInstrument_artefacts/` in the build directory. Its bundle filenames, `Morph 1.1.vst3` (macOS and Windows), `Morph 1-1.vst3` (Linux) and `Morph 1.1.component` (macOS), allow coexistence with the original effect; both display as Morph in the host. Building does not install a plug-in or change any saved session. The original effect has separate targets and identifiers.

**Linux:** VST3 is a planned 1.1.0 release target. The source supports the VST3 build target; see [Linux development build instructions](https://github.com/QenTerra/morph/blob/main/docs/development.md#linux-110-development-target) for requirements and a manual test installation. Linux AU is not a target and no Linux binary is included in the 1.0.0 release.

The [test guide](https://github.com/QenTerra/morph/blob/main/docs/testing.md) covers verification; the [instrument tests](https://github.com/QenTerra/morph/tree/main/tests) include analysis, hybrid rendering, MIDI voices, editor behavior and preset handling. A passing test run is not a host or platform compatibility guarantee.

- [Editable artwork](https://github.com/QenTerra/morph/blob/main/artwork/readme.md)
- [Dependency notices](https://github.com/QenTerra/morph/blob/main/THIRD_PARTY_NOTICES.md)
- [Public website source](https://github.com/QenTerra/morph/tree/main/website)
- [Release process](release-process.md)

For the Linux x86-64 preview, see the [packaging and host verification guide](https://github.com/QenTerra/morph/blob/main/packaging/linux/readme.md). The public Linux release is not yet available.
