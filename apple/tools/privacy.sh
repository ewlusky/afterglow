#!/bin/sh
# Every "required reason" API that an app's code calls is declared in its PrivacyInfo.xcprivacy, or App Store Connect
# refuses the upload (ITMS-91053). Searches the code that ships (not the tests) for each kind Apple lists and fails when
# the manifest does not name that kind. Runs anywhere with grep: sh apple/tools/privacy.sh
set -eu
cd "$(dirname "$0")/.."
bad=0
check() { # check <category> <pattern>
  hits=$(grep -rnE "$2" $code --include='*.swift' --include='*.m' --include='*.c' --include='*.h' 2>/dev/null || true)
  if [ -n "$hits" ] && ! grep -q "NSPrivacyAccessedAPICategory$1<" "$manifest"; then
    echo "privacy: code calls a $1 API that $manifest does not declare:"; echo "$hits" | head -5; bad=1
  fi
}
app() { # app <manifest> <the code it speaks for>
  manifest=$1; code=$2
  [ -f "$manifest" ] || { echo "privacy: $manifest is missing"; exit 1; }
  check UserDefaults 'UserDefaults|NSUserDefaults|CFPreferences'
  check FileTimestamp 'creationDate|modificationDate|ModificationDate|CreationDate|NSFileCreationDate|NSFileModificationDate|getattrlist|[^a-z_]f?stat\(|lstat\(|fstatat\('
  check SystemBootTime 'systemUptime|mach_absolute_time|CLOCK_MONOTONIC|CLOCK_UPTIME|CACurrentMediaTime'
  check DiskSpace 'volumeAvailableCapacity|volumeTotalCapacity|systemFreeSize|systemSize|statfs|statvfs'
  check ActiveKeyboards 'activeInputModes'
}
app App/PrivacyInfo.xcprivacy "App Atelier Kit AU Core/*.c Core/*.h Core/include"
app Synth/App/PrivacyInfo.xcprivacy "Synth/App Synth/Extension Synth/Kit Synth/AU Core/synth/*.c Core/synth/*.h Core/synth/include"
[ $bad = 0 ] && echo "privacy: every required-reason API the apps call is declared"
exit $bad
