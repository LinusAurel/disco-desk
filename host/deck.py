"""Local macOS companion for the Disco Desk touch display (protocol 3).

The board is the clock and the touch surface. This service feeds it tiles, hands taps to the
Disco Desk agent (which owns the macOS permissions and verifies the switch) and reports back.
"""

import argparse
import base64
import ctypes
import ctypes.util
import datetime as dt
import json
import math
import os
import queue
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import threading
import time
import traceback
import unicodedata
import uuid
import zlib
from contextlib import contextmanager, suppress
from functools import lru_cache
from pathlib import Path

import serial
import spotify
from probe_link import ProbeLink
from pyocd.core.exceptions import Error as ProbeError
from serial.tools import list_ports

try:
    import pyphen
except ImportError:  # optional: without it titles simply are not hyphenated
    pyphen = None

try:
    import AppKit
except ImportError:  # optional: without it the tiles show their state lamp instead of the app icon
    AppKit = None

HOME = Path.home()
CONFIG = HOME / "Library/Application Support/DiscoDesk"
AGENT_SOCK = CONFIG / "agent.sock"
HOST_SOCK = CONFIG / "host.sock"
CLAUDE_APP = "com.anthropic.claudefordesktop"
CODEX_APP = "com.openai.codex"
MUSE_APP = "com.meta.endo"
BAMBU_APP = "com.bambulab.bambu-studio"
SHORTCUTS_APP = "com.apple.shortcuts"
# the ST-LINK on the board also shows a USB drive; unplugging it mounted makes Finder warn
PROBE_DRIVE = Path("/Volumes/DIS_F746NG")
ICON_PX = 26  # firmware/src/deck.h
ICON_CHUNK = 72  # bytes per I line, firmware/src/icons.inc
PRIORITY = {"WAIT": 3, "WORK": 2, "DONE": 1, "IDLE": 0, "ENDED": -1}
DEFAULT_TILES = [
    {"kind": "recent", "source": "claude"},
    {"kind": "recent", "source": "codex"},
    {"kind": "app", "bundle": BAMBU_APP, "label": "Bambu Studio"},
    {"kind": "app", "bundle": MUSE_APP, "label": "Muse"},
]
SCENES = 10  # 0 Orbit .. 9 Regenglas; the board and the Mac app share this range
DEFAULT_SCENE = 3
TITLE_BYTES = 43  # board title buffer is 44 bytes including the terminator
SHY = "\u00ad"  # soft hyphen: the board shows "-" only where a line breaks
DND_ON = "Disco Desk Fokus an"
DND_OFF = "Disco Desk Fokus aus"
WEEKDAYS = ["Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"]
MONTHS = [
    "Januar",
    "Februar",
    "März",
    "April",
    "Mai",
    "Juni",
    "Juli",
    "August",
    "September",
    "Oktober",
    "November",
    "Dezember",
]


def log(message):
    print(time.strftime("%H:%M:%S"), message, file=sys.stderr, flush=True)


@contextmanager
def db(path):
    # sqlite3's own context manager only commits; it never closes the handle.
    conn = sqlite3.connect(path.as_uri() + "?mode=ro", uri=True, timeout=0.25)
    try:
        yield conn
    finally:
        conn.close()


def clean(value, limit):
    """UTF-8 for the board: no separators, no emoji, cut on a character boundary."""
    text = unicodedata.normalize("NFC", str(value or ""))
    keep = "ÄÖÜäöüß·…–›"
    text = "".join(
        c
        if c in keep or (" " <= c <= "~")
        else unicodedata.normalize("NFKD", c).encode("ascii", "ignore").decode()
        for c in text
    )
    text = re.sub(r"[|\x00-\x1f\x7f]", " ", text)
    text = re.sub(r"\s+", " ", text).strip()
    data = text.encode()
    if len(data) <= limit:
        return text
    cut = data[: limit - 3]
    return cut.decode(errors="ignore").rstrip() + "…"


def setting(config, key, default, low, high):
    """A number from deck.json, held to the range the board accepts."""
    try:
        value = int(config.get(key, default))
    except (TypeError, ValueError):
        value = default
    return min(max(value, low), high)


def short_title(text, limit=48):
    """First line, first sentence: Codex titles are often the whole first prompt."""
    line = (text or "").strip().splitlines()[0] if (text or "").strip() else ""
    line = re.split(r"(?<=[.!?;:])\s", line)[0].rstrip(".;:")
    if len(line) > limit:
        line = line[:limit].rsplit(" ", 1)[0] + "…"
    return line


@lru_cache(maxsize=1)
def _hyphenator():
    return pyphen.Pyphen(lang="de_DE", left=3, right=3) if pyphen else None


