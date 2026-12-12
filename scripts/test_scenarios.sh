#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
PORT_BASE="${PORT_BASE:-18900}"

index=0
for scenario in low_battery high_activity weak_signal; do
    port=$((PORT_BASE + index))
    index=$((index + 1))
    log_file="$BUILD_DIR/scenario-$scenario.log"
    out_file="$BUILD_DIR/scenario-$scenario.out"
    db_file="$BUILD_DIR/scenario-$scenario.db"
    rm -f "$db_file" "$db_file-wal" "$db_file-shm"

    "$BUILD_DIR/server/watch_server" \
        --config "$ROOT/server/config/server.ini" \
        --port "$port" \
        --log "$log_file" \
        --db "$db_file" >"$out_file" 2>&1 &
    server_pid=$!
    sleep 0.4

    "$BUILD_DIR/tools/simulator/watch_sim" \
        --host 127.0.0.1 \
        --port "$port" \
        --count 12 \
        --interval-ms 10 \
        --scenario "$scenario"

    kill -INT "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true

    echo "--- $scenario ---"
    grep -E "WELCOME|mode changed|done" "$out_file" || true
    echo
done

port=$((PORT_BASE + index))
log_file="$BUILD_DIR/scenario-reconnect.log"
out_file="$BUILD_DIR/scenario-reconnect.out"
db_file="$BUILD_DIR/scenario-reconnect.db"
rm -f "$db_file" "$db_file-wal" "$db_file-shm"

"$BUILD_DIR/server/watch_server" \
    --config "$ROOT/server/config/server.ini" \
    --port "$port" \
    --log "$log_file" \
    --db "$db_file" >"$out_file" 2>&1 &
server_pid=$!
sleep 0.4

"$BUILD_DIR/tools/simulator/watch_sim" \
    --host 127.0.0.1 \
    --port "$port" \
    --count 30 \
    --interval-ms 5 \
    --scenario normal \
    --reconnect-every 10

kill -INT "$server_pid" 2>/dev/null || true
wait "$server_pid" 2>/dev/null || true

echo "--- reconnect ---"
grep -E "WELCOME|connected|done|closing" "$out_file" || true
echo
