#!/bin/sh
# The wiring page (apple/Atelier/WiringPage.swift) and the view that draws the table's light (WiringSurface.swift)
# type-checked on Linux against stand-ins for Apple's modules, and which of their expressions take the compiler long.
# SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
#
#   sh apple/KitTests/linux.sh                  (once: GlowKit is taken from build/kit-linux)
#   sh parked/wiring-table/stub/check.sh        (Swift for Linux on the PATH)
#
# What it shows: that the page's own code holds together (its names, its types, what it asks of WiringPlan, WiringList
# and WiringLife), before a Mac is asked. What it cannot show: that Apple's calls are spelled as Apple has them. The
# stand-ins are signatures written down by hand (SwiftUI-more.swift and MetalKit.swift here, and
# parked/synth-helpers/stub), so the Mac still decides. A call the page newly makes needs its signature there first.
#
# It compiles the same plain files as linux.sh does, so a Swift that cannot take one of them stops here as it does
# there (Swift 6.0 gives up on a line of Look/Strand.swift; CI's takes it).
#
# SLOW (200): an expression that takes longer than so many milliseconds is named. screens.yml builds with an older
# Xcode than apple.yml, and that one gives up on a long expression: write it in steps, each with its type.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
apple="$root/apple"
kit="$root/build/kit-linux"
out="$root/build/wiring-stub"
command -v swiftc > /dev/null 2>&1 || { echo "check.sh: no swiftc on this machine: nothing was checked"; exit 1; }
[ -f "$kit/GlowKit.swiftmodule" ] || { echo "check.sh: run apple/KitTests/linux.sh first (build/kit-linux has no GlowKit)"; exit 1; }
mkdir -p "$out"
synth="$root/parked/synth-helpers/stub"
cp "$synth/UniformTypeIdentifiers.swift" "$synth/QuartzCore.swift" "$synth/UIKit.swift" "$here/MetalKit.swift" "$out/"
# (the synth's pages build their views without a builder and on the main thread; this page does neither)
sed -e 's/associatedtype Body: View; var body: Body { get }/associatedtype Body: View; @ViewBuilder var body: Body { get }/' \
    -e 's/public struct Text: View { public init(_ s: String) {}/public struct Text: View { nonisolated public init(_ s: String) {}/' \
    "$synth/SwiftUI.swift" > "$out/SwiftUI.swift"
grep -q "@ViewBuilder var body" "$out/SwiftUI.swift" && grep -q "nonisolated public init(_ s: String)" "$out/SwiftUI.swift" ||
  { echo "check.sh: parked/synth-helpers/stub/SwiftUI.swift is not as this script expects it"; exit 1; }
cat "$here/SwiftUI-more.swift" >> "$out/SwiftUI.swift"
for m in UniformTypeIdentifiers QuartzCore UIKit MetalKit SwiftUI; do
  (cd "$out" && swiftc -swift-version 5 -I . -module-name "$m" -emit-module -emit-module-path "$m.swiftmodule" -parse-as-library "$m.swift") ||
    { echo "check.sh: the stand-in for $m does not compile"; exit 1; }
done
# the plain files, as linux.sh names them
look=$(sed -n '/^LOOK="/,/"$/p' "$apple/KitTests/linux.sh" | tr '\n' ' ' | sed -e 's/^LOOK="//' -e 's/"[ ]*$//')
files=$(grep -E '^plain Atelier ' "$apple/KitTests/linux.sh" | sed -e 's/^plain Atelier //' -e 's/\$LOOK//')
[ -n "$look" ] && [ -n "$files" ] || { echo "check.sh: apple/KitTests/linux.sh no longer names the plain files as this script reads them"; exit 1; }
SWIFT="-swift-version 5 -Onone -I $apple/Core/include -Xcc -I$root/ipad/core -Xcc -I$root/app -Xcc -I$apple/Core"
rc=0
# shellcheck disable=SC2086
(cd "$apple" && swiftc $SWIFT -I "$kit" -I "$out" -module-name Atelier -typecheck -parse-as-library -wmo \
  -Xfrontend -warn-long-expression-type-checking="${SLOW:-200}" $look $files "$here/AppStub.swift" Atelier/WiringPage.swift Atelier/WiringSurface.swift) > "$out/log" 2>&1 || rc=1
# (every error, and of the warnings those of the wiring table's own files)
grep -E "^[^ ].*: error: " "$out/log" || true
grep -E "^[^ ]*Wiring[A-Za-z]*\.swift:[0-9]+:[0-9]+: warning: " "$out/log" || true
if [ "$rc" = 0 ]; then
  echo "check.sh: the wiring page and the view of its light type-check against the stand-ins ($(swiftc --version 2>/dev/null | head -1))"
else
  echo "check.sh: the wiring page or the view of its light does NOT type-check against the stand-ins (all of it: $out/log)"
fi
exit $rc
