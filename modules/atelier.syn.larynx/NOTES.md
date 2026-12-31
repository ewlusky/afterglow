# Notes on making Larynx

The log the job asked for: every place where the guide was unclear, wrong, missing
something or cost me time, with what I did instead and what sentence would have helped; and
every message of the check that I did not understand at once. Written as I went, over two
rounds — the second began when the check's answer came back. Read it as the maker's side of
a conversation about the kit.

## First, the thing that shaped everything

**The kit and the example were not in what I was given.** JOB.md says the guide "leads to
everything else you need (CONTRACT.md, agm.h)" and tells me to look at "the kit folder, the
example (modules/atelier.syn.example)". My handoff contained README.md, CONTRACT.md,
CHANGES.md, agm.h and my own folder — **no `modules/kit/` and no `atelier.syn.example`**. The
starter in my folder *is* the example under a new id (its own header comment says so), so I
had its shape after all; but `kit/new.py`, `kit/check.py`, `kit/face.py` and the `HEADERS`
allow-list inside the check never existed for me. I also had no way to run anything at all
(no shell, no compiler, no audio). README step 1 anticipates exactly this — "If you can't
run anything, such as an AI that only writes files, write it all the same, and say in
SPEC.md what was never tried" — and that sentence is the only reason this folder is
finished. Everything below is therefore written *against* the check rather than *with* it —
until its one answer arrived, which has its own section next.

What would have helped: "The folder you are given already contains the example renamed; if
the kit is missing, build to the list in CONTRACT 'What the check does' and say so in the
report."

## The check's answer: one refusal, and what it would not say

The kit's side ran the check for me and sent back everything it said — one refusal, no
warnings:

    FAIL  port {'key': 'mouth', 'name': 'Mouth: vowel place', 'kind': 'control', 'dir': 'out', 'min': 0}: needs its own key, a name, kind (sound, notes, control) and dir (in, out)
    NOT OK: 1 problems, 0 warnings

I did not understand it at once, and the reason is worth stating plainly: **the port has
all four things the message asks for.** "mouth" is its own key (no other port or row uses
it), it has a name, its kind is one of the three, its dir is one of the two, all spelled the
way CONTRACT's own socket example spells them. The message is a list of fields the port
already has; it does not say which one is wrong, or why. So I diffed it against the only
port like it: "Loudness" has the same kind, the same dir, the same `"min": 0` — and passed.
The one difference left standing was the name: "Mouth: vowel place", eighteen characters
with a colon in it, against "Loudness", eight clean ones. CONTRACT states a name limit for
three things — rows "up to 16 characters", the module 20, sounds 24 — and nothing at all
for ports. So the best reading I have is that the port's name is held to the row's limit of
sixteen and mine was two over (with the colon as a second, weaker suspect).

What I did: renamed the port "Mouth place" — eleven characters, no punctuation but the
space — which rules out both suspects in one move. And I want it on record that this fix is
**inference, not knowledge**: the rule that refused the port is written nowhere I was
allowed to look, and if the check refuses that port again, the answer is in `check.py`'s
own code, which this handoff never contained.

What would have helped, either of: "A port's name follows the row's rule: up to 16
characters"; or a refusal that names the failing field, as in "port 'mouth': name is 18
characters, at most 16".

The silver lining of a refusal that stops the check before the sound: nothing of mine has
ever been run, so no measurement in report.md is stale — but it also means the code reached
the second round still never having met a compiler, and re-reading it again for that reason
found the worst bug of the job (next section but one).

## Where the guide was unclear, missing or cost me time

1. **Lanes, cables and Steer — did they tell me what to do with my knobs?** (The job asks
   this in particular, so first.) **Steer: mostly yes.** It says what a steered knob
   *suffers* — a finger crossing its whole range in a tenth of a second, a new place about
   every 10 ms, lifting springs it back, "you get `AGM_KNOB` in nearly every block, and the
   sound has to follow without steps or crackle" — and what goes well under a finger:
   "`main` ... a knob one hears over its whole travel, not one that only does something in
   its last tenth", plus "Only knobs that turn smoothly take one, not `bool`, `enum` or
   `count`". That decided my Vowel knob's whole design: a `norm` row, first of the rows and
   first of `main`, something audible at *every* place of the travel (a vowel loop whose two
   ends meet, so nothing dead at either end), and my own smoothing fast enough to beat the
   10 ms updates (walks of 8–20 ms, coefficients rebuilt every 32 frames from walked
   frequencies). What it never told me:
   - whether a lane's **depth** (−1 to 1 "of the knob's travel") is in the knob's *unit* or
     in *normalized travel*. I assumed normalized, because `bool`/`enum`/`count` rows may
     not take a cable and they are the rows without a natural linear travel.
   - whether `curve: "log"` changes what a lane *does* to the value, or only what the
     player's finger does.
   - how fast my own smoothing should be. Steer's "a new place comes about every 10 ms"
     implies my walk must beat that, but it never says so outright.
   A sentence like "a lane moves a knob in normalized travel; your code sees the result in
   the row's own unit, and your smoothing should settle within about 20 ms" would have
   settled all three.
