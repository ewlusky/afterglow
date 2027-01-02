# The module contract, version 1

Every rule of a module. [README.md](README.md) shows the way through them, [agm.h](agm.h) is the interface in C, and
[kit/check.py](kit/check.py) tests nearly all of this. "The app" is Atelier, "Evan" its owner.

**State on 30 December 2026: a draft.** The kit works, and instruments play in the app, with the song's place, key and chord, their knobs kept with
the song, and their own faces. Effects are chosen like a sound, under "Effect modules", and work on one player or on everything. Cables move knobs:
"A cable" below. Not there yet:
a module's light on a Lightpad, `faces.pencil`. Until the first module is in the app,
names may still change.

## The folder

    modules/<id>/
      module.json     what it is: name, knobs, sockets, faces, look, load
      sounds.json     its sounds
      SPEC.md         what it is good for, how it behaves, where everything comes from
      src/module.c    or module.cpp: the sound. It may include other files in src
      art/            its pictures, if it has any: svg, png, jpg
      test/           your own tests, if you like. Not run by us

- `id` is permanent, lower case with dots, and the folder's name: `atelier.syn.<name>`, `atelier.eff.<name>`.
- The code is your own, or MIT with its notice kept. No GPL. The pictures are your own, or free to use and change.
- Recordings, waves from elsewhere and bought presets never go in the folder. See [Packs](#packs).
- Pictures: up to 2 MB each and 10 MB together. An svg is a plain drawing: no scripts, nothing loaded from elsewhere.

## The code

- C11, or C++17 without exceptions, RTTI and static constructors. `src/module.c` is the only file compiled; it includes the others.
- From the standard library, only headers for mathematics, memory and number types (the list is `HEADERS` in `check.py`). No
  assembler. The app runs on ARM, the check often on x86: use intrinsics only with a plain C way beside them.
- All modules end up in one program. So everything is `static` except the one thing made with `AGM_EXPORT`.
- **No globals that change.** Everything that changes is in the copy's own memory. `const` tables are fine.
- **No memory calls, files, locks, printing, threads or clocks**, anywhere.
- Chance takes its seed from a knob or a constant, and may go on from there with a count of the notes. The same events give the same sound every time.

## One copy, from start to end

A copy is one use of the module. The same module in two slots is two copies, which know nothing of each other.

A player can have two sounds and go from one to the other in the middle of a phrase. Which one is up makes no difference to your copy:

- It may still get notes while the other sound is up: a note ends in the copy it began in, and a loop goes on in the place it was played in. So
  don't take a pause in the notes for the end of the song.
- Any instrument's copy rests after about 6 s of silence with no note held: no `render`, and nothing tells it so. The next note wakes it.
- Both sounds may be yours. Two different ones are two copies, each with its own knobs and its own load. The same sound in both places is one copy.
- A cable stays with its module when the player flips. If both sounds are of that module, it moves the knob in both. What a player does (loud,
  press, slide, pitch) is one lane for both sounds.
- The app puts an effect only into a player's first place, or into the places for effects.

| Call | When | Rule |
|---|---|---|
| `size` | first | Bytes one copy needs, up to 32 MB. 0: it can't run. Files of a pack don't count |
| `open` | once | `me` is that much memory, all zero, aligned to 64 bytes. This is where tables are filled. It never runs on the audio thread, but keep it under 0.1 s, because a song may open many copies. Return 1 |
| `sound` | once, after `open`. May be 0 | The name of the sound, for whatever is not a knob, such as which recordings to use. If every sound is made of knobs, leave it 0. Return 1 if you know the name, 0 if not |
| `restore` | once, if the song has a save | See [Saving](#saving) |
| `say` | before any `render` | One event. It counts from the first frame of the next `render` |
| `render` | again and again | The sound of the next 32 to 256 frames, always a multiple of 32 |
| `save` | between two renders | See [Saving](#saving) |
| `close` | at the end. May be 0 | Nothing to free, so most modules leave it 0 |

- `say`, `render` and `save` run on the audio thread, one at a time. They never wait, and take the same short time always.
- The app starts a copy with `AGM_KNOB` for every row, then tempo, key and chord. So your code holds no default values.
- **To change the sound, the app makes a second copy** and lets the first ring out. A playing copy never gets `sound` again.
- The app splits its blocks so that no event comes more than 32 frames late. You don't need to queue events.
- The rate can be 44,100, 48,000 or 96,000. It never changes for a copy.

## Events

`agm.h` lists them all, with what each field holds. The rules round them:

- **Notes.** At most 16 are held at once: the app ends one before it starts a seventeenth. `id` is the note's own number until
  its note off, then it may be used again. After the note off the note rings out as you like, so keep a few voices more than 16.
- Bend, press and slide start at 0 for each new note. If the finger landed with something else, those events follow at once,
  before the next `render`. They then come often: smooth them.
- A note on never comes for an id that is still held.
- **Bend** has no limit. Keep the pitch where you can still sound it (up to about 10,000 Hz is plenty), and make partials that would
  go above half the rate quieter, so they don't come back as wrong notes.
- An id you don't know, a row you don't have, an event you don't know: ignore it.
- **Beat.** While the song plays, `AGM_BEAT` comes before every `render`. The song can jump, so take it as it comes. With
  `AGM_STOP` the beats stop, and held notes stay held.
- **Key and chord** are a root and a set of notes. Bit 0 is the root, bit 7 the fifth: C major is `0xAB5`, a minor chord `0x89`.
  A set may hold three notes or a whole scale, and may lack its root: take the bits that are there.
  The chord is the one that Atelier's chords make, on any instrument, for as long as it is held or an arp plays it.
- **A copy made while the song plays** hears `AGM_PLAY` and then `AGM_BEAT` before its first `render`, with the song's place at that moment. So don't wait
  for beat 0 to begin.
- `AGM_QUIET` stops everything, echoes too: silent within 960 frames at any rate (10 ms at 96,000), without a click.
- When no note is held and the song has stopped, the sound ends within 30 seconds. So a note off always lets a very long tail end,
  even in an instrument that rings on. A held note may ring as long as it likes.

## Sound in and out

- 32-bit float, stereo, in the order of the sound ports in `module.json`. No two buffers overlap.
- `out` holds old data: write every frame. `in` without a cable is silence, never a null pointer.
- **Level (an instrument; an effect has its own rule below):** eight hard notes together stay at or under 1.0. One hard note peaks at about 0.1 to 0.2. If the two disagree, the first one counts.
  The check plays the first eight different `note` squares of your Lightpad face, or a chord round middle C if there are none. Every sound of a module is about
  as loud as the others. The app has its own volume and its own limiter, so you need neither.
- Every number you write is finite, whatever the knobs do.

## module.json

The example's file shows every part. Unknown fields are ignored.

| Field | What |
|---|---|
| `id`, `version` | `version` is a whole number that grows with every version you send |
| `kind` | `sound` (an instrument), `effect`, `control` (moves knobs), `generator` (plays notes) |
| `family` | `keys pluck bass lead pad strings winds voice drums loops texture` for instruments, `dynamics tone space echo motion dirt` for effects, `sequence chords utility` for the rest. The browser groups by it |
| `name` | up to 20 characters |
| `about` | one sentence that says what it is good for, up to 120 characters |
| `tags` | up to 8 words in lower case, for searching |
| `caps` | `abi`: 1. `loadQ8`: see [Load](#load). `loadFrom`: `"guess"`, or where and when it was measured |
| `rows`, `ports`, `faces`, `look`, `phrase` | below |

### Knobs: `rows`

    { "key": "cutoff", "index": 3, "name": "Cutoff", "def": 800, "min": 40, "max": 12000, "unit": "hz", "curve": "log", "main": true }

- Up to 512. `index` counts from 0 in order, and is the `index` of `AGM_KNOB`.
- **A key is never renamed, moved or used again**, because songs hold it. New rows go at the end.
- `name` is what the player reads, up to 16 characters.
- `unit`: `norm` (0 to 1), `pan` (-1 to 1), `gain`, `s`, `ms`, `hz`, `db`, `ratio`, `semis`, `deg`, `beats`, `percent`, `bool` (0 or 1),
  `enum` (0 to max in whole numbers, with `choices`, a name for each), `count` (whole numbers from `min` to `max`, shown as they are).
- `curve`: `lin`, or `log` for times and frequencies (then `min` is above 0). It says how the knob's travel maps to its range.
- `main`: one to eight, the best ones to play with first. They get the best places on the devices. The first
  three that turn smoothly are the three knobs every player has at hand, so put those first.
- A touch or a cable **moves a knob for a moment** and lets it spring back. You just get the sum as `AGM_KNOB`, often many times a
  second. So every knob except `bool`, `enum` and `count` has to move without clicks.
- A knob normally changes the notes already sounding. Where that makes no sense, such as the material of a struck bar, it may count
  from the next note on.

An instrument's own modulation (envelopes, LFOs, what press does) is made of ordinary rows: an amount, a target as `enum`.

### Sockets: `ports`

    { "key": "out", "name": "Out", "kind": "sound", "dir": "out" }

| Kind | Carries | Several cables into one socket |
|---|---|---|
| `sound` | stereo sound | added together |
| `notes` | notes with bend, press and slide | played together |
| `control` | one moving value, out of the module. `"min": 0` for 0 to 1, `"min": -1` for -1 to 1 | added, each with its own depth |

- `key` is a word no other socket of yours has, and `name` is what the player reads, up to 16 characters.
- An instrument has at least one notes input and a sound output. An effect has a sound input and output. At most 8 of one kind each way,
  and one notes input.
- Every knob is a control input by itself: don't list any.

**An effect** stands in one of the places for effects: each player has a chain of four and everything together has one, and no player is given up for
it. There it gets no notes and none of the track's knobs, and `AGM_QUIET` when it is switched off. One with a notes input can also be put on a player
like an instrument, whose pads and loops then play it, and works on another player or on everything, as the player chooses. Either way its `render` is called
all the time, with that sound in `in[0]` and `in[1]`, whether or not a note is held, so:

- What it is not asked to change it passes on **to the last bit** (copy it, don't filter it with a filter that is open). The app then keeps the
  player's own echo and room as they were, and makes them from the effect's output as soon as that differs.
- On one player it hears the dry sound, before echo and room. On everything it hears the whole mix, in blocks of 32 frames.
- One that takes notes is played like an instrument: a held pad is a note, with press and slide, and loops play it again.
- A sound of an effect should be about as loud as what comes in. The check warns, and does not fail, when one peaks more than 9 dB above it.
- What comes in may be over full scale, up to about 4 when much plays, and the app turns it down later. So don't cut it off at 1: a loud
  song would crackle in an effect that does nothing. What goes out stays under 16, whatever the knobs do.
- Three things that are easy to miss and that the check looks for with a plain sine: a **place that is read from** (a delay's length, a room's
  pre-delay) must fade over to the new place, about 20 ms, one move at a time, and not jump; an effect must **start at the level it goes on
  with**; and what a distortion pushes **to one side** has to be taken out again, or it thumps.
- It **fades away** once nothing comes in, with every knob at either end: feedback at its top has to lose a little on every round, or the
  effect goes on after the song. It may take long, as strings that ring for 20 s do: what counts is that it gets quieter all the time. One that is
  meant to go on for ever needs a switch for it, and `AGM_QUIET` ends it.
- It needs no `phrase`: the check sends sound through it. `faces.pencil` may stand in an effect too, and there it leans on knobs only.
- It adds no delay of its own to what it passes on. If it fails, the app lets the sound through as it came.
- Useful extras: an envelope, an LFO, how loud it is, the notes of its own sequencer.
- The order in this list is the order in `agm_io` and in `emit`, counted for each kind and direction by itself.
- **Everything works without a cable.** The app makes the usual connections, and draws the back of the rack from this list.
- **Notes out:** call `emit` during `render`, with `at` as the frame in this block. Give each note an id of your own, and end every
  note you start, also at `AGM_STOP` and `AGM_QUIET`.
- Control outputs: write one value per `render`.
- **A cable** goes from a lane to a knob, with a depth from -1 to 1 of the knob's travel. Lanes are every control output of every module, what each
  player does (how loud it is, press, slide, how high it plays), waves in time with the song (a swing, a rise, chance; 1 to 32 beats) and a pad that
  steers (below). One module takes 16. Lanes on one knob add up, and stop at its ends. The app follows a lane over about 5 ms, so your output may
  jump, as an envelope's start does; its knob's place stays yours. The depth is a share of the knob's way from `min` to `max` as its `curve` lays it
  out, so on a `log` knob equal pushes are equal steps to the ear, and you get the value in the row's own unit. Only knobs that turn smoothly take
  one, not `bool`, `enum` or `count`. Players see a control output by its `name`, so say what it follows: "Loudness", "Each cut". `"min": 0` or `-1`
  tells them which way it goes. Cables between sound sockets are not there yet.
- **Steer:** a Lightpad, or a pad on the screen, can move knobs in place of playing notes. Sideways and up are lanes from -1 to 1, press from 0 to 1,
  and the player picks a knob of any module for each. You write nothing for it, and can't tell it from another cable. It is the hardest thing a knob
  meets: a finger may cross its whole range in a tenth of a second, a new place comes about every 10 ms, and lifting brings it back as fast. The app
  draws lines between the places, you get `AGM_KNOB` in nearly every block, and the sound has to follow without steps or crackle: a walk of 5 to 20 ms
  towards the newest value does it. What goes well under a finger is what `main` is for: a knob one hears over its whole travel, not one that only
  does something in its last tenth.

### Faces: `faces`

What every module has, so that it works on every device. The app draws these in the colours of `look`.

- **`panel`:** pages, each `{ "name", "sections": [ { "name", "items": [...] } ] }`. An item is
  `{ "as": "knob", "row": "cutoff" }`, or `switch` (a `bool`), `choice` (an `enum`), `envelope` with `"rows": [attack, decay, sustain, release]`, or `steps` with
  2 to 32 `rows`. Put every row on some page (the check warns if one is missing).
- **`lightpad`:** the pad has 25 squares, and feels position and pressure. Either the whole pad is one field,
  `{ "as": "field", "x": "cutoff", "y": "drive", "press": "warp" }` (`press` may be left out; to the right and up is more), or
  `{ "as": "squares", "squares": [ 25 of them ] }`, from top left to bottom right, row by row. A square is `null` or one of these:

| Square | Does |
|---|---|
| `{ "as": "note", "note": 36, "name": "Kick" }` | plays that key, with strike, press, slide and lift. A drum or a slice of a loop is a note |
| `{ "as": "hold", "row": "crush", "to": 0.8, "name": "Crush" }` | moves the row towards `to` while it is held, by how hard it is pressed, and lets it spring back |
| `{ "as": "knob", "row": "cutoff" }` | a slide of the finger turns it, and it stays |
| `{ "as": "switch", "row": "sync" }`, `{ "as": "choice", "row": "wave", "value": 2 }` | sets it |

  Low notes go at the bottom, like on a keyboard stood on end: square 20 is bottom left. The notes are fixed numbers and don't follow the
  song's key. This is for modules played by squares. Any instrument can also be played with the app's own note grid.
- **`light`** in `agm_io` lets the module light its 25 squares, for example the slice that sounds now. The app picks the colour and shows the touch
  itself. It is 0 when no pad shows the module.

### An Apple Pencil Pro: `faces.pencil`

Optional. A Pencil on the screen plays like a finger, and its pressure is strike and press. Here a module says what else the Pencil does. Nothing new
arrives in `say`: it is all notes and `AGM_KNOB`. The app does not read this part yet; the shape is settled so that a module can already carry it.

    "pencil": {
      "press":   { "row": "drive", "amount": 0.4 },
      "tilt":    { "row": "cutoff", "amount": 0.5 },
      "roll":    { "row": "warp", "amount": 1 },
      "squeeze": { "row": "sync" },
      "assign":  true
    }

- **`press`, `tilt`, `roll`** lean on a knob while the tip is down, and it springs back when the tip lifts. `amount` is -1 to 1: the share of the
  knob's range. `press` comes on top of the note's own `AGM_PRESS`. They need a knob that glides, not a `bool`, `enum` or `count`.
- **`squeeze`** steps a `bool` or `enum` row once. It only arrives while the tip is off the glass, so it can't be held during a note.
- **`assign`:** true lets the player choose other knobs and amounts, which the app keeps with the scene.
- What a module leaves out does what the app does everywhere: roll leans on the first `main` knob, squeeze flips the screen's slot, tilt does nothing.
- Everything must work without a Pencil, so each knob named here is on a page of the panel too.
- Loops keep strike, bend, press and slide. In the first version tilt, roll and squeeze are live only: a loop doesn't repeat them.

### Its own look: `look`

Optional, and wanted: every module may have an art style of its own.

- **`colors`:** all five, as `"#rrggbb"`: `back`, `panel` (behind controls), `ink` (words), `accent`, `glow` (what moves). `ink` must be readable on `back`
  and `panel` (contrast 4.5 or more), because it is read on a dark stage.
- **`knob`:** `arc`, `cap`, `dot` or `bar`. **`letters`:** `plain`, `round`, `serif`, `mono`, `wide` or `narrow`.
- **`face`:** a front of its own, shown before the standard pages. It is a drawing 1000 wide and `height` 200 to 1000 high, with things placed on it:

| `as` | Fields besides `x y w h` |
|---|---|
| `knob`, `switch`, `choice` | `row`. `style` may be `arc cap dot bar`. **`none`** draws nothing: your artwork shows the control, and the app only takes the finger. A knob rises to the right and up; with `"flip": true` to the left and up, for artwork that moves that way |
| `pad` | `note`, `name`: plays that key. How far the finger goes up is slide, a Pencil's force is strike and press. `style` `none` as above |
| `envelope`, `steps` | `rows` |
| `field` | `x_row`, `y_row`: a surface on the screen for two knobs. `style` `none` as above: your artwork moves with both rows |
| `text` | `text`, `size` (16 or more), `color`, `align` (`left center right`), `letters` (other than the look's) |
| `value` | `row`: what the knob says now ("240 ms", "Tape"), with the same fields as `text` |
| `picture` | `file`. With `by` (a number in `view`) or `row` (a knob, from its lowest to its highest), `move` (`turn fade right up grow`) and `to` it moves: at 0 it is as drawn, at 1 it has moved by `to` (degrees, opacity, units, units, or times its size). `show` is `fade` the other way: hidden at 0, and at 1 its opacity is `to`. Opacity stops at 0 and 1, so a `fade` with `to` -1 is gone halfway, and a `show` with `to` 2 is whole halfway |
| `curve` | `view`: `[first, count]`, and `color`. `draw`: `line`, `fill`, `mirror`, `bars`, `dots`, or `ring`. `line`, `fill`, `bars` and `dots` have 0 at the bottom and 1 at the top; `bars` share the width evenly, each 0.7 of its share, in its middle; `mirror` grows from the middle line both ways; `ring` has 0 at half the way out, 1 at the edge. `line`: how thick (4). `glow`: true |

- **Controls that look like yours.** The app's own knobs and boxes are plain, and look the same in every module. For a face with a character of its own,
  draw them: a picture with `"row": "drive", "move": "turn", "to": 270`, a knob of style `none` over it, and a `value` where you want it.
  The picture is as drawn when the knob is lowest. A picture turns round its middle, so draw it in a square.
- **Lamps:** a picture with a `row` and `"at": 2` has moved only while that switch, choice or count is at 2. One for each choice, with
  `"move": "show", "to": 1`, and a `choice` of style `none` over them all.
- `"blend": "add"` on a picture or a curve adds it to what lies behind, as light does.
- An svg: shapes, paths, gradients, clips. iOS may not draw filters, text, masks or style sheets. So draw words as paths, and make soft glows, grain
  and photographed materials as png.
- On an iPad's whole screen there is room for a `height` of about 580 to 680. A lower face leaves bars above and below. Beside the pages, in a module of the bench,
  a face shows only where its smallest control is still 40 points: with 60 of 1000 that takes the whole screen, with 110 less than half of it.
- `art` is the picture behind everything: `art/<name>.svg`, `.png` or `.jpg`. Make a png about 2000 pixels wide.
- A control is at least 60 by 60, and no two overlap. Other things may lie anywhere, in the order you list them.
- Keep the drawing inside its frame: a circle that reaches over the edge is cut off straight. Keep lines and edges away from the knobs and from
  their names, which stand in the lowest 30 of each knob's place.
- A `curve` of a wave needs about 10 ms of sound to look like one; one block is less than 1 ms. Keep the last samples in your own memory, and start
  where the wave rises through the middle, so that a steady note stands still.
- **`view`** in `agm_io` is 256 numbers from 0 to 1 (`AGM_VIEW`; 128 until January 2027) that your `render` may write for `picture` and `curve`, and
  for a face you draw yourself: a wave, a level, a playhead. The app shows the newest about 30 times a second. It is 0 when the face is not on screen.
  The screen looks far less often than `render` runs, so a level that only shows the last block misses what came between: keep the highest in your
  own memory and let it fall. What is heard must never depend on whether `view` is there: `kit/same.py` says when it does.
  Every host hands it over all zero, so what you do not write is 0. `kit/seen.py` prints what an effect writes.
- **What the app keeps the same everywhere:** the thin frame round the face with the module's name, the sound's name with back and next, the way to the
  browser and the slots; how a knob turns under a finger, and the value it shows; the cables; the devices' own lights. Leave those out of your drawing.
- When there is little room, the app shows the standard pages in your colours. So never put a knob only on the face.

### A face the module draws: `look.face.draw`

For a face that moves in ways a list of things cannot say: shapes that bend, many pieces at once, things a finger drags that are no knobs. Your own
code says what is seen, about sixty times a second. `atelier.eff.example` is a small finished one: an echo drawn as a tape, with no knob on it.

```json
"face": { "height": 430, "draw": { "pictures": ["art/reel.svg"], "words": ["Time", "Again"] } }
```

```c
typedef struct { float head; } Seen;                       /* what you keep between frames */
static void draw(void *keep, const agm_look *now, agm_list *to) { ... }
AGM_FACE(atelier_eff_example) = { sizeof(agm_face), sizeof(Seen), draw };
```

- A face has `draw` or the things of the table above, not both. `art` may still lie behind it.
- **`draw` runs on the screen's side,** never inside `render` and never with `me`. Of the sound it knows only what `render` wrote to `view`: write
  plain numbers there (a level, a place, how long ago), and let `draw` make the picture of them. It gets `keep`, memory of its own that is all zero
  when the face comes on screen (at most 256 KB), and `now`: each row's value, `view`, the seconds since the face came on and since the last frame,
  the fingers, and the song: whether it plays (`playing`), its beats a minute (`tempo`) and its place in beats (`beat`), which stands while the
  song does. The rules of the code count for it too: no memory asked for, no files, nothing global that changes.
- **Whole from the first frame.** The first frame comes before anything has been heard: `view` is all zero, and a copy that has not run yet
  looks the same. The app shows the face so, silent and still, on the module's card. So draw everything that is there when it is silent, every handle
  included, and let the sound only move it. The check fails a face whose first frame shows nothing.
- **The list.** `draw` fills `to` from the back to the front with the helpers of `agm.h`: `agm_picture` (one of `pictures`, or a part of it, so a
  sheet of frames is one file), `agm_shape` and `agm_line` over corners you give with `agm_corner`, `agm_oval` and `agm_arc` (an oval, a ring, a
  part of either), `agm_words` (one of `words`), `agm_value` (a row as the app writes it, or a number of your own in that row's unit),
  `agm_number` (a number of your own in a unit you name: `AGM_AS_S`, `AGM_AS_DB` ..., for what really is where no row says it), `agm_move` ...
  `agm_back` (everything between is moved, turned, leant, grown or made fainter as one sheet), `agm_window` ... `agm_back` (everything between is
  seen only inside the corners). At most 2,048 entries and 16,384 corners a frame, sheets and windows 16 deep. Places are in the face's units:
  1000 wide, `height` high, y down; angles in degrees, clockwise, 0 at the right; a colour is `0xRRGGBBAA`, so every colour has its own
  opacity, each end of a run too.
- **Many of a kind.** A shape and the line round it may name the same corners, which then count once. A line with `AGM_PAIRS` takes every two
  corners as a stroke of its own: a thousand rain drops, grid lines or grains are one entry. What a number in a unit cannot be (no number at
  all, as the dB of silence is) is an error: hold it in.
- **How it is painted,** the same in the app and on the kit's page. `AGM_SMOOTH` is the curve through every corner: the piece from a to b is a
  cubic whose inner points are a + (b - before) / 6 and b - (after - a) / 6, and at the ends of an open line the end counts twice. A sheet is put
  at its place, turned there, leant, then grown. `AGM_ADD` adds light to what lies behind. `AGM_RUN` runs a shape from one colour to another
  between two places, and a filled oval from `color` in its middle to `color2` at its rim. A part of an oval goes from an angle so many degrees
  on (the other way when that is less than 0), and is nothing at 0, so a ring that shows how much can fall to nothing; filled, a part is a
  wedge from the middle. Words stand in the middle of their box's height, at its left, middle or right, and are made smaller when they are too
  long; a box of no width is a point they are set at, and they are never made smaller then. `AGM_EDGE` puts an edge in `color2` round the
  letters, for words that lie on a picture. A number is written as the app writes a value of its unit, a value halfway between two as the even one.
- **What a finger can take** is an `agm_handle` with a number of your own (0 to 63), a box and the row or two rows it moves. Nothing is drawn for
  it: draw the thing yourself, and put the handle where it is. The app makes the box 60 by 60 at least. While a finger holds it, `agm_held` gives
  you where the finger is, where it came down and what the rows stood at then. Say what that does with `agm_set`: the app turns the row as it
  turns any knob, and the next frame has the new value. An `agm_set` with no finger on a handle of that row is an error. Four fingers at
  once, one to a handle. A tap on a handle with `AGM_STEPS` steps its row on, for a switch or a choice; two quick taps on any other send its rows
  back to where the sound has them.
- **Less motion.** When `now->calm` is set, the player has asked for that: nothing moves by itself then. What is heard, what a finger does and
  where the song is still move.
- **Never only a flash.** What moves should say something true: where the echo is, how much is taken away, what the knob did. A picture that
  merely gets brighter with the sound says little; move it, bend it, or let it travel.
- Letters are 16 or more, as on every face. VoiceOver finds each handle and names it after its rows, so no row needs a name drawn for that.
- The standard pages still show every knob, so a row may be left off the face.
- **To see it:** `python modules/kit/face.py modules/<id> face.html` builds your module for the browser and writes a page that runs it: the sound goes
  through unheard, the face moves, a finger or the mouse takes the handles, and a slider for each row stands under it. Its song always plays, at
  120. Add `?calm` to the page's address for less motion, `?still` for a picture that stands and `?first` for the first frame, before anything
  has been heard. It needs clang with `wasm-ld`, or `python -m pip install ziglang`, and a module written in C.

### A phrase: `phrase`

A few notes that show it off, played when someone presses "listen" and by the check: up to 64 of
`{ "at": 0, "len": 1, "note": 60, "strike": 0.8, "press": 0.5, "slide": 0 }`, in beats, at 120 beats a minute. The key is let go at `at` + `len`
and rings out from there; press and slide are said once, as it begins. It ends within 32 beats.
Only for modules that take notes.

## Sounds: `sounds.json`

    { "sounds": [ { "name": "Small Bell", "family": "pluck", "tags": ["glass"], "knobs": { "ratio": 3.5 } } ] }

- Up to 1024. The first is what you hear when the module is loaded.
- `knobs` holds only what differs from `def`. `family` and `tags` are for the browser, and `family` falls back to the module's own.
- `name`: up to 24 characters, each one once, your own words.
- The app does everything round it: searching, favourites, back and next, and saving the player's own sounds.

## Packs

A pack is a zip that the player opens on the device. It brings recordings and waves, stays private, and needs no new version of the
app. It holds the files, and a `sounds.json` like the one above for the sounds that need them.

- `f->get(f->ctx, "piano/c3.wav", &bytes)` gives a whole file as it is on the disk, or 0. Names use `/`. Read the format yourself, and check every size:
  a file can be damaged. Call it only in `size`, `open` and `sound`.
- **Long recordings:** files are not loaded into memory. The first touch of a part reads the disk, which is too slow for `render`. So in `sound`, read
  through the first half second of each recording. While one plays, call `f->ahead(f->ctx, from, bytes)` for the part about half a second ahead.
- The module works without its pack: it opens, and has at least one sound that needs none.
- To check with a pack: `--pack FOLDER`.

## Saving

Most modules write no code for this: `save` and `restore` are 0. The song keeps the module's id, the sound's name, the knobs that differ from it, and the cables.

What is no knob, such as a drawn wave, goes through `save` and `restore`. `save` returns the bytes it needs, up to 64 KB, and writes only when `room` is
enough (first it is called with `to` 0). Start with a version number of your own. `restore` gets back what some version of your module
once wrote, or damaged bytes: check everything, and return 0 if it is no good. It comes after `sound` and before the knobs.

A recording made by the player does not fit there. The first module that needs one asks for it.

## Load

`caps.loadQ8` is what one copy costs with eight notes held, in 1/256 of one core of an iPad mini (A17 Pro), at 48,000 in calls of 32 frames.
**The ceiling is 38**, which is 15 %. The check measures on your computer. Until someone measured it on the iPad, write a guess on the high side and
`"loadFrom": "guess"`; three times what the check measures on a fast computer is a fair one. The cost should not jump: a note that starts costs no more than one that sounds.

## Many modules

Atelier is meant to have dozens.

- **Having a module costs next to nothing.** Nothing of it runs until it is put in a slot, and the browser reads only the json files.
- Several of a kind are welcome, such as five drum machines. Each has its own id and stands in the same `family`.
- **Swapping while playing:** the app opens the new copy beside the old one and switches on the bar. The old one gets its note offs, rings out, and
  is closed. Its loops and cables stay with the slot.
- **What it all costs together** is measured while it plays: Atelier's Sounds page shows the share of its time that the sound engine uses, and how
  often it came too late. `sh apple/Core/test/load.sh` tells beforehand, on a computer, what each module adds and what full songs cost.
- If a song's module or pack is missing, its place stays, with its name, and the loops are kept.
- iPadOS lets no app download new code. So a new module comes with a new version of the app. New sounds for it can come any time, as a pack.

## What the check does

It reads the json files, looks into the compiled code for forbidden calls and globals, then plays every sound: phrase, eight hard notes,
silence after letting go and after `AGM_QUIET`, blocks of 32, 128 and 256, two copies at once, sixteen random fingers with every knob moving at three
rates, each knob jumping from end to end, saving, and damaged saves. It also measures how an instrument plays, and warns:

- **in tune:** one note in every octave from key 36 to 96, and key 60 bent by 12. More than 30 cents off is a warning. It listens for the strongest
  tone near the pitch, and says nothing where there is none. A wide vibrato counts too: if it's meant, let the warning stand and say why.
- **strike:** a hard strike should be at least 1 dB louder than a soft one.
- **a held note:** press and slide should change a note that already sounds. The check also lists the knobs such a note doesn't hear. That's
  right for an attack or a release; for a tone or a filter it's a mistake.

Sounds of the families `drums`, `loops` and `texture` are measured for strike only, and effects not at all.

**An effect** gets the same tests with sound in place of notes. What comes in is a bright saw that peaks at 0.35, 110 Hz on the left and 165 Hz
on the right, half a second long, every 0.75 s. After `AGM_STOP` nothing comes in. Then:

- **after `AGM_QUIET`** it renders 960 frames, and from there on, for 9,600 frames, every sample has to be under -60 dB, at 48,000 and at 96,000.
- **ringing on:** after the stop it may ring for 30 s if it gets quieter all the time, with each knob at either end.
- **on a plain sine** of 110 Hz at 0.1, which hides nothing: it should not start much louder than it goes on, nor lean to one side, and a knob or the
  tempo that moves should add no edge.

For instruments and effects alike, every knob is turned to its ends in a new copy, and again in one that already runs: both should be heard.

**A face the module draws** is run as the app runs it: its first frame before anything is heard (it has to show something, and it warns when a
handle is missing then), three seconds with sound and a song at 120, then with less motion asked for, nothing heard and the song stopped (it has
to stand still), then a finger on each handle, dragged across and up and back (it warns when that turns nothing) and a tap where a tap steps, then
1,500 frames with everything at random. Every entry has to be good: a picture, words and rows that are there, corners that are in the list,
numbers that are numbers, letters of 16 or more. It says how many entries and corners the face needs at the most and how long a frame takes, and
warns over 2 ms.

With many sounds, the longest tests run on the first 24 only,
and saving on the first three. The rules count for all of them.

A warning is not a refusal: read it and decide. How it sounds is for people to judge.

## Changing this contract

Only the app's side edits this file, `agm.h` and `kit`. Ask for what you need, with the module that needs it. Additions keep version 1: structs grow at
the end, and `bytes` says how much is there. Anything that would break a finished module gets a new version number, and the old one keeps working.
