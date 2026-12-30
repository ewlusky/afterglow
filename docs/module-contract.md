# The module contract, version 1 (draft)

What a module gives the Atelier app so that the app can load it, play it, save it, show it and wire it to others.
A module's author works only in `modules/<id>/`. The app side (the **platform**) is `app/`, `apple/Core`, `apple/Kit` and
`apple/Atelier`, and a module never changes it.

**State on 30 December 2026: this is a design.** Nothing in `modules/` is built or loaded yet. What exists is named at the
end. The first modules are whole instruments: a synth engine with its own sounds. Effects, controls and generators use the
same contract.

## What is in the folder

    modules/<id>/
      module.json     what it is: name, knobs, sockets, faces, load
      SPEC.md         how it behaves, and where the knowledge came from
      src/            C or C++, with nothing outside the folder but agm.h and the standard library
      sounds.json     the names of its factory sounds, and the knob values of those that need no recordings
      test/           what the author tests beyond the common test

- `id` is permanent, in lower case with dots (`atelier.syn.<name>`), and equal to the folder's name.
- The code is the author's own, or MIT with its notice kept. This repository is public.
- Recordings, wavetables taken from elsewhere and bought presets never go in the folder. They travel as a pack (a zip the
  player opens on the device), and the module asks for its files by name.
  The pack has a `sounds.json` of its own, so that the app can list its sounds before it opens the module.
- There is no list to add a line to. The build finds the folders.
- iPadOS does not let an app download new code. So a new engine arrives with a new build of the app, and new sounds for it
  can arrive at any time as a pack.

## Load, play, close

`agm.h` will hold this (names may still change until the first module runs):

```c
typedef struct { int what, at, id, index; float v; } agm_event;   /* at: frame in this block; id: which note */
typedef struct { int bytes; void *ctx; const void *(*get)(void *ctx, const char *name, size_t *bytes); } agm_files;

typedef struct {
  int bytes, frames;                                       /* bytes: of this struct, so that it can grow */
  const float *const *in;  float *const *out;              /* two channels for each sound socket, in the order of ports */
  float *control;                                          /* one value for each control output */
  void *ctx; void (*emit)(void *ctx, int socket, const agm_event *e);      /* notes out */
  float *light;                                            /* the 25 squares, 0 to 1: see Faces */
} agm_io;

typedef struct {
  int bytes, abi;                                          /* abi 1 */
  const char *id;
  size_t (*size)(float rate, const agm_files *f);          /* bytes of one copy */
  int  (*open)(void *me, float rate, const agm_files *f);  /* 0: could not */
  int  (*sound)(void *me, const char *name);               /* a factory sound, or pack/<pack>/<name> */
  void (*say)(void *me, const agm_event *e);
  void (*render)(void *me, const agm_io *io);
  void (*close)(void *me);
  size_t (*save)(void *me, void *to, size_t room);         /* these two may be 0: see Saving */
  int  (*restore)(void *me, const void *from, size_t bytes);
} agm_module;
```

| Event | Value |
|---|---|
| note on, note off | strike and lift, 0 to 1 |
| bend, press, slide | per note: semitones, 0 to 1, -1 to 1 counted from where the finger landed |
| knob | `index` is the row in `module.json`, `v` is in that row's own unit, cables already added |
| tempo, beat, play, stop | beats per minute, the place in the song in beats |
| key, chord | the key's root and scale, the chord sounding now |
| quiet | stop every note at once |

- At most 16 notes sound at once. The platform gives each an `id` that is its own until after the note off.
- `render` gets 32 frames or a multiple of it, at most one engine block, in 32-bit float stereo. A socket with no cable
  gets silence, never a null pointer.
- `say` and `render` are never called at the same time for one copy. Neither may allocate, lock, read a file or wait.
- `open` and `sound` run away from the audio. To change a sound, the platform prepares a second copy and swaps it in, so a
  playing copy never loads.
- Everything that changes in a copy is inside its own `size` bytes, and `open` allocates nothing. Files from `agm_files` are
  shared by all copies, read-only, and stay in place while a copy is open. No changing globals: used twice, a module gives two separate copies.
- A copy keeps the rate it was opened with. When the rate changes, the platform closes it and opens a new one.
- With the same events a copy gives the same output every time. Chance takes its seed from a knob.

## Knobs

`rows` in `module.json`, as the module factory writes them now: `key`, `index`, `def`, `min`, `max`, `unit`. One
field is new: `curve`, `lin` or `log`, for how the knob's travel maps to its range.

- A key is never renamed, moved or used again. New rows go at the end.
- Mark at most eight rows `main`, the best ones to play with first. They get the Lightpad's and the panel's best places.
- A touch on Steer, or a cable, is **added on top of** the knob. The saved knob does not move, and it springs back.
  It moves along the knob's travel, so it follows `curve`, and it stops at `min` and `max`.

