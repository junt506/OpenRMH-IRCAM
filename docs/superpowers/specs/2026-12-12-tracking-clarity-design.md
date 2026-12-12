<!-- SPDX-License-Identifier: MIT -->
# Smart tracking, a clearer image, and Viewfinder polish: design

Date: 2026-12-12. Status: written from the owner's conversation of 2026-12-12; awaiting the owner's approval.
It extends the approved Viewfinder design (`docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md`, "the
Viewfinder spec"). Everything there still holds, including its non-goals: no AI, all original features kept.

## 1. Intent

The owner uses the P2 on a laptop, in three situations:
- **Hunting:** at night, often with the camera fixed and left running.
- **Electronics on the desk:** the camera fixed, looking at components.
- **House surveys.**

After using plans 1–2b they asked for three things:
1. **Smart tracking.** Zoomed tiles that follow warm things automatically, with a clear visual link to where each
   is in the image. The point is to keep watching several animals or components at once without moving the camera
   or dragging boxes by hand.
2. **A clearer picture.** In low-contrast scenes (a room, a living room at a distance) the image is so grainy that
   they "can't make up what I am seeing". The official Android app shows the same camera "buttery smooth and crisp".
   Turning sharpening off (Y) helped only a little and lost detail they want to keep.
3. **Polish they hit while using it:**
   - the zoom window's crosshairs can't be hidden and aren't as smooth as the main ones;
   - the MAX/MIN tabs on the temperature tape look cramped;
   - there is no undo;
   - every spot looks alike;
   - lining the zoom box up with the dual-palette box by hand is fiddly.

**Success:**
- Left on a scene, tracking keeps up to 10 warm objects in tidy tiles that follow them smoothly, without the user
  touching anything.
- A room at a distance looks clean and readable, close to the Android app, without losing edges.
- The small irritations are gone.

**Anti-goals:**
- Tiles that cover the live image.
- Boxes that jump between targets.
- A "clean" picture that smears moving animals or invents detail.
- Any change to temperature readings. Tracking and clarity are display-only, as everywhere in this port.

## 2. Part A: polish and small features (a small change)

Agreed with the owner item by item on 2026-12-12.

1. **Zoom window crosshairs.**
   - A toggle hides the zoom window's Max/Min marks: right-click in the zoom window → "Show Max/Min", default on.
   - The marks move with the same motion as the main trackers: the spring from Viewfinder spec §5.6, sub-pixel
     position and stickiness, for display only.
2. **Temperature tape tabs.** The lime MAX/MIN tags get room for their text, centred with padding, and lie fully
   inside the tape's translucent background. Today the text sits in the tag's left corner and the tag is clipped.
3. **Labels kept clear of the tape.** Tracker labels (Max/Min/Centre) obey `ThermalImageItem::overlayRight` like
   element labels do. The owner's screenshot shows a "Min:" label half under the tape.
4. **Undo / redo.**
   - **Keys:** Ctrl+Z undoes, Ctrl+Shift+Z (and Ctrl+Y) redoes.
   - **What can be undone:** adding, deleting (one or all), moving and resizing spots, lines, ROIs, the dual box and
     the zoom box, plus the colour changes made from the context menu.
   - **Steps:** one drag is one step. A history of at least 50 steps; a new action clears the redo history.
   - **Not undone:** camera, palette, unit and view changes (rotation, split view). They are settings, not "things
     on the screen".
   - A toast names what was undone, e.g. "Undo: move TM2".
5. **Distinct spot colours.**
   - Each new spot takes the next colour of a fixed high-visibility set of 10, in this order: lime, magenta, cyan,
     yellow, orange, white, pink, sky blue, mint, violet.
   - Every spot keeps its dark outline, so it stays visible on any palette. Its label chip carries a stripe of its
     colour.
   - The grabbed (selected) spot gets a highlight ring, since colour no longer marks selection.
   - A context-menu option "Classic Spot Colors" restores the original's selected/passive colours. The original's
     "Temp Crosshair Selected/Passive Color" entries keep working and apply in classic mode.
   - Default: distinct colours on (the owner's request).
6. **"Fit" the zoom box to the palette box.**
   - While the zoom box is dragged over the dual-palette box, a small "Fit" chip appears on the zoom box.
   - Clicking it sets the zoom box to the smallest frame-aspect box that contains the dual box, centred on it, then
     clamped into the frame.
   - A second chip state, "Linked", keeps it fitted while the palette box is moved or resized, until the zoom box is
     dragged again.

## 3. Part B: smart tracking (a project)

### 3.1 What the user sees

- **Turning it on:**
  - a **Tracking** tool in the rail's tool grid (new tile) and a hotkey (the builder's call among free keys; G is
    free);
  - a **Movement** toggle beside it;
  - a **preset** picker and a **sensitivity** slider in the tracking panel's header and in Settings.
- **Targets:** things warmer than their surroundings, by at least the sensitivity (°C, default from the preset).
  With Movement on, only such things that also move against the still background.
  - **Movement starts a track; it doesn't need to keep it (my call):** a deer that stops walking keeps its tile.
  - **Movement needs a still camera (my call):** the owner usually holds the laptop and leaves it fixed when
    hunting. While the whole picture moves, Movement pauses with a hint ("hold the camera still for Movement"), and
    warmth-based tracking carries on. No whole-frame motion compensation.
- **Presets.** Each sets: minimum warmth over the surroundings; the size range in pixels at the current resolution;
  a plausible surface-temperature range; and whether movement is required by default. The owner was told that,
  without AI, presets tune *what counts as a target*, not *what it is*.

  | Preset | Starting values (the builder tunes them on recordings) |
  |---|---|
  | Human | warmth ≥ 2 °C; person-sized; surface 26–38 °C |
  | Animal | warmth ≥ 1.5 °C; cat to deer; surface 20–40 °C |
  | Electronics | warmth ≥ 3 °C; small; any temperature above ambient + 3 °C; still |
  | Drone | warmth ≥ 1 °C; small; any temperature; moving |
  | Vehicle | warmth ≥ 3 °C; large; hot parts 30–120 °C |
  | Custom | the slider plus size and temperature limits, remembered between runs |

- **Tiles: up to 10, in a panel on the right (layout "A", the owner's choice).**
  - **Layout:** 1–4 targets show as one column of large tiles; 5–10 as two narrower columns. The panel never
    takes more than about a third of the window and never covers the live image: the live view narrows, as with
    split view.
  - **Coming and going:** tiles slide in as targets appear and the others move smoothly to make room. A tile
    whose target has left fades out after about a second, and the rest close up.
  - **Content:** each tile shows its target zoomed so that it fills about half the tile, with some surroundings.
    A strip shows its hottest temperature, coloured like the tile's number (①…⑩, from the distinct colour set of
    Part A).
- **Links:**
  - **Outline:** each target has a coloured outline in the live image.
  - **Line:** a thin line in the same colour runs from the outline to its tile.
  - **Motion:** outline, line and the tile's zoom all glide with the tracker spring (Viewfinder spec §5.6), so a
    moving animal stays centred without jitter.
- **Panel width (my call):**
  - The panel's width is fixed while Tracking is on. It doesn't open and close as targets come and go, so the live
    image doesn't rescale each time an animal appears.
  - It widens from one column to two at the fifth target and narrows back only after targets have stayed at four or
    fewer for a few seconds. The change is animated, and elements follow, being in image coordinates.
  - With split view also on, the shared panel keeps split view's draggable border and minimums (live view ≥ 385 px,
    panel ≥ 200 px), and the tiles fill the space under the zoom window.
