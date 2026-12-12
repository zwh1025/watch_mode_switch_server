#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
PORT="${PORT:-18930}"
rm -f "$BUILD_DIR/smoke.db" "$BUILD_DIR/smoke.db-wal" "$BUILD_DIR/smoke.db-shm"

LOG_FILE="$BUILD_DIR/smoke-server.log"
OUT_FILE="$BUILD_DIR/smoke-server.out"

"$BUILD_DIR/server/watch_server" \
    --config "$ROOT/server/config/server.ini" \
    --port "$PORT" \
    --log "$LOG_FILE" \
    --db "$BUILD_DIR/smoke.db" >"$OUT_FILE" 2>&1 &
server_pid=$!
cleanup() {
    kill -INT "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT

sleep 0.4
python3 "$ROOT/scripts/smoke_test.py" 127.0.0.1 "$PORT"

kill -INT "$server_pid" 2>/dev/null || true
wait "$server_pid" 2>/dev/null || true
trap - EXIT

echo "server log tail:"
tail -n 8 "$OUT_FILE" || true
