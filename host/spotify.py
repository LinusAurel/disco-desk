"""What Spotify plays on this Mac, for the deck's music page.

The helper app reads and steers Spotify over AppleScript (it holds the Automation permission);
this module polls it on a worker thread, fetches the cover and turns it into RGB565 pixels.
Needs only the standard library and macOS `sips`.
"""

import struct
import subprocess
import tempfile
import threading
import time
import urllib.request
import zlib
from pathlib import Path

POLL_SECONDS = 1.5
COVER_SIZE = 200  # pixels per side on the deck
ART_BASE = 0xC0300000  # two cover slots in SDRAM above the mailbox
ART_SLOT_BYTES = 0x20000
COMMANDS = {"toggle", "next", "prev", "play", "show"}
STATES = {"playing": "PLAY", "paused": "PAUSE", "stopped": "STOP", "closed": "OFF", "missing": "OFF"}


def bmp_to_rgb565(data):
    """Pixels of an uncompressed 24- or 32-bit BMP as little-endian RGB565, top row first."""
    if data[:2] != b"BM":
        raise ValueError("not a BMP")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp, compression = struct.unpack_from("<HI", data, 28)
    if bpp not in (24, 32) or compression not in (0, 3):
        raise ValueError(f"BMP {bpp} bit, compression {compression}")
    step = bpp // 8
    stride = (width * step + 3) & ~3
    rows = range(abs(height)) if height < 0 else range(height - 1, -1, -1)
    out = bytearray()
    for y in rows:
        row = data[offset + y * stride : offset + y * stride + width * step]
        for x in range(0, width * step, step):
            b, g, r = row[x], row[x + 1], row[x + 2]
            out += struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
    return abs(width), abs(height), bytes(out)


def cover_pixels(url, size=COVER_SIZE):
    """Download a Spotify cover and scale it to size x size RGB565."""
    # the 300 px variant is enough and a quarter of the 640 px download
    url = url.replace("ab67616d0000b273", "ab67616d00001e02")
    if not url.startswith("https://i.scdn.co/image/"):
        raise ValueError("unexpected cover URL")
    with urllib.request.urlopen(url, timeout=5) as response:
        jpeg = response.read(2_000_000)
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = Path(tmp, "cover.jpg"), Path(tmp, "cover.bmp")
        src.write_bytes(jpeg)
        subprocess.run(
            ["sips", "-z", str(size), str(size), "-s", "format", "bmp", str(src), "--out", str(dst)],
            check=True,
            capture_output=True,
            timeout=10,
        )
        return bmp_to_rgb565(dst.read_bytes())


def clip(text, limit):
    """At most limit UTF-8 bytes, no separators, cut on a character boundary."""
    data = " ".join(str(text).replace("|", "/").split()).encode()[:limit]
    return data.decode(errors="ignore")


class Music:
    """Latest Spotify state; poll() runs on its own thread, the deck loop reads lines()."""

    def __init__(self, ask, cover=cover_pixels, clock=time.monotonic):
        self.ask = ask
        self.cover = cover
        self.clock = clock
        self.lock = threading.Lock()
        self.now = {"state": "closed"}
        self.at = clock()
        self.art = None  # (id, w, h, pixels) waiting to be written to the deck
        self.art_id = 0
        self.art_url = ""
        self.sent = ("", "")
        self.sent_at = 0.0
        self.error = ""
        self.wake = threading.Event()  # set by Spotify's change notification

    def start(self):
        threading.Thread(target=self.loop, daemon=True).start()

    def loop(self):
        while True:
            self.poll()
            self.wake.wait(POLL_SECONDS)
            self.wake.clear()

    def poll(self):
        result = self.ask({"kind": "media", "target": "now"}, timeout=3)
        media = result.get("media") or {}
        with self.lock:
            self.error = "" if result.get("ok") else result.get("title", "")
            if not result.get("ok"):
                return
            self.now = media
            self.at = self.clock()
        url = media.get("artwork", "")
        if url and url != self.art_url:
            self.art_url = url
            # a new id at once: the deck drops the old cover with the old title, not after the download
            with self.lock:
                self.art_id = self.art_id % 9999 + 1
                art_id = self.art_id
            try:
                w, h, pixels = self.cover(url)
            except Exception as error:  # noqa: BLE001 - a missing cover is no reason to stop
                self.error = f"Cover: {error}"
                return
            with self.lock:
                if art_id == self.art_id:
                    self.art = (art_id, w, h, pixels)

    def command(self, name):
        if name in COMMANDS:
            threading.Thread(
                target=lambda: (self.ask({"kind": "media", "target": name}, timeout=5), self.poll()),
                daemon=True,
            ).start()

    def position_ms(self):
        """Position now, counted on from the last poll while playing."""
        with self.lock:
            pos = int(self.now.get("position") or 0)
            if self.now.get("state") == "playing":
                pos += int((self.clock() - self.at) * 1000)
            return min(pos, int(self.now.get("duration") or pos))

    def lines(self, force=False):
        """The M and MT lines when they changed, or every 10 s so the deck's clock stays in step."""
        with self.lock:
            n = dict(self.now)
        state = STATES.get(n.get("state"), "OFF")
        playing = state in {"PLAY", "PAUSE"}
        head = f"M|{state}|{int(n.get('duration') or 0) if playing else 0}|{self.art_id if playing else 0}"
        text = "|".join(
            [
                "MT",
                clip(n.get("title", ""), 44) if playing else "",
                clip(n.get("artist", ""), 34) if playing else "",
                clip(n.get("album", ""), 34) if playing else "",
            ]
        )
        due = force or (head, text) != self.sent or self.clock() - self.sent_at > 10
        if not due:
            return []
        self.sent, self.sent_at = (head, text), self.clock()
        return [text, f"{head}|{self.position_ms() if playing else 0}"]

    def take_art(self):
        with self.lock:
            art, self.art = self.art, None
            return art


def art_checksum(pixels):
    return zlib.crc32(pixels) & 0xFFFFFFFF


def watch_changes(wake):
    """Set wake whenever Spotify changes track or state. Blocks; must run on the main thread, which is the
    only one Cocoa delivers distributed notifications to. Returns at once without pyobjc."""
    try:
        from Foundation import NSDate, NSDistributedNotificationCenter, NSObject, NSRunLoop
    except ImportError:
        return

    class SpotifyObserver(NSObject):
        def changed_(self, _note):
            wake.set()

    observer = SpotifyObserver.new()
    NSDistributedNotificationCenter.defaultCenter().addObserver_selector_name_object_(
        observer, "changed:", "com.spotify.client.PlaybackStateChanged", None
    )
    while True:
        NSRunLoop.currentRunLoop().runUntilDate_(NSDate.dateWithTimeIntervalSinceNow_(60))
