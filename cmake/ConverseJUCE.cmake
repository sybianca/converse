# SPDX-License-Identifier: AGPL-3.0-only
# Import a host-native juceaide from the exact pinned JUCE checkout in CI.
# Normal developer builds keep JUCE's own bootstrap.
set(CONVERSE_JUCEAIDE "" CACHE FILEPATH "Prebuilt juceaide for this host")
if(CONVERSE_JUCEAIDE)
  if(NOT EXISTS "${CONVERSE_JUCEAIDE}")
    message(FATAL_ERROR "Missing juceaide: ${CONVERSE_JUCEAIDE}")
  endif()
  execute_process(COMMAND "${CONVERSE_JUCEAIDE}" version
    RESULT_VARIABLE status OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Cannot run juceaide: ${CONVERSE_JUCEAIDE}")
  endif()
  file(STRINGS "libs/JUCE/CMakeLists.txt" juce_project REGEX "^project[(]JUCE VERSION ")
  string(REGEX MATCH "[0-9]+[.][0-9]+[.][0-9]+" expected_version "${juce_project}")
  if(NOT version STREQUAL "JUCE v${expected_version}")
    message(FATAL_ERROR "Expected juceaide ${expected_version}, got ${version}")
  endif()
  message(STATUS "Using prebuilt juceaide ${version}")
  set(JUCE_MODULES_ONLY ON)
  add_subdirectory(libs/JUCE)
  unset(JUCE_MODULES_ONLY)
  add_executable(juceaide IMPORTED GLOBAL)
  set_property(TARGET juceaide PROPERTY IMPORTED_LOCATION "${CONVERSE_JUCEAIDE}")
  add_executable(juce::juceaide ALIAS juceaide)
  include(libs/JUCE/extras/Build/CMake/JUCEUtils.cmake)
else()
  add_subdirectory(libs/JUCE)
endif()

# Export the host path without assuming the layout of JUCE's nested build.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/juceaide-path.txt" CONTENT "$<TARGET_FILE:juceaide>")
