#!/usr/bin/env python3
"""End-to-end CLI + SQLite integration test.

Starts the real server, runs the simulator, sends CLI commands over stdin, and
checks both the server responses and the SQLite state.
"""

import argparse
import os
import socket
import sqlite3
import subprocess
import sys
import time


def reserve_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def wait_for_port(port: int, timeout: float = 5.0) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return True
        except OSError:
            time.sleep(0.05)
    return False


def wait_for_command_state(db_path: str, expected: str, timeout: float = 4.0):
    deadline = time.time() + timeout
    last_error = None
    last_state = None
    while time.time() < deadline:
        try:
            with sqlite3.connect(db_path, timeout=1.0) as connection:
                row = connection.execute(
                    "SELECT state FROM commands ORDER BY id DESC LIMIT 1"
                ).fetchone()
                if row is not None:
                    last_state = row[0]
                    if last_state == expected:
                        return last_state
        except sqlite3.OperationalError as error:
            last_error = error
        time.sleep(0.1)
    if last_error is not None:
        print(f"sqlite query error: {last_error}", file=sys.stderr)
    return last_state


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True)
    parser.add_argument("--sim", required=True)
    parser.add_argument("--workdir", required=True)
    args = parser.parse_args()

    os.makedirs(args.workdir, exist_ok=True)
    db_path = os.path.join(args.workdir, "integration.db")
    log_path = os.path.join(args.workdir, "integration.log")
    for path in (db_path, log_path, db_path + "-wal", db_path + "-shm"):
        try:
            os.remove(path)
        except FileNotFoundError:
            pass

    port = reserve_port()
    server = None
    simulator = None
    try:
        server = subprocess.Popen(
            [
                args.server,
                "--port",
                str(port),
                "--db",
                db_path,
                "--log",
                log_path,
                "--log-level",
                "info",
                "--heartbeat-timeout",
                "30",
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
        )

        if not wait_for_port(port):
            print("server did not start", file=sys.stderr)
            return 1

        assert server.stdin is not None
        server.stdin.write("mode watch001 CARE\n")
        server.stdin.flush()
        time.sleep(0.3)

        simulator = subprocess.Popen(
            [
                args.sim,
                "--host",
                "127.0.0.1",
                "--port",
                str(port),
                "--device",
                "watch001",
                "--count",
                "1000",
                "--interval-ms",
                "5",
            ],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )

        state = wait_for_command_state(db_path, "acked")
        if state != "acked":
            print(f"expected queued command state acked, got {state}", file=sys.stderr)
            return 1

        time.sleep(0.2)
        server.stdin.write("mode watch001 BOOST\n")
        server.stdin.flush()

        state = wait_for_command_state(db_path, "acked")
        if state != "acked":
            print(f"expected online command state acked, got {state}", file=sys.stderr)
            return 1

        server.stdin.write("stats\n")
        server.stdin.flush()
        time.sleep(0.2)
        server.stdin.write("quit\n")
        server.stdin.flush()

        server.wait(timeout=10)
        server_output = server.stdout.read() if server.stdout is not None else ""
    finally:
        if simulator is not None and simulator.poll() is None:
            simulator.terminate()
        if simulator is not None:
            try:
                simulator_output, _ = simulator.communicate(timeout=5)
            except subprocess.TimeoutExpired:
                simulator.kill()
                simulator_output, _ = simulator.communicate()
        else:
            simulator_output = ""
        if server is not None and server.poll() is None:
            server.kill()
            server.wait(timeout=5)

    print("--- server output ---")
    print(server_output)
    print("--- simulator output ---")
    print(simulator_output)

    if server.returncode != 0:
        print(f"server exited with {server.returncode}", file=sys.stderr)
        return 1
    if "queued manual mode CARE" not in server_output:
        print("missing queued offline command confirmation", file=sys.stderr)
        return 1
    if "sent manual mode BOOST" not in server_output:
        print("missing online command confirmation", file=sys.stderr)
        return 1
    if "db_reports=" not in server_output:
        print("missing stats output", file=sys.stderr)
        return 1
    if "CMD id=" not in simulator_output:
        print("simulator did not receive CMD", file=sys.stderr)
        return 1
    if "mode=CARE" not in simulator_output or "mode=BOOST" not in simulator_output:
        print("simulator did not receive both modes", file=sys.stderr)
        return 1

    with sqlite3.connect(db_path) as connection:
        report_count = connection.execute("SELECT COUNT(*) FROM reports").fetchone()[0]
        command_state = connection.execute(
            "SELECT state FROM commands ORDER BY id DESC LIMIT 1"
        ).fetchone()[0]
    print(f"reports={report_count} command_state={command_state}")
    if report_count <= 0:
        print("no reports persisted", file=sys.stderr)
        return 1
    if command_state != "acked":
        print(f"command was not acknowledged, state={command_state}", file=sys.stderr)
        return 1

    print("integration test passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
