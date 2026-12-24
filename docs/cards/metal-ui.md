---
card: metal-ui
read-when: drawing the AFTERGLOW or ATELIER screens with Metal (glow, trails, curves, scopes, meters), choosing when a frame is drawn, or showing live touches on a picture of an instrument
verified: 22 Dec 2026 (pointers by check_pointers.py). visage draws on macOS, Windows, Linux and the web, not iOS: its Metal code was read, not run, and iOS notes are marked [Apple, unverified here].
---
# Drawing on the GPU: what visage (Vital's author, MIT) and GRAB (a ROLI owner, MIT) worked out

## When to draw: late, not early
Touch-to-light delay is mostly waiting. visage's commits of 1 and 2 Nov 2026 moved from "draw when the display link
fires" to "draw as late as recent frames say is safe":
- time to leave = the slowest of the last 16 draws + 1.5 ms, never more than 60 % of a refresh:
  @src visage-1222 visage_windowing/macos/windowing_macos.mm#L1177 "CFTimeInterval lead"
  @src visage-1222 visage_windowing/macos/windowing_macos.mm#L522 "kDrawDeadlineMargin = 0.0015"
- animate to the frame's target time, not to "now", or motion stutters.
- if finished frames are queueing, skip ONE draw and look again, so a hiccup does not become lasting delay:
  @src visage-1222 visage_graphics/gpu/gpu_metal.mm#L583 "bool waitForFrame(uint16_t idx, int) override"
  measured from when the frame was really shown: @src visage-1222 visage_graphics/gpu/gpu_metal.mm#L670 "addPresentedHandler"
Here: the view that draws the pads. At 120 Hz a refresh is 8.3 ms, so a 2 ms draw could start about 3.5 ms before the
glass instead of 8.3 (arithmetic, not a measurement). Read the pad state (glow_snapshot) at the start of the late draw, never at the display link.
[Apple, unverified here]: on iOS, CAMetalDisplayLink gives a deadline and the drawable; an iPhone app needs
CADisableMinimumFrameDurationOnPhone in Info.plist to pass 60 Hz.
Judge: glow_snapshot's frame clock at draw against presentedTime, printed on a screen.

## The first frame that uses an effect must not hitch
visage builds its Metal libraries at build time and its pipelines in the background when the effect is made. Here: compile
.metal files in the app target (never newLibrary(source:)), and make every pipeline while the splash is up.

## Glow that looks like light (the look NOISE had)
@src visage-1222 visage_graphics/post_effects.cpp#L577 "int BloomPostEffect::preprocess"
1. draw into a colour format that can pass 1.0; keep only what passes 1, scaled so hue stays:
   @src visage-1222 visage_graphics/shaders/fs_mult_threshold.sc#L13 "u_threshold.x / value"
2. halve up to 6 times; at each size blur across, then down, with 3 reads that do the work of 5:
   @src visage-1222 visage_graphics/shaders/fs_small_blur.sc#L9 "1.3333333333333333"
3. come back up, adding each size to the next, times 2; add the result over the picture.
Cost is fixed by the screen, not by how many pads glow, and a wide glow costs little more than a narrow one. Here: one
pass for the whole grid, so 25 pads and 16 trails share it. Brightness above 1 is then the "how hard" of a touch.

## Curves and scopes as one rectangle
The points go in a 1-row texture and the pixel works out its distance to the line, so 1000 points are 2 triangles:
line @src visage-1222 visage_graphics/shaders/fs_graph_line.sc#L10 "float distanceSquared"
fill (exact area under the curve in each pixel, no shimmer) @src visage-1222 visage_graphics/shaders/fs_graph_fill.sc#L11 "float pieceArea"
Here: waveform, envelope, LFO and the five touch curves in ATELIER.

## The five touch curves, drawn as ROLI drew them
Dashboard's shapes, measured by GRAB: strike, press and lift rise as a quadratic from (0, min) to (sensitivity, max) and
stay flat; slide is an S around the middle; glide is the same on its side; near 127 all are the diagonal.
@src GRAB src/gui/SensitivityCurve.h#L6 "quadratic from (0, min)"
GRAB puts all five in one graph, the chosen one lit, with a live dot a finger. Here: ATELIER's touch page.

## A finger on a picture of the instrument
GRAB draws a disc for the strike (fixed for the note's life) inside a ring that breathes with the press; x is glide, y is
slide; values ease a third of the way each 60 Hz frame. Lift is a pulse. White keys are equal cells and a black key sits on the
boundary, so the ring lands on the key: @src GRAB src/gui/LiveKeysStrip.h#L224 "float pianoX (int s) const"
Snapped blocks are drawn from the topology's own positions and turns. Here: ATELIER's LUMI and Lightpad view. At 120 Hz
use a time constant (about 40 ms), not "a third a frame".
