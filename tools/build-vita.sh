#!/usr/bin/env bash
# Build MM3RecompVita for PlayStation Vita (.vpk) using VitaSDK (60 FPS Release build).
#
# Usage:
#   ./tools/build-vita.sh /path/to/rom.nes
#
# Output:
#   build-vita/MM3RecompVita.vpk
#
# Runtime ROM installation on PS Vita:
#   Copy your .nes ROM (CRC32 603AAA57, Mapper 4) to:
#     ux0:/data/MM3RecompVita/
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
VITASDK="${VITASDK:-/usr/local/vitasdk}"
BUILD_DIR="$REPO/build-vita"
HOST_BUILD_DIR="$REPO/build-vita-host"

usage() {
    echo "Usage: $0 <path-to-rom.nes>" >&2
    exit 1
}

if [[ $# -ne 1 ]]; then
    echo "Error: provide only the path to your compatible .nes ROM (no extra options)." >&2
    usage
fi
if [[ "$1" == -* ]]; then
    usage
fi

ROM_PATH="$1"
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

if [[ ! -f "$REPO/nesrecomp/tools/verify_usa_rom.py" ]] \
   || [[ ! -f "$REPO/nesrecomp/external/shared-cores/recomp-audio-core/CMakeLists.txt" ]] \
   || [[ ! -f "$REPO/recomp-ui/recomp_ui.cmake" ]]; then
    echo "==> Fetching missing submodules (nesrecomp, recomp-ui)..."
    python3 "$REPO/tools/fetch_submodules.py"
fi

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

echo "==> [2/3] Configuring MM3RecompVita for PS Vita (60 FPS Release build)..."
cmake -S "$REPO" -B "$BUILD_DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DNESRECOMP_BUILD_PROFILE=release \
    -DCMAKE_C_FLAGS_RELEASE="-O2 -mtune=cortex-a9 -DNDEBUG" \
    -DCMAKE_CXX_FLAGS_RELEASE="-O2 -mtune=cortex-a9 -DNDEBUG" \
    -DNESRECOMP_ROM="$ROM_PATH" \
    -DNESRECOMP_HOST_COMPILER="$HOST_RECOMPILER"

echo "==> [3/3] Building eboot.bin and MM3RecompVita.vpk..."
cmake --build "$BUILD_DIR" --parallel "$JOBS"

echo ""
echo "Build complete!"
echo "  VPK: $BUILD_DIR/MM3RecompVita.vpk"
echo ""
echo "To run on PS Vita:"
echo "  1. Install $BUILD_DIR/MM3RecompVita.vpk via VitaShell"
echo "  2. Copy your .nes ROM into ux0:/data/MM3RecompVita/"
