#!/usr/bin/env python3
"""Small protocol smoke test for the running server.

Usage: python3 scripts/smoke_test.py <host> <port>
"""

import socket
import sys


def crc16(text: str) -> str:
    crc = 0xFFFF
    for byte in text.encode("ascii"):
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return f"{crc:04X}"


def frame(payload: str) -> str:
    return f"{payload}|crc={crc16(payload)}\n"


def read_line(sock: socket.socket) -> str:
    data = b""
    while b"\n" not in data:
        chunk = sock.recv(1024)
        if not chunk:
            raise RuntimeError("server closed the connection")
        data += chunk
    return data.split(b"\n", 1)[0].decode("ascii")


def main() -> int:
    host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8888

    with socket.create_connection((host, port), timeout=3) as sock:
        sock.settimeout(3)

        sock.sendall(frame("GARBAGE").encode("ascii"))
        reply = read_line(sock)
        print("garbage ->", reply)
        assert reply.startswith("ERR|"), reply

        good_hello = frame("HELLO|v=1|dev=watch001|fw=1.0.0|boot=AB12CD34")
        crc_pos = good_hello.index("|crc=") + 5
        bad_hello = good_hello[:crc_pos] + ("0" if good_hello[crc_pos] != "0" else "1") + good_hello[crc_pos + 1 :]
        sock.sendall(bad_hello.encode("ascii"))
        reply = read_line(sock)
        print("bad crc ->", reply)
        assert "BAD_CRC" in reply, reply

        sock.sendall(good_hello.encode("ascii"))
        reply = read_line(sock)
        print("hello ->", reply)
        assert reply.startswith("WELCOME|"), reply

        report = frame(
            "RPT|v=1|dev=watch001|boot=AB12CD34|seq=1|ts=1760000000|"
            "bat=87|temp=264|humi=512|hr=76|steps=1234|act=42|rssi=-58|flags=2"
        )
        sock.sendall(report.encode("ascii"))
        reply = read_line(sock)
        print("report ->", reply)
        assert reply.startswith("ACK|"), reply

    print("smoke test passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
