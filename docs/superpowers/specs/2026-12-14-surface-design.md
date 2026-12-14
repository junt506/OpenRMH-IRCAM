<!-- SPDX-License-Identifier: MIT -->
# 3D Surface — design

Date: 2026-12-14. The rail's "3D Surface" screen (viewfinder design §5.3; the original's SurfacePlotGUI) — the last
large screen still a placeholder. The owner asked for development to continue.

## What the original does (facts from `src/RMH_OpenGL_SurfacePlot.h`, `src/SurfacePlotGUI.h`)

- **Data** (`RMH_ThermalViewer_UpdateSurfacePlotMenuScreen`): the processed image (RGB16 per pixel, ProcessedThermalImage)
  as colours, the raw frame (FrameThermalDataRaw) as heights, between the frame's raw max and min.
- **Projection** (`RMH_OpenGL_UpdateTextureFieldOfView`): gluPerspective(60°, W/H, 5, 10000); gluLookAt(eye (W/2, H/2,
  H × 1.732051393 × 0.5), centre (W/2, H/2, 0), up (0, 1, 0)). Background (35,35,35); depth test on.
- **Model** (`RMH_OpenGL_RenderSurfacePlot`): translate(W/2 + X, H/2 − Y, Z); rotate(180° + YAngle) about X;
  rotate(−XAngle) about Z; rotate(−YXAngle) about Y.
- **Mesh** (`RMH_OpenGL_RenderSurfacePlotPolygons`): width = (w/h) × H, height = H, centred; one quad per pixel in the
  pixel's colour (RGB16 / 65536); corner heights z(x,y), z(x+1,y), z(x+1,y+1), z(x,y+1) with z = (raw − min) ×
  1 / ((max − min) / (H × MaxZHeight)), drawn at −z; on the last row the lower corners repeat the upper ones.
  **D40 (found):** the loop, unrolled by 8 with a look-ahead, never draws each row's first 8 pixels nor its last one,
  and draws the rest shifted 8 quads left. The port draws every pixel's quad with the same corner rule.
- **Mouse:** left drag: XAngle / YAngle = pointer − grab offset; middle drag: X / Y = pointer − offset; right drag:
  YXAngle = pointer x − offset; wheel: Z −= 25 (down) / += 25 (up).
- **Menu** ("3D Surface Plot:"): Polygon Mode (Point / Line / Fill; fill by default); Point Mode Size (Size 1–5);
  Line Mode Size (Size 1–5); Reset To Default View (all 0); Save Snapshot (the panel as "SnapShot_…png" in the
  snapshot folder, "Snapshot Has Been Saved To Path Location." / "Could Not Save The Snapshot To Path Location!");
  Surface Z Height Scale: −90 % … +90 % (MaxZHeight 0.1 … 1.9, "-50% - Default" 0.5).
  **D38 (found):** "+60%" is 1.5 (as +50 %); the port uses 1.6. **D39 (found):** "0%" is 0, which flattens the surface;
  the port uses 1.0.
- Docked from the rail (SurfacePlotMenuButton) or in its own window (SurfacePlotUndockButton); closing hides.

## Decided

- **Core `ircam/surface_plot.h`:** `SurfaceQuads surfaceMesh(rgb16, raw, w, h, rawMax, rawMin, H, maxZHeight)` (quads
  with corners and colour) and `QMatrix`-free `surfaceMvp(...)` maths as plain arrays (testable without GL).
- **`SurfaceModel` (app):** view state (angles, translation), mouse handling, polygon mode, sizes, Z scale, reset,
  active while shown; mesh rebuilt per processed frame while active.
- **`SurfaceView` (QQuickFramebufferObject, GL 3.3 core):** draws the mesh (two triangles per quad, flat colour),
  glPolygonMode for point / line, glPointSize; line widths above 1 may draw as 1 on core-profile drivers (ruling).
- **`SurfaceScreen.qml`:** the view, its menu, POP OUT; Save Snapshot through CaptureController (a grab of the view).
