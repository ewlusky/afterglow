# glowpack: MPE sound packs of our own

A glowpack is laid out like a NOISE pack but uses only open formats, so it plays in AFTERGLOW, ATELIER and any SFZ
player, and needs nothing from any company to keep working.

```
My Pack/
  glowpack.json            name, author, and for each sound: its .sfz, category, Lightpad colours, touch mapping
  <Sound>.sfz              standard SFZ, the five touch dimensions written as opcodes
  samples/<Sound>/...      the audio, copied byte for byte (FLAC or WAV)
  colours/<Sound>.colours  Lightpad colours in NOISE's own colour-file layout (2 a melodic sound, 16 a 4x4 kit)
My Pack.zip                the same folder, zipped: open it in AFTERGLOW or ATELIER as it is
```

## The five dimensions

The wiring follows how ROLI's sound designers wired 269 Equator presets: strike changes level, press changes
brightness, glide changes pitch, slide moves the filter, and lift changes the release. The depths are set per category
(keys, pluck, bass, lead, pad, kit) in `TOUCH` in `glowpack.mjs`, and a recipe can override them for any sound.

| dimension | MPE message | SFZ opcodes written |
|---|---|---|
| strike | note-on velocity | `amp_veltrack` |
| press | channel pressure on the note's own channel | `fil_type=lpf_1p`, `cutoff`, `cutoff_chanaft` |
| glide | per-note pitch bend, 48 semitones | `bend_up`, `bend_down` |
| slide | CC74 | `fil2_type=lpf_2p`, `cutoff2`, `cutoff2_oncc74`, `resonance2`, and `set_cc74=64` |
| lift | note-off velocity | `ampeg_release`, `ampeg_release_oncc132` (extended CC 132 in sfizz) |

All of these opcodes appear in sfizz's region parser (`src/sfizz/Region.cpp`, where 132 is `ExtendedCCs::noteOffVelocity`).
Whether a note-off velocity read at release time changes the release that same note gets has not been checked by
playing it in sfizz. A player that is not MPE-aware applies channel pressure and CC74 to every note on that channel.
In MPE each note has its own channel, so each note gets its own pressure and CC74.

## Making a pack

```
node tools/glowpack/glowpack.mjs RECIPE.json OUT_FOLDER --check
node ipad/tools/packcheck.mjs "OUT_FOLDER/My Pack.zip" --decode
```

A recipe names the sources. They can be an existing `.sfz`, a folder with one file for each key (a regex captures the
MIDI root), or up to 16 one-shots for a kit. The header comment of `glowpack.mjs` describes the format. `--check`
re-reads every `.sfz` with the iPad apps' own parser. It confirms that every sample is present, that every opcode is
in the list above, and that each sound has the number of colours NOISE expects. `node tools/glowpack/test.mjs` runs
the whole tool on made-up sine waves.

Packs made from anyone's sample library stay on that person's own computer and devices. Never commit them, attach them
to a release or put them in CI. The tool and its made-up test data are the only parts that go in this repo.

## Not yet

- The pages and GlowCore play a glowpack as loose `.sfz` files. They guess each sound's category from its name and do
  not read `glowpack.json`, so for now kits play as keys and the pages use their own default colours and touch.
  Reading `glowpack.json` needs the same change in `ipad/core/packs.js` and `apple/Core/glow_packs.c`.
- Synth sounds (no samples). The plan is to add them as an `engine` block in `glowpack.json`, once the engine's
  preset format has settled.
