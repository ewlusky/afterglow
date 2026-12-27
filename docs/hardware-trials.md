# What only real instruments can answer

The drivers for the Lightpad Block M and the LUMI keys (ROLI Piano M) are written and tested against pretend ones
(`apple/Core/test/roli_fakes.h`). This page says what is known from the owner's real ones, and which trials are ready and wait.

## Known from the real ones (17 December 2026, by cable from a Windows PC)

`rolitap play` ran both drivers as the app runs them. What came out is in [apple/README.md](../apple/README.md#checking-it), and the
pretend instruments answer as the real ones did. Beyond that:

- The ports are named "Lightpad Block" and "ROLI Piano M". The Lightpad is block number 1 with a serial that starts LPM, the
  LUMI block number 38 with LKB. Type an instrument by its serial, not by its name.
- With ROLI's own apps open, both instruments send an acknowledgement every second, and an app writes the Lightpad's setting 20
  again when it overhears the LUMI. Two hosts at once undo each other: close ROLI's apps first.
- A block's packet starts with its clock (32 bits) and holds several messages. In all 493 packets of that day the clock was 0. None
  held a touch, so whether touches carry a time is not known.
- There is no battery message. The battery rides in the topology answer, which `glow_cable` asks for every 30 s. ROLI's host calls it
  low under 20 % and full from 88 %.
- Each mode of a LUMI has its own switches for the keys' pitch bend and pressure. On the owner's keyboard the bend was off in modes 1
  to 3. `glow_keys` switches both on in the mode the keyboard is in, once a link.
- From ROLI's own table, not measured: a Lightpad's connectors are 0, 1 top; 2, 3 right; 4, 5 bottom; 6, 7 left. A LUMI's are 0, 1 left;
  2 to 5 top; 6, 7 right.

## Ready, and not run yet

Three short trials with `apple/Core/tools/rolitap.c`, on the PC, with the instruments on a cable. They make no sound. Each checks the
tool first (`rolitap self`), refuses to start while a ROLI app is open, and writes its results beside itself: `.txt` (counts) and `.log`
(every packet, with serial numbers: keep it private). The PowerShell scripts that start them, with the built tools, are on the owner's PC;
the private folder says where ([HANDOFF.md](../HANDOFF.md#the-private-folder)). A `rolitap` you build yourself does not look for ROLI's apps: close them first.

| Trial | Takes | It decides | Then |
|---|---|---|---|
| **LUMI lights** (`rolitap lights`) | a few minutes, seven parts | whether the keys still send bend, pressure and slide, and the octave buttons still work, while our program lights them. Hold part 1 (the keyboard as it was) against part 5 (ours) | if good, switch `glow_keys_lights` on by default. It is off today |
| **Pad slide** (`rolitap slide`) | five minutes: 4 turns of 6 slides, then circles, three fingers, once round the edge, three presses of the side button | whether slides end nearer to the note with ROLI's pitch correction; how often and how late the pad tells of a touch in ROLI's words, in MIDI and in our 'TOU'; how near the edge a finger gets | merge `parked/lightpad-slide` if slides are better; take up `parked/lightpad-rectangles` if touches come quickly enough |
| **Snapped** (`rolitap snapped`) | one minute, the Lightpad snapped to the LUMI's left end, then to its right | on which channels each snapped block plays, and whether settings hold for each block through the one port | give each block of a chain a track of its own (`glow_source_channels` is there for it) |

`slide` and `snapped` are not on main: they are in [parked/lightpad-slide](../parked/README.md).

**The edge.** ROLI's XYZ Pad takes 0.07 to 1.93 of 0 to 2 as a control's whole range, so a finger's middle may never come nearer to the
edge than about 3.5 %. Our strips and squares on the touch layouts already reach their ends at 80 and 1920 of 2000. If the trial finds
that a finger stops near 70 and 1930, the FM-1's FX page needs a change too: `gw_ps_fx_at` in `app/app.c` (zones 0 to 800 and 1200 to 2000)
loses 8 to 9 % at each zone's outer end. With E = the margin measured: left and top (v - E) * 100 / (800 - E), right and bottom
(v - 1200) * 100 / (800 - E). `app/tests/12_fx.txt` changes with it.

## Nobody has tried

Either app on a real iPhone or iPad; Core MIDI and Bluetooth with the real instruments; two real Lightpads at once; a Seaboard Block or
RISE. "Not checked yet" in [apple/README.md](../apple/README.md#not-checked-yet) is the full list.
