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

## What it knows of the packs

- **Sets are found by id, not by name.** A key map (`.roliinstrument`) begins with `ROLI`, four bytes and 32 hex
  digits: the uuid by which every preset asks for it. Names differ between a preset and a set; ids do not.
- **Packs share sets.** A piano that came with one Equator2 pack is played by presets of a dozen others. So all
  Equator2 packs go into one zip, where each set lies once. An Equator (1) pack gets a zip of its own with all it plays.
- **A file may be no sound.** A `.wav` can have a right header and scrambled bytes after it: played, that is noise at
  full level, and "it opens" and "it is not silent" say nothing. Its bytes are spread evenly over all 256 values and no
  frame goes with the next. A set with one such file is left out and named.
- **A sound tuned by octaves plays other samples.** The knob "Coarse" of a sampler moves the key first and then looks for
  its zone: 24 semitones down, middle C plays the samples of the C two octaves below. Measured on Equator2 against the
  original's recordings of one note (the share of the recording that a plain filter makes out of the right sample: 0.998,
  out of the sample at the held key: 0.61). The readers do this, the zips hold the sets as they are.
- **Each preset is there twice**, for a 5D player and (under `Standard` or `2D`) for plain keys. The first is taken.
- **Loops.** The `.sfz` here give a loop's end as its last frame. The originals count it one way in some sets and
  another way in others, so the end that fits is taken where one frame more or less fits clearly better. In about forty
  sets a loop was written only inside the original sound file and is lost: `putloops.py` takes it from the same set in a
  NOISE pack, or finds one in the sound. A sound that rings out is left alone.

## What is in a zip

| | |
|---|---|
| `glowsets.txt` | a line a set: the id (32 hex digits), a space, where its `.sfz` lies in the zip |
| `<Pack>/<Pack>.manifest` | the pack's name, its picture, its 5D presets |
| `<Pack>/Equator[2]/Presets/` | the presets as they are, with their colours and touch demos where the pack has them |
| `<Pack>/Equator[2]/Samples/<Set>/` | the set's `.sfz` and its samples |

Samples are FLAC: the same sound to the last bit (each is checked against the MD5 it carries) at about a third of the
size. Every file has blocks of one size and a seek point for each, so that a player may start anywhere in a sample, or
read only its beginning until a key is played.

## Who reads it

`ipad/core/packs.js` in the web apps and `apple/Core/glow_packs.c` in the native ones, the same to the last bit. An
Equator sound goes into a slot of our own engine with its samples, tuned as its sampler is. Of the Equator2 sounds a
slot plays those that are nothing but samples; the rest are for an engine of their own, which takes a set whole and
untouched (`glow_samples_open` in `apple/Core/include/glow_packs.h`).
