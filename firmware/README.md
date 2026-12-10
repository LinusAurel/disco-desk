# Disco Desk

Ein Tipp auf das Deck holt die App oder die Claude-Code-Sitzung nach vorn, an der du weiterarbeiten willst. Das Display ist für den Keil mit USB an der Rückseite um 180° gedreht eingebaut; Bild und Touch sind passend gedreht.

Drei Teile arbeiten zusammen:

- **Firmware** (`firmware/`) zeichnet die Oberfläche, zählt den Fokusblock und meldet Tipps.
- **Hostdienst** (`host/deck.py`, launchd `de.disco-desk.host`) spricht über den ST-LINK mit dem Board, liest Claude- und Codex-Sitzungen und leitet Tipps weiter.
- **Mac-App** (`~/Applications/Disco Desk.app`) ist der Deck-Editor. Mit `--agent` läuft sie zusätzlich als Hintergrund-Agent (launchd `de.disco-desk.agent`), der Apps und Terminal-Tabs nach vorn holt und erst nach geprüftem Erfolg „ok“ meldet. Nur der Agent braucht die macOS-Berechtigungen „Bedienungshilfen“ und „Automation › Terminal“.

## Am Deck

- **Start**: vier Kacheln, frei belegbar. Standard: die wichtigste Claude-Sitzung, die wichtigste Codex-Sitzung, Bambu Studio, Muse. „Wichtigste“ heißt: wartend vor arbeitend vor fertig. Ein Tipp zeigt sofort „öffne …“; das Häkchen erscheint erst, wenn der Mac das Fenster vorn gesehen hat. Fehler zeigen die Abhilfe, z. B. „Mac gesperrt – am Mac entsperren, dann erneut tippen“ oder „Sitzung beendet – Tippen setzt sie in Terminal fort“.
- **Sitzungen**: alle offenen Claude-Code- und Codex-Sitzungen, nach Startzeit sortiert, damit Plätze stabil bleiben. Gleich beginnende Titel werden über den unterscheidenden Teil gekürzt. Senkrecht wischen blättert.
- **Fokus**: großer Restzeit-Countdown, „endet HH:MM“. Start, Pause und Weiter liegen auf der breiten Taste links; „Fertig“ rechts daneben schließt den Block nach einer Sekunde Halten ab und zählt ihn. Nach dem Block bietet das Deck „Neuer Block“ oder „Kurze Pause“ an. Der Block läuft auf dem Board weiter, auch ohne Mac. Startet das Board neu, setzt der Mac den Block mit der richtigen Restzeit fort.
- **Ruhe**: Verbindung, letzter Wechsel, Fokusblöcke heute und der Zugang zum Ruhebild.
- **Ruhebild** startet nach der eingestellten Zeit (Standard 2 min): Lichtlinie, Orbit, Relief oder Aurora mit dezenter Uhr, während eines Fokusblocks mit der Restzeit. Die erste Berührung weckt nur das Display. „Bewegung reduzieren“ schaltet Überblendungen ab.

Ein zweiter Tipp auf eine Kachel, die noch wechselt, wird ignoriert. Ohne Verbindung zeigt das Deck nach 8 s „offline“ und meldet Tipps sofort als „Mac nicht verbunden“. Nach dem Wiederverbinden gleicht der Host Kacheln und Einstellungen automatisch ab.

## Auf dem Mac

- **Deck** (⌘1): Vorschau der Startseite in Originalgröße (1:1, umschaltbar auf 2×), gezeichnet vom selben C-Code wie die Firmware. Platz in der Vorschau anklicken, Belegung wählen (Sitzung, App, Kurzbefehl, Link oder frei), mit ⌘← / ⌘→ verschieben und mit „Am Mac testen“ (⌘T) genau so auslösen, wie das Board es täte. ⌘S speichert. Links unten steht, ob die Einstellung ungespeichert, nur lokal gespeichert oder auf dem Board bestätigt ist.
- **Fokus** (⌘2): Blocklänge und Fernbedienung des laufenden Blocks.
- **Ruhebild** (⌘3): Szene, Ruhezeit, „Bewegung reduzieren“, „Auf dem Deck zeigen“.
- **Zustand** (⌘4): Verbindung, letzter Wechsel mit Dauer, Berechtigungen des Agenten.

Einstellungen und Status liegen in `~/Library/Application Support/DiscoDesk/` (`deck.json`, `status.json`, `host-state.json`). Unbekannte Schlüssel in `deck.json` bleiben erhalten.

## Nicht stören während des Fokusblocks

Der Hostdienst schaltet „Nicht stören“ ein, sobald ein Fokusblock läuft (Pause und Kurze Pause zählen nicht), und wieder aus, wenn der Block pausiert, endet oder zurückgesetzt wird. Er schaltet nur aus, was er selbst eingeschaltet hat; ein von dir von Hand gesetzter Fokus bleibt unberührt. Dafür braucht er zwei Kurzbefehle, einmalig anlegen:

1. Kurzbefehle-App öffnen, ⌘N für einen neuen Kurzbefehl.
2. Namen exakt `Disco Desk Fokus an` vergeben, Aktion „Fokus festlegen“ hinzufügen und auf „Nicht stören“ · „Einschalten“ · „Bis zum Ausschalten“ stellen.
3. Zweiten Kurzbefehl `Disco Desk Fokus aus` mit derselben Aktion anlegen, aber „Ausschalten“.
4. Prüfen: `shortcuts run "Disco Desk Fokus an"` und `shortcuts run "Disco Desk Fokus aus"` im Terminal. macOS fragt beim ersten Lauf evtl. nach einer Freigabe.

Der Hostdienst prüft alle 5 Minuten, ob beide Kurzbefehle existieren, und meldet es in `status.json` unter `dnd` (`enabled`, `shortcuts`: `ok`/`missing`, `active`, `last_error`). Abschalten: `"focusDnd": false` in `deck.json` (Standard `true`).

## Build, Installation, Wiederherstellung

- Firmware: `uvx --from platformio==6.1.18 pio run -d firmware`. Bildschirmansichten ohne Hardware: `cc -O2 -Isrc tools/render.c -o render && ./render OUT` (im Ordner `firmware`).
- Mac-App: `mac/install-dev.sh` baut, signiert mit der lokalen Identität „Disco Desk Local“ (damit macOS die Berechtigungen über Neubauten hinweg behält) und startet den Agenten neu. `mac/build.sh` baut ohne Installation.
- Hostdienst: Python-Abhängigkeiten in `host/requirements.txt` (`pyphen` liefert die Silbentrennung der Kachelnamen; fehlt es, bleiben Titel ungetrennt), installieren mit `uv pip install --python "$HOME/Library/Application Support/DiscoDesk/env/bin/python" -r host/requirements.txt`; Neustart mit `launchctl kickstart -k gui/$(id -u)/de.disco-desk.host`.

Die aktuelle Firmware ist `firmware/disco-desk.bin`. Frühere Stände: `firmware/recovery/deck-v1.bin`, `firmware/recovery/deck-v2.bin` und das ursprüngliche Flash-Abbild `firmware/recovery/original-internal-flash.bin`. Vor dem Flashen den Hostdienst stoppen (`launchctl bootout gui/$(id -u)/de.disco-desk.host`), dann `st-flash --connect-under-reset --reset write DATEI 0x08000000`, danach den Dienst wieder laden (`launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/de.disco-desk.host.plist`). Flashen ändert keine Einstellungen; die liegen auf dem Mac.

Die Schrift ist Inter Medium unter der SIL Open Font License; die Glyphen sind eingecheckt und lassen sich mit `firmware/tools/make_font.py` neu erzeugen.
