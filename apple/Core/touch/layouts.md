# A touch layout for every sound: the rules

`../include/glow_layout.h` has the types and the functions, `glow_layout.c` is them, and this file says what they do.
Everything here is our own design; where it gives a number, `../test/layout_check.c` holds the code to it.

Words used: a **cell** is one light, 1.0 wide. The surface is 0..15 both ways, x to the right, y DOWN. A finger's x, y
are cells with fractions. **Clamp** means: below the low end becomes the low end, above the high end the high end.

## 1. Fingers and zones
1. A DOWN looks for its zone: the first entry of `zone[]` that is not GLOW_Z_NONE and holds the point. A zone holds
   x if `zone.x <= x < zone.x + zone.w`, and y the same way. The x and y of every DOWN and MOVE are clamped to
   0..14.999 before anything else is done with them.
2. A finger belongs to the zone it landed in until it lifts, wherever it goes. A finger that landed in no zone, or on a
   pad with no note (2.4), does nothing until it lifts: its MOVE and UP give no events.
3. A DOWN or MOVE with an x, y or z that is not a finite number is ignored: no events, nothing changes. An UP always
   counts; its x and y are not looked at, and a z that is not finite is 0. z is clamped to 0..1 everywhere.
4. An id outside 0..15, a phase that is none of the three, a MOVE or UP of a finger that is not down: no events.
5. A DOWN for a finger that is already down first ends it as an UP with z 0 would, then lands it. The events of both
   come out of the one call, in that order.
6. Before the first `glow_lay_set` nothing gives events and nothing is drawn.
7. "Changed", "the same" and "stays" are meant with a grain: two values less than 0.0001 apart are the same.
8. Never write more than `cap` events or rectangles. What does not fit is left out (callers give GLOW_LAY_EVENTS).

## 2. A GRID: which note is where
`S` is `key.steps` (0 means 12). The scale is the lowest S bits of `key.scale`; if they are all 0, every step is in it.
1. Pads: column `c = floor((x - zone.x) * cols / w)`, clamped to 0..cols-1. Rows count from the BOTTOM:
   `r = floor((zone.y + zone.h - y) * rows / h)`, clamped to 0..rows-1.
2. `degrees` 0: the pad's step is `base + c + r * R`, R = `row_step`, or S when `row_step` is 0.
   Its note is `home + step`.
3. `degrees` 1: let the scale have N notes, at steps s[0] < s[1] < ... < s[N-1]. The pad's degree is
   `d = c + r * R`, R = `row_step`, or N when `row_step` is 0. Its note is
   `home + base + S * floor(d / N) + s[d mod N]`. This holds for negative d too (needed in 3.2): floor goes down
   (-1 / 7 gives -1) and mod is never negative.
4. A note below 0 or above 127 is no note: its pad is silent and dark.
5. The **pitch** of note n is `tuning[n]`, or n when `tuning` is 0.

## 3. A GRID: a finger on it
1. DOWN: one event, ON, with the pad's note, its pitch, and v = z, but at least 0.01. ON sets what was last sent for
   this finger to bend 0, slide 0.5, press 0.
