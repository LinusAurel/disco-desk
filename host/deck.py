"""Local macOS companion for the Disco Desk USB touch display."""

import argparse
from contextlib import contextmanager
import ctypes
from functools import lru_cache
import datetime as dt
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import sys
import time
import unicodedata
import uuid

from pyocd.core.exceptions import Error as ProbeError
from probe_link import ProbeLink
import serial
from serial.tools import list_ports

HOME = Path.home()
CONFIG = HOME / "Library/Application Support/DiscoDesk"
CLAUDE_APP = "com.anthropic.claudefordesktop"
MUSE_APP = "com.meta.endo"
CODEX_APP = "com.openai.codex"
PRIORITY = {"WAIT": 3, "WORK": 2, "DONE": 1, "IDLE": 0}
TERM_SCRIPT = """
on run argv
    tell application "Terminal"
        repeat with w in windows
            repeat with t in tabs of w
                if tty of t is (item 1 of argv) then
                    set selected tab of w to t
                    set index of w to 1
                    activate
                    return
                end if
            end repeat
        end repeat
    end tell
end run
"""


@contextmanager
def db(path):
    # sqlite3's own context manager only commits; it never closes the handle.
    conn = sqlite3.connect(path.as_uri() + "?mode=ro", uri=True, timeout=0.25)
    try:
        yield conn
    finally:
        conn.close()


def ascii_field(value, limit):
    value = unicodedata.normalize("NFKD", str(value)).encode("ascii", "ignore").decode()
    return re.sub(r"[^ -~]|[|]", " ", value).strip()[:limit] or "-"


def age(when):
    seconds = max(0, int(time.time() - when))
    if seconds < 3600:
        return f"{seconds // 60} min"
    return f"{seconds // 3600} h"


def card(name, state, detail, action):
    return (name, state, ascii_field(detail, 25), action)


@lru_cache(maxsize=24)
def event_state(path, modified_ns):
    """Only inspect the tail. Neither chat text nor tool output goes to the board."""
    with open(path, "rb") as stream:
        end = stream.seek(0, os.SEEK_END)
        stream.seek(max(0, end - 180000))
        rows = stream.readlines()
    for raw in reversed(rows):
        try:
            event = json.loads(raw)
        except (ValueError, UnicodeError):
            continue
        p = event.get("payload", {})
        kind = p.get("type")
        state = None
        if event.get("type") == "event_msg":
            if kind in {"task_complete", "turn_aborted"}:
                state = "DONE"
            elif kind in {"task_started", "user_message"}:
                state = "WORK"
            elif kind in {
                "request_user_input",
                "exec_approval_request",
                "apply_patch_approval_request",
            }:
                state = "WAIT"
        if event.get("type") == "response_item":
            if kind in {"function_call", "custom_tool_call"}:
                state = (
                    "WAIT"
                    if p.get("name", "").endswith("request_user_input")
                    else "WORK"
                )
            elif kind in {
                "reasoning",
                "function_call_output",
                "custom_tool_call_output",
            }:
                state = "WORK"
            elif (
                kind == "message"
                and p.get("role") == "assistant"
                and p.get("phase") == "final_answer"
            ):
                state = "DONE"
        if state:
            return state, dt.datetime.fromisoformat(
                event["timestamp"].replace("Z", "+00:00")
            ).timestamp()
    return "IDLE", Path(path).stat().st_mtime


def codex_sessions():
    choices = []
    with db(HOME / ".codex/state_5.sqlite") as conn:
        rows = conn.execute("""SELECT id, rollout_path, coalesce(nullif(name,''),title)
            FROM threads WHERE archived=0 AND originator='Codex Desktop' AND thread_source='user'
            ORDER BY updated_at DESC LIMIT 8""")
        for thread, path, title in rows:
            try:
                state, stamp = event_state(path, os.stat(path).st_mtime_ns)
                uuid.UUID(thread)
            except (OSError, ValueError):
                continue
            if state == "WORK" and time.time() - stamp > 3600:
                state = "IDLE"
            choices.append((PRIORITY[state], stamp, thread, state, title or "Chat"))
    return sorted(choices, reverse=True)


