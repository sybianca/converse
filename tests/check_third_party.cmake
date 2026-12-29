# SPDX-License-Identifier: AGPL-3.0-only
# Adapted from Confine, tests/check_third_party.cmake (commit 1b2580a), AGPL-3.0-only.
# CNVS-10: THIRD_PARTY.md names every dependency and copied file, the Catch2 pin matches the submodule,
# the licence is the AGPL, and the build does not reach into a sibling project.
# Run as: cmake -DROOT=<repo> -P check_third_party.cmake
set(catch2Commit 08092139210881f01a34e60c5f2fd6afa0ea4024)
file(READ "${ROOT}/THIRD_PARTY.md" notices)

# Name, version and licence must sit on the same line, so that another entry cannot satisfy them.
foreach(entry
    "Catch2[^\n]*3\\.16\\.1[^\n]*${catch2Commit}[^\n]*BSL-1\\.0"
    "IBM Plex Sans[^\n]*OFL-1\\.1")
  if(NOT notices MATCHES "${entry}")
    message(FATAL_ERROR "THIRD_PARTY.md has no line matching: ${entry}")
  endif()
endforeach()

# Every file that declares itself adapted from elsewhere is named by its path.
file(GLOB_RECURSE adaptable RELATIVE "${ROOT}" "${ROOT}/engine/*" "${ROOT}/plugin/*" "${ROOT}/tools/*" "${ROOT}/tests/*")
set(unlisted "")
foreach(f IN LISTS adaptable)
  if(NOT f MATCHES "\\.(c|cpp|h|hpp|mm|cmake|mjs|js|py|sh|txt)$")
    continue()
  endif()
  file(READ "${ROOT}/${f}" text)
  # Keep the first six lines only.
  string(REGEX MATCH "^([^\n]*\n?)([^\n]*\n?)([^\n]*\n?)([^\n]*\n?)([^\n]*\n?)([^\n]*\n?)" head "${text}")
  if(head MATCHES "dapted from")
    string(FIND "${notices}" "${f}" pos)
    if(pos EQUAL -1)
      list(APPEND unlisted "${f}")
    endif()
  endif()
endforeach()
if(unlisted)
  string(JOIN "\n  " list ${unlisted})
  message(FATAL_ERROR "adapted files not named in THIRD_PARTY.md:\n  ${list}")
endif()

# The pinned commit is the checked-out submodule. A source archive has no .git and nothing to compare.
find_program(GIT_PROGRAM git)
if(GIT_PROGRAM AND EXISTS "${ROOT}/.git")
  execute_process(COMMAND "${GIT_PROGRAM}" -C "${ROOT}" submodule status --recursive
    OUTPUT_VARIABLE status RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "git submodule status failed: ${rc}")
  endif()
  # The leading space excludes "+" (another commit than recorded) and "-" (not initialised).
  if(NOT status MATCHES "(^|\n) ${catch2Commit} libs/Catch2")
    message(FATAL_ERROR "libs/Catch2 is not recorded and checked out at ${catch2Commit}:\n${status}")
  endif()
  if(PLUGIN)
    foreach(path JUCE clap-juce-extensions clap-juce-extensions/clap-libs/clap clap-juce-extensions/clap-libs/clap-helpers)
      if(NOT status MATCHES "(^|\n) ([0-9a-f]+) libs/${path}( |\n|$)")
        message(FATAL_ERROR "Uninitialised or mismatched plugin dependency: libs/${path}")
      endif()
      string(FIND "${notices}" "${CMAKE_MATCH_2}" location)
      if(location EQUAL -1)
        message(FATAL_ERROR "Missing pin for libs/${path} in THIRD_PARTY.md")
      endif()
    endforeach()
  endif()
endif()

file(READ "${ROOT}/LICENSE" license)
if(NOT license MATCHES "GNU AFFERO GENERAL PUBLIC LICENSE")
  message(FATAL_ERROR "LICENSE is not the GNU AGPL")
endif()

# No source or build file names a sibling project or a personal directory. This script is exempt:
# it has to spell out what it forbids.
file(GLOB_RECURSE sources RELATIVE "${ROOT}"
  "${ROOT}/engine/*" "${ROOT}/plugin/*" "${ROOT}/tools/*" "${ROOT}/tests/*" "${ROOT}/cmake/*")
list(APPEND sources CMakeLists.txt CMakePresets.json)
list(REMOVE_ITEM sources tests/check_third_party.cmake)
set(offending "")
foreach(f IN LISTS sources)
  if(NOT f MATCHES "\\.(c|cpp|h|hpp|mm|cmake|mjs|js|py|sh|json|txt)$" OR NOT EXISTS "${ROOT}/${f}")
    continue()
  endif()
  file(READ "${ROOT}/${f}" text)
  if(text MATCHES "\\.\\.[/\\\\]+(confine|contort|convect)" OR text MATCHES "/Users/")
    list(APPEND offending "${f}")
  endif()
endforeach()
if(offending)
  string(JOIN "\n  " list ${offending})
  message(FATAL_ERROR "path to a sibling project or personal directory in:\n  ${list}")
endif()
message(STATUS "THIRD_PARTY.md, LICENSE, submodule pin and paths consistent")
