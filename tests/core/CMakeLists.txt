# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

add_executable(ircam_core_tests
    test_main.cpp
    test_palettes.cpp
    test_cameras.cpp
    test_camera_core.cpp
    test_snapshot.cpp
    test_image_processing.cpp
    test_formats.cpp
    test_live_logic.cpp
)
target_link_libraries(ircam_core_tests PRIVATE ircam::core ircam_doctest)
target_compile_definitions(ircam_core_tests PRIVATE IRCAM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
ircam_set_warnings(ircam_core_tests)
if(MSVC)
    target_compile_definitions(ircam_core_tests PRIVATE _CRT_SECURE_NO_WARNINGS)  # std::getenv in tests
endif()

add_test(NAME core.unit COMMAND ircam_core_tests)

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
    endif()
    add_test(NAME upstream.decoder_unittests
             COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests/tools
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
