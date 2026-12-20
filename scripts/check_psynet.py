"""Probe a PsyNet 2 directory and STUN listener without creating a lobby."""
import argparse
import secrets
import re
import socket
import struct


def exchange(host, port, payload):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(3)
        sock.connect((host, port))
        sock.send(payload)
        reply = sock.recv(2048)
        prefix = b"PSYRELAY1|LIST_CHALLENGE|"
        if payload == b"PSYRELAY1|LIST2" and reply.startswith(prefix):
            token = reply[len(prefix):]
            if not re.fullmatch(rb"[0-9]{1,20}-[0-9]{1,20}", token):
                raise SystemExit("Invalid directory challenge")
            sock.send(payload + b"|" + token)
            reply = sock.recv(2048)
        return reply


def check(host, port):
    if not exchange(host, port, b"PSYRELAY1|PING").startswith(b"PSYRELAY1|PONG|"):
        raise SystemExit("No PsyNet PONG")
    if not exchange(host, port, b"PSYRELAY1|LIST2").startswith(
        (b"PSYRELAY1|LIST_END|", b"PSYRELAY1|LOBBY|")
    ):
        raise SystemExit("The server needs PsyNet 2")
    print("PsyNet 2 directory reachable")
    request = struct.pack("!HHI", 1, 0, 0x2112A442) + secrets.token_bytes(12)
    reply = exchange(host, 3478, request)
    if reply[:2] != b"\x01\x01" or reply[4:20] != request[4:] or len(reply) <= 20:
        raise SystemExit("No matching STUN binding response")
    print("STUN reachable")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("--port", type=int, default=27779)
    args = parser.parse_args()
    check(args.host, args.port)
