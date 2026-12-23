# Scala tunings: the rules

`../include/glow_tune.h` has the types and the functions, `glow_tune.c` is them, `../test/tune_check.c` holds them to
this. Scala's file formats are public
(https://www.huygens-fokker.org/scala/scl_format.html); this file says all that is needed. Rules marked "ours" are
choices where the format says nothing. The text comes from strangers: whatever it holds, the reader never reads or writes
outside what it was given, never loops for ever, and answers with one of the codes.

## 1. Lines, for both kinds of file
1. A line ends at `\n`, `\r` or `\r\n`, or where the text ends. The three bytes EF BB BF at the very start are skipped.
2. A line whose first byte is `!` is a comment and does not count, wherever it stands. Nothing is learned from it.
3. A line that holds nothing but spaces and tabs is skipped too (ours), except as the description of a .scl (2.1).
4. A number is read from the line's first **word**: skip spaces and tabs, then take the bytes up to the next space, tab
   or end of the line. What follows the word is a remark and does not count, even when it has points or digits.
5. Read numbers by hand, digit by digit, not with strtod, atof, sscanf and the like: those follow the computer's
   language and read "701.955" as 701 where people write a comma.
6. An **integer** is an optional `-` and 1 to 10 digits, nothing else. Anything else is GLOW_TUNE_NUMBER.
7. A **decimal** is an optional `-`, digits, and at most one point among, before or after them; at least one digit and at
   most 30 bytes. No exponent. Anything else is GLOW_TUNE_NUMBER.

## 2. A scale file, .scl
In this order:
1. the description: the first line that is not a comment, as it is, also when it is empty. Leading and trailing spaces
   and tabs are cut off, then it is cut to 63 bytes.
2. how many notes follow, an integer. Below 0: GLOW_TUNE_NUMBER. 0: GLOW_TUNE_PERIOD. More than GLOW_TUNE_STEPS: GLOW_TUNE_BIG.
3. that many notes, one a line. The scale's first note (0 cents) is not in the file. The word decides:
   - it has a point: a decimal, in cents. It may be negative.
   - else a ratio: `a/b`, or `a` alone, which means a/1. a and b are 1 to 10 digits each and above 0, at least up to
     2147483647; no sign. Its cents are 1200 * log2(a / b). Anything else is GLOW_TUNE_NUMBER.
   What comes after the last of them does not count.
4. The last note is where the scale repeats: `period`. It has to be above 0, else GLOW_TUNE_PERIOD. The others, in the order
   they stand, are cents[1] .. cents[count - 1]. They need not rise.
5. Too few lines: GLOW_TUNE_SHORT. When a file has several faults, the one that comes first in the file is the answer.

## 3. A mapping file, .kbm
In this order, each on its own line, from the line's first word:
1. size, an integer, 0..GLOW_TUNE_KEYS (more: GLOW_TUNE_BIG);
2. the first and 3. the last MIDI note to retune, 4. the middle note, 5. the reference note: integers 0..127;
6. the reference note's frequency in Hz: a decimal or an integer, above 0;
7. the formal octave: an integer 0..1024, how many scale steps higher each repeat of the mapping starts;
8. `size` entries, one a line: the scale step this key plays, an integer 0..1024, or `x` or `X` for a key without a note.
   The first is for the middle note, the next for the key above it, and so on. When the text ends before all are there,
   the rest are keys without a note.
A number outside its range is GLOW_TUNE_NUMBER (a size above GLOW_TUNE_KEYS is GLOW_TUNE_BIG). A text that ends before
line 7 is there is GLOW_TUNE_SHORT. Unused `key[]` entries are GLOW_TUNE_X.

## 4. The pitches
Division rounds down here and the remainder is never negative: -1 = -1 * 12 + 11.
1. Which degree a MIDI note plays, D(note), counted from the middle note, any whole number:
   - size 0: `note - middle`;
   - else `note - middle = q * size + i`; no note when `key[i]` is GLOW_TUNE_X; else `q * octave + key[i]`, with `count` in place of an
     octave of 0.
2. The cents of degree d, with `d = r * count + j`: `r * period + cents[j]`.
3. `pitch[note] = R + (cents of D(note) - cents of D(reference)) / 100`, R the pitch of the reference frequency,
   `69 + 12 * log2(hz / 440)`.
4. `step[note]` is j of 4.2: the note's place in the scale, 0 for the note it starts on.
5. A key without a note has step GLOW_TUNE_X, and a pitch all the same, so that a finger can slide over it: on the straight
   line, by note number, between the nearest keys below and above that have one. Those may lie outside 0..127: the mapping
   goes on in both directions.
6. The reference note without a note, or a mapping whose keys all have none: GLOW_TUNE_REFERENCE.
7. No mapping (m is 0): size 0, middle note 60, and note 60 has pitch 60.

## 5. Equal steps
`glow_scale_equal`: cents[i] = i * period / count. count below 1 or a period that is not above 0 (or not finite):
GLOW_TUNE_PERIOD. count above GLOW_TUNE_STEPS: GLOW_TUNE_BIG. The name is an empty string.

Work in double; only `pitch[]` is float.
