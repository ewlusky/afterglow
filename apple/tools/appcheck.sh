#!/bin/sh
# What App Store Connect would refuse an app for, and what must never be in one, looked for in the built app before it
# is sent (a Mac: plutil). sh apple/tools/appcheck.sh PATH/TO/An.app [BUILD NUMBER]
set -eu
app="$1"; number="${2:-}"; plist="$app/Info.plist"; bad=0
say() { echo "appcheck: $1"; bad=1; }
value() { plutil -extract "$1" raw -o - "$plist" 2>/dev/null || true; }

plutil -lint -s "$app/PrivacyInfo.xcprivacy" || say "no privacy manifest, or a broken one (ITMS-91053)"
[ -n "$(value CFBundleIcons.CFBundlePrimaryIcon.CFBundleIconName)$(value 'CFBundleIcons~ipad.CFBundlePrimaryIcon.CFBundleIconName')" ] || say "no icon named in Info.plist (ITMS-90713)"
[ -f "$app/Assets.car" ] || say "no Assets.car: the icon is not in the app (ITMS-90022)"
[ -n "$(value UILaunchScreen.UIColorName)" ] || say "no colour for the launch screen: the app opens on white"
[ "$(value ITSAppUsesNonExemptEncryption)" = false ] || say "no answer on encryption: the build would wait for one by hand"
[ -n "$(value CFBundleShortVersionString)" ] || say "no version"
case "$(value CFBundleVersion)" in *'$('* | '') say "the build number was not filled in" ;; esac
[ -z "$number" ] || [ "$(value CFBundleVersion)" = "$number" ] || say "build number $(value CFBundleVersion), not $number"
# nobody's sounds: no pack, bank, preset or recording goes out inside an app
found=$(find "$app" -type f | grep -iE '\.(zip|wav|aiff?|flac|ogg|mp3|m4a|caf|sfz|sf2|glowpack|rpkg|roliaudio|noisepack|expect)$' || true)
[ -z "$found" ] || { say "sound files inside the app:"; echo "$found" | head -10; }

echo "$(value CFBundleDisplayName) $(value CFBundleShortVersionString) ($(value CFBundleVersion)), $(value CFBundleIdentifier), $(du -sh "$app" | cut -f1)"
[ $bad = 0 ] && echo "appcheck: ready to be sent"
exit $bad
