# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

add_executable(ircam_core_tests
    test_main.cpp
    test_palettes.cpp
    test_cameras.cpp
    test_camera_core.cpp
    test_colorbar.cpp
    test_histogram.cpp
    test_plot2d.cpp
    test_live_pipeline.cpp
    test_subpixel.cpp
    test_measurements.cpp
    test_clear_view.cpp
    test_warm_detector.cpp
    test_warm_tracker.cpp
    test_camera_motion.cpp
    test_camera_profile.cpp
    test_snapshot.cpp
    test_image_processing.cpp
    test_formats.cpp
    test_live_logic.cpp
    test_raw_recording.cpp
    test_surface_plot.cpp
    test_radiometry.cpp
)
target_link_libraries(ircam_core_tests PRIVATE ircam::core ircam_doctest)
target_compile_definitions(ircam_core_tests PRIVATE IRCAM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
ircam_set_warnings(ircam_core_tests)
if(MSVC)
    target_compile_definitions(ircam_core_tests PRIVATE _CRT_SECURE_NO_WARNINGS)  # std::getenv in tests
endif()

add_test(NAME core.unit COMMAND ircam_core_tests)

# RAW recording cross-check helper (tests/tools/opencv_avi_crosscheck.py, CI job legacy-opencv-avi).
add_executable(ircam_avi_tool ../tools/ircam_avi_tool.cpp)
target_link_libraries(ircam_avi_tool PRIVATE ircam::core)
ircam_set_warnings(ircam_avi_tool)
set(_avi_roundtrip "${CMAKE_CURRENT_BINARY_DIR}/avi_tool_roundtrip.avi")
add_test(NAME core.avi_tool_write COMMAND ircam_avi_tool write "${_avi_roundtrip}" 256 386 25 4 600000)
add_test(NAME core.avi_tool_verify COMMAND ircam_avi_tool verify "${_avi_roundtrip}" 256 386 25 4)
set_tests_properties(core.avi_tool_write PROPERTIES FIXTURES_SETUP avi_roundtrip)
set_tests_properties(core.avi_tool_verify PROPERTIES FIXTURES_REQUIRED avi_roundtrip)

if(Python3_Interpreter_FOUND)
    add_test(NAME port.palette_digests
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/port/palette_digests.py --check)
    add_test(NAME port.camera_table
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/port/check_camera_table.py)
    add_test(NAME port.ui_inventory
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/port/ui_inventory.py --check)
    if(TARGET ircam-raw)
        add_test(NAME port.core_vs_reference
                 COMMAND ${Python3_EXECUTABLE} -m unittest -v tests/port/test_core_vs_reference.py
                 WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
        set_tests_properties(port.core_vs_reference PROPERTIES ENVIRONMENT "IRCAM_RAW_TOOL=$<TARGET_FILE:ircam-raw>")
        add_test(NAME port.radiometry_reference
                 COMMAND ${Python3_EXECUTABLE} -m unittest -v tests/port/test_radiometry_reference.py
                 WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
        set_tests_properties(port.radiometry_reference PROPERTIES ENVIRONMENT "IRCAM_RAW_TOOL=$<TARGET_FILE:ircam-raw>")
    endif()
    if(TARGET ircam-raw AND TARGET ircam-doctor AND TARGET ircam-capture)
        add_test(NAME port.tools
                 COMMAND ${Python3_EXECUTABLE} -m unittest -v tests/port/test_tools.py
                 WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
        set_tests_properties(port.tools PROPERTIES ENVIRONMENT "IRCAM_TOOL_DIR=$<TARGET_FILE_DIR:ircam-capture>")
    endif()
    # Both directions against OpenCV's FFmpeg AVI writer/reader, when Python has cv2 (CI installs it).
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import cv2, numpy" RESULT_VARIABLE _ircam_no_cv2
                    OUTPUT_QUIET ERROR_QUIET)
    if(_ircam_no_cv2 EQUAL 0)
        add_test(NAME port.opencv_avi_crosscheck
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tools/opencv_avi_crosscheck.py
                         --tool $<TARGET_FILE:ircam_avi_tool> --workdir ${CMAKE_CURRENT_BINARY_DIR}/avi_crosscheck)
    endif()
    add_test(NAME upstream.decoder_unittests
             COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests/tools
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
