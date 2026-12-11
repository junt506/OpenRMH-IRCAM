# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# ircam_set_warnings(<target>): strict warnings for new code (handover §11).
# Code moved from src/ keeps the author's style; where it trips a warning that is not a real bug,
# the moved file disables that one warning locally and says why.

function(ircam_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
        # Third-party headers (Qt, libusb) are <...> includes: hold them to no warnings, so /WX judges our code only.
        # Code qmlcachegen generates from the QML files instantiates Qt templates that MSVC flags as unreachable
        # (C4702, inside Qt's own headers); it is not ours to change.
        target_compile_options(${target} PRIVATE /external:anglebrackets /external:W0)
        if(IRCAM_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target} PRIVATE -Wshadow=local)   # GCC only; Clang has no "=local" form
        endif()
        if(IRCAM_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
    if(IRCAM_SANITIZE AND NOT MSVC)
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()