def codex():
    choices = codex_sessions()
    if not choices:
        return card("Codex", "IDLE", "App oeffnen", ["app", CODEX_APP])
    _, stamp, thread, state, title = choices[0]
    return card(
        "Codex", state, age(stamp) + " / " + title, ["url", "codex://threads/" + thread]
    )


def claude_sessions():
    choices = []
    for path in (HOME / ".claude/sessions").glob("*.json"):
        try:
            d = json.loads(path.read_bytes())
            pid = int(d["pid"])
            os.kill(pid, 0)
            stamp = d.get("statusUpdatedAt", d["updatedAt"]) / 1000
            status = d.get("status", "")
            state = {
                "busy": "WORK",
                "waiting": "WAIT",
                "waiting_for_input": "WAIT",
                "needs_input": "WAIT",
                "requires_action": "WAIT",
                "idle": "IDLE",
            }.get(status, "IDLE")
            choices.append(
                (PRIORITY[state], stamp, pid, state, Path(d.get("cwd", "")).name)
            )
        except (OSError, ValueError, KeyError, TypeError):
            continue
    return sorted(choices, reverse=True)


def claude():
    choices = claude_sessions()
    if not choices:
        return card("Claude Code", "IDLE", "App oeffnen", ["app", CLAUDE_APP])
    _, stamp, pid, state, title = max(choices)
    return card("Claude Code", state, age(stamp) + " / " + title, ["claude", pid])


def muse():
    default = card("Muse", "IDLE", "App oeffnen", ["app", MUSE_APP])
    # Metadata only. Notification bodies and unrelated apps are never read.
    path = HOME / "Library/Group Containers/group.com.apple.usernoted/db2/db"
    with db(path) as conn:
        row = conn.execute(
            """SELECT max(delivered_date) FROM record JOIN app USING(app_id)
            WHERE identifier=?""",
            (MUSE_APP,),
        ).fetchone()
    if row and row[0]:
        stamp = row[0] + 978307200
        if 0 <= time.time() - stamp < 86400:
            return card("Muse", "WAIT", "Mitteilung / " + age(stamp), ["app", MUSE_APP])
    return default


def shortcut():
    default = card(
        "Bambu Studio",
        "ACTION",
        "Drucker anzeigen",
        ["app", "com.bambulab.bambu-studio"],
    )
    try:
        cfg = json.loads((CONFIG / "action.json").read_text())
        target = cfg["shortcut"]
        if isinstance(target, str) and target.strip():
            return card(
                cfg.get("label", "Kurzbefehl"),
                "ACTION",
                "Kurzbefehl starten",
                ["shortcut", target],
            )
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return default


def snapshot():
    cards = []
    for reader, name, app in (
        (codex, "Codex", CODEX_APP),
        (claude, "Claude Code", CLAUDE_APP),
        (muse, "Muse", MUSE_APP),
    ):
        try:
            cards.append(reader())
        except (sqlite3.Error, OSError, ValueError):
            cards.append(card(name, "IDLE", "Status unbekannt", ["app", app]))
    cards.append(shortcut())
    return cards


def activate(target):
    kind, value = target
    if kind == "claude":
        info = subprocess.run(
            ["/bin/ps", "-o", "tty=", "-p", str(value)], capture_output=True, text=True
        )
        tty = info.stdout.strip()
        if re.fullmatch(r"ttys[0-9]+", tty):
            subprocess.Popen(["/usr/bin/osascript", "-e", TERM_SCRIPT, "/dev/" + tty])
            return
        kind, value = "app", CLAUDE_APP
    commands = {
        "url": ["/usr/bin/open"],
        "app": ["/usr/bin/open", "-b"],
        "shortcut": ["/usr/bin/shortcuts", "run"],
    }
    subprocess.Popen(
        [*commands[kind], value], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )


def settings():
    try:
        data = json.loads((CONFIG / "deck.json").read_text())
        if not isinstance(data, dict):
            data = {}
    except (OSError, ValueError):
        data = {}
    return data


