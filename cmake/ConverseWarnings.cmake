# SPDX-License-Identifier: AGPL-3.0-only
# Every warning is an error in our own targets. Third-party code never gets these flags.
function(converse_enable_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
  endif()
endfunction()
