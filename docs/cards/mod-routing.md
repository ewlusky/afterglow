---
card: mod-routing
read-when: designing or building how a modulation source (LFO, envelope, pressure, slide, macro) is sent to a control: the drag, the meters, the table of routes, or how a route is kept in the engine and in a preset (ATELIER Synth's matrix; any "assign" gesture in either app)
verified: 23 Dec 2026. Vital's pointers by check_pointers.py at its pin. Apple's two pages (Drag and drop, Gestures) were read whole, FabFilter's two help pages and the Shift paper through the web tool's extracts with their quotes (stored copies of Oct to Dec 2026). Everything under "proposed" is a proposal: nothing of it is built or tried on glass.
---
# Sending a modulation to a knob: Vital's drag, held against fingers

Vital is GPL: this card holds what it does and why it works, in our words. The pointers are there so a claim can be
checked, never so a line can be taken. Read whole: modulation_manager, modulation_button, modulation_meter and the
route's processor. Read in part: modulation_matrix (header, rows, sorting, readouts), synth_slider (menu and
modulation parts), synth_base, synth_types, synth_parameters and load_save (the parts on routes). Not read: the rest
of interface/ (LFO, envelope and wavetable editors, preset browser, skin).

## What Vital does, in the order a player meets it
1. **Press selects, leaving the handle drags.** A source's handle is one target for both: a press selects the source,
   and it turns into a drag only once the pointer has left the handle, and only while a route is free.
   @src vital src/interface/editor_components/modulation_button.cpp#L240 "mouse_state_ != kDraggingOut"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L680 "hasFreeConnection()"
2. **Everything that can take it lights up at once**: every control that is on screen in a switched-on section; the
   ones this source already feeds are drawn apart.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L709 "bool should_show = model->isShowing()"
3. **The route is real while you hover, not after the drop.** Over a control the route is made at once and is heard;
   moving off takes it away again; letting go keeps it. Nothing is confirmed, so nothing has to be imagined.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L815 "connectModulation(source_name, name);"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L865 "removeModulation(source_name, temporarily_set_synth_slider_"
4. **The first depth comes from where the knob stands**: with p the knob's place along its travel (0 to 1), the
   depth is 1 - p, so the source sweeps from the set value to the top. Two-sided (a key held): twice the smaller of p
   and 1 - p. Never less than a quarter of the travel. A fresh route is therefore audible and never runs off the end.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L806 "float modulation_amount = 1.0f - percent;"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L28 "kDefaultModulationRatio = 0.25f"
5. **Depth and polarity can be changed before letting go**: the wheel turns the depth of the hovered route, a key
   held or let go flips one-sided and two-sided, both while the button is still down.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L927 "mouseWheelMove(new_event, wheel)"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L901 "bool bipolar = e.mods.isAnyModifierKeyDown();"
6. **What is carried shows the source moving**: a ring whose fill follows the source's value now.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L1062 "interpolatedWith(control, mod_percent[0])"
7. **A source dropped on a route's depth** makes that depth follow the second source: the route's own depth goes to
   zero and the second source opens it up to what it was. One gesture gives "vibrato on the wheel", or with our
   instruments "the wobble comes in with pressure".
   @src vital src/interface/editor_sections/modulation_manager.cpp#L783 "hover_slider->getValue() * 0.5f"
8. **Afterwards, selection shows the routes.** A selected source gets a small depth knob beside each control it
   feeds; hovering a control shows the depth knobs of everything that feeds it.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L1643 "makeCurrentModulatorAmountsVisible()"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L1244 "makeModulationsVisible(slider, true);"
9. **A depth knob's own menu**: remove, bypass, one- or two-sided, stereo, type a value. Double click removes, the
   middle button bypasses. A control's menu and a source's menu each list their routes to cut one or all.
   @src vital src/interface/editor_sections/modulation_manager.cpp#L215 "options.addItem(kDisconnect,"
   @src vital src/interface/editor_sections/modulation_manager.cpp#L1362 "removeModulation(connection->source_name, connection->destination_name);"
   @src vital src/interface/editor_components/synth_slider.cpp#L242 "kClearModulations"
10. **Depth is shown in the control's own unit** where the control is linear (its travel times the depth), a plain
    number otherwise. @src vital src/interface/editor_sections/modulation_manager.cpp#L1508 "float display_multiply = scale * (details.max - details.min);"
