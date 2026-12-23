#!/bin/sh
# gate.sh in a repository made for it, with a pretend `gh`: what sends a build of the synth, what does not, and what the
# notes say. sh apple/Synth/tools/gatetest.sh            (needs git, jq and openssl; reaches nothing)
set -eu
gate=$(cd "$(dirname "$0")" && pwd)/gate.sh
at=$(mktemp -d); trap 'rm -rf "$at"' EXIT
mkdir "$at/bin" "$at/repo"
# its runs, the newest first, a line each: id, its title, whether "upload" ran well
cat > "$at/bin/gh" <<'GH'
#!/bin/sh
# gh api PATH --jq FILTER
case $2 in
  *workflows*) jq -Rn '{workflow_runs: [inputs | split("|") | {id: .[0]}]}' < "$RUNS" | jq -r "$4" ;;
  */jobs*) id=${2%/jobs*}; grep "^${id##*/}|" "$RUNS" | jq -R '{jobs: [{name: "gate", conclusion: "success"}, {name: "upload", conclusion: split("|")[2]}]}' | jq -r "$4" ;;
  *) grep "^${2##*/}|" "$RUNS" | jq -R '{display_title: split("|")[1]}' | jq -r "$4" ;;
esac
GH
chmod +x "$at/bin/gh"
export RUNS="$at/runs" GITHUB_REPOSITORY=o/r GITHUB_OUTPUT="$at/out" GITHUB_EVENT_NAME=workflow_run PATH="$at/bin:$PATH"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t GIT_CONFIG_GLOBAL=/dev/null
cd "$at/repo"; git init -q
commit() { # commit TITLE FILE...
  title=$1; shift
  for f in "$@"; do mkdir -p "$(dirname "$f")"; echo "$title" >> "$f"; done
  git add -A; git commit -qm "$title"; git rev-parse HEAD
}
n=0; bad=0
want() { # want WHAT SEND [WORDS the notes or the reason hold]...
  what=$1 send=$2; shift 2; n=$((n + 1)); : > "$GITHUB_OUTPUT"
  said=$(sh "$gate" 2>&1) || said="$said (it failed)"
  grep -qx "send=$send" "$GITHUB_OUTPUT" || { bad=1; echo "gatetest: $what: not send=$send"; echo "$said"; }
  for w in "$@"; do echo "$said" | grep -qF -- "$w" || { bad=1; echo "gatetest: $what: \"$w\" is not said"; echo "$said"; }; done
}
: > "$RUNS"
a=$(commit 'The other apps (#1)' apple/App/x.swift apple/Look/Ink.swift)
b=$(commit 'The synth sings (#2)' apple/Core/synth/synth.c)
want "no build before" yes "The first build" "- The synth sings" "no build before"
if grep -q "The other apps" "$GITHUB_OUTPUT"; then bad=1; echo "gatetest: another app's change is in the synth's notes"; fi
echo "7|synth-testflight $b|skipped" > "$RUNS"
want "a run that ended well and sent nothing (no app entry yet)" yes "no build before"
echo "8|synth-testflight $b|success" > "$RUNS"
want "the same commit again" no "nothing that is in the synth changed"
printf '9|synth-testflight %s|skipped\n8|synth-testflight %s|success\n' "$b" "$b" > "$RUNS"
want "an empty run after one that sent" no
GITHUB_EVENT_NAME=workflow_dispatch want "by hand" yes "asked for by hand" "Nothing new: the build before, sent again."
commit 'Tests, tools, words and the other apps (#3)' apple/Synth/KitTests/t.swift apple/Synth/tools/x apple/Core/synth/test/t.c \
  apple/Core/synth/tools/g.mjs apple/Synth/README.md apple/App/x.swift apple/project.yml apple/Look/Dial.swift > /dev/null
want "nothing that is in it" no
c=$(commit 'A warmer light (#4)' apple/Look/Light.metal)
want "the look it shares" yes "New since the build before:" "- A warmer light"
commit 'A new knob (#5)' apple/Synth/Face/F.swift > /dev/null
want "its own code" yes "- A new knob" "changed since $b"
echo "9|synth-testflight $(git rev-parse HEAD)|success" > "$RUNS"
git checkout -q "$c"
want "an older commit after a newer one went out" no "a later commit went out already"
echo "9|synth-testflight 0123456789012345678901234567890123456789|success" > "$RUNS"
want "a commit nobody knows" yes "no build before"
echo "9|something else|success" > "$RUNS"
want "a run that names no commit" yes "no build before"
: "$a"
[ $bad = 0 ] && echo "gatetest: $n checks passed"
exit $bad
