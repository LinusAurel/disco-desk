# Deck protocol

Deck and host talk in text lines over the ST-LINK serial port (115200 baud), fields separated by `|`. The deck drops any line it cannot parse. With a debug probe attached the host reads the same lines from a mailbox in SDRAM (`LINK` at 0xC0200000, see `host/probe_link.py`) and can read the frame buffer directly.

## Host to deck

| Line | Meaning |
|---|---|
| `S\|HH:MM\|date\|session_pages\|SS\|YYYY-MM-DD` | clock, date text (`Do, 10. Dezember`), number of session pages, seconds, local date; the deck turns the minute itself if a line is late and sets its RTC from the line when it is off by 2 s or more |
| `C\|minutes\|saver\|motion\|revision` | focus default, seconds until the clock, reduce motion, config revision |
| `T\|bank\|i\|token\|state\|hue\|icon\|title\|meta` | one tile; bank 0 is the start page, 1+ are session pages; `icon` is the key of its app icon (8 hex digits) or `-` |
| `I\|key\|n\|base64` | chunk `n` (0–37) of an app icon: 26 × 26 premultiplied RGBA from the top row, 72 bytes per chunk, the last one 40; sent once per key after `HELLO`, before the first `T` that uses it |
| `R\|token\|ok\|title\|detail` | result of a tap, sent only after the switch was verified |
| `L\|ms` | latency of the last verified switch |
| `F\|state\|break\|total\|left\|blocks\|minutes[\|today]` | focus state from the Mac or a restore after a deck restart; `today` is the day's focus in seconds; minutes 5–120, total ≤ 7200 |
| `LOOK\|night\|face` | night 0/1; clock face 0 analog, 1 digits, 2 words |
| `LOCK\|1` / `LOCK\|0` | lock to the clock (taps and `G` ignored, display on) / release; follows the Mac screen lock, repeated every 10 s, only a change acts |
| `DISPLAY\|0` / `DISPLAY\|1` | panel off until the next touch / on |
| `MSG\|text` | short message in the header for 10 s |
| `M\|state\|dur\|art\|pos` | what Spotify plays: state `PLAY`, `PAUSE`, `STOP` or `OFF` (closed or not installed), length and position in ms, `art` the id of the current cover or 0; resent on change and every 10 s, the deck runs the position on in between |
| `MT\|title\|artist\|album` | the track's texts, at most 44, 34 and 34 bytes; empty when nothing plays |
| `ART\|slot\|id\|w\|h\|crc32` | a 200 × 200 RGB565 cover is in SDRAM slot 0 (0xC0300000) or 1 (0xC0320000), written by the host over the probe; the deck takes it when `id` matches `M`, the size fits and the CRC-32 of the pixels agrees. Over UART alone there is no cover |
| `G\|page` | show a page: 0 start, 1 sessions, 2 focus, 3 music, 4 clock |
| `PING` | deck answers `DECK 3 LCD=… TOUCH=… TAPS=… PAGE=… FRAMES=… BANK=… FB=… F=…` |
| `METRICS` | `METRICS\|count\|avg_us\|max_us\|frame_interval\|page` |
| `FREEZE\|ms` | hold the current frame for at most 20 s (for a clean frame read) |
| `CAPTURE` | debug only: streams the frame over UART as `FRAME 480 272 RGB888 RLE8`; blocks the deck for seconds |
| `SIM\|x0\|y0\|x1\|y1\|ms` | replay a touch stroke in panel coordinates, ms 0–5000 |

## Deck to host

| Line | Meaning |
|---|---|
| `HELLO DISCO-3` | after boot; the host then resends everything |
| `CONFIG rev` | a `C` line was applied; `rev` is its revision |
| `TAP\|i\|token\|bank` | a tile was tapped |
| `ICON\|key` | a `T` named an icon the deck no longer has complete; the host sends its `I` lines again |
| `BANK\|n` | deck wants the tiles of session page n |
| `FOCUS\|state\|break\|total\|left\|blocks\|minutes\|today` | focus changed on the deck |
| `MEDIA\|key` | a player key on the music page: `prev`, `toggle`, `next` or `show` (a tap on the cover brings Spotify to the front, its window back if minimized or closed); the host steers Spotify through the helper |
| `FACE\|n` | the user swiped the clock face |

## Testing from a shell

`host/deckctl.py` talks to the running host service over `host.sock`:

```bash
python3 host/deckctl.py '{"cmd":"send","line":"PING"}'
python3 host/deckctl.py '{"cmd":"show","page":4}'
python3 host/deckctl.py '{"cmd":"sim","x0":100,"y0":130,"x1":300,"y1":130,"ms":250}'
python3 host/deckctl.py frame out.png
```

`send` passes only single lines starting with `PING`, `METRICS`, `C`, `MSG`, `DISPLAY` or `LOCK`; only `PING` and `METRICS` return a reply. Lines are at most 119 bytes.
