# openpacks: a person's own Equator packs, for their iPhone and iPad

`openpacks.py` turns a folder of Equator and Equator2 packs, whose samples lie open as `.sfz` and `.wav` beside the
originals, into zips that AFTERGLOW and ATELIER read. It needs Python with numpy, and ffmpeg.

```sh
python3 tools/openpacks/openpacks.py PACKS --check                      # what is there; nothing is written
python3 tools/openpacks/putloops.py  PACKS loops.json --noise FOLDER    # loops for the sets that lost theirs
python3 tools/openpacks/openpacks.py PACKS OUT --loops loops.json       # the zips
python3 tools/openpacks/test.py                                         # both, on made-up packs (Node too)
```

To an iPhone or iPad: connect it by cable, open the Finder (a Mac) or the Apple Devices app (Windows), Files, the app,
and put the zips in. The web apps take the same zips.

What it reads is a person's own, and so is what it writes: neither ever goes into a repository, a build or a release.
It opens no locked file (`.roliaudio`, `.equatorwavetable`), and of an original key map it reads the first 40 bytes.

## When a pack arrives

An Equator or Equator2 pack with open samples is a folder with its `.manifest`, its presets, and each sample set as `.wav` files with an `.sfz` and
the original key map (`.roliinstrument`).

1. Keep the pack as it came, and work on a copy.
2. `openpacks.py FOLDER --check` reads every file, writes nothing, and names any set that is not sound. **"0 packs, 0 sample sets" means that it
   tested nothing,** though it ends without an error: the pack's own files are missing.
3. `openpacks.py FOLDER OUT` makes the zips; `putloops.py` finds missing loop points for `--loops`.
4. `sh apple/Core/test/real.sh OUT` has the pages' reader and the apps' read them, on the owner's own machine.
5. The zips go to a device by cable or through the Files app.

Only WAV files with an SFZ, and none of a pack's own files: zip the folder as it is. The apps read loose SFZ instruments, and step 4 tests that zip too.
What to check first, and which sounds each pack completes, is in the private folder's `HANDOFF-PRIVATE.md`.

## What it knows of the packs

- **Sets are found by id, not by name.** A key map (`.roliinstrument`) begins with `ROLI`, four bytes and 32 hex
  digits: the uuid by which every preset asks for it. Names differ between a preset and a set; ids do not.
- **Packs share sets.** A piano that came with one Equator2 pack is played by presets of a dozen others. So all
  Equator2 packs go into one zip, where each set lies once. An Equator (1) pack gets a zip of its own with all it plays.
- **A file may be no sound.** A `.wav` can have a right header and scrambled bytes after it: played, that is noise at
  full level, and "it opens" and "it is not silent" say nothing. Its bytes are spread evenly over all 256 values and no
  frame goes with the next. A set with one such file is left out and named.
- **A sound tuned by octaves plays other samples.** The knob "Coarse" of a sampler moves the key first and then looks for
  its zone: 24 semitones down, middle C plays the samples of the C two octaves below. Measured on both synthesizers
  against the original's recordings: the share of a recording that a plain filter makes out of the right sample was 0.998
  on Equator2 (out of the sample at the held key: 0.61), and on Equator, an octave up and an octave down at three keys
  each, 0.63 to 0.997 (held key: 0.16 to 0.27). The readers do this, the zips hold the sets as they are.
- **Wavetables go by ids too.** An Equator2 preset names one in its list (`<WAVETABlE>`, spelled so): slot n belongs to
  source n + 1, which plays a table as type 0; what is no id there is the name of a plain shape, the engine's own to
  make. An open table is a mono `.wav` of whole waves, 2048 samples each, beside an `index.csv` whose columns `wav` and
  `id` say which is which. It is tested as a sample is, and one that is no whole number of waves is left out and named.
