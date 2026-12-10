#!/usr/bin/env python3
"""Talk to the running host service from a shell, for tests and debugging.

  deckctl.py '{"cmd":"send","line":"PING"}'     any host.sock command, prints the reply
  deckctl.py '{"cmd":"show","page":3}'          switch the deck to a page
  deckctl.py frame out.png                      read the live frame over the probe

Needs only the standard library.
"""

import json
import socket
import struct
import sys
import zlib
from pathlib import Path

SOCK = Path.home() / "Library/Application Support/DiscoDesk/host.sock"
W, H = 480, 272


def ask(cmd, timeout=30):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(timeout)
        s.connect(str(SOCK))
        s.sendall(json.dumps(cmd).encode() + b"\n")
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            data += chunk
    return json.loads(data)


def png(path, rgb):
    # the panel is mounted upside down: rotate 180 degrees to match what you see
    rows = [rgb[y * W * 3 : (y + 1) * W * 3] for y in range(H)][::-1]
    raw = b"".join(
        b"\0" + b"".join(r[x * 3 : x * 3 + 3] for x in range(W - 1, -1, -1))
        for r in rows
    )

    def chunk(tag, body):
        return (
            struct.pack(">I", len(body))
            + tag
            + body
            + struct.pack(">I", zlib.crc32(tag + body))
        )

    head = struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)
    Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", head)
        + chunk(b"IDAT", zlib.compress(raw, 6))
        + chunk(b"IEND", b"")
    )


def main(argv):
    if len(argv) == 3 and argv[1] == "frame":
        reply = ask({"cmd": "frame"}, timeout=60)
        if not reply.get("frame"):
            sys.exit(f"no frame: {reply}")
        png(argv[2], bytes.fromhex(reply["frame"]))
        print(argv[2])
    elif len(argv) == 2:
        print(ask(json.loads(argv[1])))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
