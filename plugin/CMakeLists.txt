# SPDX-License-Identifier: AGPL-3.0-only
set(formats VST3)
if(APPLE)
  list(APPEND formats AU)
endif()
juce_add_plugin(Converse
  COMPANY_NAME "Confine Project" PRODUCT_NAME Converse
  BUNDLE_ID org.confine.converse PLUGIN_MANUFACTURER_CODE Cnfp PLUGIN_CODE Cnvs
  FORMATS ${formats} VST3_CATEGORIES Fx Delay
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Converse PRIVATE Processor.cpp Parameters.cpp Session.cpp SessionEditor.cpp)
target_compile_definitions(Converse PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Converse PRIVATE converse_engine clap_juce_extensions juce::juce_audio_processors
  PUBLIC juce::juce_recommended_config_flags)
include(${CMAKE_SOURCE_DIR}/cmake/ConverseClap.cmake)
clap_juce_extensions_plugin(TARGET Converse CLAP_ID org.confine.converse CLAP_FEATURES audio-effect delay stereo mono)

# JUCE compiles its modules in this target too. Restrict strict warnings to our sources.
if(MSVC)
  set(plugin_warnings /W4 /WX /utf-8)
else()
  set(plugin_warnings -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
endif()
set_source_files_properties(Processor.cpp Parameters.cpp Session.cpp SessionEditor.cpp PROPERTIES COMPILE_OPTIONS "${plugin_warnings}")

if(APPLE)
  # Local development bundles need a resource seal as well as a signed executable.
  foreach(format AU CLAP VST3)
    add_custom_command(TARGET Converse_${format} POST_BUILD
      COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:Converse_${format}>"
      VERBATIM)
  endforeach()
endif()
