# Make a module for Atelier

Atelier is an iPad app for playing music with ROLI Lightpads and MPE keyboards, where every finger bends, presses and
slides a note of its own. **Atelier is the host, and modules are the instruments and effects loaded into it**, the way
VSTs load into a music program. This folder is everything you need to make one: you don't need the app, a Mac, or the rest
of this repository.

A module is a folder with the sound in C or C++, a description of its knobs and sockets, its sounds, and its artwork. The
app does the rest: it plays the module from any device, saves it in songs, loops it, wires it to others, and draws it.

| File | What it is for |
|---|---|
| this page | the way from an idea to a module in the app |
| [CONTRACT.md](CONTRACT.md) | every rule and every field. Read it before you write code |
| [agm.h](agm.h) | the interface: the only header of ours that you include |
| [atelier.syn.example](atelier.syn.example) | a small finished module that passes every check. Copy its shape |
| [atelier.eff.example](atelier.eff.example) | a small effect that draws its own face: a tape, with nothing on it that is a knob. Read its `src/face.h` before you draw one |
| [kit/new.py](kit/new.py) | makes your folder, ready to be changed |
| [parts.h](kit/start/atelier.eff.start/src/parts.h) | small parts for an effect: knobs that walk, delay lines, switches that don't click, a mix, a picture. An effect's folder starts with a copy, which is yours; an instrument may copy it too |
| [kit/check.py](kit/check.py) | tests a module the way we do, and writes its sounds as wav files |
| [kit/face.py](kit/face.py) | draws its faces into a web page, so that you can look at them |
| [kit/same.py](kit/same.py) | says whether a module still sounds the same to the last bit after a change that should change nothing a player hears |
| [kit/seen.py](kit/seen.py) | prints what an effect tells its face while a made-up sound goes through it |
| [CHANGES.md](CHANGES.md) | what is new in the kit |

## What makes a good one

- **It is an instrument of its own**, with a reason to exist beside the others: an engine, a way of answering the fingers, or
  a character that nothing else in the app has. Say in one sentence what it is good for.
- **The touch is the instrument.** Strike, press, slide, bend and lift each do something you can hear, in every sound. A knob you
  could turn with a mouse is second.
- **It sounds good in the first ten seconds**, on the first sound, with no knob touched.
- **It looks like itself**, and like a rare instrument, not like a web page. Different modules may look completely different:
  paint, metal, paper, neon, a woodcut. The app keeps a thin frame round it that is the same everywhere. What makes a face look
  like a form in a browser: rows of equal knobs, rounded boxes with an outline, a title above each group, much empty flat
  colour. What helps: one large thing in the middle that moves with the sound and says how the synth works; controls drawn as
  part of it (style `none`, see CONTRACT.md); sizes that differ with importance; material, light and depth; few words.
- A full instrument has dozens of sounds that differ from each other. Sixteen good ones are a fine first version.

## Seven steps

You need Python 3.9 or newer and a C compiler. If there is none, `python -m pip install ziglang` brings one on any
computer, and the check finds it by itself. **If you can't run anything,** such as an AI that only writes files, write it all the same, and say in
SPEC.md what was never tried: we run the check and send you what it says.

1. **Read** CONTRACT.md and the example's files.
2. **Pick an id** that no folder here has: `atelier.syn.<name>` for an instrument, `atelier.eff.<name>` for an effect. It
   can never change. This makes the folder, from a small finished module. The check says OK to that copy at once, which
   says nothing about yours yet: the line "still the example's" lists what is left to replace:

       python modules/kit/new.py atelier.syn.<name> "Its Name"

3. **Write SPEC.md first**, one page: what it is good for, what each part of the touch does, how the sound is made, where the
   ideas and the code come from, what is unfinished.
4. **Write the sound** in `src/module.c` (or `module.cpp`). Run the check early, with one plain sound, and often after that:

       python modules/kit/check.py modules/atelier.syn.<name>

   To see what it does in numbers, and to compare it with something else, measure it. This writes tables of the loudness and
   brightness of every sound, the effect at ten frequencies, and each knob at five places:

       python modules/kit/check.py modules/<id> --numbers numbers.md

   After a change that should change nothing a player hears (a number for the face, tidier code), ask whether it still sounds the
   same to the last bit. This holds the folder as it is against the last commit, or with `--from` against any other:

       python modules/kit/same.py modules/<id>

5. **Make the sounds** in `sounds.json`, and listen. `--wav OUT` writes the phrase of each sound as a wav file. If you
   can't listen, look at the numbers: loudness, spectrum over time, and how both change with press and strike.
