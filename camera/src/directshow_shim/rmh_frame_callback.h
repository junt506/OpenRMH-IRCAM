// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Force-included into src/ds_grabber_callback.cpp in the native build only. That file (kcwongjoe/directshow_camera
// as modified by the author) includes the C++/CLI header RMH_Application_ThermalViewer.h for one call made on every
// sample; the build predefines that header's guard and this declaration replaces it. DirectShowBackend defines it.
#pragma once
void RMH_ThermalViewer_FrameCrabberCallback();
