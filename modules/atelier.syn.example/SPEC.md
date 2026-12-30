# Example

Two sine waves for each note: one is heard, the other bends it. More bending is a brighter sound.

- **Strike** sets how loud a note is, and part of its brightness. **Press** opens it further. **Slide** leans the brightness up
  or down. **Bend** moves the pitch, and it walks there in about 10 ms.
- `ratio` is the second wave's pitch against the first: whole numbers sound like an organ, others like a bell.
- `attack` and `release` are the time the loudness takes to get most of the way.
- The `loud` output follows how much is sounding.

**Where it comes from:** phase modulation is common knowledge (John Chowning, 1973). The code was written for this example, and
nothing was copied.

**Known limits:** `loadQ8` is a guess. High notes with a high ratio are made duller on purpose.