- **Each preset is there twice**, for a 5D player and (under `Standard` or `2D`) for plain keys. The first is taken.
- **Packs lean on the factory library.** Many sounds of the Equator2 packs play a sample set or a wavetable that
  came with the synthesizer and is in no pack. `--loose "FOLDER=Name"` takes that library in, wherever it
  lies: its presets become a pack of that name, its sets and wavetables serve all of them. A preset is left out where a
  pack has it already (the same id), and one for plain keys where there is a 5D one of its name; where there is none it
  is taken, since those answer to slide and pressure too. A library may have one list of all its wavetables
  (`...index.csv`: `uuid`, `wav_file`, and `relative_path`, the original each lies beside) in place of one a folder.
- **Loops.** The original goes round a loop after end - start frames: its key maps give the first frame that is not
  played any more (measured on one held note: 41 dB of agreement a quarter second in, a frame more or fewer 25 to 28).
  The `.sfz` here copy that number, cut to the file's last frame, while SFZ means the last frame played: so an end inside
  the file is one less, and one on the last frame may be either (the one that fits is taken). Some sets were made a frame
  off, which is a small step at every turn. That is how the original sounds, so it stays; where one frame more or less fits
  clearly better, the set's `.sfz` says so in a comment, for a player that wants the smoother turn. In about forty
  sets a loop was written only inside the original sound file and is lost: `putloops.py` takes it from the same set in a
  NOISE pack, or finds one in the sound. A sound that rings out is left alone.

## What is in a zip

