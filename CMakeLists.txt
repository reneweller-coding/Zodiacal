# Zodiacal: the granular synth of the family -- hundreds of thousands of grains of Noctuary's sample library, each
# chosen on the GPU to fit the harmony, the brightness and the noisiness asked for (docs/PLAN.md). The code keeps the
# folder's working name (namespace granular, GRANULAR_ options), as Empyrean's keeps `additiv`.
#
# Layout:
#   Core/          the engine (static library GranularCore): the corpus, the GPU grains (CUDA), the instrument around
#                  them, and the modules borrowed from Empyrean (tuning, conductor, effects); no JUCE
#   Tools/render   zodi_render: the instrument offline, a preset or a chord into a WAV, and its loudness
#   Tools/corpus   make_catalog.py: Noctuary's catalogue as Core/src/Catalog.inc
#   Tools/presets  make_presets.py: the factory bank as Core/src/Presets.inc
#   Tools/renderapp  Zodiacal Journeys: the journeys rendered into files, a small program (needs JUCE)
#   Tools/manual   make_manual.py: docs/manual from the same texts as the panel's help
#   Tests/         granular_selftest, granular_loadtest (the loader, a failing card, your own recordings),
#                  granular_journeytest (the plug-in's journey against the renderers')
#   Plugin/        JUCE VST3 + Standalone
#
# Built with CUDA 13.4 for the RTX 5090 (Blackwell, sm_120), as Empyrean. Windows only for now.
cmake_minimum_required(VERSION 3.30)
project(Zodiacal VERSION 1.2.0 LANGUAGES C CXX CUDA)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Family.cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CUDA_STANDARD 20)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)
if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    set(CMAKE_CUDA_ARCHITECTURES 120)
endif()
add_compile_definitions(GRANULAR_VERSION="${PROJECT_VERSION}")

