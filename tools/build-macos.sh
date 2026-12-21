#!/usr/bin/env bash
# Title policy only; platform orchestration belongs to the pinned engine.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
NES_ENGINE="${NESRECOMP_ROOT:-$REPO/nesrecomp}"
if [[ -z "${NESRECOMP_ROOT:-}" && ! -f "$NES_ENGINE/tools/build_cycle_macos.sh" ]]; then
    python3 "$REPO/tools/fetch_submodules.py"
fi
APP_NAME="MM3RecompVita"
CMAKE_TARGET="MM3RecompVita"
ROM_EXTS="nes"
EXTRA_ARGS=""
REGEN_CMD=""
PREBUILD_CMD=""
POSTBUILD_CMD=""
PROD_CMAKE_FLAGS=()
DEBUG_CMAKE_FLAGS=( -DNESRECOMP_DEV_UI=ON )
BUNDLE_ID="com.mm3recomp.vita"
source "$NES_ENGINE/tools/build_cycle_macos.sh" "$@"