- **Stickiness:**
  - A tile stays on its target until the target leaves the view; it never switches to something warmer.
  - New targets take free tiles.
  - Beyond 10 targets, the most clearly warm untracked ones wait for a free tile.
- **Tile clicks:**
  - left-click **pins** (my call on what pinning adds):
    - the tile holds its target until it is unpinned;
    - while the target is out of sight, the tile keeps the last place it was seen with a "lost" badge, and picks the
      target up again when it reappears nearby;
    - pinned tiles stay first in line when there are more than 10 targets;
    - another left-click unpins;
  - right-click **dismisses**: the target is not picked again until it leaves and comes back.
- **With split view on:** the zoom window sits at the top of the same right-hand panel and the tracking tiles stack
  under it.

### 3.2 How it works (the builder's frame; details left to the builder)

- **Where it runs:**
  - a UI-neutral C++ detector and tracker, pure C++ in the core, tested without a window;
  - it reads each frame's temperatures (`LiveFrame` thermal / measured data), never the display field, and never
    writes back;
  - the display draws its output.
- **Per frame:**
  1. Estimate the surrounding temperature with a large-scale smooth of the frame.
  2. Mark pixels warmer than it by the preset's warmth.
  3. Group them into connected objects.
  4. Drop objects outside the preset's size and temperature ranges.
  5. With Movement on, keep only objects that overlap pixels moving against a slowly updated background.
- **Over time:**
  - match each object to an existing track by predicted position (constant velocity) and overlap;
  - give unmatched objects new tracks; a track survives a short loss before it ends;
  - this is what stops tiles hopping when two targets cross.