def hyphenate_word(word, room):
    """Soft hyphens into one long word, at most `room` bytes' worth, middle breaks first."""
    h = _hyphenator()
    if not h or room < len(SHY.encode()):
        return word
    points = sorted(h.positions(word), key=lambda p: abs(p - len(word) / 2))
    points = sorted(points[: room // len(SHY.encode())])
    out, last = [], 0
    for p in points:
        out.append(word[last:p])
        last = p
    out.append(word[last:])
    return SHY.join(out)


def board_title(text, limit=TITLE_BYTES):
    """Title for the board: cut first, then add soft hyphens only into the spare bytes."""
    text = clean(text, limit)
    room = limit - len(text.encode())
    if room < len(SHY.encode()):
        return text
    parts, last = [], 0
    for m in re.finditer(r"[A-Za-zÄÖÜäöüß]{10,}", text):
        word = hyphenate_word(m.group(), room)
        room -= len(word.encode()) - len(m.group().encode())
        parts += [text[last : m.start()], word]
        last = m.end()
    parts.append(text[last:])
    return "".join(parts)


def title_state(title, state):
    """Session titles carry a status emoji by convention; it outranks an idle process."""
    mark = (title or "").strip()[:1]
    if state in {"IDLE", "DONE"} and mark == "\U0001f64b":  # raising hand: needs me
        return "WAIT"
    if state == "IDLE" and mark == "\u2705":
        return "DONE"
    return state


def hue(key):
    return zlib.crc32(str(key).encode()) % 8


def write_json(path, data):
    temp = path.with_suffix(".tmp")
    temp.write_text(json.dumps(data, ensure_ascii=False, indent=1))
    temp.replace(path)


# ---- sessions --------------------------------------------------------------


@lru_cache(maxsize=48)
def codex_state(path, modified_ns):
    """Only the tail of the rollout, and only event types: no chat text leaves the Mac."""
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
        elif event.get("type") == "response_item":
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
            stamp = dt.datetime.fromisoformat(event["timestamp"]).timestamp()
            return state, stamp
    return "IDLE", Path(path).stat().st_mtime


def codex_sessions():
    out = []
    path = HOME / ".codex/state_5.sqlite"
    if not path.exists():
        return out
    with db(path) as conn:
        rows = conn.execute("""SELECT id, rollout_path, coalesce(nullif(name,''),title), cwd, created_at
            FROM threads WHERE archived=0 AND originator='Codex Desktop' AND thread_source='user'
            ORDER BY updated_at DESC LIMIT 12""").fetchall()
    for thread, rollout, title, cwd, created in rows:
        try:
            uuid.UUID(thread)
            state, stamp = codex_state(rollout, os.stat(rollout).st_mtime_ns)
        except (OSError, ValueError, TypeError):
            continue
        if state == "WORK" and time.time() - stamp > 3600:
            state = "IDLE"
        state = title_state(title, state)
        out.append(
            {
                "id": "codex:" + thread,
                "source": "codex",
                "title": short_title(title) or "Codex-Chat",
                "project": Path(cwd or "").name or "Codex",
                "state": state,
                "stamp": stamp,
                "started": float(created or 0),
                "app": CODEX_APP,
                "action": {
                    "kind": "url",
                    "target": "codex://threads/" + thread,
                    "expect": CODEX_APP,
                },
            }
        )
    return out


SEEN = CONFIG / "sessions-seen.json"


def tty_of(pid):
    with suppress(OSError):
        out = os.popen(f"ps -o tty= -p {int(pid)}").read().strip()
        if out and out not in {"??", "-"}:
            return "/dev/" + out
    return ""


def claude_sessions(seen):
    out, live = [], set()
    for path in (HOME / ".claude/sessions").glob("*.json"):
        try:
            d = json.loads(path.read_bytes())
            pid = int(d["pid"])
            os.kill(pid, 0)
        except (OSError, ValueError, KeyError, TypeError):
            continue
        if d.get("kind", "interactive") != "interactive":
            continue
        status = d.get("status", "")
        state = {
            "busy": "WORK",
            "waiting": "WAIT",
            "waiting_for_input": "WAIT",
            "needs_input": "WAIT",
            "requires_action": "WAIT",
        }.get(status, "IDLE")
        sid = d.get("sessionId", "")
        cwd = d.get("cwd") or ""
        name = d.get("name") or Path(cwd).name or "Claude Code"
        state = title_state(name, state)
        stamp = float(d.get("statusUpdatedAt") or d.get("updatedAt") or 0) / 1000
        desktop = d.get("entrypoint") == "claude-desktop"
        item = {
            "id": "claude:" + sid,
            "source": "claude",
            "title": name,
            "project": Path(cwd).name,
            "state": state,
            "stamp": stamp,
            "started": float(d.get("startedAt") or 0) / 1000,
            "app": CLAUDE_APP,
        }
        if desktop:
            host = d.get("hostSessionId") or ""
            item["action"] = (
                {"kind": "desktop", "target": host}
                if host.startswith("local_")
                else {"kind": "app", "target": CLAUDE_APP}
            )
        else:
            tty = tty_of(pid)
            item["action"] = {
                "kind": "terminal",
                "target": tty,
                "cwd": cwd,
                "session": sid,
            }
            seen[sid] = {
                "title": name,
                "cwd": cwd,
                "started": item["started"],
                "last": time.time(),
            }
        live.add(sid)
        out.append(item)
    # CLI sessions that ended recently stay visible so a tap can resume them where they were.
    for sid, info in list(seen.items()):
        if sid in live:
            continue
        if time.time() - info.get("last", 0) > 12 * 3600:
            seen.pop(sid)
            continue
        out.append(
            {
                "id": "claude:" + sid,
                "source": "claude",
                "title": info["title"],
                "project": Path(info["cwd"]).name,
                "state": "ENDED",
                "stamp": info["last"],
                "started": info["started"],
                "app": CLAUDE_APP,
                "action": {"kind": "resume", "target": sid, "cwd": info["cwd"]},
            }
        )
    return out


def distinguish(sessions):
    """Titles that share a long prefix show only what differs; the prefix moves to the meta line."""
    for s in sessions:
        s["show"], s["meta"] = s["title"], s["project"]
    for a in sessions:
        for b in sessions:
            if a is b:
                continue
            n = len(os.path.commonprefix([a["title"], b["title"]]))
            cut = a["title"].rfind(" ", 0, n + 1)
            if n >= 8 and cut > 4 and len(a["title"]) - cut > 3:
                a["show"] = a["title"][cut + 1 :]
                a["meta"] = a["title"][:cut]
    return sessions


# ---- deck configuration ----------------------------------------------------


def settings():
    try:
        data = json.loads((CONFIG / "deck.json").read_text())
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def ensure_v3():
    """Adds the v3 keys once; existing values stay exactly as the user set them."""
    data = settings()
    changed = False
    if not isinstance(data.get("tiles"), list) or len(data["tiles"]) != 4:
        tiles = [dict(t) for t in DEFAULT_TILES]
        for i, action in enumerate((data.get("actions") or [])[:4]):
            if isinstance(action, dict) and str(action.get("shortcut", "")).strip():
                tiles[i] = {
                    "kind": "shortcut",
                    "name": action["shortcut"],
                    "label": action.get("label") or action["shortcut"],
                }
        data["tiles"] = tiles
        changed = True
    for key, value in {"reduceMotion": False, "focusDnd": True, "version": 3}.items():
        if key not in data:
            data[key] = value
            changed = True
    if not data.get("revision"):
        data["revision"] = str(uuid.uuid4()).upper()
        changed = True
    if changed:
        write_json(CONFIG / "deck.json", data)
    return data


def valid_scene(value, fallback=DEFAULT_SCENE):
    with suppress(TypeError, ValueError):
        if 0 <= int(value) < SCENES:
            return int(value)
    return fallback


THEMES = ("nachtglas", "braun")
FACES = 2
DEFAULT_LOCATION = {"name": "Berlin", "lat": 52.52, "lon": 13.405}


def sun_times(day, lat, lon):
    """Local sunrise and sunset (NOAA approximation, about a minute off); None in polar day or night."""
    n = day.timetuple().tm_yday
    g = 2 * math.pi / 365 * (n - 1)
    eqt = 229.18 * (
        0.000075
        + 0.001868 * math.cos(g)
        - 0.032077 * math.sin(g)
        - 0.014615 * math.cos(2 * g)
        - 0.040849 * math.sin(2 * g)
    )
    decl = (
        0.006918
        - 0.399912 * math.cos(g)
        + 0.070257 * math.sin(g)
        - 0.006758 * math.cos(2 * g)
        + 0.000907 * math.sin(2 * g)
        - 0.002697 * math.cos(3 * g)
        + 0.00148 * math.sin(3 * g)
    )
    phi = math.radians(lat)
    cos_h = (
        math.cos(math.radians(90.833)) / (math.cos(phi) * math.cos(decl))
    ) - math.tan(phi) * math.tan(decl)
    if not -1 <= cos_h <= 1:
        return None
    h = math.degrees(math.acos(cos_h))
    midnight = dt.datetime(day.year, day.month, day.day, tzinfo=dt.UTC)
    rise = midnight + dt.timedelta(minutes=720 - 4 * (lon + h) - eqt)
    fall = midnight + dt.timedelta(minutes=720 - 4 * (lon - h) - eqt)
    return rise.astimezone().replace(tzinfo=None), fall.astimezone().replace(
        tzinfo=None
    )


def appearance(config, now=None):
    """The look the deck should show right now, from the user's settings."""
    now = now or dt.datetime.now()
    theme = config.get("theme") if config.get("theme") in THEMES else "braun"
    setting = (
        config.get("appearance")
        if config.get("appearance") in ("auto", "day", "night")
        else "auto"
    )
    loc = config.get("location") if isinstance(config.get("location"), dict) else {}
    try:
        lat, lon = float(loc["lat"]), float(loc["lon"])
        name = str(loc.get("name") or "")
    except (KeyError, TypeError, ValueError):
        lat, lon, name = (
            DEFAULT_LOCATION["lat"],
            DEFAULT_LOCATION["lon"],
            DEFAULT_LOCATION["name"],
        )
    sun = sun_times(now.date(), lat, lon)
    if setting == "auto":
        night = (
            not (sun and sun[0] <= now < sun[1]) if sun else now.month in (11, 12, 1)
        )
    else:
        night = setting == "night"
    try:
        face = int(config.get("face", 0)) % FACES
    except (TypeError, ValueError):
        face = 0
    return {
        "theme": theme,
        "setting": setting,
        "night": night,
        "face": face,
        "sunrise": f"{sun[0]:%H:%M}" if sun else None,
        "sunset": f"{sun[1]:%H:%M}" if sun else None,
        "location": name,
    }


class FocusMode:
    """Switches macOS Do Not Disturb with two Shortcuts, only while the host itself set it.

    Shortcuts runs happen on worker threads (they can take seconds); the serial loop only
    calls sync() and reads the cheap attributes."""

    def __init__(self, run=subprocess.run, clock=time.monotonic):
        self.run, self.clock = run, clock
        self.exe = shutil.which("shortcuts") or "/usr/bin/shortcuts"
        self.active = False  # true only if this host switched it on
        self.shortcuts = "unknown"  # ok | missing | unknown (not checked yet)
        self.last_error = None
        self.enabled = True
        self.checked = None
        self.checking = self.working = False
        self.retry_at = 0.0

    def report(self):
        return {
            "enabled": self.enabled,
            "shortcuts": self.shortcuts,
            "active": self.active,
            "last_error": self.last_error,
        }

    def refresh(self, every=300):
        """Re-read the shortcut list now and then, so a freshly made shortcut is noticed."""
        if self.checking or (
            self.checked is not None and self.clock() - self.checked < every
        ):
            return
        self.checking = True
        threading.Thread(target=self.list_shortcuts, daemon=True).start()

    def list_shortcuts(self):
        try:
            done = self.run(
                [self.exe, "list"],
                capture_output=True,
                text=True,
                timeout=10,
                stdin=subprocess.DEVNULL,
            )
            names = {
                unicodedata.normalize("NFC", n.strip())
                for n in done.stdout.splitlines()
            }
            if done.returncode != 0:
                raise OSError(
                    done.stderr.strip() or f"shortcuts list exit {done.returncode}"
                )
            have = {DND_ON, DND_OFF} <= names
            self.shortcuts = "ok" if have else "missing"
            if have and self.last_error and "fehlt" in self.last_error:
                self.last_error = None
        except (OSError, subprocess.SubprocessError) as error:
            self.shortcuts = "missing"
            self.last_error = f"shortcuts list: {error}"
        finally:
            self.checked = self.clock()
            self.checking = False

    def sync(self, want):
        """Bring Do Not Disturb in line with `want`; never blocks."""
        self.refresh(
            every=20 if self.shortcuts != "ok" and want != self.active else 300
        )
        if self.working or want == self.active or self.clock() < self.retry_at:
            return
        if self.shortcuts != "ok":
            if self.shortcuts == "missing":
                self.last_error = f"Kurzbefehle „{DND_ON}“ und „{DND_OFF}“ fehlen"
            return
        self.working = True
        threading.Thread(target=self.switch, args=(want,), daemon=True).start()

    def switch(self, want):
        name = DND_ON if want else DND_OFF
        try:
            done = self.run(
                [self.exe, "run", name],
                capture_output=True,
                text=True,
                timeout=10,
                stdin=subprocess.DEVNULL,
            )
            if done.returncode != 0:
                raise OSError(done.stderr.strip() or f"exit {done.returncode}")
            self.active, self.last_error = want, None
        except subprocess.TimeoutExpired:
            self.last_error, self.retry_at = (
                f"{name}: Zeitüberschreitung",
                self.clock() + 30,
            )
        except (OSError, subprocess.SubprocessError) as error:
            self.last_error, self.retry_at = f"{name}: {error}", self.clock() + 30
        finally:
            self.working = False


def _draw_icon(path):
    image = AppKit.NSWorkspace.sharedWorkspace().iconForFile_(path)
    rep = AppKit.NSBitmapImageRep.alloc().initWithBitmapDataPlanes_pixelsWide_pixelsHigh_bitsPerSample_samplesPerPixel_hasAlpha_isPlanar_colorSpaceName_bytesPerRow_bitsPerPixel_(
        None, ICON_PX, ICON_PX, 8, 4, True, False, AppKit.NSDeviceRGBColorSpace, ICON_PX * 4, 32
    )
    AppKit.NSGraphicsContext.saveGraphicsState()
    try:
        ctx = AppKit.NSGraphicsContext.graphicsContextWithBitmapImageRep_(rep)
        AppKit.NSGraphicsContext.setCurrentContext_(ctx)
        ctx.setImageInterpolation_(AppKit.NSImageInterpolationHigh)
        image.drawInRect_fromRect_operation_fraction_(
            AppKit.NSMakeRect(0, 0, ICON_PX, ICON_PX),
            AppKit.NSZeroRect,
            AppKit.NSCompositingOperationCopy,
            1.0,
        )
        ctx.flushGraphics()
    finally:
        AppKit.NSGraphicsContext.restoreGraphicsState()
    return bytes(rep.bitmapData())[: ICON_PX * ICON_PX * 4]


@lru_cache(maxsize=64)
def app_icon(bundle):
    """(key, pixels) of an app's icon at ICON_PX, premultiplied RGBA from the top row, or None."""
    if not AppKit or not bundle:
        return None
    try:
        url = AppKit.NSWorkspace.sharedWorkspace().URLForApplicationWithBundleIdentifier_(bundle)
        if url is None:
            return None
        px = _draw_icon(url.path())
    except Exception as e:  # noqa: BLE001 - an icon is decoration; never let it stop the tiles
        log(f"icon {bundle}: {e}")
        return None
    return f"{zlib.crc32(px):08x}", px


@lru_cache(maxsize=64)
def url_app(url):
    """Bundle id of the app that opens this link, or ''."""
    if not AppKit or not url:
        return ""
    with suppress(Exception):
        app = AppKit.NSWorkspace.sharedWorkspace().URLForApplicationToOpenURL_(
            AppKit.NSURL.URLWithString_(url)
        )
        if app is not None:
            return AppKit.NSBundle.bundleWithURL_(app).bundleIdentifier() or ""
    return ""


def bambu_recent():
    """Most recent Bambu Studio project; opened only when Bambu is not running yet."""
    path = HOME / "Library/Application Support/BambuStudio/BambuStudio.conf"
    with suppress(OSError, ValueError, KeyError, TypeError):
        text = path.read_text()
        data = json.loads(text[text.index("{") :])
        recent = data["recent_projects"]["001"]
        if Path(recent).exists():
            return recent
    return ""


def muse_state():
    path = HOME / "Library/Group Containers/group.com.apple.usernoted/db2/db"
    with suppress(sqlite3.Error, OSError), db(path) as conn:
        row = conn.execute(
            "SELECT max(delivered_date) FROM record JOIN app USING(app_id) WHERE identifier=?",
            (MUSE_APP,),
        ).fetchone()
        if row and row[0] and 0 <= time.time() - (row[0] + 978307200) < 86400:
            return "WAIT"
    return None


class Model:
    def __init__(self):
        self.seen = {}
        with suppress(OSError, ValueError):
            self.seen = json.loads(SEEN.read_text())
        self.sessions = []
        self.apps = ""

    def refresh(self):
        items = []
        with suppress(sqlite3.Error, OSError, ValueError):
            items += codex_sessions()
        try:
            items += claude_sessions(self.seen)
        except Exception as error:  # noqa: BLE001 - a session file in an unexpected shape
            log(f"claude sessions: {type(error).__name__}: {error}")
        with suppress(OSError):
            write_json(SEEN, self.seen)
        # positions stay put: newest start first, never re-sorted by state.
        # Ended sessions follow on the last page, only the few that ended recently.
        live = sorted(
            (s for s in items if s["state"] != "ENDED"), key=lambda s: -s["started"]
        )
        ended = sorted(
            (
                s
                for s in items
                if s["state"] == "ENDED" and time.time() - s["stamp"] < 3 * 3600
            ),
            key=lambda s: -s["stamp"],
        )
        self.sessions = distinguish((live + ended[:4])[:32])
        self.apps = os.popen("lsappinfo list 2>/dev/null").read()

    def pages(self):
        return max(1, (len(self.sessions) + 3) // 4)

    def session_tile(self, s):
        return {
            "title": s["show"],
            "meta": s["meta"],
            "state": s["state"],
            "hue": hue(s["id"]),
            "app": s["app"],
            "action": s["action"],
            "id": s["id"],
        }

    def recent(self, source):
        pool = [
            s for s in self.sessions if s["source"] == source and s["state"] != "ENDED"
        ]
        if not pool:
            app = CLAUDE_APP if source == "claude" else CODEX_APP
            label = "Claude" if source == "claude" else "Codex"
            return {
                "title": label,
                "meta": "keine offene Sitzung",
                "state": "IDLE",
                "hue": 255,
                "app": app,
                "action": {"kind": "app", "target": app},
                "id": "app:" + app,
            }
        best = max(pool, key=lambda s: (PRIORITY[s["state"]], s["stamp"]))
        tile = self.session_tile(best)
        tile["title"], tile["meta"] = best["title"], best["project"]
        return tile

    def tile(self, spec):
        if not isinstance(spec, dict):
            spec = {}
        kind = spec.get("kind")
        if kind == "recent":
            return self.recent(spec.get("source", "claude"))
        if kind == "session":
            for s in self.sessions:
                if s["id"] == spec.get("id"):
                    tile = self.session_tile(s)
                    tile["title"], tile["meta"] = (
                        spec.get("label") or s["title"],
                        s["project"],
                    )
                    return tile
            return {
                "title": spec.get("label") or "Sitzung",
                "meta": "nicht gefunden",
                "state": "ENDED",
                "hue": 255,
                "app": CODEX_APP
                if str(spec.get("id", "")).startswith("codex:")
                else CLAUDE_APP,
                "action": None,
                "id": spec.get("id", ""),
            }
        if kind == "app":
            bundle = spec.get("bundle", "")
            on = f'bundleID="{bundle}"' in self.apps
            state = "APP" if on else "OFF"
            meta = "" if on else "Tippen startet"
            if bundle == BAMBU_APP:
                recent = bambu_recent()
                if recent:
                    meta = Path(recent).name.split(".")[0]
                    if not on and "project" not in spec:
                        spec = {**spec, "project": recent}
            if bundle == MUSE_APP and muse_state():
                state, meta = "WAIT", "neue Mitteilung"
            action = {"kind": "app", "target": bundle}
            if spec.get("project"):
                action["project"] = spec["project"]
            return {
                "title": spec.get("label") or bundle.split(".")[-1],
                "meta": spec.get("meta") or meta,
                "state": state,
                "hue": 255,
                "app": bundle,
                "action": action,
                "id": "app:" + bundle,
            }
        if kind == "shortcut":
            return {
                "title": spec.get("label") or spec.get("name", ""),
                "meta": "Kurzbefehl",
                "state": "IDLE",
                "hue": 255,
                "app": SHORTCUTS_APP,
                "action": {"kind": "shortcut", "target": spec.get("name", "")},
                "id": "shortcut:" + spec.get("name", ""),
            }
        if kind == "url":
            return {
                "title": spec.get("label") or "Link",
                "meta": spec.get("meta", ""),
                "state": "IDLE",
                "hue": 255,
                "app": url_app(spec.get("url", "")),
                "action": {"kind": "url", "target": spec.get("url", "")},
                "id": "url:" + spec.get("url", ""),
            }
        return {
            "title": "",
            "meta": "",
            "state": "EMPTY",
            "hue": 255,
            "app": "",
            "action": None,
            "id": "",
        }

    def bank(self, bank, config):
        if bank == 0:
            return [
                self.tile(spec) for spec in (config.get("tiles") or DEFAULT_TILES)[:4]
            ]
        chunk = self.sessions[(bank - 1) * 4 : bank * 4]
        tiles = [self.session_tile(s) for s in chunk]
        return tiles + [self.tile({})] * (4 - len(tiles))


# ---- screen lock ---------------------------------------------------------


@lru_cache(maxsize=1)
def _cg():
    cg = ctypes.cdll.LoadLibrary(ctypes.util.find_library("CoreGraphics"))
    cf = ctypes.cdll.LoadLibrary(ctypes.util.find_library("CoreFoundation"))
    cg.CGSessionCopyCurrentDictionary.restype = ctypes.c_void_p
    cf.CFStringCreateWithCString.restype = ctypes.c_void_p
    cf.CFStringCreateWithCString.argtypes = [
        ctypes.c_void_p,
        ctypes.c_char_p,
        ctypes.c_uint32,
    ]
    cf.CFDictionaryGetValue.restype = ctypes.c_void_p
    cf.CFDictionaryGetValue.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    cf.CFBooleanGetValue.restype = ctypes.c_bool
    cf.CFBooleanGetValue.argtypes = [ctypes.c_void_p]
    cf.CFRelease.argtypes = [ctypes.c_void_p]
    key = cf.CFStringCreateWithCString(None, b"CGSSessionScreenIsLocked", 0x08000100)
    return cg, cf, key


def mac_screen_locked():
    """True while the login window covers the session, None if it cannot be read."""
    try:
        cg, cf, key = _cg()
        info = cg.CGSessionCopyCurrentDictionary()
        if not info:
            return None
        try:
            value = cf.CFDictionaryGetValue(info, key)
            return bool(value) and cf.CFBooleanGetValue(value)
        finally:
            cf.CFRelease(info)
    except (OSError, AttributeError):
        return None


# ---- agent -----------------------------------------------------------------


def ask_agent(request, timeout=30):
    started = time.monotonic()
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(timeout)
            s.connect(str(AGENT_SOCK))
            s.sendall(json.dumps(request).encode() + b"\n")
            data = b""
            while not data.endswith(b"\n"):
                chunk = s.recv(4096)
                if not chunk:
                    break
                data += chunk
        result = json.loads(data)
    except (OSError, ValueError) as error:
        log(f"agent: {error}")
        result = {
            "ok": False,
            "code": "agent",
            "title": "Helfer antwortet nicht",
            "detail": "Disco Desk öffnen",
            "ms": 0,
        }
    result["total"] = int((time.monotonic() - started) * 1000)
    return result


# ---- board link ------------------------------------------------------------


def open_link():
    ports = [
        p for p in list_ports.comports() if p.vid == 0x0483 and "usbmodem" in p.device
    ]
    for p in ports:
        if p.serial_number:
            with suppress(OSError, ProbeError, ValueError):
                link = ProbeLink(p.serial_number).__enter__()
                link.kind = "probe"
                return link
        with suppress(OSError, serial.SerialException):
            link = serial.Serial(p.device, 115200, timeout=0.12)
            link.kind = "uart"
            return link
    return None


class Deck:
    def __init__(self, once=False):
        self.once = once
        self.model = Model()
        self.config = ensure_v3()
        self.config_mtime = 0
        self.link = None
        self.bank = 0
        self.tokens = {}  # (bank, slot) -> (tile id, token)
        self.targets = {}  # token -> action
        self.sent = {}
        self.icons_sent = set()  # icon keys the board has since its last start
        self.icon_px = {}  # key -> pixels, to answer ICON requests
        self.icon_asked = {}  # key -> when the board last asked
        self.next_token = int(time.time()) % 100000 * 10
        self.results = queue.Queue()
        self.commands = queue.Queue()
        self.busy = threading.Lock()
        self.state = self.load_state()
        self.board = ""
        self.reply = ""
        self.synced = ""
        self.last_switch = self.state.get("lastSwitch")
        self.dnd = FocusMode()
        self.music = spotify.Music(ask_agent)
        self.art_job = None  # (slot, id, w, h, pixels, offset) being written to the board
        self.last_art = None  # (id, w, h, pixels), sent again after a board restart
        self.theme_line = ""
        self.look = None
        self.locked = None
        self.dnd.active = bool(self.state.get("dndActive"))  # survives a host restart
        self.dnd.refresh()

    # persisted host state: focus with absolute end time, last switch
    def load_state(self):
        with suppress(OSError, ValueError):
            return json.loads((CONFIG / "host-state.json").read_text())
        return {}

    def save_state(self):
        write_json(CONFIG / "host-state.json", self.state)

    def send(self, line):
        data = line.encode()
        if len(data) >= 120:
            raise ValueError(f"line too long: {line[:40]}")
        if self.link.kind == "probe":
            self.link.write(data + b"\n")
        else:
            self.link.write(data + b"\n")

    def readline(self):
        # while a switch is in flight, come back quickly to deliver its result
        quick = self.busy.locked() or not self.results.empty() or self.art_job
        raw = (
            self.link.readline(0.01)
            if quick and self.link.kind == "probe"
            else self.link.readline()
        )
        return raw.decode(errors="replace").strip() if raw else ""

    def token_for(self, bank, slot, tile):
        key = (bank, slot)
        current = self.tokens.get(key)
        if not current or current[0] != tile["id"]:
            self.next_token += 1
            current = (tile["id"], self.next_token)
            self.tokens[key] = current
        if tile["action"]:
            self.targets[current[1]] = tile["action"]
        return current[1] if tile["action"] else 0

    def push_icon(self, key, px):
        """Sends an icon in I lines; the board keeps a few and asks again (ICON|key) for one it dropped."""
        for n in range(0, len(px), ICON_CHUNK):
            data = base64.b64encode(px[n : n + ICON_CHUNK]).decode()
            self.send(f"I|{key}|{n // ICON_CHUNK}|{data}")
        self.icons_sent.add(key)

    def icon_key(self, tile):
        icon = app_icon(tile.get("app", ""))
        if not icon:
            return ""
        key, px = icon
        self.icon_px[key] = px
        if key not in self.icons_sent:
            self.push_icon(key, px)
        return key

    def push_tiles(self, force=False):
        tiles = self.model.bank(self.bank, self.config)
        self.current_tiles = tiles
        for i, t in enumerate(tiles):
            token = self.token_for(self.bank, i, t)
            t["iconKey"] = self.icon_key(t)
            line = "|".join(
                [
                    "T",
                    str(self.bank),
                    str(i),
                    str(token),
                    t["state"],
                    str(t["hue"]),
                    t["iconKey"] or "-",
                    board_title(t["title"]),
                    clean(t["meta"], 35),
                ]
            )
            if force or self.sent.get((self.bank, i)) != line:
                self.send(line)
                self.sent[(self.bank, i)] = line

    def push_status(self):
        now = dt.datetime.now()
        date = f"{WEEKDAYS[now.weekday()]}, {now.day}. {MONTHS[now.month - 1]}"
        self.send(f"S|{now:%H:%M}|{date}|{self.model.pages()}")

    def push_config(self):
        c = self.config
        self.send(
            "|".join(
                [
                    "C",
                    str(setting(c, "focusMinutes", 25, 5, 120)),
                    str(setting(c, "saverSeconds", 120, 0, 3600)),
                    str(valid_scene(c.get("scene"))),
                    "1" if c.get("reduceMotion") else "0",
                    str(c.get("revision", ""))[:40],
                ]
            )
        )

    def restore_focus(self):
        """After a board restart the host's record wins; while the board runs, the board does."""
        f = self.state.get("focus")
        if not f or f.get("state") not in (0, 1, 2, 3):
            return
        if f.get("day") != dt.date.today().isoformat():
            if f["state"] not in (1, 2):
                return  # yesterday's blocks and minutes do not carry over
            f.update(day=dt.date.today().isoformat(), blocks=0, todayMinutes=0)
        state, left = f["state"], f["left"]
        if state == 1:
            left = int(f["endsAt"] - time.time())
            if left <= 0:
                state, left = 3, 0
                if not f.get("break"):
                    f["blocks"] = f.get("blocks", 0) + 1
                    f["todayMinutes"] = f.get("todayMinutes", 0) + f["total"] // 60
                f.update(state=3, left=0)
                self.save_state()
        today = int(f.get("todayMinutes", 0)) * 60
        self.send(
            f"F|{state}|{int(bool(f.get('break')))}|{f['total']}|{left}|{f.get('blocks', 0)}|"
            f"{f['minutes']}|{today}"
        )

    def on_focus(self, parts):
        st, brk, total, left, blocks, minutes = map(int, parts[1:7])
        today = dt.date.today().isoformat()
        focused = int(parts[7]) if len(parts) > 7 and parts[7].isdigit() else None
        f = {
            "state": st,
            "break": brk,
            "total": total,
            "left": left,
            "blocks": blocks,
            "minutes": minutes,
            "endsAt": time.time() + left if st == 1 else None,
            "day": today,
            "at": time.time(),
        }
        if focused is not None:
            f["todayMinutes"] = focused // 60
        self.state["focus"] = f
        self.save_state()
        self.dnd_tick()

    def focus_today(self):
        """The focus record as the Mac shows it: yesterday's blocks and minutes count as none."""
        f = self.state.get("focus")
        if (
            not f
            or f.get("day") == dt.date.today().isoformat()
            or f.get("state") in (1, 2)
        ):
            return f
        return {
            **f,
            "blocks": 0,
            "todayMinutes": 0,
            "state": 0 if f.get("state") == 3 else f.get("state"),
        }

    def push_lock(self, force=False):
        """The deck locks to the clock while the Mac screen is locked."""
        locked = mac_screen_locked()
        if locked is None:
            return
        if force or locked != self.locked:
            if locked != self.locked:
                log(f"deck {'locked' if locked else 'unlocked'} with the Mac")
            self.locked = locked
            self.send(f"LOCK|{int(locked)}")

    def push_theme(self, force=False):
        look = appearance(self.config)
        line = f"LOOK|{THEMES.index(look['theme'])}|{int(look['night'])}|{look['face']}"
        if force or line != self.theme_line:
            self.theme_line = line
            self.send(line)
        self.look = look

    def on_face(self, parts):
        """The user swiped the Braun clock face on the deck: save it, no echo."""
        with suppress(TypeError, ValueError):
            face = int(parts[1])
            if not 0 <= face < FACES:
                return
            data = settings() or self.config
            if data.get("face") != face:
                data["face"] = face
                write_json(CONFIG / "deck.json", data)
            self.config = data
            with suppress(OSError):
                self.config_mtime = (CONFIG / "deck.json").stat().st_mtime
            self.push_theme()  # keeps theme_line in step, sends nothing new

    def on_scene(self, parts):
        """The user changed the ambient scene on the deck: keep deck.json in step, no echo."""
        scene = valid_scene(parts[1], None)
        if scene is None:
            return
        data = settings() or self.config
        if data.get("scene") != scene:
            data["scene"] = scene  # revision stays: the board already runs this scene
            write_json(CONFIG / "deck.json", data)
        self.config = data
        # remember our own write so the config watcher does not push it back to the board
        with suppress(OSError):
            self.config_mtime = (CONFIG / "deck.json").stat().st_mtime

    def dnd_wanted(self):
        f = self.state.get("focus") or {}
        running = (
            f.get("state") == 1
            and not f.get("break")
            and (f.get("endsAt") or 0) > time.time()
        )
        return bool(self.config.get("focusDnd", True)) and running

    def dnd_tick(self):
        self.dnd.enabled = bool(self.config.get("focusDnd", True))
        self.dnd.sync(self.dnd_wanted())
        if self.dnd.active != bool(self.state.get("dndActive")):
            self.state["dndActive"] = self.dnd.active
            self.save_state()

    def focus_command(self, action, minutes=None):
        f = dict(
            self.state.get("focus")
            or {
                "state": 0,
                "break": 0,
                "total": 0,
                "left": 0,
                "blocks": 0,
                "minutes": int(self.config.get("focusMinutes", 25)),
            }
        )
        if f["state"] == 1 and f.get("endsAt"):
            f["left"] = max(0, int(f["endsAt"] - time.time()))
        if minutes in (15, 25, 50, 90):
            f["minutes"] = minutes
        if action == "start":
            f.update(
                state=1, total=f["minutes"] * 60, left=f["minutes"] * 60, **{"break": 0}
            )
        elif action == "break":
            f.update(state=1, total=300, left=300, **{"break": 1})
        elif action == "pause" and f["state"] == 1:
            f["state"] = 2
        elif action == "resume" and f["state"] == 2:
            f["state"] = 1
        elif action == "finish" and f["state"] in (1, 2):
            f.update(state=3, left=0)
            if not f["break"]:
                f["blocks"] += 1
        elif action == "reset":
            f.update(state=0, left=0, total=0, **{"break": 0})
        self.send(
            f"F|{f['state']}|{int(bool(f['break']))}|{f['total']}|{f['left']}|{f['blocks']}|{f['minutes']}"
        )

    def tap(self, token):
        received = time.monotonic()
        action = self.targets.get(token)
        if not action:
            self.results.put(
                (
                    token,
                    {
                        "ok": False,
                        "title": "Veraltet",
                        "detail": "Nochmal tippen",
                        "total": 0,
                    },
                )
            )
            return

        def work():
            with self.busy:  # one switch at a time; a second tap waits its turn
                request = {"kind": action["kind"], "target": action.get("target", "")}
                for key in ("cwd", "project", "expect"):
                    if action.get(key):
                        request[key] = action[key]
                if action["kind"] == "terminal" and not request["target"]:
                    request = {
                        "kind": "resume",
                        "target": action.get("session", ""),
                        "cwd": action.get("cwd", ""),
                    }
                result = ask_agent(request)
                if (
                    result.get("code") == "ended"
                    and action["kind"] == "terminal"
                    and action.get("session")
                ):
                    action.update(kind="resume", target=action["session"])
                result["received"] = received
                self.results.put((token, result))

        threading.Thread(target=work, daemon=True).start()

    def finish_tap(self, token, result):
        ok = bool(result.get("ok"))
        title = result.get("window") or result.get("title") or ""
        title = re.sub(r"\s*\(via [^)]*\)$", "", title)
        if ok:
            short = clean(title, 30) or "vorn"
            detail = ""
        else:
            short = clean(result.get("title", "Fehlgeschlagen"), 30)
            detail = clean(result.get("detail", ""), 47)
        self.send(f"R|{token}|{int(ok)}|{short}|{detail}")
        # board TAP read to R written: what the hand waits for, minus the link hops
        host_ms = int(
            (time.monotonic() - result.get("received", time.monotonic())) * 1000
        )
        ms = int(result.get("total", result.get("ms", 0)))
        if ok:
            self.send(f"L|{ms}")
        self.last_switch = {
            "ok": ok,
            "title": title,
            "code": result.get("code"),
            "ms": ms,
            "agentMs": result.get("ms"),
            "hostMs": host_ms,
            "front": result.get("front"),
            "at": time.time(),
            "detail": result.get("detail", ""),
        }
        self.state["lastSwitch"] = self.last_switch
        self.save_state()
        log(f"tap {token} -> {result.get('code')} {ms}ms host {host_ms}ms {title}")
        self.write_status()

    def write_status(self):
        status = {
            "updated": time.time(),
            "online": bool(self.link),
            "board": self.board,
            "bank": self.bank,
            "revision": self.config.get("revision"),
            "synced": self.synced,
            "focus": self.focus_today(),
            "lastSwitch": self.last_switch,
            "dnd": self.dnd.report(),
            "music": {"state": self.music.now.get("state", "closed"), "error": self.music.error},
            "appearance": {
                k: v
                for k, v in (self.look or appearance(self.config)).items()
                if k != "face"
            },
            "tiles": [
                # exactly what the board draws, so the Mac preview matches it
                {
                    **{k: t[k] for k in ("state", "hue", "app")},
                    "title": clean(t["title"], 40),
                    "boardTitle": board_title(t["title"]),  # with soft hyphens, as sent
                    "meta": clean(t["meta"], 40),
                }
                for t in getattr(self, "current_tiles", [])
            ],
            "sessions": [
                {
                    **{k: s[k] for k in ("id", "project", "state", "app", "source")},
                    "title": clean(s["title"], 40),
                }
                for s in self.model.sessions
            ],
        }
        with suppress(OSError):
            write_json(CONFIG / "status.json", status)

    def handle(self, line):
        parts = line.split("|")
        kind = parts[0]
        if kind == "TAP" and len(parts) >= 4:
            self.tap(int(parts[2]))
        elif kind == "BANK" and len(parts) >= 2:
            self.bank = int(parts[1])
            self.model.refresh()
            self.push_tiles(force=True)
        elif kind == "FOCUS" and len(parts) >= 7:
            self.on_focus(parts)
        elif kind == "ICON" and len(parts) >= 2:
            key = parts[1]
            if key in self.icon_px and time.monotonic() - self.icon_asked.get(key, 0) > 2:
                self.icon_asked[key] = time.monotonic()
                self.push_icon(key, self.icon_px[key])
        elif kind == "SCENE" and len(parts) >= 2:
            self.on_scene(parts)
        elif kind == "MEDIA" and len(parts) >= 2:
            self.music.command(parts[1])
        elif kind == "FACE" and len(parts) >= 2:
            self.on_face(parts)
        elif line.startswith("CONFIG "):
            self.synced = line.split(" ", 1)[1]
        elif line.startswith("HELLO"):
            log("board restarted")
            self.sent.clear()
            self.icons_sent.clear()
            self.board = ""
            self.greet()
            return
        elif line.startswith(("DECK ", "METRICS")):
            self.board = line if line.startswith("DECK ") else self.board
            self.reply = line

    def greet(self):
        self.reply = ""
        self.send("PING")
        end = time.monotonic() + 1.5
        while not self.reply.startswith("DECK") and time.monotonic() < end:
            line = self.readline()
            if line:
                self.handle(line)
        self.push_config()
        self.push_theme(force=True)
        self.push_lock(force=True)
        self.push_status()
        self.bank = 0
        self.push_tiles(force=True)
        if self.last_art:
            self.start_art(*self.last_art)
        self.push_music(force=True)
        # restore only into a board that has no block of its own (it restarted)
        if " F=0" in self.board:
            self.restore_focus()

    def control(self, cmd):
        """Commands from the Mac app over host.sock; run on the link thread."""
        op = cmd.get("cmd")
        if op == "focus":
            minutes = cmd.get("minutes")
            self.focus_command(
                cmd.get("action", ""), int(minutes) if minutes is not None else None
            )
        elif op == "show":
            self.send(f"G|{int(cmd.get('page', 0))}")
        elif op == "sim":
            self.send(
                "SIM|"
                + "|".join(str(int(cmd[k])) for k in ("x0", "y0", "x1", "y1", "ms"))
            )
        elif (
            op == "send"
            and isinstance(cmd.get("line"), str)
            and not re.search(r"[\r\n]", cmd["line"])
            and cmd["line"].split("|")[0]
            in {
                "PING",
                "METRICS",
                "C",
                "MSG",
                "DISPLAY",
                "LOCK",
            }
        ):
            self.reply = ""
            self.send(cmd["line"])
            if cmd["line"].split("|")[0] not in {"PING", "METRICS"}:
                return {"ok": True}  # the board answers only PING and METRICS
            end = time.monotonic() + 1
            while not self.reply and time.monotonic() < end:
                line = self.readline()
                if line:
                    self.handle(line)
            return {"ok": bool(self.reply), "reply": self.reply}
        elif op == "frame" and self.link.kind == "probe":
            return {"ok": True, "frame": self.frame_hex()}
        elif op == "test":
            return ask_agent(cmd.get("request", {}))
        elif op == "test_spec":
            # a draft tile from the Mac editor, resolved exactly as the board would
            action = self.model.tile(cmd.get("spec") or {}).get("action")
            if not action:
                return {"ok": False, "title": "Nicht belegt", "detail": ""}
            request = {
                k: v
                for k, v in action.items()
                if k in {"kind", "target", "cwd", "project", "expect"}
            }
            if request["kind"] == "terminal" and not request.get("target"):
                request = {
                    "kind": "resume",
                    "target": action.get("session", ""),
                    "cwd": action.get("cwd", ""),
                }
            return ask_agent(request)
        if op not in {"focus", "show", "sim"}:
            return {"ok": False, "error": "Befehl nicht erlaubt"}
        return {"ok": True}

    def frame_hex(self):
        self.send("FREEZE|15000")
        self.reply = ""
        self.send("PING")
        end = time.monotonic() + 1.5
        while not self.reply.startswith("DECK") and time.monotonic() < end:
            line = self.readline()
            if line:
                self.handle(line)
        addr = int(re.search(r"FB=([0-9a-f]+)", self.reply or self.board).group(1), 16)
        started = time.monotonic()
        words = self.link.target.read_memory_block32(addr, 480 * 272)
        self.send("FREEZE|0")
        log(f"frame read {time.monotonic() - started:.1f}s")
        return b"".join((w & 0xFFFFFF).to_bytes(3, "big") for w in words).hex()

    def serve_control(self):
        with suppress(OSError):
            HOST_SOCK.unlink()
        server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        server.bind(str(HOST_SOCK))
        os.chmod(HOST_SOCK, 0o600)
        server.listen(4)
        while True:
            try:
                client, _ = server.accept()
            except OSError as error:
                log(f"control accept: {error}")
                time.sleep(1)
                continue
            threading.Thread(target=self.answer, args=(client,), daemon=True).start()

    def answer(self, client):
        """One control request; each runs on its own thread so a slow test blocks nobody."""
        try:
            with client:
                client.settimeout(5)
                data = b""
                with suppress(OSError):
                    while not data.endswith(b"\n"):
                        chunk = client.recv(4096)
                        if not chunk:
                            break
                        data += chunk
                try:
                    cmd = json.loads(data)
                except ValueError:
                    return
                if not isinstance(cmd, dict):
                    return
                if cmd.get("cmd") == "status":
                    reply = {"ok": True}
                elif cmd.get("cmd") in {"test", "test_spec"}:
                    # needs no board; must not stall the link loop for a slow launch
                    reply = self.control(cmd)
                else:
                    box = queue.Queue()
                    self.commands.put((cmd, box))
                    try:
                        reply = box.get(timeout=40)
                    except queue.Empty:
                        reply = {"ok": False, "error": "Deck getrennt"}
                with suppress(OSError):
                    client.sendall(json.dumps(reply).encode() + b"\n")
        except Exception:  # noqa: BLE001 - keep the control thread alive
            log("control: " + traceback.format_exc(limit=3))

    # ---- music page: lines from spotify.Music, the cover written over the probe ----

    def push_music(self, force=False):
        art = self.music.take_art()
        if art:
            self.last_art = art
            self.start_art(*art)
        for line in self.music.lines(force):
            self.send(line)
        self.write_art_chunk()

    def start_art(self, art_id, w, h, pixels):
        # over UART a cover would take seconds of line time: the board keeps its placeholder
        if self.link.kind == "probe":
            self.art_job = [art_id % 2, art_id, w, h, pixels, 0]

    def write_art_chunk(self, size=8192):
        # one 8 KiB piece per loop pass (about 0.15 s) so taps are not held up by a whole cover
        job = self.art_job
        if not job:
            return
        slot, art_id, w, h, pixels, offset = job
        addr = spotify.ART_BASE + slot * spotify.ART_SLOT_BYTES
        self.link.target.write_memory_block8(addr + offset, pixels[offset : offset + size])
        job[5] = offset + size
        if job[5] >= len(pixels):
            self.link.target.flush()
            self.art_job = None
            self.send(f"ART|{slot}|{art_id}|{w}|{h}|{spotify.art_checksum(pixels)}")

    def session_loop(self):
        self.greet()
        last_refresh = last_status = last_lock = 0
        while True:
            now = time.monotonic()
            line = self.readline()
            if line:
                self.handle(line)
            while not self.results.empty():
                self.finish_tap(*self.results.get())
            self.push_music()
            while not self.commands.empty():
                cmd, box = self.commands.get()
                try:
                    box.put(self.control(cmd))
                except Exception as error:
                    box.put({"ok": False, "error": str(error)})
                    if isinstance(error, (OSError, serial.SerialException, ProbeError)):
                        raise
            if now - last_lock > 0.5:
                # repeated every 10 s in case a line was lost; the board acts only on a change
                self.push_lock(force=int(now) % 10 == 0 and int(last_lock) % 10 != 0)
                last_lock = now
            if now - last_status > 2:
                last_status = now
                self.push_status()
                self.push_theme()
                self.dnd_tick()
            if now - last_refresh > 3:
                last_refresh = now
                mtime = (
                    (CONFIG / "deck.json").stat().st_mtime
                    if (CONFIG / "deck.json").exists()
                    else 0
                )
                if mtime != self.config_mtime:
                    self.config_mtime = mtime
                    self.config = ensure_v3()
                    self.push_config()
                self.model.refresh()
                self.push_tiles()
                self.write_status()
                if self.once:
                    return

    def run(self):
        threading.Thread(target=self.serve_control, daemon=True).start()
        threading.Thread(target=hide_probe_drive, daemon=True).start()
        self.music.start()
        last_error = None
        while True:
            self.link = open_link()
            if self.link:
                started = time.monotonic()
                try:
                    log(f"link {self.link.kind}")
                    self.session_loop()
                    if self.once:
                        return
                except Exception as error:  # noqa: BLE001 - reconnect instead of exiting
                    message = f"{type(error).__name__}: {error}"
                    if message != last_error or time.monotonic() - started > 60:
                        expected = (OSError, serial.SerialException, ProbeError)
                        log(
                            message
                            if isinstance(error, expected)
                            else traceback.format_exc(limit=4)
                        )
                        last_error = message
                finally:
                    with suppress(Exception):
                        self.link.__exit__(
                            None, None, None
                        ) if self.link.kind == "probe" else self.link.close()
                    self.link = None
                    self.art_job = None
                    self.sent.clear()
                    self.icons_sent.clear()
                    self.write_status()
            # a pulled cable or a sleeping Mac: answer pending commands, try again soon
            while not self.commands.empty():
                self.commands.get()[1].put({"ok": False, "error": "Deck getrennt"})
            self.dnd_tick()
            time.sleep(2)


def hide_probe_drive():
    while True:
        if os.path.ismount(PROBE_DRIVE):
            subprocess.run(
                ["diskutil", "unmount", str(PROBE_DRIVE)], capture_output=True, check=False
            )
        time.sleep(3)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--once", action="store_true")
    args = parser.parse_args()
    CONFIG.mkdir(parents=True, exist_ok=True)
    deck = Deck(args.once)
    if args.once:
        deck.run()
        return
    # the main thread waits for Spotify's change notifications, the deck runs beside it
    threading.Thread(target=deck.run, daemon=True).start()
    spotify.watch_changes(deck.music.wake)
    while True:
        time.sleep(3600)


if __name__ == "__main__":
    main()
