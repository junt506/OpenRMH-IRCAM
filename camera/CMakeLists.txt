# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# libircam_camera: ICameraBackend and its backends (docs/DECISIONS.md ADR-011). The synthetic and replay backends
# are portable; platform backends (V4L2, DirectShow, libusb) are added per platform.

find_package(Threads REQUIRED)

add_library(ircam_camera STATIC
    src/backend.cpp
    src/synthetic_backend.cpp
    src/replay_backend.cpp
    src/frame_stats.cpp
    src/usb_path.cpp
    src/p3_protocol.cpp
)
add_library(ircam::camera ALIAS ircam_camera)
target_include_directories(ircam_camera PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(ircam_camera PUBLIC ircam::core Threads::Threads)
ircam_set_warnings(ircam_camera)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ircam_camera PRIVATE src/v4l2_backend.cpp src/uevent.cpp)  # kernel UAPI headers only, no libv4l
endif()

# Windows: the legacy DirectShow layer from src/ (kcwongjoe/directshow_camera, MIT), compiled natively and untouched
# (handover §10: /clr removed for these files only in this build; the .vcxproj keeps building them as before).
if(WIN32)
    set(_ircam_ds "${CMAKE_SOURCE_DIR}/src")
    add_library(ircam_directshow_legacy STATIC
        ${_ircam_ds}/abstract_ds_camera.cpp
        ${_ircam_ds}/camera_device.cpp
        ${_ircam_ds}/ds_camera.cpp
        ${_ircam_ds}/ds_camera_device.cpp
        ${_ircam_ds}/ds_camera_properties.cpp
        ${_ircam_ds}/ds_camera_property.cpp
        ${_ircam_ds}/ds_camera_stub.cpp
        ${_ircam_ds}/ds_camera_utils.cpp
        ${_ircam_ds}/ds_grabber_callback.cpp
        ${_ircam_ds}/ds_video_format.cpp
        ${_ircam_ds}/uvc_camera.cpp)
    target_include_directories(ircam_directshow_legacy PUBLIC "${_ircam_ds}")
    # ds_grabber_callback.cpp includes the app's C++/CLI header for its per-sample callback: skip that header (its
    # #ifndef guard) and declare the callback instead (directshow_shim/rmh_frame_callback.h). src/ is not modified.
    set_source_files_properties(${_ircam_ds}/ds_grabber_callback.cpp PROPERTIES
        COMPILE_DEFINITIONS RMH_Application_ThermalViewer_H
        COMPILE_OPTIONS "/FI${CMAKE_CURRENT_SOURCE_DIR}/src/directshow_shim/rmh_frame_callback.h")
    target_compile_definitions(ircam_directshow_legacy PUBLIC UNICODE _UNICODE)  # as the .vcxproj (CharacterSet Unicode)
    set_target_properties(ircam_directshow_legacy PROPERTIES CXX_STANDARD 17)
    target_compile_options(ircam_directshow_legacy PRIVATE /W3 /utf-8 /wd4996 /wd4244 /wd4267 /wd4018)
    target_link_libraries(ircam_directshow_legacy PUBLIC strmiids ole32 oleaut32 uuid)
    target_sources(ircam_camera PRIVATE src/directshow_backend.cpp)
    # The legacy headers name a parameter `default` (ds_camera_property.h), which only MSVC's permissive mode accepts.
    set_source_files_properties(src/directshow_backend.cpp PROPERTIES COMPILE_OPTIONS "/permissive")
    target_link_libraries(ircam_camera PRIVATE ircam_directshow_legacy)
    target_compile_definitions(ircam_camera PRIVATE NOMINMAX)
endif()

# Thermal Master P3 over libusb (LGPL-2.1, shared library only). Optional: without libusb-1.0 the backend is left out.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND NOT WIN32)
    pkg_check_modules(IRCAM_LIBUSB IMPORTED_TARGET libusb-1.0)
endif()
if(IRCAM_LIBUSB_FOUND)
    target_sources(ircam_camera PRIVATE src/p3_libusb_backend.cpp)
    target_link_libraries(ircam_camera PRIVATE PkgConfig::IRCAM_LIBUSB)
    target_compile_definitions(ircam_camera PUBLIC IRCAM_HAVE_LIBUSB=1)
    message(STATUS "P3 libusb backend: on (libusb ${IRCAM_LIBUSB_VERSION})")
else()
    message(STATUS "P3 libusb backend: off (libusb-1.0 not found)")
endif()
