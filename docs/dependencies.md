# Dependencies

CMake pins JUCE 8.0.8 and WavPack 5.8.1 by archive digest. minimp3 is pinned to commit `8e80fbdd10970cdb93afc9d0f7ce6631537ee787`. The shipped modules, code notices, license texts and source download are listed in [third-party notices](../THIRD_PARTY_NOTICES.md).

The Apple and Microsoft platform SDKs and compilers are build prerequisites and are not redistributed. Blender is used for visual authoring, not required to run the plug-in. Do not infer the VST3 SDK license from a newer release: this build uses the SDK included with its pinned JUCE dependency.

On a dependency update, review the precise upstream revision, its nested codecs and licenses, then rebuild and retest actual WAV exports and the installer.
