#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
PORT="${PORT:-8888}"
COUNT="${COUNT:-1000}"
INTERVAL_MS="${INTERVAL_MS:-10}"
LOG_FILE="$BUILD_DIR/server-demo.log"
SERVER_OUT="$BUILD_DIR/server-demo.out"

bash "$ROOT/scripts/build_server.sh"

"$BUILD_DIR/server/watch_server" \
    --config "$ROOT/server/config/server.ini" \
    --port "$PORT" \
    --log "$LOG_FILE" \
    --db "$BUILD_DIR/demo.db" >"$SERVER_OUT" 2>&1 &
SERVER_PID=$!
cleanup() {
    kill -INT "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
}
trap cleanup EXIT

sleep 0.5

set +e
"$BUILD_DIR/tools/simulator/watch_sim" \
    --host 127.0.0.1 \
    --port "$PORT" \
    --count "$COUNT" \
    --interval-ms "$INTERVAL_MS"
SIM_RC=$?
set -e

kill -INT "$SERVER_PID" 2>/dev/null || true
wait "$SERVER_PID" 2>/dev/null || true
trap - EXIT

echo
echo "server log tail:"
tail -n 12 "$SERVER_OUT" || true

exit "$SIM_RC"
