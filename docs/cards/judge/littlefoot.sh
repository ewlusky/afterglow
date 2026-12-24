#!/bin/sh
# docs/cards/judge/littlefoot.sh [AFTERGLOW_DIR]: the language claims of docs/cards/littlefoot.md, run in ROLI's own compiler and VM.
# It uses afterglow's pad/lfc (sh pad/lfc/build.sh makes it, about 25 s and a download the first time); LFC names another.
# Then littlefoot_traps.py reads our own programs. Not part of run.sh: it needs git over the network once.
HERE=$(cd "$(dirname "$0")" && pwd)
AG=$(cd "${1:-$HERE/../../..}" && pwd)
LFC="${LFC:-${TMPDIR:-/tmp}/ag-lfc/lfc}"
[ -x "$LFC" ] || CHECK=1 sh "$AG/pad/lfc/build.sh" >/dev/null || exit 1
T=$(mktemp -d); rc=0
ok() { echo "PASS $1"; }; bad() { echo "FAIL $1"; rc=1; }
cat > "$T/t.littlefoot" <<'LF'
#heapsize: 16
int calls;
int misses;
bool yes() { ++calls; return true; }
bool no() { ++misses; return false; }
void initialise()
{
    int x = 0x12345678;
    sendMessageToHost (1, x >> 8 & 0xff, (x >> 8) & 0xff);
    if (no() && yes()) misses = 100;
    sendMessageToHost (2, calls, misses);
    bool a = true; bool b = false;
    sendMessageToHost (3, (a || b && b) ? 1 : 0, 0);
    int big = 0x7fffffff; int neg = -2;
    sendMessageToHost (4, (big > neg) ? 1 : 0, 0);
    int zero = calls - calls;
    int q = 5 / zero;
    sendMessageToHost (5, q, 0);
}
void repaint() { sendMessageToHost (6, 0, 0); }
LF
"$LFC" compile "$T/t.littlefoot" "$T/t.bin" >/dev/null || rc=1
"$LFC" sim "$T/t.bin" init repaint > "$T/out"
has() { grep -q "sendMessageToHost($1)" "$T/out" && ok "$2" || bad "$2"; }
has "1, 1193046, 86" "x >> 8 & 0xff is x >> (8 & 0xff)"
has "2, 1, 1" "&& runs its right side all the same"
has "3, 0, 0" "a || b && c is (a || b) && c"
has "4, 0, 0" "0x7fffffff > -2 is false (compared by subtracting)"
grep -q "Division by zero" "$T/out" && ! grep -q "sendMessageToHost(5" "$T/out" && ok "a division by zero ends the function" || bad "division by zero"
has "6, 0, 0" "and the program runs on"
refuse() {
  printf 'void initialise()\n{\n    %s\n}\n' "$1" > "$T/c.littlefoot"
  "$LFC" compile "$T/c.littlefoot" "$T/c.bin" 2>&1 | grep -q "compile error" && ok "refused: $1" || bad "not refused: $1"
}
refuse 'int x = 1; x |= 2;'
refuse 'int x = -8 >>> 1;'
refuse 'float f = 5.0; f = f % 2.0;'
refuse 'float f = max (1, 2.0);'
refuse 'float f = 1.5; int x = f;'
refuse 'int a[3];'
refuse 'int x = 3; switch (x) { }'
python3 -I "$HERE/littlefoot_traps.py" "$AG"/pad/*.littlefoot || rc=1
rm -rf "$T"
exit $rc
