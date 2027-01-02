# Example Echo

A plain echo, in debug builds of the app only. It is there to show how a module draws its own face, and the app's tests and the
kit's own tests draw it.

The sound is the kit's starter echo (`kit/start`): two delay lines, one for each side; what comes out of one is made duller (`tone`),
rounder when it is loud (`tape`), and goes back in (`again`).

The face is a tape that runs from right to left. `render` writes to `view` how loud each of the last 64 slices of a second and a half
was as it went onto the tape, and how loud the sound goes in and the echo comes out; `src/face.h` draws the tape from those, so every
echo is seen coming back, smaller each time. There is no knob on it: the head that reads the tape is dragged along it (Time), the way
back over the tape is pulled higher (Again), two wedges are dragged open (Tone, Mix) and the reel is tapped (Tape).

It is a test card and not a look: plain shapes in the module's five colours. Nothing was copied from elsewhere.
