<!-- SPDX-License-Identifier: MIT -->
# Tracking that sees whole objects, a Hottest lock, and the owner's display choices — design

Date: 2026-12-12 (owner feedback after the first camera check of PRs #39 and #40). Approved by the owner in chat:
"yes go with 1, begin development".

## Why

What the owner saw on the real P2:

- **Tracking breaks a person into pieces.** Standing close to the camera, the owner was split into arm, shoulder,
  legs and scraps of shirt. Each piece got its own box and tile. The pieces changed every frame, so new tracks kept
  starting while old ones lingered for a second, and the tiles piled up.
  - *Cause:* the detector judged each pixel against a 49×49-pixel mean of its own neighbourhood. A body wider than
    that is its own "surroundings", so the clothing reads as cool next to the bare skin.
- **Locking onto a target doesn't hold.** The owner wants one simple mode that tracks only the hottest thing and
  stays on it until it leaves, "as accurate as if I am using AI, without AI unless we absolutely have to".
- **TRACK and MOVE look the same.** The owner couldn't tell the two rail buttons apart.
- **Clear view:** the owner prefers the original picture. It is grainier but keeps more detail.
- **Balanced contrast:** it "completely messed it up". The owner asked why it is an option at all, and wants Linear.

## Goals

1. One warm object gets one box: a person standing close is one target, clothes included.
2. A **Hottest** mode:
   - It tracks a single target, starting with the hottest object in view.
   - It stays on that object even when something hotter appears, until the object leaves the frame or has been
     unseen for about 1 s.
   - About 0.5 s after it lets go, it locks onto whatever is hottest then.
   - The other warm objects show as faint outlines with a small LOCK chip; clicking a chip moves the lock there.
   - Right-clicking the tile skips that object and moves to the next hottest.
3. One clear choice of tracking mode, **HOTTEST · ALL · MOVING**, in the tracking panel. The rail keeps only
   TRACK (on/off, G).
4. Steadier tracking in ALL and MOVING:
   - no tile for a blob that flickers into view for one or two frames;
   - no second track for a piece of an object that is already tracked;
   - steadier boxes.
5. Clear view off by default. Its switch stays in Settings.
6. Balanced contrast removed completely. Linear is the only contrast.

## Non-goals and anti-goals

- **No AI model.** The owner chose option 1. Revisit only if the presets still pick the wrong things on the camera.
- **No change to any temperature reading.** Tracking reads temperatures and display options only change pixels.
  This is a project ground rule.
- **Anti-goals:**
  - a mode that needs fiddling before it works;
  - tracking that jumps to a hotter object while locked;
  - tiles that pile up or flicker.

## Approaches

The owner chose option 1 in chat.

1. **Smarter grouping, without AI** (chosen):
   - judge warmth against the room's temperature, not the immediate neighbourhood;
   - join everything warm that touches into one object;
   - lock a single target by following its object frame to frame with motion prediction.

   *Pros:* fast, nothing to install, can be tested on recordings.
   *Cons:* two people touching become one box, and it can't tell what an object is.
2. **AI detector** (a public thermal YOLO-type model through ONNX Runtime).
   - *Pros:* it knows "person", "animal", "car".
   - *Cons:* a large extra dependency, CPU load, and the public thermal datasets and models are often licensed for
     non-commercial use only. Training our own needs hundreds of labelled clips. It only helps the presets, not
     "the hottest thing".

## Design

### Detector: whole objects (`WarmDetector`)

1. **Room temperature where you are:**
   - Find the ambient temperature: the frame's median.
   - Find the "cool" pixels: those below ambient + ½·warmth.
   - The room map is the mean of the cool pixels in a large box around each pixel (radius max(16, min(W,H)/4)).
   - Where fewer than 10 % of a box's pixels are cool, the room map uses the ambient value instead.
2. **Seeds and outlines (hysteresis):**
   - A *seed* is at least `warmth` above the room map.
   - The *outline* is every pixel at least ½·`warmth` above the room map.
   - An object is an 8-connected outline region that holds a seed. A person is warmer than the room in both skin
     and clothing, so the whole person is one region.
3. **Too big:** a region larger than the preset's largest size (for example a warm wall with someone in front of
   it) is cut again at a higher level, `warmth` higher each time, up to 4 times. Only the pieces that hold a seed
   are kept.
4. **Merging:** regions whose boxes overlap or nearly touch merge into one object. "Nearly touch" means within
   max(2, 2·√(pixels / (256·192))) pixels. The preset's size and temperature checks apply to the merged object.
5. **"Any" preset:** a new first preset, and the default.
   - It takes any warm object from 2 px up to 40 % of the frame, at any temperature.
   - Its warmth is 1.5 °C.
   - The presets become Any, Human, Animal, Electronics, Drone, Vehicle, Custom. Custom is now index 6; its saved
     settings are unaffected.

### Tracker: steadier (`WarmTracker`)

- **Confirmation:** a new track gets a tile only after 3 frames in a row. A tentative track that misses a frame ends.
- **Absorbing pieces:** an unmatched object with at least half of its box inside a matched track's box starts no
  track.
- **Matching by overlap:** an object whose box overlaps the track's predicted box with an IoU of at least 0.2
  matches even if its centroid jumped outside the gate. A blob that grows or shrinks moves its centroid.
- **Steady boxes:** the box edges follow the object with a factor of 0.5 per frame.

### Hottest lock (`WarmTracker` single mode)

The lock is a choice made over the tracker's own tracks, so it reuses the matching, coasting, pins and dismissals.

- `setSingle(true)`: only the locked track gets a slot, slot 0.
- **Lock:** the confirmed, undismissed track with the highest peak.
- **Release:** the lock lets go when its track ends, that is when the object leaves the frame or has been unseen
  for 25 frames. A pinned lock waits for its object instead.
- **Re-lock:** after a release, it waits 12 frames, then locks onto the hottest again.
- `lockAt(x, y)`: locks the confirmed track whose box holds the point, or the nearest one within 20 px.
  It returns false if there is none.
- **Dismiss** while locked: the object stays hidden until it leaves, and the lock moves at once to the next hottest.
- `candidates()`: the confirmed, undismissed tracks other than the locked one. They are drawn as faint outlines
  with LOCK chips.

### App and UI

- **`TrackingModel`:**
  - `mode` replaces `movement`: 0 Hottest, 1 All, 2 Moving. The default is Hottest.
  - New `lockAt(id)` and `candidates`.
  - A preset no longer changes the mode.
- **Rail:** TRACK only.
- **Panel header:**
  - a row of three toggle buttons, HOTTEST · ALL · MOVING;
  - below it, the preset menu and the sensitivity slider.
  - In Hottest mode, the single tile is the full panel width and carries a "LOCKED" badge.
- **Overlay:** in Hottest mode, candidates show as thin grey dashed outlines with a LOCK chip at the top-left corner.
  Only the chip takes clicks, so the image stays free for measurements.
- **Settings → Smart tracking:** a Mode combo replaces the Movement switch.
- **Display:**
  - `ViewfinderApp` no longer turns Clear view on.
  - Contrast, `balancedAvailable`, the tape's Balanced labels, the Settings combo, the pipeline's contrast path and
    `plateau_equalization` are removed.

### Proof on real data

- A bench tool, `ircam-tracking-bench`, runs the detector and tracker over a RAW AVI recording and reports, per run:
  - objects per frame;
  - track starts per 100 frames;
  - lock switches.
- It is tuned on the owner's own recording of a person (`hc1/person`, untracked) when one is available.

## Left to the builder

The exact layout spacing, the outline styling and the test scenes.