def write_status(page, bank, revision):
    status = {"updated": time.time(), "page": page, "bank": bank, "revision": revision}
    temp = CONFIG / "status.tmp"
    temp.write_text(json.dumps(status))
    temp.replace(CONFIG / "status.json")


def bank_cards(bank):
    if bank == 0:
        return snapshot()
    if bank == 1:
        try:
            sessions = codex_sessions()[:4]
        except (sqlite3.Error, OSError, ValueError):
            sessions = []
        cards = [
            card(
                title,
                state,
                "Codex / " + age(stamp),
                ["url", "codex://threads/" + thread],
            )
            for _, stamp, thread, state, title in sessions
        ]
        return cards + [card("Freier Platz", "EMPTY", "Kein weiterer Chat", None)] * (
            4 - len(cards)
        )
    if bank == 2:
        sessions = claude_sessions()[:4]
        cards = [
            card(
                title or "Claude Code", state, "Claude / " + age(stamp), ["claude", pid]
            )
            for _, stamp, pid, state, title in sessions
        ]
        return cards + [
            card("Freier Platz", "EMPTY", "Keine weitere Sitzung", None)
        ] * (4 - len(cards))
    actions = [
        ("Finder", "com.apple.finder"),
        ("Terminal", "com.apple.Terminal"),
        ("Kurzbefehle", "com.apple.shortcuts"),
        ("Bambu Studio", "com.bambulab.bambu-studio"),
    ]
    cards = [
        card(name, "ACTION", "App oeffnen", ["app", bundle]) for name, bundle in actions
    ]
    try:
        custom = settings().get("actions")
        if custom is None:
            custom = json.loads((CONFIG / "actions.json").read_text())
        if isinstance(custom, list):
            for i, action in enumerate(custom[:4]):
                if (
                    isinstance(action, dict)
                    and isinstance(action.get("shortcut"), str)
                    and action["shortcut"].strip()
                ):
                    cards[i] = card(
                        action.get("label") or action["shortcut"],
                        "ACTION",
                        "Kurzbefehl starten",
                        ["shortcut", action["shortcut"]],
                    )
                elif isinstance(action, dict) and action.get("label"):
                    cards[i] = card(
                        action["label"], "ACTION", "App oeffnen", cards[i][3]
                    )
    except (OSError, ValueError):
        pass
    return cards


class CpuSampler:
    """CPU utilization from the interval between consecutive Mach tick samples."""

    def __init__(self):
        self.lib = ctypes.CDLL("/usr/lib/libSystem.B.dylib")
        self.host = self.lib.mach_host_self()
        self.previous = None

    def read(self):
        ticks = (ctypes.c_uint32 * 4)()
        count = ctypes.c_uint32(4)
        if self.lib.host_statistics(self.host, 3, ticks, ctypes.byref(count)) != 0:
            return -1
        current = list(ticks)
        prev, self.previous = self.previous, current
        if prev is None:
            return -1
        delta = [(a - b) & 0xFFFFFFFF for a, b in zip(current, prev)]
        total = sum(delta)
        return round(100 * (total - delta[2]) / total) if total else -1


