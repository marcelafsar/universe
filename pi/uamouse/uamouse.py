#!/usr/bin/env python3
"""UAMouse daemon — TCP move server -> USB HID mouse reports.

Listens on TCP port 7331 (all interfaces). The PC app sends the same
7-byte packets as the Arduino firmware:

    [0xAA, dx_lo, dx_hi, dy_lo, dy_hi, buttons, checksum]
    dx/dy: int16 little-endian relative counts.
    buttons: bit0 = left held. checksum: sum(bytes 1..5) & 0xFF.
    Handshake: single byte 0x55 -> replies b"UAOK".

Each packet becomes boot-protocol HID reports on /dev/hidg0
(buttons, X, Y), chunked to +/-127 so the cursor lands exactly.
Runs as a systemd service (uamouse.service); needs only stdlib Python.
"""

import socket
import struct
import time

PORT = 7331
HIDG = "/dev/hidg0"


def clamp127(v):
    return max(-127, min(127, v))


def send_move(dx, dy, buttons):
    try:
        with open(HIDG, "wb", buffering=0) as h:
            while dx != 0 or dy != 0:
                cx = clamp127(dx)
                cy = clamp127(dy)
                h.write(bytes([buttons & 0x07, cx & 0xFF, cy & 0xFF]))
                dx -= cx
                dy -= cy
            if dx == 0 and dy == 0 and buttons:
                # Pure button change still needs a report to carry it.
                h.write(bytes([buttons & 0x07, 0, 0]))
    except OSError:
        time.sleep(0.05)  # gadget rebinding; drop this packet, stay alive


def handle(conn):
    buf = b""
    conn.settimeout(300.0)
    try:
        while True:
            data = conn.recv(256)
            if not data:
                return
            buf += data
            while True:
                if not buf:
                    break
                if buf[0] == 0x55 and len(buf) == 1:
                    conn.sendall(b"UAOK")
                    buf = b""
                    break
                if buf[0] == 0x55:
                    # Ping bytes never live inside packets: answer, resync.
                    conn.sendall(b"UAOK")
                    buf = buf[1:]
                    continue
                if buf[0] != 0xAA:
                    buf = buf[1:]
                    continue
                if len(buf) < 7:
                    break
                pkt = buf[:7]
                buf = buf[7:]
                if (sum(pkt[1:6]) & 0xFF) != pkt[6]:
                    continue  # corrupt: drop, never act on it
                dx, dy = struct.unpack_from("<hh", pkt, 1)
                send_move(dx, dy, pkt[5])
    except (OSError, TimeoutError):
        return


def main():
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", PORT))
    srv.listen(1)
    while True:
        conn, _ = srv.accept()
        try:
            handle(conn)
        finally:
            try:
                conn.close()
            except OSError:
                pass


if __name__ == "__main__":
    main()
