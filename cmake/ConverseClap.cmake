# SPDX-License-Identifier: AGPL-3.0-only
# The pinned wrapper has no port configuration hook and assumes every state load succeeds.
# Adapt only the build copy. Fail at configure time if an upstream change invalidates a hook.
get_target_property(clap_root clap_juce_sources CLAP_JUCE_SOURCE_DIR)
set(wrapper "${clap_root}/src/wrapper/clap-juce-wrapper.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${wrapper}")
file(READ "${wrapper}" code)
function(replace_wrapper_section begin end replacement)
  string(FIND "${code}" "${begin}" first)
  string(FIND "${code}" "${end}" last)
  if(first LESS 0 OR last LESS_EQUAL first)
    message(FATAL_ERROR "Review the CLAP adapter at ${begin}")
  endif()
  string(SUBSTRING "${code}" 0 ${first} prefix)
  string(SUBSTRING "${code}" ${last} -1 suffix)
  set(code "${prefix}${replacement}${suffix}" PARENT_SCOPE)
endfunction()

replace_wrapper_section("const auto busDefaultLayout = bus->getDefaultLayout();" "// For now we only support mono"
  "const auto busDefaultLayout = bus->getCurrentLayout();\n")
replace_wrapper_section("uint32_t audioPortsConfigCount()" "bool implementsNotePorts()"
  "#include \"ClapPorts.h\"\n")
replace_wrapper_section("// JUCE has no way to report an unstream error" "processor->setStateInformation(chunkMemory"
  "if (chunkMemory.getSize() > INT_MAX || !converse::readState(chunkMemory.getData(), (int)chunkMemory.getSize())) return false;\n")
string(REPLACE "#include <clap-juce-extensions/clap-juce-extensions.h>" "#include <clap-juce-extensions/clap-juce-extensions.h>\n#include \"ReadState.h\"" code "${code}")

set(generated "${CMAKE_CURRENT_BINARY_DIR}/ConverseClap.cpp")
if(APPLE)
  set(generated "${CMAKE_CURRENT_BINARY_DIR}/ConverseClap.mm")
endif()
# JUCE 9 needs no legacy Objective-C shim.
file(CONFIGURE OUTPUT "${generated}" CONTENT "@code@" @ONLY)
set_property(TARGET clap_juce_sources PROPERTY INTERFACE_SOURCES "${generated}")
target_include_directories(clap_juce_sources INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
