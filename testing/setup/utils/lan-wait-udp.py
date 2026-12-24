#!/usr/bin/env python3

import socket
import struct
import sys
import time

CTL = 0x80000000
SERVER_INFO_REQUEST = b"\x02QUAKE\x00\x03"
SERVER_INFO_REPLY = 0x83


def wait_for_server(address, port, map_name, timeout):
    packet = struct.pack("!I", CTL | (4 + len(SERVER_INFO_REQUEST))) + SERVER_INFO_REQUEST
    deadline = time.monotonic() + timeout

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.connect((address, port))
        while time.monotonic() < deadline:
            sock.settimeout(min(1, max(0.01, deadline - time.monotonic())))
            try:
                sock.send(packet)
                reply = sock.recv(2048)
            except OSError:
                time.sleep(0.2)
                continue

            if len(reply) < 5 or reply[4] != SERVER_INFO_REPLY:
                continue
            if struct.unpack_from("!I", reply)[0] != CTL | len(reply):
                continue
            fields = reply[5:].split(b"\x00", 3)
            if len(fields) == 4 and fields[2] == map_name.encode():
                return True
    return False


if __name__ == "__main__":
    address, port, map_name, timeout = sys.argv[1:]
    if not wait_for_server(address, int(port), map_name, int(timeout)):
        print(f"No {map_name} server responded at {address}:{port}.", file=sys.stderr)
        sys.exit(1)