11. **Two meters, and the knob itself never moves.** On a control: a lit span from the set value to where the sound
    is now (the shared sum and, while one sounds, a voice's own; one value a stereo side). While a depth knob is
    turned: the span that one route covers, half each way when two-sided. On a source: a bar between its value now
    and a smoothed one, so a fast LFO reads as a band, not a flicker (it closes a quarter of the gap each 1/60 s;
    about 58 ms). Only routed or selected sources show it, and a selected source is run even when it feeds nothing.
    @src vital src/interface/editor_components/modulation_meter.cpp#L162 "vital::utils::min(mod_percent_, knob_percent)"
    @src vital src/interface/editor_components/modulation_meter.cpp#L192 "knob_percent - amount * 0.5f"
    @src vital src/interface/editor_sections/modulation_manager.cpp#L1169 "kModSmoothDecay * seconds * kTimeDecayScale"
    @src vital src/interface/editor_components/modulation_button.cpp#L325 "forceShowModulation"
12. **A source carries its routes**: small depth knobs in rows of three inside the source; a call-out when they do
    not fit. A source with no route yet shows a "drag me" mark when hovered.
    @src vital src/interface/editor_sections/modulation_manager.cpp#L1911 "kMaxModulationsAcross = 3"
    @src vital src/interface/editor_components/modulation_button.cpp#L272 "show_drag_drop_ = parent_->getSynth()->getSourceConnections"
13. **The table is the same routes, not a second system**: a row is number, source, two-sided, stereo, bend, depth,
    destination, with a live bar; any column sorts; one empty row always waits below the last; the chosen row has a
    curve editor for that route alone. Picking another source or destination in a row cuts the old route and makes
    the new one.
    @src vital src/interface/editor_sections/modulation_matrix.h#L177 "enum SortColumn {"
    @src vital src/interface/editor_sections/modulation_matrix.cpp#L983 "num_show = i + 2;"
    @src vital src/interface/editor_sections/modulation_matrix.cpp#L1015 "MOD REMAP"

## How a route is kept (decide this before a route gets a permanent number)
- A route is two names and five numbers: source, destination; depth -1 to 1, bend -10 to 10, two-sided, stereo,
  bypass; plus an optional curve drawn for it. @src vital src/common/synth_parameters.cpp#L522 "mod_parameter_list[] = {"
- There are 64 places and a new route takes the first free one, so a place's number only tells the order things were
  made in. A preset writes source and destination by name for each place; a host automates "place 7's depth".
  The same patch built in another order has other numbers. For a synth with a ledger of permanent ids this is the
  trap: give permanent ids to the places (and say so), never to what happens to sit in them.
  @src vital src/common/synth_constants.h#L37 "kMaxModulationConnections = 64"
  @src vital src/common/synth_types.cpp#L63 "isConnectionAvailable(connection.get())"
  @src vital src/common/load_save.cpp#L109 "modulation_data[\"source\"] = connection->source_name;"
- Depth is a share of the destination's whole travel (1 = all of it), and a two-sided route swings half its depth
  each way, so the depth is always the whole span. Each destination has two sums, one shared and one per voice.
  @src vital src/common/synth_base.cpp#L146 "change.destination_scale = vital::Parameters::getParameterRange"
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L94 "bipolar_offset = -bipolar_->value() * 0.5f"
  @src vital src/common/synth_base.cpp#L148 "change.poly_destination ="
- No clicks: a change of depth is walked across the block instead of jumping, and a place handed to a control of
  another range starts from zero. This is what makes point 3 (routes made and unmade under the pointer while a note
  sounds) possible at all.
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L100 "delta_amount = (modulation_amount_ - current_amount)"
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L57 "if (last_destination_scale_ != *destination_scale_)"
- Stereo turns the right side's sign round (width from any source with one switch); bend curves the source's
  travel (around its middle when two-sided); bypass gives silence; a route runs at control rate unless source and
  route are audio rate.
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L96 "constants::kRightOne * 2.0f * stereo_->value()"
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L279 "futils::powerScale(modulation_abs, power)"
  @src vital src/synthesis/modules/modulation_connection_processor.cpp#L61 "if (isControlRate() || source->isControlRate())"
- **Growing later without moving what exists.** Vital went from 32 to 64 routes and from two to three oscillators.
  Each parameter carries the version it came in, and the list is sorted by that first and by name second, so every
  older parameter keeps its place and the new ones stand behind; the host is given them in that order. This answers
  "append-only or spares" for a host that recalls parameters by place (apple/Synth's open question for Logic; still
  test it there).
  @src vital src/common/synth_parameters.cpp#L37 "return a->version_added < b->version_added;"
  @src vital src/plugin/synth_plugin.cpp#L27 "vital::Parameters::getDetails(i)"
  @src vital src/common/synth_parameters.cpp#L538 "kOldMaxModulations = 32"

## What a finger cannot do, and what stands in (proposed)
FabFilter's Twin 3 runs the same idea on iPad (fabfilter.com/help/twin/using/modulationslots and .../using/ios): a
source has a drag button of its own; on grabbing it "the interface dims and all modulation targets are
highlighted"; a line runs from the source to the finger and "will snap to any available modulation target"; after
the drop a panel of the routes on that target "will popup near the target control", each with a depth slider,
invert, on/off and remove; a modulated control wears a dot in its source's colour, and a tap on source, control or
dot opens its routes. Its knobs: drag up or down, a second finger held for fine, double tap for the default, press
and hold to type. Apple's guide (Drag and drop; Gestures) adds: offer another way than dragging; show whether a
destination accepts; a drop that fails must show it; prefer undo; controls may open under a held item ("spring
loading"); scroll under a held item; touch and hold reveals more; three fingers swiped left undo.

| the mouse has | on glass | why |
|---|---|---|
| hover to see a control's routes | a tap selects and stays selected; fed controls wear a dot per source, a tap on the dot opens its routes | there is no hover; Vital shows a control's depth knobs only under the pointer, FabFilter leaves a dot on it always |
| a menu on the right button | the panel beside the control, everything in it visible | hold on a knob already means "type a value"; our rule is depth behind a hold, never a menu  |
| the wheel during the drag | the panel opens beside the control at the drop, so the next touch is the depth | point 4 makes the first depth right more often than not |
| a key for two-sided | a switch in the panel; a second finger for fine | no keys |
| double click removes | a remove button, undone by the system's three-finger swipe | double tap already means "back to default" |
| the pointer shows what it is over | hit point = the touch itself, snapped to the nearest control that accepts; the name and the span it would get stand above the finger; a line from the source shows which one is caught | the fingertip hides its target. Shift (Vogel and Baudisch, CHI 2007): show what is hidden above the finger, only when needed; a pointer held off the finger was 1.57 times slower on big targets and cannot reach one edge |
| one big page | page tabs open under a held source; the page scrolls near its edges; and a second way: tap a source to arm it, go anywhere, tap a control | Apple: never dragging alone. Arm-then-tap is also the one-handed and the VoiceOver way |
| drag from the handle | the handle only drags and starts at once, a tap on it selects | the system's own drag needs a hold first [unverified here]; a wait before every route would make the best gesture the slowest |

## Where glass and a Lightpad beat the mouse (proposed)
- **The other hand plays.** The route is live under the finger (point 3) while the other hand holds a chord on the
  keys or the pad: keys and pads must keep working during a drag. A mouse player needs a second device for this.
- **The five dimensions are sources with meters**: press the pad and Pressure's bar moves, so the instrument shows
  what there is to drag. **Show, do not pick**: hold a control on the glass and move on the instrument; the
  dimension that travelled most is offered as its source.
- **A first depth per destination.** Point 4 does not know what a knob means: on a pitch knob at its middle it
  gives half the whole range. One optional "first depth" per parameter in the synth's own list beats it there, with
  point 4 as the fallback.

## Slips not to copy
- By drag every route starts one-sided; made in the table, LFO, random, stereo and pitch sources start two-sided.
  Two rules for one thing. @src vital src/common/synth_types.cpp#L25 "kBipolarModulationSourcePrefixes"
- Depth knobs 24 pixels across at normal size, and nothing visible until a hover: both fail on glass.
  @src vital src/interface/editor_sections/modulation_manager.cpp#L1652 "int width = size_ratio_ * 24.0f;"

## Checks that are not opinions
| claim | check |
|---|---|
| a route under the finger is real, and gone again when the finger moves off | pure model of the gesture (no SwiftUI in it, so it runs on Linux): press, leave, over a control, off, drop; after "off" the engine's state is bit-equal to before the drag |
| no click when a route comes or goes under a held note | render a held note, make and unmake a route at full depth: the largest step between two samples stays within that of the same note with the route fixed |
| the three ways agree | a route made by drag, by arm-then-tap and in the table gives the same engine snapshot and the same golden render |
| first depth | a table test of point 4 over p = 0, 0.2, 0.5, 0.75, 1, one- and two-sided, and the per-parameter override |
| it is fast and found without help | UI test: touches and seconds from launch to "LFO moves the cutoff"; every target at least 44 pt [Apple, unverified here]. Then a player, unprompted, on the device |
| the gesture before the pages | build it first on a bare screen of three knobs and time real fingers; mis-drops counted, not guessed |