## Saving

Most modules write no save code. The platform stores its `id`, the name of its sound, the knobs that differ from that sound,
its cables, and which slot it sits in. What is no knob, such
as a drawn wave or a step pattern, goes through `save` and `restore`, starting with a version number of the author's.
It holds at most 64 KB, because it travels inside the song. Sound a module records itself does not fit there: it needs a
file of its own, which is an addition for the first module that records. Knobs an older app does not know are kept as they are. If the module or its pack is
missing, the slot stays with its name and the loops are kept.

## Faces

A module describes its three faces and draws none of them. The platform draws them, so all modules belong together and get
new looks for free.

1. **Panel:** `pages`, each with `sections`, each with items: a row's key and how to show it (knob, choice, switch,
   envelope, wave, step row).
2. **Lightpad:** 25 squares, or the whole pad as one field with two knobs. A square is one of these:
   - `note`: strikes a note number of the module's choice, with strike, press, slide and lift like any other note. A drum or a
     slice of a beat is a note.
   - `hold`: moves a row while it is held, by how hard it is pressed, and springs back on release. The saved knob stays.
   - `knob`, `switch`, `choice`, or nothing.

   The module may light its squares through `light` in `agm_io`, for example the slice that is sounding. The platform picks
   the colour, shows the newest value about 30 times a second, and draws a touch by itself.
3. **Keys:** the scale and chord colours of the app, unless the module gives certain keys a job.

Also: a name, one sentence that says what it is good for, a phrase that shows it off, and a small emblem. Its controls take
the colour of the instrument it sits on.

## Sockets and cables

`ports` in `module.json` lists what can be wired. There are three kinds, and a cable joins two of the same kind.

| Kind | Carries | More than one cable into a socket |
|---|---|---|
| sound | stereo audio | added together |
| notes | notes with their bend, press and slide | played together |
| control | one moving value, 0 to 1 or -1 to 1 | added, each with its own depth |

- Every knob is a control input by itself and needs no entry. An engine lists at least `notes` in and `sound` out.
- Useful extra outputs: an envelope, an LFO, how loud it is, the notes of its own sequencer.
- Everything works without a cable. The platform makes the usual ones: device to notes, sound to the slot's effects, then
  level, then the room.
- Control is read once per 32 frames. A cable that would close a circle is refused in version 1.
- Beat, key and chord reach every module as events. They need no cable.
- The view of the back of the rack is drawn from this list.

## Load

`caps.loadQ8` says what one copy costs with eight notes held, in 1/256 of one core of the iPad mini (A17 Pro), at 48 kHz, in
calls of 32 frames (the dearest case). Everything that is on by default together stays under half a core. The proposed ceiling for one engine is 15 %
(`loadQ8` 38). A number that was not measured on the iPad is marked as a guess.

## The common test

One command on Windows, macOS or Linux, which writes files and plays nothing aloud. It checks that a module:

1. loads, and refuses a wrong file without falling over;
2. plays each factory sound, with no silence, no broken numbers and nothing above full scale;
3. gives the same output in blocks of 32 and of 128;
4. gives two copies that do not disturb each other;
5. follows every knob from end to end without a click louder than a set limit;
6. comes back the same after save and load, and refuses a damaged save;
7. is silent after `quiet`, and allocates nothing while playing;
8. has valid `module.json`, faces and ports.

A module that passes can be merged. How it sounds is for Evan to judge.

## What exists, and what the platform still has to build

| Part | Today | To build |
|---|---|---|
| Sound | `ag_host` (`app/ag_engine.h`): notes with bend, press and slide, three macros, tempo, and `render`. TROPIC, SOLO and TRIO play through it | `agm.h` over it: more than one copy, all knobs, beat, key, chord, sound inputs |
| Knobs and saving | `HubType`, `HubRow`, `HubBook` on `claude/modular-screens` | main, two slots per instrument, saving in the song |
| Added on top of a knob | the engine's own knobs, same branch | a module's knobs |
| Faces | by hand for each built-in page | drawing from the description |
| Cables | one device can drive one module's knobs, same branch | sockets, cables, the back view |
| Test | `check_modules.py`, for `module.json` only, not in this repository | the common test, and one tiny synth as an example |

The platform's first delivery is `agm.h`, the common test and the example. A module can be written and tested against those
before the app can load it.

## Changing this contract

Only Naps edits this file and `agm.h`. A module's author who needs something else asks for it with the case that needs it.
Additions keep `abi` 1. Anything that would break a finished module gets a new number, and the old one keeps working.
