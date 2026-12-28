# SPDX-License-Identifier: AGPL-3.0-only
add_library(converse_engine STATIC ParamTable.cpp Engine.cpp EchoLoop.cpp Motion.cpp WornModes.cpp)
target_include_directories(converse_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(converse_engine PUBLIC cxx_std_20)
set_target_properties(converse_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
converse_enable_warnings(converse_engine)
