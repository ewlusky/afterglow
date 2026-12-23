#!/bin/sh
# AFTERGLOW GRID checks in ROLI's own VM (lfc sim). Needs lfc (lfc/build.sh).
set -e
pad=$(cd "$(dirname "$0")" && pwd); LFC=${LFC:-${TMPDIR:-/tmp}/ag-lfc/lfc}; bin=$pad/afterglow-grid.bin
fail=0; ok() { echo "ok   $1"; }; bad() { echo "FAIL $1"; fail=1; }
out=$($LFC sim "$bin" cfg:20=5 cfg:3=48 cfg:6=74 cfg:12=64 init repaint "touch:0,0.3,0.3,0.05,0.065" "move:0,0.35,0.5,0.1,0.05" \
      "end:0,0.35,0.5,0,0.05" "msg:$((0x50494E47)),7,0" "msg:$((0x42544E4D)),0,0" btn:0 btnup:0)
echo "$out" | grep -q "checksum ok 1" && ok "program checksum" || bad "program checksum"
# a tap at 6.5 % of full strike (just over a soft landing) plays at the floor, pressure 5 % at 23 (ROLI's straight line: 8 and 6)
echo "$out" | grep -q "sendNoteOn(1, 68, 31)" && ok "light tap: strike 0.065 -> velocity 31 (the floor, 25 %, as NOISE)" || bad "light tap velocity"
echo "$out" | grep -q "sendChannelPressure(1, 23)" && ok "light tap: pressure 0.05 -> 23" || bad "light tap pressure"
echo "$out" | grep -q "sendCC(1, 74," && ok "slide CC 74 at the touch" || bad "slide"
echo "$out" | grep -q "sendPitchBend(1, 82" && ok "glide: pitch bend on a move" || bad "glide"
echo "$out" | grep -q "sendNoteOff(1, 68, 23)" && ok "lift: release velocity bent like the strike" || bad "lift"
echo "$out" | grep -q "sendMessageToHost(1347374663, 7, 4)" && ok "PING 7 -> PONG 7, version 4 (host screens, chord columns, arp lanes)" || bad "PONG"
echo "$out" | grep -q "sendCC(0, 102, 127)" && ok "side button down: CC 102 127 on the master channel" || bad "button CC"
echo "$out" | grep -q "sendMessageToHost(1112821248, 0, 0)" && ok "side button up reported to the host" || bad "button event"
echo "$out" | grep -q "setLocalConfig(20" && bad "BTNM 0: the button still changes the grid" || ok "BTNM 0: the button leaves the grid alone"
# a soft landing (the pad says strike ~0 when a finger lands before any pressure) plays at once, at the floor
d=$($LFC sim "$bin" cfg:20=5 init repaint "touch:0,0.3,0.3,0,0.01" | grep NoteOn)
echo "$d" | grep -q "sendNoteOn(1, 68, 31)" && ok "a soft landing plays at once, at the floor" || bad "soft landing ($d)"
# pad looks, each a word in the heap: pad 5 its own green as an outline (its middle stays dark), pad 10 the grid's colour made dark
d=$($LFC sim "$bin" cfg:20=4 init "heap:144=00FF0082" "heap:164=00000005" "heap:224=01" repaint dump | grep -E "^  [0-9A-F]{6} ")
row5=$(echo "$d" | sed -n 6p | awk '{print $5, $6, $7}'); row9=$(echo "$d" | sed -n 9p | awk '{print $9}')
[ "$row5" = "00FF00 000000 00FF00" ] && ok "a pad's own colour as an outline" || bad "outline look ($row5)"
[ "$row9" = "0D121F" ] && ok "a pad made dark" || bad "dark look ($row9)"
# a screen written straight into the heap (NOISE's way): pad 0 red solid, pad 5 green outline, then the redraw count
h=$($LFC sim "$bin" cfg:20=4 init repaint "heap:124=0000FF81" "heap:144=00FF0082" "heap:224=01" repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 1p | awk '{print $1}')" = "FF0000" ] && [ "$(echo "$h" | sed -n 6p | awk '{print $5, $6, $7}')" = "00FF00 000000 00FF00" ] \
  && ok "heap screen: colours and looks from one write" || bad "heap screen"
