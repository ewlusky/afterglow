#!/bin/sh
# SPDX-License-Identifier: MIT
# release.sh [X.Y]: AFTERGLOW's FM-1 package in out/ (without X.Y: the version build.sh names).
# The hub's shared workflow runs it from a version tag (.github/workflows/release.yml). These are the steps of the
# package job in .github/workflows/fm1-build.yml, so a release is built the way every push is: fm1-base and felucca-bsp
# at the commits build.sh pins, then from fm1-base's tools/toolchain.lock JieLi's toolchain, the three files of the
# JieLi AC79 SDK, uv and Python with Pillow, each checked by hash. If JieLi's server or gitee.com can't be reached, it
# builds with the toolchain the hub's workflow provides ($JIELI_TOOLCHAIN, $AC79_SDK).
set -e
cd "$(dirname "$0")"
[ -z "$1" ] || export AFTERGLOW_FM1_VERSION="$1"
[ -f docs/screen.png ] || { echo "release.sh: a release needs docs/screen.png (the hub's card picture)" >&2; exit 1; }
sh build.sh prepare
T=work/fm1-base/tools/setup_toolchain.sh
sudo -n apt-get install -y -qq libfribidi0 >/dev/null 2>&1 || echo "release.sh: libfribidi0 not installed (the font's text shaping)"
$T --only uv,python
if $T --only jieli,ac79-sdk; then
    unset JIELI_TOOLCHAIN AC79_SDK
elif [ -n "${JIELI_TOOLCHAIN:-}" ] && [ -n "${AC79_SDK:-}" ]; then
    echo "release.sh: the pinned toolchain could not be fetched; building with the workflow's ($JIELI_TOOLCHAIN)"
else
    exit 1
fi
sh build.sh package
