#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
PORT="${PORT:-18940}"
rm -f "$BUILD_DIR/multi.db" "$BUILD_DIR/multi.db-wal" "$BUILD_DIR/multi.db-shm"

"$BUILD_DIR/server/watch_server" \
    --config "$ROOT/server/config/server.ini" \
    --port "$PORT" \
    --log "$BUILD_DIR/multi-server.log" \
    --db "$BUILD_DIR/multi.db" >"$BUILD_DIR/multi-server.out" 2>&1 &
server_pid=$!
cleanup() {
    kill -INT "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT

sleep 0.4

"$BUILD_DIR/tools/simulator/watch_sim" --port "$PORT" --device watch-a \
    --scenario low_battery --count 12 --interval-ms 10 \
    >"$BUILD_DIR/multi-a.out" 2>&1 &
a_pid=$!

"$BUILD_DIR/tools/simulator/watch_sim" --port "$PORT" --device watch-b \
    --scenario high_activity --count 12 --interval-ms 10 \
    >"$BUILD_DIR/multi-b.out" 2>&1 &
b_pid=$!

wait "$a_pid"
wait "$b_pid"

kill -INT "$server_pid" 2>/dev/null || true
wait "$server_pid" 2>/dev/null || true
trap - EXIT

echo "--- watch-a (low_battery) ---"
grep -E "WELCOME|mode changed|done" "$BUILD_DIR/multi-a.out" || true
echo "--- watch-b (high_activity) ---"
grep -E "WELCOME|mode changed|done" "$BUILD_DIR/multi-b.out" || true