option(GRANULAR_BUILD_TOOLS "Build zodi_render and the tests" ON)
option(GRANULAR_BUILD_PLUGIN "Build the JUCE plugin (VST3 + Standalone)" ON)
option(GRANULAR_AVX2 "Build the C++ of the core with AVX2 + FMA (the effects' vector paths)" ON)
option(GRANULAR_STATIC_RUNTIME "Link the MSVC runtime statically (the release)" OFF)
if(GRANULAR_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(GRANULAR_JUCE_TAG "9.0.1" CACHE STRING "JUCE git tag to fetch when no local checkout is found")
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
endif()

find_package(CUDAToolkit 13.4 REQUIRED)

# The engine: the corpus and its catalogue, the GPU grains, the instrument, and Empyrean's (Noctuary's) tuning,
# conductor and effects. FLAC through dr_flac (public domain or MIT-0), as in Noctuary and Empyrean.
add_library(GranularCore STATIC
    Core/src/Grains.cu
    Core/src/Catalog.cpp
    Core/src/Corpus.cpp
    Core/src/Params.cpp
    Core/src/Presets.cpp
    Core/src/Recordings.cpp
    Core/src/Sky.cpp
    Core/src/Tuning.cpp
    Core/src/Effects.cpp
    Core/src/Limiter.cpp
    Core/src/Loudness.cpp
    Core/src/Modulation.cpp
    Core/src/Balance.cpp
    Core/src/Floor.cpp
    Core/src/Image.cpp
    Core/src/Blur.cpp
    Core/src/Sun.cpp
    Core/src/Convolution.cpp
    Core/src/Morph.cpp
    Core/src/PresetMap.cpp
    Core/src/Route.cpp
    Core/src/Journeys.cpp
    Core/src/JourneyWalk.cpp
    Core/src/Help.cpp
    Core/src/Cast.cpp
    Core/src/Engine.cpp
    Core/filter/src/Filter.cpp)
# Core/filter: Noctuary's voice filter, byte for byte (plan I phase 2, 04.12.2026; Tools/family/sync_filter.py)
target_include_directories(GranularCore PUBLIC Core/include Core/filter PRIVATE ThirdParty/dr_libs)
target_compile_definitions(GranularCore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:_WIN32_WINNT=0x0A00 UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS>)
target_compile_options(GranularCore PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:-lineinfo --Werror cross-execution-space-call -Xcompiler=/wd4211>
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<BOOL:${GRANULAR_AVX2}>>:/arch:AVX2>
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive->)
target_link_libraries(GranularCore PUBLIC CUDA::cudart_static avrt)
set_target_properties(GranularCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(GRANULAR_BUILD_TOOLS)
    enable_testing()
    family_doccheck()

    # zodi_render: the instrument offline -- a preset with its conductor, or a chord, into a 24-bit WAV.
    add_executable(zodi_render Tools/render/main.cpp)
    target_compile_options(zodi_render PRIVATE /W4 /permissive-)
    target_link_libraries(zodi_render PRIVATE GranularCore)
    target_link_options(zodi_render PRIVATE /STACK:8388608)
    family_bin(zodi_render)

    # granular_brain_audit: the conductors and the figures without the card (Engine::auditConductor), for
    # Tools/audit/music_audit.py (20.11.2026, after Empyrean's additiv_brain_audit).
    add_executable(granular_brain_audit Tools/render/brain_audit.cpp)
    target_compile_options(granular_brain_audit PRIVATE /W4 /permissive-)
    target_link_libraries(granular_brain_audit PRIVATE GranularCore)
    target_link_options(granular_brain_audit PRIVATE /STACK:8388608)
    family_bin(granular_brain_audit)

    add_executable(granular_selftest Tests/selftest.cpp)
    target_compile_options(granular_selftest PRIVATE /W4 /permissive-)
    target_link_libraries(granular_selftest PRIVATE GranularCore)
    target_link_options(granular_selftest PRIVATE /STACK:8388608)
    add_test(NAME selftest COMMAND granular_selftest)

    # granular_loadtest: the loader's thread and the card, a failing card, missing recordings, the player's own
    # recordings, a strand's choice (25.12.2026). On the card, about two minutes.
    add_executable(granular_loadtest Tests/loadtest.cpp)
    target_compile_options(granular_loadtest PRIVATE /W4 /permissive-)
    target_compile_definitions(granular_loadtest PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(granular_loadtest PRIVATE GranularCore)
    target_link_options(granular_loadtest PRIVATE /STACK:8388608)
    add_test(NAME loadtest COMMAND granular_loadtest)

    # The conductor is the family's (20.11.2026, plan A1): Core/include/granular/ClusterBrain.h is generated from
    # Tools/family/ClusterBrain.h.in (home of record: Noctuary's repository) and never edited by hand.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME brain_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_brain.py"
                 --check "${CMAKE_SOURCE_DIR}/Core/include/granular/ClusterBrain.h" --product granular)
        # What the family shares (24.12.2026): the files Tools/family/sync_shared.py copies from their one home, and the
        # values of Constants.h (sample rate, reference pitch, pi), written nowhere else. A second each.
        add_test(NAME shared_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_shared.py"
                 --check)
        add_test(NAME constants_once COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/check_constants.py")
        # Noctuary's voice filter (plan I phase 2): Core/filter must be Noctuary's files byte for byte
        add_test(NAME filter_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_filter.py"
                 --check)
        # The music audit (Tools/audit/music_audit.py, 21.11.2026, Empyrean's e0efcc7): the conductors and the figures
        # of 200 presets for an hour each, without the card (granular_brain_audit), against Tests/golden/
        # music_audit.json. Labelled slow: about five minutes on two processes.
        add_test(NAME music_audit COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/audit/music_audit.py"
                 --check "${CMAKE_SOURCE_DIR}/Tests/golden/music_audit.json" --exe "$<TARGET_FILE:granular_brain_audit>"
                 --jobs 2)
        set_tests_properties(music_audit PROPERTIES LABELS "slow" TIMEOUT 3600)
    endif()
endif()

# The plugin. JUCE from ThirdParty/JUCE, else from a sibling's checkout, else fetched (cmake/Family.cmake).
if(GRANULAR_BUILD_PLUGIN)
    family_juce(${GRANULAR_JUCE_TAG})
    add_subdirectory(Plugin)
    # Zodiacal Journeys: the journeys rendered into WAV, FLAC, Ogg Vorbis or MP3, faster than real time (25.12.2026), on
    # the family's render app (Tools/renderapp/RenderKit.h).
    add_subdirectory(Tools/renderapp)
    if(GRANULAR_BUILD_TOOLS)
        # A journey's step in the plug-in and in the renderers: the same notes (JourneyWalk.h). Links the plug-in's shared
        # code (juce_add_plugin makes Zodiacal that library, JUCE in it) and sees the headers as it does: its own folders
        # and definitions, so that JUCE is neither built twice nor with other switches. Needs the card.
        add_executable(granular_journeytest Tests/journeytest.cpp)
        target_link_libraries(granular_journeytest PRIVATE Zodiacal GranularCore)
        target_compile_definitions(granular_journeytest PRIVATE $<TARGET_PROPERTY:Zodiacal,COMPILE_DEFINITIONS>)
        target_include_directories(granular_journeytest PRIVATE Plugin $<TARGET_PROPERTY:Zodiacal,INCLUDE_DIRECTORIES>)
        target_compile_options(granular_journeytest PRIVATE /W4 /permissive-)
        target_link_options(granular_journeytest PRIVATE /STACK:67108864)
        add_test(NAME journeytest COMMAND granular_journeytest)
        # any value but 1: a test's run, which leaves the player's settings out and is still to be heard (1 silences it)
        set_tests_properties(journeytest PROPERTIES LABELS "audio" TIMEOUT 600 ENVIRONMENT "GRANULAR_MUTE=0")
        set(GRANULAR_PLUGINVAL "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/pluginval/pluginval.exe")
        if(NOT EXISTS "${GRANULAR_PLUGINVAL}")
            set(GRANULAR_PLUGINVAL "${CMAKE_CURRENT_SOURCE_DIR}/../BerlinSchoolGenerator/ThirdParty/pluginval/pluginval.exe")
        endif()
        if(EXISTS "${GRANULAR_PLUGINVAL}")
            add_test(NAME pluginval COMMAND "${GRANULAR_PLUGINVAL}" --strictness-level 10 --timeout-ms 900000
                     --validate "$<TARGET_FILE_DIR:Zodiacal_VST3>/../..")
            set_tests_properties(pluginval PROPERTIES LABELS "audio;slow")
        endif()
    endif()
endif()