2. **Lanes as sources: clear enough to be useful.** "Lanes are every control output of
   every module, what each player does ..., waves in time with the song ..., and a pad that
   steers. One module takes 16" plus "Players see a control output by its `name`, so say
   what it follows" — that is why I added a second control output, "Mouth: vowel place",
   for other modules to eat. (The check later refused that name — see its own section
   above; it is "Mouth place" now.) Missing: whether a control **output** declares its
   range with `"min"` the way an input does. The `"min"` rule appears in the socket table
   for inputs and again in the cable bullet, without saying it applies to outputs too. I put
   `"min": 0` on both and guessed.
3. **`phrase`: what is `len`?** The fields are listed (`at`, `len`, `note`, `strike`,
   `press`, `slide`) but nothing says whether the note-off comes at `at + len` or whether
   `len` includes the release, nor whether `press` and `slide` are held for the whole note
   or swept through it. I assumed: held from `at` to `at + len`, press and slide constant
   from the start. One sentence would have settled it, and it matters — the phrase is what
   the check turns into a wav and what a player hears first on "listen".
4. **Level numbers that can disagree.** "One hard note peaks at about 0.1 to 0.2" and
   "eight hard notes together stay at or under 1.0": eight notes at 0.2, perfectly in
   phase, break the second. "If the two disagree, the first one counts" helps, but a worked
   number ("aim near 0.12 and let the notes' crest do the rest") would have saved me a long
   detour of estimating band-pass response peaks by hand. With no way to measure I aimed
   per-note ≈ 0.10 (`G0` 0.14, sustain capped at 0.95) and I cannot say whether I hit it.
5. **The tuning warning against vibrato.** "More than 30 cents off is a warning. It listens
   for the strongest tone near the pitch." Nothing says whether a *deliberate* vibrato
   counts. I kept every sound under about 40 cents at full press, and left one wide-vibrato
   sound in ("Wail") expecting its warning. A sentence like "vibrato reads as detune; keep
   preset depth low or expect the warning" would have helped.
6. **Lightpad `field` orientation.** A field is `x`, `y`, `press`, but nothing says which
   way `y` runs (up = max?). I guessed up = max, chose `y: "throat"` to match, and lit the
   pad's squares by the same guess. If it is the other way round the pad still works; only
   the light is mirrored. One word ("up is more") would have settled it.
7. **What `light` should show for a field pad.** "`light` ... lets the module light its 25
   squares, for example the slice that sounds now" is written with note-squares in mind. I
   chose to glow where the mouth is (the knob values) at an brightness that follows
   loudness; nothing told me whether that is idiomatic or whether the app's own touch
   display makes it noise. Small cost; it may be code to delete.
8. **`loadQ8` with nothing to measure.** "Until someone measured it on the iPad, write a
   guess on the high side ... three times what the check measures on a fast computer is a
   fair one" — but the check is the only thing that measures, and I could not run it. I
   counted flops by hand (five resonators, up to three sources per note) and wrote 16 with
   `"loadFrom": "guess"`. A sentence for the no-tools case would have helped: "if you can
   run nothing, keep the guess high and say so in the report."
