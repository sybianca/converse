# SPDX-License-Identifier: AGPL-3.0-only
# Offline tools. They share small libraries with the tests, so that measurements and renders use the same code.
function(converse_tool_library name)
  add_library(${name} STATIC ${ARGN})
  target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_features(${name} PUBLIC cxx_std_20)
  converse_enable_warnings(${name})
endfunction()

converse_tool_library(converse_wav Wav.cpp)
converse_tool_library(converse_sources Sources.cpp)
converse_tool_library(converse_loudness Loudness.cpp)

converse_tool_library(converse_render_core RenderCore.cpp)
target_link_libraries(converse_render_core PUBLIC converse_engine converse_wav)

add_executable(converse-render Render.cpp)
target_link_libraries(converse-render PRIVATE converse_render_core converse_loudness)

add_executable(converse-sources SourcesMain.cpp)
target_link_libraries(converse-sources PRIVATE converse_sources converse_wav)

add_executable(converse-match MatchMain.cpp)
target_link_libraries(converse-match PRIVATE converse_loudness converse_wav)

add_executable(converse-interp-bench InterpolationBench.cpp)
target_include_directories(converse-interp-bench PRIVATE ${CMAKE_SOURCE_DIR}/engine)

add_executable(converse-load LoadBench.cpp)
target_link_libraries(converse-load PRIVATE converse_engine converse_sources)

foreach(tool converse-load converse-render converse-sources converse-match converse-interp-bench)
  converse_enable_warnings(${tool})
endforeach()

add_executable(converse-factory-render FactoryRender.cpp)
target_link_libraries(converse-factory-render PRIVATE converse_render_core converse_loudness)
converse_enable_warnings(converse-factory-render)
