# SPDX-License-Identifier: AGPL-3.0-only
# Adapted from Confine, tests/check_spdx.cmake (commit 1b2580a), AGPL-3.0-only.
# CNVS-10: every source file of the project carries the SPDX header within its first three lines.
# Run as: cmake -DROOT=<repo> -P check_spdx.cmake
# Only the listed directories are searched, so libs/ and build/ are never read. plugin/ and ui/ may not exist.
file(GLOB_RECURSE files RELATIVE "${ROOT}"
  "${ROOT}/engine/*" "${ROOT}/plugin/*" "${ROOT}/ui/*" "${ROOT}/tools/*" "${ROOT}/tests/*"
  "${ROOT}/cmake/*" "${ROOT}/.github/*")
# Appended by hand: a GLOB_RECURSE pattern without wildcard would search the whole tree, libs/ included.
list(APPEND files CMakeLists.txt)
set(checked 0)
set(missing "")
foreach(f IN LISTS files)
  if(NOT f MATCHES "\\.(c|cpp|h|hpp|mm|cmake|mjs|js|py|sh|yml)$" AND NOT f MATCHES "(^|/)CMakeLists\\.txt$")
    continue()
  endif()
  file(READ "${ROOT}/${f}" text)
  # Anchored at the start of the file: at most two complete lines may precede the identifier.
  if(NOT text MATCHES "^([^\n]*\n)?([^\n]*\n)?[^\n]*SPDX-License-Identifier: AGPL-3\\.0-only")
    list(APPEND missing "${f}")
  endif()
  math(EXPR checked "${checked} + 1")
endforeach()
if(missing)
  string(JOIN "\n  " list ${missing})
  message(FATAL_ERROR "missing SPDX header in:\n  ${list}")
endif()
if(checked LESS 20)
  message(FATAL_ERROR "suspiciously few files checked: ${checked}")
endif()
message(STATUS "SPDX header present in ${checked} files")
