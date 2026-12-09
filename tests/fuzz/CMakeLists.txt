# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# File-loader fuzz targets (fuzz_targets.h). Always: the replay driver, run by ctest. With IRCAM_FUZZ=ON (clang):
# one libFuzzer binary per target, e.g. build/<preset>/tests/fuzz/fuzz_snapshot <corpus dir> -max_total_time=60.

add_library(ircam_fuzz_targets STATIC fuzz_targets.cpp)
target_link_libraries(ircam_fuzz_targets PUBLIC ircam::core)
ircam_set_warnings(ircam_fuzz_targets)

add_executable(ircam_fuzz_replay replay_main.cpp)
target_link_libraries(ircam_fuzz_replay PRIVATE ircam_fuzz_targets)
ircam_set_warnings(ircam_fuzz_replay)

foreach(_target snapshot snapshot_frame recording session)
    # Inputs the fuzzers have found (regressions/<target>/*.fuzz) run before the mutated seeds.
    file(GLOB _regressions CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/regressions/${_target}/*.fuzz")
    add_test(NAME fuzz.replay.${_target} COMMAND ircam_fuzz_replay ${_target} --iterations 150 ${_regressions})
endforeach()

if(IRCAM_FUZZ)
    foreach(_pair snapshot:snapshot snapshot_frame:snapshotFrame recording:recording session:session)
        string(REPLACE ":" ";" _parts "${_pair}")
        list(GET _parts 0 _name)
        list(GET _parts 1 _function)
        add_executable(fuzz_${_name} libfuzzer_main.cpp)
        target_compile_definitions(fuzz_${_name} PRIVATE IRCAM_FUZZ_TARGET=${_function})
        target_link_libraries(fuzz_${_name} PRIVATE ircam_fuzz_targets)
        target_link_options(fuzz_${_name} PRIVATE -fsanitize=fuzzer)
        ircam_set_warnings(fuzz_${_name})
    endforeach()
endif()
