#!/bin/sh
# Is there anything new in the synth to send, and what would the build's notes say? synth-testflight.yml's first job.
#   sh apple/Synth/tools/gate.sh            (in a checkout with its history, with GITHUB_REPOSITORY, GITHUB_EVENT_NAME, GITHUB_OUTPUT
#                                            and GH_TOKEN; test: apple/Synth/tools/gatetest.sh)
# Needs git and gh. Reads no secret.
set -eu
cd "$(git rev-parse --show-toplevel)"
sha=$(git rev-parse HEAD)

# What is in the synth: what targets.yml builds it from. (Not apple/project.yml, whose settings it takes: those lines
# change for the two apps' sake. After one that matters here, send a build by hand.)
own() { # own <git command and its words>: that command, over the synth's own code
  "$@" -- apple/Core/synth apple/Synth ':(exclude)apple/Core/synth/test' ':(exclude)apple/Core/synth/tools' \
    ':(exclude)apple/Synth/KitTests' ':(exclude)apple/Synth/tools' ':(exclude,glob)apple/**/*.md'
}
look() { # and over what its screen has of the two apps' look
  "$@" -- apple/Look/Ink.swift apple/Look/Shapes.swift apple/Look/SoundPicture.swift apple/Look/LightSurface.swift \
    apple/Look/Light.metal apple/Look/Fonts
}

# The commit of the last build that was sent: the newest run that ended well and in which "upload" ran. (One that ended
# well without it held nothing new, or found no app entry at Apple: what it held is still to be sent.)
last=
for run in $(gh api "repos/$GITHUB_REPOSITORY/actions/workflows/synth-testflight.yml/runs?status=success&per_page=30" --jq '.workflow_runs[].id' || true); do
  sent=$(gh api "repos/$GITHUB_REPOSITORY/actions/runs/$run/jobs?per_page=30" \
    --jq '[.jobs[] | select(.name == "upload" and .conclusion == "success")] | length' || echo 0)
  [ "${sent:-0}" -gt 0 ] || continue
  last=$(gh api "repos/$GITHUB_REPOSITORY/actions/runs/$run" --jq '((.display_title // "") | capture("(?<sha>[0-9a-f]{40})") | .sha) // empty' || true)
  break
done
[ -z "$last" ] || git cat-file -e "$last^{commit}" 2> /dev/null || last=

# Whatever cannot be found out sends the build: only a clear "nothing new" holds one back.
send=yes; why="asked for by hand"
if [ "$GITHUB_EVENT_NAME" = workflow_run ]; then
  why="no build before this one is known"
  if [ -n "$last" ]; then
    why="the synth changed since $last"
    if [ "$last" != "$sha" ] && git merge-base --is-ancestor "$sha" "$last"; then
      send=no; why="a later commit went out already ($last)"
    elif own git diff --quiet "$last" "$sha" && look git diff --quiet "$last" "$sha"; then
      send=no; why="nothing that is in the synth changed since $last"
    fi
  fi
fi

# The notes: the changes since the build before, the newest first, as their pull requests are titled. The first build has
# them all.
if [ -z "$last" ]; then head="The first build. What went into it:"; since=$sha
elif git merge-base --is-ancestor "$last" "$sha"; then head="New since the build before:"; since="$last..$sha"
else head="The newest change:"; since="-1 $sha"; fi
# shellcheck disable=SC2086   (two words where it says -1)
changes=$(own git log --format='- %s' $since)
[ -n "$changes" ] || changes=$(look git log --format='- %s' $since)
[ -n "$changes" ] || head="Nothing new: the build before, sent again."
notes=$({ echo "$head"; echo "$changes" | sed -E '/^$/d; s/ \(#[0-9]+\)$//' | head -30; echo "(main at $(git rev-parse --short HEAD))"; })

mark=$(openssl rand -hex 12)
{ echo "send=$send"; echo "notes<<$mark"; echo "$notes"; echo "$mark"; } >> "$GITHUB_OUTPUT"
echo "$sha: send=$send ($why)"
echo "$notes" | sed 's/^/  | /'
[ "$send" = yes ] || echo "::notice::Nothing sent: $why."
