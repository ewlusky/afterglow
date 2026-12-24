#!/bin/sh
# The synth as an app on the Mac that this runs on, with its plug-in for GarageBand and Logic. Nobody else's Mac opens it: that
# would take a Developer ID and Apple's own look at it.
#   sh apple/Synth/mac.sh          builds it and puts it into ~/Applications, in place of the one that is there
#   sh apple/Synth/mac.sh build    builds it only, in apple/DerivedData/Mac
# It is an iPad app built for the Mac (Catalyst), for this Mac's own kind of processor. Needs Xcode and xcodegen. It opens no
# window and makes no sound. A person's own sounds lie in ~/Library/Containers/com.evanlusky.synth, and nothing here goes there.
set -eu
what=${1:-install}
case $what in build | install) ;; *) echo "mac.sh [build]"; exit 2 ;; esac
cd "$(dirname "$0")/.."
name="ATELIER Synth.app" id=com.evanlusky.synth
made=$PWD/DerivedData/Mac built=$PWD/DerivedData/Mac/Build/Products/Release-maccatalyst/SynthApp.app
app=$made/$name to=$HOME/Applications/$name rights=$PWD/Synth/mac.entitlements
known=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

# Whoever plays it isn't interrupted: said before the build, and looked at once more after it.
free() {
  if pgrep -f "$to/Contents/" > /dev/null; then echo "The synth is open, or an app has its plug-in open. Close it, then run this again."; exit 1; fi
}
[ "$what" = build ] || free

mkdir -p "$made"
xcodegen generate --quiet
# (on xcodebuild's command line alone this is not enough: the scheme then has no Mac to be built for)
sed -i '' 's/SDKROOT = iphoneos;/SDKROOT = iphoneos; SUPPORTS_MACCATALYST = YES;/' Afterglow.xcodeproj/project.pbxproj
# Family 6 is the Mac's own size: without it macOS draws an iPad's screen at 77 %, and letters of 13 points look like 10.
# (with the hardened runtime and no team, the plug-in stops as it opens)
worked=0
xcodebuild build -project Afterglow.xcodeproj -scheme SynthApp -configuration Release -derivedDataPath "$made" \
  -destination 'platform=macOS,variant=Mac Catalyst' SUPPORTS_MACCATALYST=YES TARGETED_DEVICE_FAMILY=1,2,6 ONLY_ACTIVE_ARCH=YES \
  CODE_SIGN_IDENTITY=- CODE_SIGN_STYLE=Manual CODE_SIGN_ENTITLEMENTS="$rights" ENABLE_HARDENED_RUNTIME=NO > "$made/build.log" 2>&1 || worked=$?
xcodegen generate --quiet                            # (the project as it is for iOS)
if [ $worked != 0 ]; then grep "error:" "$made/build.log" | sort -u; echo "Not built: $made/build.log"; exit 1; fi

# Signed once more, from the inside out: without what lets a debugger in, and as somebody who stays the same from build to build.
# (A signature for this machine only is a new one each time, and macOS may take the next version for a stranger to the folder
# that a person's own sounds are in.)
[ ! -e "$app" ] || rm -r "$app"
ditto "$built" "$app"
for f in "$app"/Contents/Frameworks/*; do codesign -f -s - "$f"; done
codesign -f -s - --entitlements "$rights" -r="designated => identifier \"$id.AU\"" "$app/Contents/PlugIns/SynthAU.appex"
codesign -f -s - --entitlements "$rights" -r="designated => identifier \"$id\"" "$app"
codesign -v --deep --strict "$app"
for x in "$app" "$app/Contents/PlugIns/SynthAU.appex"; do
  codesign -d -r- "$x" 2>&1 | grep designated
  codesign -d --entitlements - "$x" 2>/dev/null | grep Key
  echo "families: $(plutil -extract UIDeviceFamily json -o - "$x/Contents/Info.plist")"
done
"$known" -u "$built" 2>/dev/null || true               # (or the system knows two of them)
[ "$what" = install ] || exit 0

free
mkdir -p "$HOME/Applications"
if [ -e "$to" ]; then
  is=$(plutil -extract CFBundleIdentifier raw -o - "$to/Contents/Info.plist")
  if [ "$is" != $id ]; then echo "$to is another app ($is): nothing was put there"; exit 1; fi
  pluginkit -r "$to/Contents/PlugIns/SynthAU.appex" || true
  /usr/bin/trash "$to"                                 # (the one before can be taken out of the Trash again)
fi
ditto "$app" "$to"
codesign -v --deep --strict "$to"
"$known" -f -R -trusted "$to"
pluginkit -a "$to/Contents/PlugIns/SynthAU.appex"
sleep 3
auval -l 2>/dev/null | grep EvLu                       # (never auval -a: it opens every plug-in there is)
auval -v aumu syn1 EvLu | grep "AU VALIDATION"
echo "$to"