2. MOVE with GLOW_G_SMOOTH: the finger glides along the row it landed in (up and down never changes the pitch).
   The note it landed on is in tune exactly where it landed, and every other pad in its own middle. So:
   - `u = (X - zone.x) * cols / w`, X the finger's x clamped to zone.x .. zone.x + w. `u0` is the same for where it landed.
   - Each column c of the row has a **centre**: c + 0.5, except the column it landed on, whose centre is `u0`.
     The columns -1 and `cols` count too: centres -0.5 and cols + 0.5, notes by the rules of 2.2 and 2.3. If the note
     of a column is no note (2.4), the pitch does not change on the way to it (use the other end's pitch for both).
   - The finger is between two neighbouring centres, A <= u <= B, with pitches PA and PB. `f = (u - A) / (B - A)`,
     `s = 1 - soft`. Then
     `g = s * f` when f <= 1/4, `g = 1 - s * (1 - f)` when f >= 3/4, and between them the straight line from s/4 to
     1 - s/4. The finger's pitch is `PA + (PB - PA) * g`, and the bend is that minus the pitch of its own note.
3. MOVE with GLOW_G_STEP: no bends. The finger plays the pads of its row one after another, like a hand across a harp.
   When its column (2.1, with x clamped into the zone) is another than the one it is on, it steps there one column at a
   time, and every column on the way sounds in order: OFF (v 0) for the note it holds, then ON for the next, v = z of
   this MOVE but at least 0.1. So a jump over three columns gives OFF ON OFF ON OFF ON. A column with no note is
   passed over: nothing starts there, and if it is the last one the finger holds no note until it reaches another.
4. MOVE with GLOW_G_STILL: no bends, no other notes.
5. Slide, for all three: `slide = clamp(0.5 + (y0 - y) / 6, 0, 1)`, y0 where it landed, y where it is (up is more).
6. Press, for all three: z.
7. One MOVE sends, in this order: the OFF and ON events of 3.3, BEND, SLIDE, PRESS. Each of the last three only when
   its value is not the same (1.7) as the one last sent for this finger. (After an ON of 3.3 that is slide 0.5 and press 0 again.)
   A finger that holds no note sends none of them.
8. UP: OFF, v = z, if it holds a note.

## 4. STRIP and XY
1. A strip lies along its longer side: across when w >= h (left is 0, right is 1), else upwards (bottom 0, top 1).
2. The ends are easy to reach: with L the length in cells and p the finger's distance from the low end,
   `place = clamp((p - 0.6) / (L - 1.2), 0, 1)`. An XY has two places: across for `control`, upwards for `control2`.
3. The newest finger leads: a finger that lands on the zone moves it from now on, and those already there do nothing
   more until they lift. When the leader lifts nobody leads; no other finger takes over.
4. `grab` 0: the leader's DOWN and each MOVE set the control to the finger's place. `grab` 1: DOWN sets nothing; each
   MOVE adds the finger's way since its last DOWN or MOVE, `(p - p_before) / (L - 1.2)`, to where the control stands
   (`value[]`, also when it was moved elsewhere meanwhile), then clamps to 0..1. So past an end the finger slips, and
   turning back moves the control at once.
5. When the leader lifts and `spring` is 1, the control goes to `rest` (an XY: both).
6. A CONTROL event is sent when a control's value changes (1.7) (for an XY first `control`, then `control2`), never when it
   stays the same. `value[]` always is what was last sent or shown.

## 5. BUTTON
1. `latch` 1: each DOWN changes it: to 0 when `value[control]` is above 0.5, else to 1. UP does nothing.
2. `latch` 0: DOWN sets it to 1; when the last finger on that button lifts it is set to 0.
3. A CONTROL event as in 4.6.

## 6. Another layout while fingers are down
1. `glow_lay_set` gives no events and leaves `value[]` as it is. `age` goes up by one. Nobody leads the new layout's zones.
2. A finger that is down goes on with the zone, key and colours it landed with, until it lifts. Its events carry the
   `tag` it landed with. So a held note is never cut and never changes its scale.
3. A finger of an old layout that leads a strip or XY goes on from the value the control had at `glow_lay_set`, sends
   its CONTROL events (4.6, against its own value), springs back when it lifts, and never touches `value[]`:
   the new layout's picture and controls are not moved by it. A momentary button of an old layout sends its 0 when that
   finger lifts (each finger for itself), also without touching `value[]`.
4. This holds for any `glow_lay_set`, also with the same layout again.

## 7. `glow_lay_quiet` and `glow_lay_show`
1. Quiet, for each finger that is down, ids from 0 up: what an UP with z 0 would send. Then every finger is dead until
   it lifts and lands again: its MOVE and UP give no events. Values stay where the springs left them.
2. Show: `value[control]` = v clamped to 0..1. A control outside 0..3 or a v that is not finite is ignored.

## 8. The picture
Rectangles of whole cells in the order they are drawn, a later one over an earlier one. At most 25 for each of the
layouts in `glow_made.c`. Never one with no width or no height. Colours are 0xRRGGBB; "a part n/m of a colour" is each
of its three channels times n, divided by m, rounded down.
1. A GRID, a rectangle a pad (no rectangle for a pad with no note). The edge of column c is
   `zone.x + (2 * c * w + cols) / (2 * cols)` in whole numbers, so pad c reaches from edge c to edge c + 1. Rows the same
   way upwards from the bottom: with `e(r) = (2 * r * h + rows) / (2 * rows)`, pad row r reaches from
   `zone.y + h - e(r + 1)` down to `zone.y + h - e(r)`.
2. A pad's colour, with `k = (note - home) mod S` (never negative):
   - `drums` given: `drums[(note - home) & 15]`;
   - k is 0 (the home note): 0xFFFFFF;
   - step k is not in the scale: 0x373744;
   - else the two colours mixed round the octave, each channel `(a * (S - k) + b * k + S / 2) / S`, a from col[0], b
     from col[1], in whole numbers.
   Then, when c + r is odd and there are no `drums`, 3/4 of that colour, so that neighbours can be told apart.
3. A pad whose note sounds now (any finger that landed on the layout shown now holds that note, on this pad or another)
   is lit instead: 0xFFFFFF, or the plain `col[0]` when its colour before the 3/4 is 0xFFFFFF already.
4. A STRIP: `n = floor(value * L + 0.5)` cells from the low end in `col[0]`, the others in 1/5 of `col[0]`.
5. An XY: the whole zone in 1/5 of `col[1]`; over it the finger's place, 3 x 3 cells in `col[1]` round the cell
   `zone.x + floor(value[control] * (w - 1) + 0.5)`, `zone.y + h - 1 - floor(value[control2] * (h - 1) + 0.5)`, cut
   off at the zone's edges.
6. A BUTTON: 0xFFFFFF when its value is above 0.5, else 1/2 of `col[1]`.
7. A dark line keeps the shaping row apart from the notes: a STRIP or BUTTON with w and h both 3 or more is drawn
   without its top row; an upward strip (4.1) without its left column instead. Fingers still count there. (An upward
   strip's length L is its full height, a strip across its full width.)
