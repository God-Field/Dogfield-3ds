#!/usr/bin/env python3
"""Reads the key for the start logo (see build_logo.py) from the HOME Menu of a console with Luma3DS.

On the console: L + Down + Select > Debugger options > Enable debugger, then Process list > menu > A, which shows a port.
Usage: read_logo_key.py <address of the console> [port]
"""
import socket
import sys

import build_logo

USUAL_PLACE, START, END, STEP = 0x306465, 0x100000, 0x360000, 0x100


class Debugger:
    def __init__(self, address, port):
        self.socket = socket.create_connection((address, port), 10)
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.waiting = b""

    def ask(self, text):
        self.socket.sendall(f"+${text}#{sum(text.encode()) & 255:02x}".encode())
        while True:
            start = self.waiting.find(b"$")
            end = self.waiting.find(b"#", start)
            if 0 <= start < end and len(self.waiting) >= end + 3:
                answer, self.waiting = self.waiting[start + 1:end], self.waiting[end + 3:]
                return answer.decode()
            data = self.socket.recv(4096)
            if not data:
                raise SystemExit("The console closed the connection")
            self.waiting += data

    def read(self, place, size):
        answer = self.ask(f"m{place:x},{size:x}")
        return b"" if len(answer) % 2 or answer.startswith("E") else bytes.fromhex(answer)


def find(debugger):
    key = debugger.read(USUAL_PLACE, 32)
    if build_logo.is_right(key):
        return key
    before = b""
    for place in range(END, START, -STEP): # it is among the data at the end
        data = debugger.read(place - STEP, STEP) + before[:31]
        for i in range(max(0, len(data) - 31)):
            if build_logo.is_right(data[i:i + 32]):
                return data[i:i + 32]
        before = data
    raise SystemExit("The key was not found")


if __name__ == "__main__":
    old = build_logo.unpack(build_logo.BASE.read_bytes())
    build_logo.unpack = lambda _: old
    debugger = Debugger(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 4000)
    try:
        key = find(debugger)
    finally:
        debugger.ask("D") # lets the HOME Menu go on
    build_logo.KEY.write_bytes(key)
    build_logo.KEY.chmod(0o600)
    print("The key is right and in", build_logo.KEY)
