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

# The validation hosts are tools, not dependencies of the plug-ins they load.
# Import exact reference binaries or build them independently of the product.
if(TARGET Converse_VST3 AND TARGET Converse_CLAP)
  if(CONVERSE_HOST_DIR)
    foreach(host converse_clap_ports converse_session_host)
      set(binary "${CONVERSE_HOST_DIR}/${host}${CMAKE_EXECUTABLE_SUFFIX}")
      if(NOT EXISTS "${binary}" OR IS_DIRECTORY "${binary}")
        message(FATAL_ERROR "Missing reference host: ${binary}")
      endif()
      add_executable(${host} IMPORTED)
      set_property(TARGET ${host} PROPERTY IMPORTED_LOCATION "${binary}")
    endforeach()
  else()
    add_executable(converse_clap_ports plugin/ClapPorts.cpp)
    target_link_libraries(converse_clap_ports PRIVATE clap-core ${CMAKE_DL_LIBS})
    converse_enable_warnings(converse_clap_ports)

    add_executable(converse_session_host EXCLUDE_FROM_ALL plugin/SessionHost.cpp)
    target_link_libraries(converse_session_host PRIVATE converse_engine juce::juce_audio_processors_headless)
    target_compile_definitions(converse_session_host PRIVATE JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}> JUCE_PLUGINHOST_VST3=1
      JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    add_custom_target(converse_reference_hosts DEPENDS converse_session_host converse_clap_ports)
  endif()

  if(APPLE)
    set(clap_path "$<TARGET_BUNDLE_DIR:Converse_CLAP>")
  else()
    set(clap_path "$<TARGET_FILE:Converse_CLAP>")
  endif()
  add_test(NAME clap_ports COMMAND converse_clap_ports "$<TARGET_FILE:Converse_CLAP>" "${clap_path}")

  option(CONVERSE_PORTABILITY_TESTS "Register standalone binary checks for CI" OFF)
  if(CONVERSE_PORTABILITY_TESTS)
    add_custom_target(converse_portability ALL DEPENDS Converse_VST3 Converse_CLAP converse_quick_smoke)
    if(TARGET converse_reference_hosts)
      add_dependencies(converse_portability converse_reference_hosts)
    endif()
    get_target_property(vst_path Converse_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME vst3_session COMMAND converse_session_host "${vst_path}" --vst3-only)
    add_test(NAME native_smoke COMMAND converse_quick_smoke)
    set_tests_properties(vst3_session clap_ports native_smoke PROPERTIES LABELS portability)
    if(APPLE)
      add_dependencies(converse_portability Converse_AU converse_plugin_tests)
      add_test(NAME native_editor_and_processor COMMAND converse_plugin_tests)
      add_test(NAME au_signature COMMAND codesign --verify --strict "$<TARGET_BUNDLE_DIR:Converse_AU>")
      set_tests_properties(native_editor_and_processor au_signature PROPERTIES LABELS portability)
    endif()
  endif()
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