def run(port, once=False, probe=None):
    transport = (
        ProbeLink(probe)
        if probe
        else serial.Serial(port, 115200, timeout=0.12, write_timeout=1, exclusive=True)
    )
    with transport as link:
        link.reset_input_buffer()
        link.write(b"PING\n")
        hello = b""
        for _ in range(20):
            hello = link.readline()
            if hello.startswith((b"DECK 1 LCD=", b"DECK 2 LCD=")):
                break
        else:
            raise OSError("Disco Desk antwortet nicht")
        v2 = hello.startswith(b"DECK 2")
        match = re.search(rb"BANK=([0-3])", hello)
        bank = int(match[1]) if match else 0
        page = 0
        applied = ""
        last_command = ""
        cpu = CpuSampler()
        targets = {}
        previous = []
        next_update = 0
        last_tap = 0
        seq = 0
        acked = set()
        last_seen = time.monotonic()
        while True:
            if time.monotonic() - last_seen > 15:
                raise OSError("Deck-Verbindung abgelaufen")
            if time.monotonic() >= next_update:
                current = bank_cards(bank)
                for i, (name, state, detail, action) in enumerate(current):
                    if v2:
                        seq = (seq + 1) & 0xFFFFFFFF
                        targets[(i, seq)] = action
                    payload = f"CARD|{i}|{state}|{ascii_field(name, 21 if v2 else 14)}|{detail}"
                    if v2:
                        payload += f"|{bank}|{seq}"
                    link.write((payload + "\n").encode())
                if v2:
                    cfg = settings()
                    rev = cfg.get("revision", "default")
                    if not isinstance(rev, str) or not re.fullmatch(
                        r"[a-zA-Z0-9-]{1,36}", rev
                    ):
                        rev = "default"
                    minutes = cfg.get("focusMinutes", 25)
                    seconds = cfg.get("saverSeconds", 120)
                    if minutes not in (15, 25, 45, 50):
                        minutes = 25
                    if seconds not in (0, 30, 60, 120, 300):
                        seconds = 120
                    scene = cfg.get("scene", 0)
                    if scene not in (0, 1, 2):
                        scene = 0
                    link.write(f"CONFIG|{minutes}|{seconds}|{rev}|{scene}\n".encode())
                    try:
                        cmd = json.loads((CONFIG / "display-request.json").read_text())
                        if (
                            isinstance(cmd, dict)
                            and cmd.get("page") in (0, 1, 2, 3)
                            and cmd["id"] != last_command
                            and 0 <= time.time() - cmd["time"] < 8
                        ):
                            link.write(f"SHOW|{cmd['page']}\n".encode())
                            last_command = cmd["id"]
                    except (OSError, KeyError, ValueError, TypeError):
                        pass
                    link.write(b"PING\n")
                    link.write(f"SYS|{dt.datetime.now():%H:%M}|{cpu.read()}\n".encode())
                    targets = dict(list(targets.items())[-24:])
                previous = current
                next_update = time.monotonic() + 3
            message = link.readline().strip()
            if message.startswith((b"ACK ", b"DECK 2 ", b"CONFIG ")):
                last_seen = time.monotonic()
            if v2 and message.startswith(b"CONFIG "):
                applied = message.split()[1].decode()
                continue
            if v2 and message.startswith(b"DECK 2 "):
                match = re.search(rb"PAGE=([0-3]).*BANK=([0-3])", message)
                if match:
                    page = int(match[1])
                    write_status(page, int(match[2]), applied)
                continue
            if message.startswith(b"HELLO DISCO-"):
                raise OSError("Deck neu gestartet")
            if v2 and re.fullmatch(rb"BANK [0-3]", message):
                bank = int(message[-1:])
                targets.clear()
                next_update = 0
                continue
            if re.fullmatch(rb"ACK [0-3]( [0-9]+)?", message):
                acked.add(int(message.split()[1]))
                if once and len(acked) == 4:
                    print("4/4 Kacheln vom Board bestaetigt")
                    return
            elif re.fullmatch(rb"TAP [0-3]( [0-9]+)?", message):
                fields = message.split()
                i = int(fields[1])
                target = (
                    targets.get((i, int(fields[2])))
                    if v2 and len(fields) == 3
                    else previous[i][3]
                    if not v2
                    else None
                )
                if target and time.monotonic() - last_tap > 0.35:
                    activate(target)
                    last_tap = time.monotonic()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--once", action="store_true")
    args = parser.parse_args()
    last_error = None
    while True:
        ports = [
            p
            for p in list_ports.comports()
            if p.vid == 0x0483 and "usbmodem" in p.device
        ]
        for p in ports:
            for probe in [p.serial_number, None] if p.serial_number else [None]:
                try:
                    run(p.device, args.once, probe)
                    if args.once:
                        return
                except (OSError, serial.SerialException, ProbeError) as error:
                    message = f"{type(error).__name__}: {error}"
                    if probe and last_error != message:
                        print(message, file=sys.stderr, flush=True)
                        last_error = message
                    continue
        if args.once:
            raise SystemExit("Kein erreichbarer ST-LINK-Port")
        time.sleep(2)


if __name__ == "__main__":
    main()