# a screen of the host's own ('MODE' 1): the 5 x 5 from the heap even when the grid is 4 x 4, colours only where the host set them
M=$((0x4D4F4445)); T=$((0x544F5500))
h=$($LFC sim "$bin" cfg:20=4 init "msg:$M,1,0" "heap:124=0000FF81" "heap:128=00FF0082" "heap:224=01" repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 2p | awk '{print $1, $3, $4, $5, $6, $7}')" = "FF0000 FF0000 00FF00 000000 00FF00 000000" ] \
  && ok "MODE 1: the host's 5 x 5 over a 4 x 4 grid (pad 0 solid, pad 1 outline, pad 2 unset = dark)" || bad "MODE 1 screen"
# its touches go to the host, not to notes: down (strike), moved (past the dead band only), up; x and y in thousandths
s=$($LFC sim "$bin" cfg:20=5 init "msg:$M,1,0" "touch:0,0.3,0.3,0.05,0.25" "move:0,0.6,0.3,0.3,0.25" "move:0,0.605,0.3,0.3,0.25" \
    "move:0,0.605,0.3,0.36,0.25" "end:0,0.6,0.3,0,0.2" | grep "event:")
echo "$s" | grep -q "sendMessageToHost($((T + 1)), $((300 << 8 | 300 << 20)), 683)" && ok "screen touch down: x 300, y 300, strike" || bad "screen touch down"
echo "$s" | grep -q "sendMessageToHost($((T + 2)), $((600 << 8 | 300 << 20)), 759)" && ok "screen touch moved: x 600" || bad "screen touch move"
[ "$(echo "$s" | grep -c "sendMessageToHost($((T + 2)),")" = 2 ] && ok "a move inside the dead band is not sent, more pressure is" || bad "dead band"
echo "$s" | grep -q "sendMessageToHost($((T + 3)), $((600 << 8 | 300 << 20)), 590)" && ok "screen touch up" || bad "screen touch up"
echo "$s" | grep -q "Note" && bad "a screen touch played a note" || ok "a screen touch plays no note"
# a touch keeps the mode it began in: a note held across MODE 1 ends as a note; a screen touch held across MODE 0 ends on the screen
n=$($LFC sim "$bin" cfg:20=5 init "touch:0,0.3,0.3,0.05,0.25" "msg:$M,1,0" "end:0,0.3,0.3,0,0.2" | grep "event:")
echo "$n" | grep -q "sendNoteOff" && ! echo "$n" | grep -q "$((T + 3))" && ok "a note held across MODE 1 ends as a note" || bad "note across MODE 1"
n=$($LFC sim "$bin" cfg:20=5 init "msg:$M,1,0" "touch:1,0.3,0.3,0.05,0.25" "msg:$M,0,0" "move:1,0.9,0.3,0.3,0.2" "end:1,0.9,0.3,0,0.2" \
    "touch:2,0.3,0.3,0.05,0.25" | grep "event:")
echo "$n" | grep -q "sendMessageToHost($((T + 3)), $((1 | 900 << 8 | 300 << 20))," && [ "$(echo "$n" | grep -c NoteOn)" = 1 ] \
  && ok "a screen touch held across MODE 0 ends on the screen; the next touch plays" || bad "screen touch across MODE 0"
# (version 3) 'MODE' 2: the host's chord columns. Column 0 red, column 3 green with its triad held, the strip blue with
# seven strings: each column's triad (rows 8-10) in its colour, its seventh (4-6) and ninth (0-2) whiter, a dark row
# under each zone; a held zone nearly white; the strip dim with its strings bright, spread evenly
h=$($LFC sim "$bin" cfg:20=5 init "msg:$M,2,0" "heap:124=0000FF80" "heap:136=00FF0081" "heap:152=FF000080" "heap:156=07000000" \
    "heap:224=01" repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 9p | awk '{print $1, $2, $3}')" = "FF0000 FF0000 000000" ] \
  && [ "$(echo "$h" | sed -n 5p | awk '{print $1}')" = "FF3030" ] && [ "$(echo "$h" | sed -n 1p | awk '{print $1}')" = "FF6060" ] \
  && ok "MODE 2: a column's triad in its colour, its seventh and ninth whiter above" || bad "MODE 2 column zones"
[ "$(echo "$h" | sed -n 4p | awk '{print $1}')" = "000000" ] && [ "$(echo "$h" | sed -n 12p | awk '{print $7}')" = "000000" ] \
  && ok "MODE 2: a dark row under each zone" || bad "MODE 2 zone gaps"
[ "$(echo "$h" | sed -n 9p | awk '{print $7, $8, $9, $10}')" = "C0FFC0 C0FFC0 C0FFC0 000000" ] \
  && [ "$(echo "$h" | sed -n 5p | awk '{print $7}')" = "30FF30" ] && ok "MODE 2: the middle column three wide, its held triad nearly white" \
  || bad "MODE 2 held zone"
[ "$(echo "$h" | sed -n 14p | awk '{print $1, $2, $3, $14, $15}')" = "000037 0000FF 000037 0000FF 000037" ] \
  && ok "MODE 2: the strum strip, seven strings" || bad "MODE 2 strip ($(echo "$h" | sed -n 14p))"
s=$($LFC sim "$bin" cfg:20=5 init "msg:$M,2,0" "touch:0,1.1,1.8,0.5,0.6" "end:0,1.2,1.8,0,0.3" | grep "event:")
echo "$s" | grep -q "sendMessageToHost($((T + 1)), $((1100 << 8 | 1800 << 20)), 974)" && echo "$s" | grep -q "sendMessageToHost($((T + 3)), " \
  && ! echo "$s" | grep -q "Note" && ok "MODE 2: touches go to the host as on MODE 1, no notes" || bad "MODE 2 touches"
# (version 4) 'MODE' 3: the host's arp lanes. Lane 0: 16 steps, green, every other step a hit (two rows of eight dots, two
# LEDs apart, rows 1 and 3); lane 1 not there; lane 2: 24 steps, blue, step 0 its only hit (rows 10, 12, 14). No
# playhead while the step's length is 0
h=$($LFC sim "$bin" cfg:20=5 init "msg:$M,3,0" "heap:124=00FF0090" "heap:128=55550000" "heap:156=FF000098" "heap:160=01000000" \
    "heap:224=01" repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 2p | awk '{print $1, $2, $3, $4, $5, $15}')" = "00FF00 000000 002F00 000000 00FF00 002F00" ] \
  && [ "$(echo "$h" | sed -n 4p | awk '{print $1, $3, $13}')" = "00FF00 002F00 00FF00" ] \
  && [ "$(echo "$h" | sed -n 1p | awk '{print $1}')$(echo "$h" | sed -n 3p | awk '{print $1}')$(echo "$h" | sed -n 6p | awk '{print $1}')" = "000000000000000000" ] \
  && ok "MODE 3: a 16-step lane as two rows of eight dots, its hits bright, the rest dim, nothing between" || bad "MODE 3 lane 0 ($(echo "$h" | sed -n 2p))"
[ "$(echo "$h" | sed -n 11p | awk '{print $1, $3}')" = "0000FF 00002F" ] && [ "$(echo "$h" | sed -n 15p | awk '{print $1, $15}')" = "00002F 00002F" ] \
  && [ "$(echo "$h" | sed -n 9p | awk '{print $1}')" = "000000" ] && ok "MODE 3: a 24-step lane in three rows; a lane not sent stays dark" || bad "MODE 3 lane 2"
# the playhead: 125 ms a step (2000 sixteenths of a ms); written at step 0, after 290 ms it is on step 2 (a hit: white);
# written 1000 into step 15, it goes round to step 1 (a rest: grey)
h=$($LFC sim "$bin" cfg:20=5 init "msg:$M,3,0" "heap:124=00FF0090" "heap:128=55550000" "heap:132=D0070000" "heap:224=01" repaint dump \
    wait:250 repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 2p | awk '{print $1, $5}')" = "FFFFFF 00FF00" ] && [ "$(echo "$h" | sed -n 17p | awk '{print $1, $5}')" = "00FF00 FFFFFF" ] \
  && ok "MODE 3: the program runs the playhead from the host's write (step 0, then step 2 after 290 ms)" || bad "MODE 3 playhead"
h=$($LFC sim "$bin" cfg:20=5 init "msg:$M,3,0" "heap:124=00FF0090" "heap:128=55550000" "heap:132=D0070000" "heap:136=18790000" \
    "heap:224=01" repaint wait:250 repaint dump | grep -E "^  [0-9A-F]{6} ")
[ "$(echo "$h" | sed -n 2p | awk '{print $1, $3}')" = "00FF00 505050" ] && ok "MODE 3: round the end of the lane, a rest under the playhead grey" \
  || bad "MODE 3 playhead round the end ($(echo "$h" | sed -n 2p))"
s=$($LFC sim "$bin" cfg:20=5 init "msg:$M,3,0" "touch:0,0.4,0.2,0.5,0.6" "move:0,0.8,0.2,0.5,0.6" "end:0,0.8,0.2,0,0.3" | grep "event:")
echo "$s" | grep -q "sendMessageToHost($((T + 1)), $((400 << 8 | 200 << 20)), 974)" && echo "$s" | grep -q "sendMessageToHost($((T + 2)), " \
  && ! echo "$s" | grep -q "Note" && ok "MODE 3: touches go to the host, no notes" || bad "MODE 3 touches"

# SCALE ONLY in every scale: a finger on each of the 25 squares plays, by ROLI's own grid and scale code, the note the
# player's grid has there (bench/gridtest.c prints it), so what the screen shows is what the pad plays
g=$(mktemp -d); trap 'rm -rf "$g"' EXIT
${CC:-cc} -O1 -ffp-contract=off -std=c99 -w -I "$pad/../app" -o "$g/gridtest" "$pad/../bench/gridtest.c" "$pad/../app/ag_play.c" \
  "$pad/../app/ag_engine.c" "$pad/../app/ag_bank.c" "$pad/../app/ag_pad.c" -lm && "$g/gridtest" > "$g/ours"
touches=$(awk 'BEGIN { for (k = 0; k < 25; k++) { p = sprintf("0,%.1f,%.1f", 0.2 + 0.4 * (k % 5), 1.8 - 0.4 * int(k / 5)); print "touch:" p ",0.5,0.5"; print "end:" p ",0,0.2" } }')
scales=0
while read -r id name notes; do
  # shellcheck disable=SC2086
  r=$("$LFC" sim "$bin" cfg:20=5 cfg:22="$id" cfg:23=1 cfg:5=2 init repaint $touches </dev/null | sed -n 's/.*sendNoteOn([0-9]*, \([0-9]*\),.*/\1/p' | tr '\n' ' ')
  [ "$r" = "$notes " ] && scales=$((scales + 1)) || bad "SCALE ONLY, $name (ROLI's $id): the pad plays $r, the screen shows $notes"
done < "$g/ours"
[ "$scales" = 19 ] && [ "$(cut -d' ' -f1 "$g/ours" | sort -un | wc -l)" = 19 ] \
  && ok "SCALE ONLY: in each of the 19 scales the pad plays what the screen shows, square by square" || bad "SCALE ONLY: $scales of 19 scales agree"

# ---- AFTERGLOW KEYS (a LUMI keyboard): the heap says what every note looks like
K=$pad/afterglow-keys.bin
keys() { "$LFC" sim "$K" init "$@" | grep -v "^>"; }
at() { echo "$1" | grep -E "^  ([0-9A-F]{6} ){24}" | sed -n "$2p" | awk "{print \$$3}"; }   # OUTPUT, which 'keys', which key (from 1)
P="heap:256=000000000000FF00FFFFFF00FF800000"        # the palette: 1 red, 2 white, 3 (0, 128, 255)
o=$(keys)
echo "$o" | grep -q "setUseDefaultKeyHandler(1, 0)" && ok "KEYS: the touches stay ROLI's, the lights are ours" || bad "KEYS key handler"
o=$(keys "$P" heap:48=0102 heap:384=80 repaint keys)
[ "$(at "$o" 1 1) $(at "$o" 1 2) $(at "$o" 1 3)" = "7F0000 7F7F7F 000000" ] && ok "KEYS: resting keys dimmed, the others dark" || bad "KEYS resting ($o)"
o=$(keys "$P" heap:71=01 repaint keys)
[ "$(at "$o" 1 24)" = "FF0000" ] && ok "KEYS: note 71 is the last key" || bad "KEYS last key"
o=$(keys "$P" heap:48=01 heap:384=80 heap:176=E3 repaint keys heap:176=00 repaint keys repaint repaint repaint repaint keys)
[ "$(at "$o" 1 1)" = "0080FF" ] && [ "$(at "$o" 2 1)" != "0080FF" ] && [ "$(at "$o" 2 1)" != "7F0000" ] && [ "$(at "$o" 3 1)" = "7F0000" ] \
  && ok "KEYS: a lit note in its own colour, fading back to rest" || bad "KEYS light ($(at "$o" 1 1) $(at "$o" 2 1) $(at "$o" 3 1))"
o=$(keys "$P" heap:60=01 cfg:4=1 repaint keys cfg:4=0 cfg:5=2 repaint keys)
[ "$(at "$o" 1 1)" = "FF0000" ] && [ "$(at "$o" 2 11)" = "FF0000" ] && ok "KEYS: the lights follow the octave and the transpose" || bad "KEYS octave"
o=$(keys "$P" cfg:4=5 cfg:5=12 heap:127=01 repaint keys)
[ "$(at "$o" 1 8)" = "FF0000" ] && [ "$(at "$o" 1 9)" = "000000" ] && ok "KEYS: past note 127 the keys are dark" || bad "KEYS top"
o=$(keys btn:2 repaint repaint repaint)
[ "$(echo "$o" | grep -c "setLocalConfig(4, 1)")" = 1 ] && ok "KEYS: an octave button moves the octave once" || bad "KEYS octave button"
o=$(keys btn:2 btn:2 btn:1 btn:2 repaint repaint repaint repaint)
[ "$(echo "$o" | grep "setLocalConfig(4,")" = "  event: setLocalConfig(4, 2)" ] && ok "KEYS: quick presses add up" || bad "KEYS quick octave presses"
o=$(keys btn:2 repaint cfg:4=1 repaint repaint repaint)
echo "$o" | grep -q "setLocalConfig(4," && bad "KEYS: the octave moved twice" || ok "KEYS: when the firmware moves the octave itself, the program does not"
o=$(keys strike:3,90 repaint keys lift:3,20 strike:3,90 repaint keys lift:3,20 repaint keys)
[ "$(at "$o" 1 4) $(at "$o" 2 4) $(at "$o" 3 4)" = "000000 FFFFFF 000000" ] \
  && ok "KEYS: a touched key is white, once the firmware has been seen to report lifts" || bad "KEYS touched key"
keys "msg:$((0x50494E47)),7,0" | grep -q "sendMessageToHost(1347374663, 7, 1)" && ok "KEYS: PING 7 -> PONG 7, version 1" || bad "KEYS PONG"
exit $fail
