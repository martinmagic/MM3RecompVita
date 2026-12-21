#!/usr/bin/env bash
# Build MegaMan3Recomp for PlayStation Vita (.vpk) using VitaSDK.
#
# Usage:
#   ./tools/build-vita.sh /path/to/MegaMan3_USA.nes [--no-bundle-rom] [--build-dir DIR]
#
# Output:
#   <build-dir>/MM3RecompVita.vpk
#
# By default, your ROM data is bundled as app0:/rom.nes inside the VPK so you
# can install and play directly via VitaShell. Pass --no-bundle-rom to build a
# VPK that loads your ROM from ux0:/data/MegaMan3Recomp/ instead.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
VITASDK="${VITASDK:-/usr/local/vitasdk}"
ROM_PATH=""
BUNDLE_ROM="ON"
BUILD_DIR="$REPO/build-vita"
HOST_BUILD_DIR="$REPO/build-vita-host"
BUILD_TYPE="Release"
BUILD_PROFILE="release"

usage() {
    echo "Usage: $0 <path-to-mm3-usa.nes> [--no-bundle-rom] [--quick] [--debug] [--build-dir DIR]" >&2
    exit 1
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --bundle-rom)    BUNDLE_ROM="ON"; shift ;;
        --no-bundle-rom) BUNDLE_ROM="OFF"; shift ;;
        --quick)      BUILD_PROFILE="quick"; shift ;;
        --debug)      BUILD_TYPE="Debug"; BUILD_PROFILE="quick"; shift ;;
        --build-dir)  BUILD_DIR="$2"; shift 2 ;;
        -h|--help)    usage ;;
        -*)           echo "Unknown option: $1" >&2; usage ;;
        *)
            if [[ -z "$ROM_PATH" ]]; then ROM_PATH="$1"; shift
            else echo "Unexpected argument: $1" >&2; usage; fi
            ;;
    esac
done

if [[ -z "$ROM_PATH" ]]; then
    echo "Error: path to North American Mega Man 3 .nes ROM is required." >&2
    usage
fi
if [[ ! -f "$ROM_PATH" ]]; then
    echo "Error: ROM file not found: $ROM_PATH" >&2
    exit 1
fi
ROM_PATH="$(cd "$(dirname "$ROM_PATH")" && pwd)/$(basename "$ROM_PATH")"

if [[ ! -f "$VITASDK/share/vita.toolchain.cmake" ]]; then
    echo "Error: VitaSDK toolchain not found at $VITASDK/share/vita.toolchain.cmake" >&2
    echo "Set VITASDK to your VitaSDK installation directory." >&2
    exit 1
fi

export VITASDK
export PATH="$VITASDK/bin:$PATH"

JOBS="$(nproc 2>/dev/null || echo 4)"

apply_vita_patch() {
    local dir="$1"
    local patch="$2"
    [[ -f "$patch" ]] || return 0
    if git -C "$dir" apply --reverse --check "$patch" >/dev/null 2>&1; then
        return 0
    fi
    echo "    Applying $(basename "$patch") to ${dir#$REPO/}..."
    git -C "$dir" apply "$patch"
}

if [[ -d "$REPO/vita/patches" ]]; then
    echo "==> [0/3] Ensuring Vita submodule patches are applied..."
    cp -f "$REPO/vita/patches/files/nesrecomp/runner/cyc/cyc_vita.c" "$REPO/nesrecomp/runner/cyc/cyc_vita.c"
    cp -f "$REPO/vita/patches/files/nesrecomp/runner/cyc/cyc_vita.h" "$REPO/nesrecomp/runner/cyc/cyc_vita.h"
    apply_vita_patch "$REPO/nesrecomp" "$REPO/vita/patches/nesrecomp.patch"
    apply_vita_patch "$REPO/recomp-ui" "$REPO/vita/patches/recomp-ui.patch"
    apply_vita_patch "$REPO/nesrecomp/external/shared-cores/recomp-audio-core" "$REPO/vita/patches/recomp-audio-core.patch"
    apply_vita_patch "$REPO/nesrecomp/external/shared-cores/recomp-diagnostics-core" "$REPO/vita/patches/recomp-diagnostics-core.patch"
    apply_vita_patch "$REPO/nesrecomp/external/shared-cores/recomp-persistence-core" "$REPO/vita/patches/recomp-persistence-core.patch"
    apply_vita_patch "$REPO/nesrecomp/external/shared-cores/recomp-presentation-core" "$REPO/vita/patches/recomp-presentation-core.patch"
fi

echo "==> [1/3] Building host NESRecomp recompiler..."
cmake -S "$REPO/nesrecomp/recompiler" -B "$HOST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HOST_BUILD_DIR" --config Release --parallel "$JOBS"
HOST_RECOMPILER="$HOST_BUILD_DIR/NESRecomp"
if [[ ! -x "$HOST_RECOMPILER" ]]; then
    echo "Error: host recompiler binary not found at $HOST_RECOMPILER" >&2
    exit 1
fi

echo "==> [2/3] Configuring MegaMan3Recomp for PS Vita ($BUILD_TYPE, profile=$BUILD_PROFILE)..."
cmake -S "$REPO" -B "$BUILD_DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DNESRECOMP_BUILD_PROFILE="$BUILD_PROFILE" \
    -DCMAKE_C_FLAGS_RELEASE="-O2 -mtune=cortex-a9 -DNDEBUG" \
    -DCMAKE_CXX_FLAGS_RELEASE="-O2 -mtune=cortex-a9 -DNDEBUG" \
    -DNESRECOMP_ROM="$ROM_PATH" \
    -DNESRECOMP_HOST_COMPILER="$HOST_RECOMPILER" \
    -DNESRECOMP_VITA_BUNDLE_ROM="$BUNDLE_ROM"

echo "==> [3/3] Building eboot.bin and MM3RecompVita.vpk..."
cmake --build "$BUILD_DIR" --parallel "$JOBS"

echo ""
echo "Build complete!"
echo "  VPK: $BUILD_DIR/MM3RecompVita.vpk"
if [[ "$BUNDLE_ROM" == "ON" ]]; then
    echo ""
    echo "To run on PS Vita:"
    echo "  Install $BUILD_DIR/MM3RecompVita.vpk via VitaShell and launch from LiveArea."
    echo "  (Your ROM data is already bundled inside app0:/rom.nes — do not redistribute this VPK.)"
else
    echo ""
    echo "To run on PS Vita:"
    echo "  1. Install $BUILD_DIR/MM3RecompVita.vpk via VitaShell"
    echo "  2. Copy your Mega Man 3 (USA) .nes ROM into ux0:/data/MegaMan3Recomp/"
fi
