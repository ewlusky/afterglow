# The bench: Atelier's modules

A page of ATELIER that a person puts together. Asked for by Evan on 26 December 2026: the boxes of a sound player's screen
(sounds at the side, how to change the sound beside them, chords, arp, effects) as modules that can be swapped, ready-made
setups and one's own, more modules later without crowding, and a choice of how each module looks and feels.

## What a person does

- **A module's name is its menu.** Tap it: another module takes its place, it moves, it stands alone in its column, or it
  goes. A module that is already on the bench changes places with this one: none is there twice.
- **The brush beside it is how it looks and plays**: the arp as rings or as rows of steps, the effects as fields or faders,
  the sound as a field or knobs, the sounds as pictures or names, the chords with their settings or large without.
- **The sounds fold away.** A tap on a sound puts it on, and the list stays, for trying many. A tap on the one that is on (or
  the arrow) folds the list, and the module behind it, the loops unless another was picked, takes its very place: nothing
  else moves. The button at its left brings the list back. Who wants it to fold after one tap turns that on in the setup's menu.
- **The lock** puts the menus away, so that a stray finger changes nothing while somebody plays.
- **Setups** come ready (Play, Chords, Loops, Shape, Fingers). Each keeps what was changed in it, and can be put back as it
  came. A person's own are copies with names of their own.
- **The keys** can lie along the foot of any setup.

## How it stands in a window

A setup is a list, not a drawing. Each module says how high it must be at least (it depends on its look); columns are filled
in order, as many modules in one as fit, or one alone where a person said so. What does not fit in the width is on the
next screen of the bench, a tap away. So the same setup works on every iPad, both ways up, and beside another app.

## Adding a module

A case in `BenchModule` (Atelier/Bench.swift: its name, what it is for, its looks, its least height) and a view for it in
`BenchContent` (Atelier/BenchPage.swift). Setups that were kept keep working; a module that a version does not know is left out.

## How it looks

ATELIER wears `InkCase.glass` (Look/Ink.swift): dark blue glass, panels with one corner cut off, an edge in the colour of the
player a module is about. It follows the sixth round of the mockups, which Evan picked for the iPad on 26 December 2026.
Cacophony keeps `InkCase.matte`. The effects have colours of their own (`Ink.effect`), none of them a player's.

## A synth's own knobs

**Synth** shows every knob of the module that the player in front plays (`BenchSynth.swift`), on the pages of its `module.json` and in its
own colours. A page that is larger than the room goes on to another screen (`SynthPages.swift`): under a finger that turns a knob nothing
scrolls. What is turned belongs to the sound: two players with the same sound share it, it comes back with the sound, and a song keeps it
(`SynthKnobs` in `SongBody.swift`). It is offered only where a module is built in.

A module's **own face** (`SynthFace.swift`) stands first, before those pages, where its smallest control is 40 points or more; the arrows
open it over the whole screen anywhere. Its drawings come from `ModuleArt.xcassets`, which `apple/tools/modules.py` writes, because iOS draws no `.svg`
from a plain file; other pictures come from the module's own folder. The module writes what moves on it only while it is seen.

A face that **the module draws itself** (`look.face.draw`; `modules/CONTRACT.md`, "A face the module draws") is one `Canvas` in the same
place (`DrawnFace` in `SynthFace.swift`). Sixty times a second the module's own `draw` lists what is seen; the core makes that list safe
and follows the fingers (`Core/glow_agm.c`, `glow_face_...`, over `modules/kit/list.h`, which the kit's check and its browser page use
too), `Kit/GlowDrawnFace.swift` hands it on as plain values, and the screen paints it by the sums of `Kit/GlowDrawn.swift`, the same
ones `modules/kit/list.js` paints by. What the face turns under a finger goes the way every knob goes. Up to four fingers are taken
through a plain `UIView`; where nothing can be taken the touch is not the face's. The song's beat reaches the face from the copy that
plays (`GlowHand.song`, as its last block had it). With Reduce Motion the module is told (`calm`), and moves only what is heard, what a
finger does and where the song is. VoiceOver finds each handle as an element named after its rows. The Hub's shelf card
shows such a face as it stands before anything sounds (`DrawnStill`).

