# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.22)

project(Converse VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/ConverseWarnings.cmake)

add_subdirectory(engine)
add_subdirectory(tools)

# Standalone CI smoke test. No Catch2, JUCE or submodules required.
add_executable(converse_quick_smoke EXCLUDE_FROM_ALL tests/engine/QuickSmoke.cpp)
target_link_libraries(converse_quick_smoke PRIVATE converse_engine)
converse_enable_warnings(converse_quick_smoke)

option(CONVERSE_BUILD_PLUGIN "Build the JUCE plug-in formats" ON)
set(CONVERSE_HOST_DIR "" CACHE PATH "Directory containing prebuilt converse_session_host and converse_clap_ports executables")
if(CONVERSE_BUILD_PLUGIN)
  include(cmake/ConverseJUCE.cmake)
  add_subdirectory(libs/clap-juce-extensions)
  foreach(dep clap_juce_extensions clap clap-helpers)
    set_property(TARGET ${dep} APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "$<TARGET_PROPERTY:${dep},INTERFACE_INCLUDE_DIRECTORIES>")
  endforeach()
  add_subdirectory(plugin)
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
