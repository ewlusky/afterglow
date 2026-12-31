# How Steer looks

Built in `Look/SteerLight.swift`, `Atelier/SteerPad.swift` and `Core/glow_steer.c`. It was drawn first as a page that is played with a finger: `steer.js` is the page's own drawing and spring, and the numbers below come from it.
What Steer does is settled in issue 296 and nothing here changes it. Checked by 23 touch tests on that page, with Prism's own sound; not seen in Atelier, on
an iPad or on a Lightpad.

## The pad on the glass: a weave that the finger pulls

![At rest](rest.jpg)
![A finger slides up and right](slide.jpg)

- Nineteen threads each way are pinned in the pad's frame. A finger that lands holds them where it stands, and nothing moves. As it slides it takes them along, so
  the whole pad shows how far it has gone and from where. There is no line and no circle: Evan has asked for none, on any pad.
- **Each way has its colour, everywhere**: sideways `#4FD8FF`, up and down `#FF6FB0`, press `#FFD27A`. The frame keeps the player's colour.
- The side the pad leans to fills with that way's light, and the threads near the finger go white.
- Lifted, the weave swings back like a plucked string and dies down in about a second. The knobs are home in a tenth, as the plan says: only the picture swings.
- Press draws the threads together round the finger, in gold.
- A knob's name stands on the side that turns it **up**, with a small line under it: the dot is where it is now, the coloured part how far it has moved.

`bent()` in `steer.js` says where a point of the weave stands, `step()` holds the spring. Take the spring in steps of 4 ms or less: at one long frame it runs away.
A frame is 38 lines of 45 points and their glow.

## The 25 lights

| When | What it shows |
|---|---|
| At rest | Dark but for the middle, which breathes slowly, and one light on each side that has knobs: blue right and left, pink up and down. The side that turns them up is bright, the other dim. A pad that plays notes is never this dark, so it reads as "something else" at once |
| A finger on it | A bright spot under the finger. The rest of the pad fills towards the side it leans to, in that way's colour |
| Press | The spot grows and turns gold |
| Hold | The four corners are amber and breathe. The spot stays where the pad was let go |

![Pressing](press.jpg)
![Held](held.jpg)

Held, the glass shows brass pins in the corners and at the spot, and the button at the top is the same amber. So the pad, the glass and the button say one thing.

## Choosing the knobs

![Choosing](choose.jpg)

The pad stays in view on the left and can be tried while choosing. Pick a way (Sideways, Up and down, Press), and the module's knobs stand beside it.
A tap hangs a knob on that way, another takes it off. A drag up or down on a knob says how far, past the middle also the other way round. The bright arc is how far the
knob goes one way, the dim arc how far it goes the other. A knob that hangs on another way wears a thin arc in that way's colour, so nothing is hidden.
These are the same cables as on the back of the modules, and the three colours can be the plugs' colours there.

## The word

"Steer" is right: it is short, a verb, and says that the hand guides something that already sounds. Its neighbour is **Notes**, so the two buttons read as one choice.
