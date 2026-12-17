#!/usr/bin/env python3
"""Tiny protocol probe for Ashen Depths.

No game client and no raylib required:
    python tools/probe_server.py 127.0.0.1 7777
It performs a Hello/Welcome handshake, waits for a Snapshot and prints a short
summary. Useful when checking a VPS firewall or a TCP tunnel.
"""
from __future__ import annotations

import argparse
import socket
import struct
import sys
import time

MSG_HELLO = 1
MSG_WELCOME = 2
MSG_REJECT = 3
MSG_INPUT = 4
MSG_SNAPSHOT = 5
MSG_PING = 6
MSG_PONG = 7


def frame(payload: bytes) -> bytes:
    return struct.pack("<I", len(payload)) + payload


def recv_exact(sock: socket.socket, size: int) -> bytes | None:
    data = bytearray()
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            return None
        data.extend(chunk)
    return bytes(data)


def recv_frame(sock: socket.socket) -> bytes | None:
    header = recv_exact(sock, 4)
    if header is None:
        return None
    (size,) = struct.unpack("<I", header)
    if size == 0 or size > 256 * 1024:
        raise ValueError(f"bad frame size {size}")
    return recv_exact(sock, size)


def main() -> int:
    parser = argparse.ArgumentParser(description="Probe an Ashen Depths server")
    parser.add_argument("host", nargs="?", default="127.0.0.1")
    parser.add_argument("port", nargs="?", type=int, default=7777)
    parser.add_argument("--name", default="PROBE")
    parser.add_argument("--timeout", type=float, default=5.0)
    args = parser.parse_args()

    name = args.name.encode("ascii", "replace")[:20]
    hello = struct.pack("<HHH", MSG_HELLO, 1, len(name)) + name
    try:
        sock = socket.create_connection((args.host, args.port), timeout=args.timeout)
    except OSError as exc:
        print(f"[probe] connect failed: {exc}", file=sys.stderr)
        return 1

    print(f"[probe] connected to {args.host}:{args.port}, sending Hello({name!r})")
    sock.sendall(frame(hello))
    deadline = time.time() + args.timeout
    welcome = None
    while time.time() < deadline:
        packet = recv_frame(sock)
        if packet is None:
            print("[probe] server closed the connection", file=sys.stderr)
            return 1
        msg_type = struct.unpack_from("<H", packet)[0]
        if msg_type == MSG_REJECT:
            code = packet[2]
            length = struct.unpack_from("<H", packet, 3)[0]
            reason = packet[5 : 5 + length].decode("utf-8", "replace")
            print(f"[probe] rejected code={code}: {reason}", file=sys.stderr)
            return 2
        if msg_type == MSG_WELCOME:
            version, player_id, seed, floor, max_players, spawn_x, spawn_z = struct.unpack_from(
                "<HIIHBff", packet, 2
            )
            welcome = (player_id, seed, floor, max_players, spawn_x, spawn_z)
            print(
                f"[probe] Welcome: protocol={version} player={player_id} seed={seed} "
                f"floor={floor} maxPlayers={max_players} spawn=({spawn_x:.1f},{spawn_z:.1f})"
            )
            break

    if welcome is None:
        print("[probe] no Welcome within timeout", file=sys.stderr)
        return 1

    input_packet = struct.pack("<HIfffI", MSG_INPUT, 1, 0.0, 0.0, 0.0, 0)
    sock.sendall(frame(input_packet))
    client_time = int(time.monotonic() * 1000) & 0xFFFFFFFF
    sock.sendall(frame(struct.pack("<HI", MSG_PING, client_time)))

    deadline = time.time() + args.timeout
    while time.time() < deadline:
        packet = recv_frame(sock)
        if packet is None:
            break
        msg_type = struct.unpack_from("<H", packet)[0]
        if msg_type == MSG_SNAPSHOT:
            tick, seed, server_time = struct.unpack_from("<III", packet, 2)
            floor = struct.unpack_from("<H", packet, 14)[0]
            cleared = packet[16]
            counts = struct.unpack_from("<HHHH", packet, 17)
            print(
                f"[probe] Snapshot: tick={tick} seed={seed} serverTime={server_time}ms "
                f"floor={floor} cleared={cleared} players={counts[0]} "
                f"monsters={counts[1]} pickups={counts[2]} events={counts[3]} "
                f"bytes={len(packet)}"
            )
            sock.close()
            return 0
        if msg_type == MSG_PONG:
            client_time, server_time = struct.unpack_from("<II", packet, 2)
            print(f"[probe] Pong: client={client_time} server={server_time}")

    print("[probe] no Snapshot within timeout", file=sys.stderr)
    sock.close()
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