9. **Some check rules live only in CHANGES.md.** CONTRACT's "What the check does" reads as
   a complete list, but at least one test that changed my code lives only in a CHANGES
   entry ("The check turns every knob again in a copy that already runs, and warns when
   only a new copy hears it"). I found it because CHANGES.md is short. A pointer in
   CONTRACT — "and see CHANGES for tests added since" — would close the gap.
10. **`sound()` and knob-only sounds.** "Return 1 if you know the name, 0 if not" and "If
     every sound is made of knobs, leave it 0" are both there, but I read them three times
     before I was sure a knob-only module wants `sound` 0 and no per-sound wiring at all.
     Minor, but it is the one place the contract made me re-read rather than act.
11. **What the guide got right and changed the design.** The "things that go wrong the
     first time" table is the best page of the kit. I built against it line by line: walks
     once per 32 frames, one hard note near 0.1, resonators in parallel that cannot feed
     back, chance seeded per note, the fast last breath of the tail, every knob re-read each
     step so held notes hear it, no clock or print anywhere. Whatever is wrong with Larynx,
     I doubt it is one of those lines.

## My own catches, kept honestly

Three bugs so far, all found by re-reading because nothing could run:

1. `noise()` first returned only negative values (a one-sided random, a DC bias waiting to
   happen). Fixed in round one.
2. The press saturation could flip sign at its own top corner (dr reached 1.2; it is 0.45
   now). Fixed in round one — but my round-one claim that 0.45 "stays monotonic well past
   any level the mouth can make" was too sure: on re-derivation the flip point sits at
   |out| = 1.49, and a freak alignment (a high note at full press with Metal high, F1
   lifted onto the fundamental, the consonant burst on top) could plausibly reach it. In
   round two the cubic's argument is clamped at ±1.2: past the clamp the soften only
   offsets, so it can never invert the wave.
3. **The formant biquads were unstable.** Round two's find, and the worst of the three.
   `bq()` stored `a1 = +2cos(w)·n` and `a2 = (α−1)·n` against a recurrence that subtracts
   them — RBJ's denominators with both feedback signs flipped. The poles land at
   −cos(w)·n ± √(cos²w·n² + (1−α)n): one of them near **−2.4, far outside the unit
   circle**. Every note would have howled and blown up in about twenty samples, and the
   check's first sound test would have failed spectacularly — it never got that far. Now
   `a1 = −2cos(w)·n`, `a2 = (1−α)·n`, the poles sit at the resonance's angle just inside
   the circle, which is what the cookbook says. I found it by re-deriving the poles on
   paper; I would rather have found it by hearing a scream and looking, but nothing here
   can make a sound.

Two rounds of hand-verification have found three bugs. None of the three is verified by
anything that runs yet — see the last section.

## Messages of the check I did not understand at once

**One message has reached me so far**, and it is the port refusal quoted in full in its own
section above. I did not understand it at once, for the reason given there: it lists four
fields the port already has and does not say which one failed. Understanding it cost a
diff against the one port that passed and a guess between two suspects (length, then
punctuation), and the guess is not checked yet.

What I did in the first round, when no message could reach me: I took CONTRACT's "What the
check does" as a specification and designed to it by hand — exact 440·2^(k/12) pulse train
with the fundamental kept strong (tuning), soft strike a third of a hard one's sustain
(strike, >9 dB), every knob read once per 32 frames and walked (the held note hears them),
all slow work in steps of 32 (blocks of 32/128/256), a ~3 ms fade that then empties every
resonator (AGM_QUIET within 960 frames), release capped at 4 s with a fast final tail (ends
within 30 s), clamps on pitch, resonance and Q (finite numbers whatever the knobs do), and
a fixed seed per note (the same events, the same sound). Which of those actually pass, I
cannot say — that is for the check to answer.

## What I could not test

- The one pass the check made over `module.json` — everything it said was the port refusal,
  now fixed — is the only thing about this folder that has ever been tested by anything.
- **The C has still never been compiled.** No compiler, no shell, on either side so far.
  It has been read line by line, twice a round, and nothing more.
- **The check has never reached the sound**: no OK, no warnings from playing, no
  `--numbers`, no wav of the phrase, no `--report` of its own. report.md is written by hand
  around the places its output would go, and says so.
- **The port fix rests on inference** (name length or the colon; both are now ruled out by
  the rename, but no written rule confirms either), and **the biquad fix rests on paper
  derivation** — right against the cookbook twice, still never against a compiler, and it
  is the kind of line where one sign is the whole instrument.
- **`kit/face.py` never ran**: the face and its svg have never been drawn by the kit's page,
  and the svg has never been through iOS.
- **Nothing was ever listened to.** Not the pulse, not one vowel, not the levels, not the
  sixteen sounds. Every judgement of "good" here is arithmetic and analogy, not ears.
- Loudness, tuning, strike, held-note hearing and load were designed, not measured.
  `loadQ8: 16` is a hand count. If the numbers come back, the first places to touch are
  `G0` (level), the vibrato factor `0.000577f` (tuning warning) and the Q cap of 30 in
  `bq` (whistle risk at high Focus and Metal).
- Two copies at once, block sizes other than 32 in practice, the Lightpad field, the
  pencil map, cables, the pad's steering — none exercised. `save`/`restore` are 0 on
  purpose (everything is knobs), so the check's save round-trip should be a no-op, but
  even that was not verified.

## Afterwards, by the kit's side

The code compiled at the first try, and the check ran it. It found the sounds about 14 dB too quiet (`G0` went from 0.14 to 0.70), and said that
Vowel is not heard, because the round of vowels ends where it begins and the check compared only the two ends. The check was wrong there and has been changed.
With both it passes with no warning. Nobody has listened to it yet, and its face has not been looked at.