Over the whole screen the button with the sliders shows every knob on the same pages (`SynthKnobPages`), and the one with the plug the back
with the cables. An effect in a chain opens only there, so what its face leaves out is found behind that button. A module without a
face opens on its knobs.

## Every module on one page

**Modules**, the second page (`HubPage.swift`), is where a module is found and put on, whatever it is made of. At the top stand the four players,
each with the drawing of the module it has; a tap brings one to the front. Under them is every module: the synths, drum machines and effects of
`modules/`, Atelier's own sounds by their kind, a person's packs, and the bench's tools. One that is tapped is shown beside them with its sounds. It
goes onto the player in front only when that is asked for, so that looking round changes nothing that plays; and the sound that was there before
is one tap away. The list, its search and who has what are in `Hub.swift`, which is tested on Linux. A new kind of module needs a shelf there
(`HubShelf`) and entries in `HubPage.fill`; a new module of a kind that is there needs nothing.

## Effects in a chain

An effect module does not take a player's place. Each player has four places for effects, one after the other, and everything together has four more;
they stand behind the players on **Modules**. A tap on an empty one shows the effects, a tap on one that is there opens its face, where it is switched
off, moved along its chain or taken out. An effect that answers to notes (the punch-ins) can still be played as a player, from the menu beside
"Add it". Which effect stands where is `Chains.swift` and goes with the song; the same effect in two places has knobs of its own in each.
`Kit/GlowPlaces.swift` puts them on the engine: the effect that was there is passed by first (`GS_FX_OFF`, 5 ms), then exchanged, so nothing clicks.
In the engine they are `ag_fx_place` (`app/ag_engine.h`), and they work before an effect that stands on a player and is aimed there.

## The rack on Modules

The page is a rack. A player's sound runs along its row as a strand of light, as high as the player is loud, through the effects that stand there, and
each does to the strand what it does to the sound: an echo leaves threads behind it, a crusher cuts it into steps. At the right the four climb to the
top and go down through the places of everything, wound into one. What an effect does is a drawing (`Look/Strand.swift`), found by the words a module
uses for itself, so one that comes later has a shape too; one with no such word only bends it.

Modules are cartridges on shelves. The one that is picked lies in the hand, beside the rack (under it on a narrow screen). A tap does everything: an
empty place that is tapped waits, and the next effect goes there. A module that is held can also be carried to a place or a player, and an effect in
the rack to another place: the two change sides. `Atelier/Rack.swift` says where everything stands, `RackView.swift` draws it. The parts in
`Assets.xcassets/Rack` were modelled and rendered for the page; their corners stay as they are at any size.

A player with two sounds has a **1 2** on its cartridge, which shows the one that is up; a tap goes to the other, and the hand then holds that one's
module. Over the sounds of a module stand the two places of the player in front: what is picked, or carried to a player, goes to the place that is lit.
A module on a shelf has the lamp of every player that has it in either place. Both sounds run through the player's one chain.

## Ready-made chains

`modules/chains.json` has chains of one to four effects that go together: for each effect its module, one of its sounds and what differs from that
sound. They stand on the Modules page on a shelf of their own and take the place of a whole chain, which can be put back until something else
there is changed. A song keeps the effects, not the ready-made chain, so one can be made better later without a song changing.
`python3 apple/tools/modules.py` says when one names a module, a sound or a knob that is not there. Each should be about as loud as what goes in.

## Not there yet

- A module's light on a Lightpad, and its sockets.

- Modules are moved from their menu, not dragged.
- The arp's steps are shown, not edited: rests, note length and swing need the engine first.
- Playing another instrument does not bring its player to the front here, as it does on the stage.
