cmake_minimum_required(VERSION 3.24)
project(Morph VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(MORPH_BUILD_TESTS "Build Morph verification programs" ON)
include(FetchContent)
# Override with FETCHCONTENT_SOURCE_DIR_JUCE / _WAVPACK for offline builds.
FetchContent_Declare(JUCE URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.8
    URL_HASH SHA256=08abd711eb0345972974d589648f5c8829cb478bc513ddb34836664b0b36d152 DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(WavPack URL https://codeload.github.com/dbry/WavPack/tar.gz/refs/tags/5.8.1
    URL_HASH SHA256=1228dda992cf70ddda278d0a7ead410cfa8ea7f29ba23da7c6fdcbefb74ca363 DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WAVPACK_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(WAVPACK_ENABLE_DSD OFF CACHE BOOL "" FORCE)
set(WAVPACK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(WAVPACK_INSTALL_CMAKE_MODULE OFF CACHE BOOL "" FORCE)
set(WAVPACK_INSTALL_PKGCONFIG_MODULE OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(JUCE WavPack)
set(formats VST3)
if(APPLE)
    list(APPEND formats AU)
endif()
juce_add_plugin(Morph COMPANY_NAME QenTerra BUNDLE_ID com.qenterra.morph
    PLUGIN_MANUFACTURER_CODE Qent PLUGIN_CODE Qm01
    PRODUCT_NAME "Morph" PLUGIN_NAME "Morph"
    DESCRIPTION "Directional sample morphing and WAV export"
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Generator
    VST3_CATEGORIES Fx Generator
    COPY_PLUGIN_AFTER_BUILD FALSE FORMATS ${formats})
set(skinParts
    about-plate.png badge.png chassis-720.png chassis-900.png
    control-rail.png crt-body-empty-right.png crt-body-empty.png crt-body-right.png
    crt-body.png crt-glass-right.png crt-glass.png
    led-error.png led-off.png led-ready.png
)
# Each action and dynamic legend has its own UV-bound artwork. Globbing also
# retriggers configuration when the asset studio exports a new state strip.
file(GLOB motionArt CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/assets/blender/cap-*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/assets/blender/dial-*-poses.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/assets/blender/crt-phosphor-motion.png")
list(TRANSFORM skinParts PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/assets/blender/" OUTPUT_VARIABLE skinArt)
juce_add_binary_data(MorphSkinData HEADER_NAME MorphSkinData.h NAMESPACE MorphSkinData
    SOURCES ${skinArt} ${motionArt})
target_sources(Morph PRIVATE src/model.h src/engine/morph-processor.cpp src/dsp/morph-dsp.cpp
    src/io/codec.cpp src/ui/morph-editor.cpp src/ui/crt-optics.cpp src/ui/blender-skin.cpp)
target_include_directories(Morph PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(Morph PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=0 JUCE_REPORT_APP_USAGE=0
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
target_link_libraries(Morph PRIVATE juce::juce_audio_processors juce::juce_audio_formats WavPack::WavPack MorphSkinData)
if(MORPH_BUILD_TESTS)
    enable_testing()
    foreach(test codec signal interface export)
        add_executable(morph-${test}-tests tests/${test}-tests.cpp)
        target_compile_definitions(morph-${test}-tests PRIVATE MORPH_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
        target_include_directories(morph-${test}-tests PRIVATE ${juce_SOURCE_DIR}/modules ${wavpack_SOURCE_DIR}/include)
        target_link_libraries(morph-${test}-tests PRIVATE Morph)
        add_test(NAME morph.${test} COMMAND morph-${test}-tests)
    endforeach()
endif()

# JUCE writes moduleinfo.json after linking the VST3. Seal the finished bundle,
# not the binary before its manifest is created. This is local ad-hoc signing.
if(APPLE)
    foreach(target Morph_VST3 Morph_AU)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND /usr/bin/codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:${target}>"
            VERBATIM)
    endforeach()
endif()

# The instrument is a separate plug-in class; old sessions keep the original effect.
add_subdirectory(src/instrument)
