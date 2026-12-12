#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"

CMAKE_ARGS=()
SQLITE_PREFIX="${SQLITE_PREFIX:-$HOME/.local/sqlite3-dev/usr}"
if [[ -d "$SQLITE_PREFIX/include" ]]; then
    CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=$SQLITE_PREFIX")
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=RelWithDebInfo "${CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" -j "${JOBS:-$(nproc)}"
ctest --test-dir "$BUILD_DIR" --output-on-failure

echo "build ok: $BUILD_DIR"
