"""A stand-in for the PsyNet server's room list. Run it with a port and each room's number of players:

    python tests/fake_psynet.py 27790 3 2
"""
from __future__ import annotations

import socket
import sys
import threading


def lobby(code: str, players: int, password: int = 0, version: int = 2) -> str:
    return f"PSYRELAY1|LOBBY|{code}|0.0.0.0|27777|{players}|16|coop|CAMA|Raz|{password}|Camp|{version}"


class FakePsyNet:
    def __init__(self, port: int, *lists: list[str]):
        """Each finished request gets the next list of answers. The last one repeats."""
        self.lists = list(lists)
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind(("127.0.0.1", port))
        self.udp.settimeout(0.05)
        self.address = self.udp.getsockname()
        self.stopped = threading.Event()

    def serve(self) -> None:
        while not self.stopped.is_set():
            try:
                data, sender = self.udp.recvfrom(1024)
            except (TimeoutError, ConnectionResetError):  # Windows resets when the app closed early
                continue
            game, _, token = data.partition(b"|LIST3|")[2].partition(b"|")
            if game and not token:
                self.udp.sendto(b"PSYRELAY1|LIST_CHALLENGE|12-34", sender)
            elif game and token == b"12-34":
                for line in self.lists.pop(0) if len(self.lists) > 1 else self.lists[0]:
                    self.udp.sendto(line.encode(), sender)

    def __enter__(self) -> FakePsyNet:
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()
        return self

    def __exit__(self, *_exc) -> None:
        self.stopped.set()
        self.thread.join()
        self.udp.close()


def full_list(*players: int) -> list[str]:
    return [lobby(f"CAMP-{i}", n) for i, n in enumerate(players)] + [f"PSYRELAY1|LIST_END|{len(players)}"]


if __name__ == "__main__":
    FakePsyNet(int(sys.argv[1]), full_list(*map(int, sys.argv[2:]))).serve()
