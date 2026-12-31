# Keep the instrument's visual assets separate from those of the original effect.
set(instrumentSharedArt ${motionArt})
list(FILTER instrumentSharedArt EXCLUDE REGEX "/dial-[^/]+-poses[.]png$")
file(GLOB instrumentArt CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*.png")
# Source artwork is retained, but all four physical keys now use the shared
# transport strips. Alignment, Link and file actions are digital controls.
list(FILTER instrumentArt EXCLUDE REGEX "/cap-[^/]+[.]png$")
juce_add_binary_data(MorphInstrumentSkinData HEADER_NAME MorphSkinData.h NAMESPACE MorphSkinData
    SOURCES ${skinArt} ${instrumentSharedArt} ${instrumentArt})

# The approved native icon is included as a real macOS bundle resource.
# On Windows JUCE generates its native icon resource from the same artwork.
set(morphIconArgs)
set(morphIconPlist "")
# Steinberg's Linux module loader strips a filename extension from the
# bundle stem again. Do not put an additional dot in the ELF bundle basename.
set(morphBundleName "Morph 1.1")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(morphBundleName "Morph 1-1")
endif()
if(APPLE)
    set(morphIconPlist "<key>CFBundleIconFile</key><string>morph.icns</string>")
elseif(WIN32)
    list(APPEND morphIconArgs ICON_BIG "${PROJECT_SOURCE_DIR}/docs/images/morph-icon.png")
endif()
add_library(MorphInstrumentDSP STATIC analysis.cpp hybrid.cpp voice-engine.cpp)
target_include_directories(MorphInstrumentDSP PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/src")
juce_add_plugin(MorphInstrument VERSION 1.1.0 COMPANY_NAME QenTerra BUNDLE_ID com.qenterra.morph.instrument
    PLUGIN_MANUFACTURER_CODE Qent PLUGIN_CODE QmI1
    # The bundle basename is deliberately distinct from the original Morph 1.0.
    PRODUCT_NAME "${morphBundleName}" PLUGIN_NAME "Morph"
    AU_EXPORT_PREFIX Morph_InstrumentAU
    ${morphIconArgs}
    PLIST_TO_MERGE "<plist><dict><key>CFBundleName</key><string>Morph</string><key>CFBundleDisplayName</key><string>Morph</string>${morphIconPlist}</dict></plist>"
    DESCRIPTION "Playable one-result spectral morphing instrument"
    IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE FORMATS ${formats})
target_sources(MorphInstrument PRIVATE processor.cpp presets/preset.cpp presets/library.cpp ui/editor.cpp ../io/codec.cpp ../ui/crt-optics.cpp ../ui/blender-skin.cpp)
target_compile_definitions(MorphInstrument PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=0 JUCE_REPORT_APP_USAGE=0
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
target_include_directories(MorphInstrument PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(MorphInstrument PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_cryptography WavPack::WavPack MorphInstrumentSkinData MorphInstrumentDSP)
if(APPLE)
    target_link_options(MorphInstrument_VST3 PRIVATE "LINKER:-exported_symbol,_GetPluginFactory" "LINKER:-exported_symbol,_bundleEntry" "LINKER:-exported_symbol,_bundleExit")
    target_link_options(MorphInstrument_AU PRIVATE "LINKER:-exported_symbol,_Morph_InstrumentAUFactory" "LINKER:-exported_symbol,_JuceAUFactory")
    set(morphIcon "${PROJECT_SOURCE_DIR}/packaging/assets/morph.icns")
    set_source_files_properties("${morphIcon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    foreach(t MorphInstrument_VST3 MorphInstrument_AU)
        target_sources(${t} PRIVATE "${morphIcon}")
        # Relink and re-seal even on an icon/Info.plist-only incremental change.
        get_target_property(morphInfoPlist ${t} MACOSX_BUNDLE_INFO_PLIST)
        set_property(TARGET ${t} APPEND PROPERTY LINK_DEPENDS "${morphIcon}" "${morphInfoPlist}")
        add_custom_command(TARGET ${t} POST_BUILD COMMAND /usr/bin/codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:${t}>" VERBATIM)
    endforeach()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(MorphInstrument_VST3 PRIVATE "LINKER:--version-script,${PROJECT_SOURCE_DIR}/packaging/linux/vst3-exports.map")
endif()
if(MORPH_BUILD_TESTS)
    add_executable(morph-instrument-voices-test "${PROJECT_SOURCE_DIR}/tests/instrument-voices.cpp" voice-engine.cpp)
    target_compile_definitions(morph-instrument-voices-test PRIVATE MORPH_TEST_SYNTH)
    add_test(NAME instrument.voices COMMAND morph-instrument-voices-test)
    foreach(module analysis hybrid timing processor editor about source-edit)
        if(EXISTS "${PROJECT_SOURCE_DIR}/tests/instrument-${module}.cpp")
            add_executable(morph-instrument-${module}-test "${PROJECT_SOURCE_DIR}/tests/instrument-${module}.cpp")
            if(module STREQUAL "processor" OR module STREQUAL "editor" OR module STREQUAL "about")
                target_link_libraries(morph-instrument-${module}-test PRIVATE MorphInstrument MorphInstrumentSkinData)
                target_include_directories(morph-instrument-${module}-test PRIVATE "${juce_SOURCE_DIR}/modules")
            else()
                target_link_libraries(morph-instrument-${module}-test PRIVATE MorphInstrumentDSP)
            endif()
            if(module STREQUAL "hybrid")
                target_compile_definitions(morph-instrument-hybrid-test PRIVATE MORPH_TEST_SOURCE_ANALYSIS)
            endif()
            add_test(NAME instrument.${module} COMMAND morph-instrument-${module}-test)
        endif()
    endforeach()
    foreach(module voices analysis hybrid timing processor editor about source-edit)
        if(TARGET morph-instrument-${module}-test)
            if(MSVC)
                target_compile_options(morph-instrument-${module}-test PRIVATE /UNDEBUG)
            else()
                target_compile_options(morph-instrument-${module}-test PRIVATE -UNDEBUG)
            endif()
        endif()
    endforeach()
    foreach(module preset-codec preset-library)
        add_executable(morph-instrument-${module}-test "${PROJECT_SOURCE_DIR}/tests/instrument-${module}.cpp")
        target_link_libraries(morph-instrument-${module}-test PRIVATE MorphInstrument)
        target_include_directories(morph-instrument-${module}-test PRIVATE "${juce_SOURCE_DIR}/modules")
        if(MSVC)
            target_compile_options(morph-instrument-${module}-test PRIVATE /UNDEBUG)
        else()
            target_compile_options(morph-instrument-${module}-test PRIVATE -UNDEBUG)
        endif()
        add_test(NAME instrument.${module} COMMAND morph-instrument-${module}-test)
    endforeach()
    add_executable(morph-instrument-preset-independent-test "${PROJECT_SOURCE_DIR}/tests/instrument-preset-independent.cpp")
    target_link_libraries(morph-instrument-preset-independent-test PRIVATE MorphInstrument)
    target_include_directories(morph-instrument-preset-independent-test PRIVATE "${juce_SOURCE_DIR}/modules")
    add_test(NAME instrument.preset-independent COMMAND morph-instrument-preset-independent-test)
endif()