| | |
|---|---|
| `glowsets.txt` | a line a set: the id (32 hex digits), a space, where its `.sfz` lies in the zip |
| `glowtables.txt` | the same for the wavetables its presets play, where they are open: the id, a space, the file |
| `glowneeds.txt` | (a library's zips) what its presets play that lies in another zip: the id, a space, that zip's name |
| `glowmodules.txt` | its effects, effect chains, touch curves and modulators (`modules.py`): what each sets, a line at a time, by the names of today's presets |
| `<Pack>/<Pack>.manifest` | the pack's name, its picture, its 5D presets |
| `<Pack>/Equator[2]/Presets/` | the presets as they are, with their colours and touch demos where the pack has them |
| `<Pack>/Equator[2]/Samples/<Set>/` | the set's `.sfz` and its samples |
| `<Pack>/Equator2/Wavetables/` | the wavetables |

Samples and wavetables are FLAC: the same sound to the last bit (each is checked against the MD5 it carries) at about a third of the
size. Every file has blocks of one size and a seek point for each, so that a player may start anywhere in a sample, or
read only its beginning until a key is played.

## A library

Packs that a person has put in order themselves (a folder a pack, each with its `pack.json`) are made into zips by
`library.py`:

```sh
python3 tools/openpacks/library.py LIBRARY LISTS --check      # what is there and what is missing: writes nothing
python3 tools/openpacks/library.py LIBRARY LISTS OUT          # a zip a pack, into OUT
```

`LISTS` is a folder of tables that say what the library's folders do not: which id each sound and wavetable has, and
which original each preset was read from (the head of `library.py` names the columns). The original goes into the zip,
for that is what the engines read. A sound without a preset is there too, to be played by itself; drum kits and single
recordings as well.

Packs of a library share sounds, and a copy in each zip would nearly triple it. So a sound that several packs hold lies
in one zip, and the others say where: `glowneeds.txt`, a line for each set or wavetable that a preset of this zip plays
and another zip has, the id, a space, that zip's name without its ending. Equator (1) presets are the exception: their
zip has all they play. Whoever reads the zips has to look an id up in every zip that is open: the native apps do for the
presets that TROPIC plays (`glow_tropic.h`), the pages do not.

## Packs of one's own

`ownpacks.py` makes small packs out of a library's zips: 12 to 30 picked sounds each, with a picture, a line that says what it is, and two
colours. Two lists say what goes where. `roster.csv` has a picked sound a line: `zip`, `name`, `pack`, `category` (Bass, Leads, Pads, Keys,
Plucks, Strings, Brass, Winds, Voices, Mallets, World, Textures or Drums), `engine`, and if one likes `tags` (with `;` between them),
`memory_mb`, `load` and `shown`, another name for it. `packs.csv` has a pack a line: `id`, `name`, `line`, `version`, `colour1`, `colour2`,
`cover`.

```sh
python3 tools/openpacks/ownpacks.py roster.csv packs.csv "the library's zips" --covers covers --check    # what is wrong, and how large it gets
python3 tools/openpacks/ownpacks.py roster.csv packs.csv "the library's zips" out --covers covers
```

Each pack's zip has a `glowpack.json` as its first entry and `cover.jpg` as its second, neither of them packed, so that an app can show many
packs without reading what is in them. The rest is as in any zip of ours. A sample set that one pack plays lies in that pack, under its
manifest's folder; one that two or more play lies once, in a zip of kind `samples` whose id the packs name in `needs`. A sound that lacks a set
or a wavetable is left out and named.

`shape` is how one note of the sound goes, for its picture: seven rows from low to high, 40 numbers from 0 to 99 in each, over 2.4 seconds
(struck at 0, let go at 1.5; a kit: kick, clap, hat and snare, 0.6 s apart). `--shapes shapes.json` puts them in: `{"the sound's id": rows}`.

| in glowpack.json | |
|---|---|
| `glowpack` | 1: the format |
| `id` | small letters, digits and -; songs remember a sound by it, so it never changes |
| `name`, `line`, `version`, `colours` | what a page shows; a higher version takes the place of a lower one |
| `kind` | `sounds`, or `samples`: recordings that other packs share, never shown by itself |
| `needs` | the ids of the `samples` packs it cannot do without |
| `sounds` | in their order: `id` ("the pack's id/the sound's name"), `name`, `category`, `engine`, `tags`, `memory_mb`, `load`, and if one likes `shape` |

## Covers that come later

`python3 tools/openpacks/covers.py <folder of pictures>` makes `Covers.zip`: one small zip with the covers of any number of packs of
one's own, each picture called by its pack's id (`low-end.jpg`, 1024 x 1024, 400 KB at most). It is added in the app like a pack, so
packs of hundreds of megabytes need not be copied again for their pictures. A cover in it goes before the pack's own, and of several
such files the newest counts. Its `glowpack.json`: `{"glowpack": 1, "id": "covers", "kind": "covers", "version": n, "covers": {"<pack
id>": {"cover": "<file in the zip>", "colours": ["#RRGGBB", "#RRGGBB"]}}}`. The two colours may be missing: the pack keeps its own.
They come from a `covers.json` beside the pictures, which has the same shape as that `covers`. An app that does not know the kind takes
it for a pack without sounds.

## What a library's sounds are like

`soundcheck.py` plays every sound of a folder of zips with the apps' own engine and writes down what it heard: whether it plays at all, the
memory it takes, how bright and how wide it is, and what a harder strike does. With a roster it plays only the picked ones, fills in
`memory_mb` and `load`, and makes their pictures for `ownpacks.py --shapes`. `load` is the part of one processor core that
one held note takes here and `load_6` what six do, so the difference is what five more notes add; a phone's core has other numbers, but the
same order. In `sounds.csv`, `instead` says why a preset was not played as it was made and a plain sample or voice stood in for it: run
the check once more on the finished packs, where that column has to be empty. `twins.csv` names the pairs that are hard to tell apart, the
engine's own sounds among them: of two like that, one is enough.

```sh
python3 tools/openpacks/soundcheck.py "the library's zips" checked --roster roster.csv
python3 tools/openpacks/ownpacks.py checked/roster.csv packs.csv "the library's zips" out --covers covers --shapes checked/shapes.json
```

It needs clang and clang++, on Linux, a Mac or in WSL, and builds its program the first time.

## Who reads it

`ipad/core/packs.js` in the web apps and `apple/Core/glow_packs.c` in the native ones, the same to the last bit. An
Equator sound goes into a slot of our own engine with its samples, tuned as its sampler is. Of the Equator2 sounds a
slot plays those that are nothing but samples; the rest are for an engine of their own, which takes a set whole and
untouched, and a wavetable the same way (`glow_samples_open`, `glow_table_open` in `apple/Core/include/glow_packs.h`).