6. **Draw it.** `python modules/kit/face.py modules/<id> face.html` makes a page to look at.
   Its first picture is live: knobs turn, choices change, and what follows the sound moves.
   For an effect, `python modules/kit/seen.py modules/<id> 128 8` prints the numbers its `render` writes to `view` while a made-up
   sound goes through it (here numbers 128 to 135), so that you see what a picture has to work with before you draw it.
   A face can be a drawing with things placed on it, or your own code can draw it sixty times a second (CONTRACT.md, "A face the module
   draws"): take that for a face that bends, travels or is taken by the hand. The page then runs your module itself.
7. **Send it** when the check says `OK`. See below.

## Things that go wrong the first time

Read this list before you write the sound: every line has cost somebody a day. For an effect, parts.h already has the answer to
the clicks, the crackle, the lean and the sound that never ends.

| The check says | What it usually is |
|---|---|
| clicks | a value that jumps. Let it walk: once per 32 frames work out where it should be, and go there in a straight line over the 32. The example does this with every knob |
| blocks of 128 sound different from blocks of 32 | slow work done once per `render`. Split the block into steps of 32 and do it once per step |
| too loud | eight hard notes add up. One hard note should peak at about 0.1 to 0.2 |
| may crackle | a delay whose reading place moves in steps. Read the old and the new place and fade between them in about 20 ms, one move at a time |
| still sounds 30 s after the sound stopped | a feedback loop that loses nothing. Keep its strength below 1 at the knob's top: 0.95 for an echo, 0.985 for a short loop as in a flanger |
| leans to one side | a lopsided distortion. Take out what lies under about 12 Hz at its end |
| a global that changes | a table filled at start-up, or `static` state. Tables: `const` with the numbers written out, or fill them in `open` inside your own memory |
| it calls ... | memory, files, locks, printing and clocks are not allowed anywhere in a module |
| not silent after AGM_QUIET | something that still holds a little, such as the filter that takes out the lean, rings an emptied loop again. Empty everything, and let the loop hear nothing for a moment |
| heard when a copy is new, and not when it is turned later | a value that is taken over once and then kept, or a walk to it that nobody goes on with. Read the knob again once per 32 frames |
| still sounding 30 s after | a voice that never counts as finished. End it below about 0.0001 |
| cents sharp or flat | a delay line that forgets the delay of the filter in its loop. The error grows with the key, so test high notes |
| a held note does not hear these knobs | the value is read once, when the note begins. Read it once per 32 frames, and walk there |
| switching these while it sounds clicks | a choice or a switch that changes the sound from one sample to the next. Let the old and the new run side by side for about 10 ms and fade over |
| a different sound the second time | memory you did not set, or chance without a fixed seed |

## Sending it in

Either way, send only your folder `modules/<id>/`:

- **on GitHub:** a pull request to `ewlusky/afterglow` with that folder and nothing else;
- **otherwise:** the folder or a zip of it, through whoever asked you to make it.

This repository is public. Recordings, waves from elsewhere and bought presets never go in: they travel as a
[pack](CONTRACT.md#packs), privately.

Send the page about it along, as the text of the pull request or as a file beside the folder:

    python modules/kit/check.py modules/<id> --report report.md

It has everything the check said and measured. Fill in its last three lists: why a warning may stay, what you could not test, and
what slowed you down in this kit. Where the code, waves and pictures come from stands in SPEC.md.

**On GitHub, step by step,** with [git](https://git-scm.com) and [gh](https://cli.github.com), after `gh auth login`. Start from a copy of your own:

    gh repo fork ewlusky/afterglow --clone
    cd afterglow
    git switch -c module-<name>

Make the module there. When the check says `OK` and report.md is filled in (keep it outside `modules/<id>/`):

    git add modules/<id>
    git status
    git commit -m "<Name>: what it is, in one line"
    git push -u origin module-<name>
    gh pr create --repo ewlusky/afterglow --base main --title "Module: <Name>" --body-file report.md

`git status` should list your folder and nothing else under "Changes to be committed". Add `--draft` while it isn't finished. If you may push to
this repository itself, clone it in place of the fork; the rest is the same.

**What happens then.** We read the code, run the same check with stricter memory tests, measure its load on the iPad and
play it. You get one answer with three lists, and each point names the file and the rule:

1. **Must change** before it can go in. If it is small, we change it ourselves and show you how.
2. **We changed** this, and why, so your copy and ours stay the same.
3. **Ideas**, which are yours to take or leave.

When it is good, it is built into the app, with its maker's name in SPEC.md, and Evan plays it there. What Evan's ears say comes back to
you. Later versions come the same way, with `version` one higher.

**Questions** go into a GitHub issue whose title starts with "Module kit:", or to whoever asked you. If the answer was
missing from these pages, we add it here. If you need something the contract doesn't have, say what your module wants
to do with it; that is how the contract grows.

**When the kit changes,** the top of CHANGES.md says what is new and whether you need to do anything. Every module in this folder is
checked again with every change of the kit, so a change can't quietly break a finished one.

## What we haven't tried yet

Two AIs have made a module from these pages. One could only write files; the other ran the check and sent its module in. Still open:

- The steps on GitHub above, from a fork, by somebody who has nothing but these pages. The second AI was given its commands.
- A computer without a compiler. There was one already.
- Whether the pages lead to a module that is good, and not only one that passes. Nobody has listened to those two yet, and the check can't hear whether a sound is worth
  playing. It can't see either whether a face is your own: "still the example's" finds exact copies only.

If you are the first to try one of these, tell us how it went in the last list of your report.

Not made, approved or supported by ROLI. ROLI, Lightpad and the names of its products belong to their owners, and are used here only to
say what the app works with.