- **Cost:** at 256 × 192 and 25 fps this fits easily on a laptop CPU. It runs off the GUI thread or within its frame
  budget (builder's call), and never stalls the live image.
- **Related extras in the Viewfinder spec §8 (my call):**
  - tracking replaces the boxing part of "Movement alert";
  - its optional sound, the "Warm-object highlight" and the "Auto hotspot list" stay separate later extras.
- **Recording and snapshots of tiles:** out of scope here. They come with plan 3 (snapshot and recording).

### 3.3 Approaches considered

- **Chosen: local-contrast objects, with movement as an optional filter.** It matches "anything warmer than its
  surroundings", and the movement filter is the owner's "Movement" button.
- **Hottest pixels only:** rejected. Boxes jump, and whole animals are missed.
- **AI recognition:** rejected. AI is a non-goal of the Viewfinder spec.

### 3.4 Verify

- **Synthetic scenes** (core tests):
  - static warm blobs give one stable track each;
  - two blobs crossing keep their identities;
  - a blob leaving ends its track after the grace time;
  - a warm static blob with Movement on gives no track, and a moving one does;
  - preset size and temperature limits drop the right objects;
  - 12 blobs give 10 tracks;
  - readings are untouched.
- **UI tests:** tiles appear, reflow 1→5→1, fade out, pin and dismiss; links follow; the panel never overlaps the
  image rect.
- **Owner check:** on the P2 (a hardware checkpoint): the desk with warm components; a person walking; outdoors if
  possible.
- **Tuning footage (my call):** the presets ship with the starting values above and are tested on synthetic scenes.
  They are tuned at the owner check, from short recordings the owner makes then. No up-front recording session.

## 4. Part C: a clearer image (a project)

### 4.1 What the user sees

- **Clear view:** a "Clear view" switch (Settings → Display; on by default) gives a clean, crisp picture in
  low-contrast scenes.
- **Compare:** holding a key (the builder's call) shows the original processing while held, for comparison.
- **Sharpening:** Y still toggles sharpening as the original does. With Clear view on, sharpening works on the
  cleaned image, so it sharpens edges instead of noise.
- **Contrast:** a "Contrast" choice beside Clear view: **Linear** (default; the colour bar stays a straight
  temperature scale, as now) or **Balanced**. Balanced spreads the palette by how common each temperature is
  (plateau histogram equalisation, as phone apps do). It shows more detail in flat scenes, but the colour bar's
  scale becomes uneven, and the tape shows its ticks where they really fall.
  - **Balanced in the range modes (my call):** Balanced is available in the automatic range mode only. In the manual
    modes the choice shows Linear, greyed out, because the user set an exact range. While Balanced is on, the tape's
    draggable MAX/MIN tags are hidden, because they assume a linear scale.

### 4.2 How it works (the builder's frame)

Display-only, in the AGC field (`LiveFrame::agc`), before sharpening.

**Linear means linear (my call):**
- In Linear contrast, Clear view never changes which colour a temperature gets. It only removes noise and adds
  cored fine detail on top of the unchanged linear mapping, in automatic and manual range modes alike.
- Compressing the smooth base layer (tone mapping) happens only in Balanced.

Steps:
1. **Noise:**
   - motion-adaptive temporal averaging: much stronger than today's `TemporalDenoise` where the scene is still, none
     where it moves, so no ghost trails;
   - then an edge-preserving spatial filter (bilateral or guided, strength tied to the measured noise level).
2. **Detail:** split the cleaned field into a smooth base and a fine detail layer (digital detail enhancement, as
   handover §8 and Viewfinder spec §9 list). Boost detail above the noise floor (coring), so small temperature
   differences read as crisp edges. The base is compressed only in Balanced.
3. **Then the original steps:** sharpening (if on) and the palette.

**Unchanged:**
- With Clear view off, the pipeline is the original's, bit for bit (existing tests).
- `LiveFrame` temperatures are never touched.
- The existing display noise-reduction switch is folded into Clear view.

### 4.3 Approaches considered

- **Chosen: clean first, then enhance detail, then sharpen.** It removes grain and keeps edges, which is what the
  owner asked for after trying Y.
- **Just turn sharpening off or blur more:** rejected; the owner tried it and lost detail.
- **Multi-frame super-resolution (SR+):** stays in Phase 7. It adds real detail on still scenes but doesn't address
  grain in moving ones.

### 4.4 Verify

- **Synthetic noisy scenes:**
  - flat-area noise reduced at least 3×;
  - a temperature step keeps at least 90 % of its edge contrast;
  - a moving disc leaves no trail beyond one frame;
  - with Clear view off, output is identical to today.
- **Owner check:** the P2 on a room at a distance, side by side with how it looked before, and against the Android
  app on the same scene if they can.

## 5. Order of work

1. Part A: polish and small features (one plan).
2. Part C: a clearer image (one plan). The grain is the owner's daily irritation, and tracking tiles look better
   on a clean image.
3. Part B: smart tracking (one plan, possibly two: detection and tracking, then the tiles).

Plan 3 (snapshot and recording) follows, as the Viewfinder spec's order of work.

## 6. Left to the builder

- The tracking hotkey.
- The compare key.
- Exact preset numbers (tuned on recordings).
- Filter choices and parameters within the limits in §4.4.
- Tile sizes within "about a third of the window".
- Animation timings (≤ 300 ms, Viewfinder spec).
- Where the detector runs (thread or in-frame).
