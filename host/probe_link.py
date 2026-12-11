"""Line transport over the board's ST-LINK debug probe, with no reset or flash writes."""

import time

from pyocd.core.helpers import ConnectHelper

BASE = 0xC0200000
MAGIC = 0x324B5344
CAPACITY = 1024


class ProbeLink:
    def __init__(self, serial_number):
        self.session = ConnectHelper.session_with_chosen_probe(
            unique_id=serial_number,
            blocking=False,
            return_first=True,
            target_override="cortex_m",
            options={
                "connect_mode": "attach",
                "frequency": 4_000_000,  # a cover in about 0.9 s instead of 1.4 s at the default
                "auto_unlock": False,
                "resume_on_disconnect": False,
            },
        )
        if self.session is None:
            raise OSError("ST-LINK nicht erreichbar")
        self.buffer = bytearray()

    def __enter__(self):
        try:
            self.session.open()
            self.target = self.session.target
            if self.target.read32(BASE) != MAGIC:
                raise OSError("Keine Disco-Desk-Mailbox")
            self.reset_input_buffer()
            return self
        except Exception:
            self.session.close()
            raise

    def __exit__(self, *exc):
        self.session.close()

    def reset_input_buffer(self):
        self.cursor = self.target.read32(BASE + 8)
        self.buffer.clear()

    def write(self, data):
        for line in data.splitlines():
            if not 0 < len(line) < 120:
                raise ValueError("Invalid packet size")
            deadline = time.monotonic() + 1
            while self.target.read32(BASE + 4):
                if time.monotonic() > deadline:
                    raise OSError("Deck antwortet nicht")
                time.sleep(0.005)
            if self.target.read32(BASE) != MAGIC:
                raise OSError("Deck neu gestartet")
            self.target.write_memory_block8(BASE + 12, list(line))
            self.target.flush()
            self.target.write32(BASE + 4, len(line))
            self.target.flush()

    def readline(self, wait=0.12):
        deadline = time.monotonic() + wait
        while b"\n" not in self.buffer:
            head = self.target.read32(BASE + 8)
            pending = (head - self.cursor) & 0xFFFFFFFF
            if pending > CAPACITY:
                raise OSError("Deck-Datenstrom neu verbinden")
            while pending:
                offset = self.cursor % CAPACITY
                take = min(pending, CAPACITY - offset)
                self.buffer.extend(
                    self.target.read_memory_block8(BASE + 132 + offset, take)
                )
                self.cursor = (self.cursor + take) & 0xFFFFFFFF
                pending -= take
            if time.monotonic() > deadline and b"\n" not in self.buffer:
                return b""
            if b"\n" not in self.buffer:
                time.sleep(0.015)
        end = self.buffer.index(10) + 1
        data = bytes(self.buffer[:end])
        del self.buffer[:end]
        return data
