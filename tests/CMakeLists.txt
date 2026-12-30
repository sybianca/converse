# SPDX-License-Identifier: AGPL-3.0-only
add_subdirectory(${CMAKE_SOURCE_DIR}/libs/Catch2 ${CMAKE_BINARY_DIR}/catch2 EXCLUDE_FROM_ALL)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/libs/Catch2/extras)
include(Catch)

# One executable per module: converse_add_tests(<name> SOURCES <files> LIBS <libraries>).
function(converse_add_tests name)
  cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
  add_executable(${name} ${ARG_SOURCES} AllocationGuard.cpp)
  target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/tools ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE ${ARG_LIBS} Catch2::Catch2WithMain)
  set(tmp ${CMAKE_CURRENT_BINARY_DIR}/tmp/${name})
  file(MAKE_DIRECTORY ${tmp})
  target_compile_definitions(${name} PRIVATE CONVERSE_TEST_TMP_DIR="${tmp}")
  converse_enable_warnings(${name})
  catch_discover_tests(${name})
endfunction()

converse_add_tests(converse_param_tests SOURCES engine/ParamTableTests.cpp LIBS converse_engine)
converse_add_tests(converse_dsp_tests SOURCES engine/RampTests.cpp engine/CeilingTests.cpp engine/TempoTests.cpp engine/ConverterTests.cpp)
converse_add_tests(converse_interpolation_tests SOURCES engine/InterpolationTests.cpp)
converse_add_tests(converse_wav_tests SOURCES tools/WavTests.cpp LIBS converse_wav)
converse_add_tests(converse_sources_tests SOURCES tools/SourcesTests.cpp LIBS converse_sources)
converse_add_tests(converse_loudness_tests SOURCES tools/LoudnessTests.cpp LIBS converse_loudness)
converse_add_tests(converse_engine_tests SOURCES engine/DryPathTests.cpp LIBS converse_render_core)

# R01 through the real program: the WAV that comes out at Mix 0 % is the one that went in, byte for byte.
add_test(NAME render_mix_zero_is_the_input
  COMMAND ${CMAKE_COMMAND} -DSOURCES=$<TARGET_FILE:converse-sources> -DRENDER=$<TARGET_FILE:converse-render>
    -DDIR=${CMAKE_CURRENT_BINARY_DIR}/tmp/render -P ${CMAKE_CURRENT_SOURCE_DIR}/check_render.cmake)

converse_add_tests(converse_loop_tests
  SOURCES engine/LoopFiltersTests.cpp engine/HeadPathTests.cpp engine/TimeMoveTests.cpp engine/EchoTests.cpp engine/StabilityTests.cpp
  LIBS converse_render_core converse_sources)

add_test(NAME spdx_headers
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_spdx.cmake)
add_test(NAME third_party_listed
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -DPLUGIN=${CONVERSE_BUILD_PLUGIN} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_third_party.cmake)
converse_add_tests(converse_mode_tests SOURCES engine/ModesTests.cpp LIBS converse_render_core converse_sources converse_loudness)
converse_add_tests(converse_motion_tests SOURCES engine/MotionTests.cpp LIBS converse_render_core converse_sources converse_loudness)
converse_add_tests(converse_stereo_tests SOURCES engine/StereoTests.cpp LIBS converse_render_core converse_sources converse_loudness)
converse_add_tests(converse_transition_tests SOURCES engine/TransitionTests.cpp LIBS converse_render_core converse_sources converse_loudness)
converse_add_tests(converse_sync_tests SOURCES engine/SyncTests.cpp LIBS converse_engine)
converse_add_tests(converse_duck_tests SOURCES engine/DuckTests.cpp LIBS converse_render_core converse_sources)
converse_add_tests(converse_sleep_tests SOURCES engine/SleepTests.cpp LIBS converse_engine converse_sources)
converse_add_tests(converse_robust_tests SOURCES engine/RobustTests.cpp LIBS converse_render_core converse_sources converse_loudness)

if(CMAKE_NM AND NOT MSVC)
  add_test(NAME engine_calls_nothing_forbidden
    COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DLIBRARY=$<TARGET_FILE:converse_engine> -P ${CMAKE_CURRENT_SOURCE_DIR}/check_audio_symbols.cmake)
endif()

if(TARGET Converse)
  converse_add_tests(converse_plugin_tests SOURCES plugin/ProcessorTests.cpp plugin/SessionTests.cpp plugin/FactoryTests.cpp plugin/UserPresetTests.cpp plugin/GestureTests.cpp plugin/EditorTests.cpp
      plugin/GraphTests.cpp plugin/LoopEstimateTests.cpp plugin/GraphScenes.cpp plugin/AccessibilityTests.cpp
    LIBS Converse converse_engine clap_juce_extensions)
  target_include_directories(converse_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
  target_include_directories(converse_plugin_tests SYSTEM PRIVATE ${JUCE_MODULES_DIR})
  target_compile_definitions(converse_plugin_tests PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
endif()

if(TARGET Converse_CLAP AND UNIX)
  add_executable(converse_clap_ports plugin/ClapPorts.cpp)
  target_link_libraries(converse_clap_ports PRIVATE clap-core ${CMAKE_DL_LIBS})
  converse_enable_warnings(converse_clap_ports)
  add_dependencies(converse_clap_ports Converse_CLAP)
  if(APPLE)
    set(clap_path "$<TARGET_BUNDLE_DIR:Converse_CLAP>")
  else()
    set(clap_path "$<TARGET_FILE:Converse_CLAP>")
  endif()
  add_test(NAME clap_ports COMMAND converse_clap_ports "$<TARGET_FILE:Converse_CLAP>" "${clap_path}")
endif()

# Explicit integration check. AU discovery requires the component to be registered.
if(TARGET Converse AND APPLE)
  add_executable(converse_session_host EXCLUDE_FROM_ALL plugin/SessionHost.cpp)
  target_link_libraries(converse_session_host PRIVATE converse_engine juce::juce_audio_processors_headless)
  target_compile_definitions(converse_session_host PRIVATE JUCE_PLUGINHOST_AU=1 JUCE_PLUGINHOST_VST3=1
    JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
endif()

if(TARGET Converse AND APPLE)
  add_executable(converse_voiceover MACOSX_BUNDLE EXCLUDE_FROM_ALL plugin/VoiceOverHost.cpp)
  # Let macOS choose the user's language for native roles and system prompts.
  # The editor's parameter names remain identical to those in the DAW.
  foreach(lang en fr)
    set(strings "plugin/${lang}.lproj/InfoPlist.strings")
    target_sources(converse_voiceover PRIVATE "${strings}")
    set_property(TARGET converse_voiceover APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${strings}")
    set_source_files_properties("${strings}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/${lang}.lproj")
  endforeach()
  set_target_properties(converse_voiceover PROPERTIES OUTPUT_NAME "Converse VoiceOver"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.confine.converse.voiceover"
    MACOSX_BUNDLE_BUNDLE_NAME "Converse VoiceOver")
  target_include_directories(converse_voiceover PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
  target_include_directories(converse_voiceover SYSTEM PRIVATE ${JUCE_MODULES_DIR})
  target_compile_definitions(converse_voiceover PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
  target_link_libraries(converse_voiceover PRIVATE Converse converse_engine clap_juce_extensions)
  converse_enable_warnings(converse_voiceover)
  add_custom_command(TARGET converse_voiceover POST_BUILD
    COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:converse_voiceover>" VERBATIM)
endif()

converse_add_tests(converse_factory_levels SOURCES plugin/FactoryLevels.cpp
  LIBS converse_render_core converse_sources converse_loudness)
