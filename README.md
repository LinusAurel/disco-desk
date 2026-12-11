# Disco Desk

Ein Tipp auf das Deck holt die App oder die Claude-Code-Sitzung nach vorn, an der du weiterarbeiten willst. Das Display ist für den Keil mit USB an der Rückseite um 180° gedreht eingebaut; Bild und Touch sind passend gedreht.

## Ordner

- `firmware/`: Firmware für das Board, [Protokoll](firmware/PROTOCOL.md), Schrift, Wiederherstellungs-Abbilder.
- `host/`: Hostdienst `deck.py` und Testwerkzeug `deckctl.py`.
- `mac/`: Mac-App (SwiftUI), `build.sh`, `install-dev.sh`.
- `versions/`: Gehäuse-Stände. Aktuell `versions/triangle-v4/` (Variante B2, Druckanleitung [PRINT-B2.md](versions/triangle-v4/PRINT-B2.md)); ältere Stände bleiben zum Vergleich. `variants/` und [mechanical-review.md](mechanical-review.md) sind Studien dazu.
- Handbuch des Boards: `UM1907-STM32F746G-DISCO.pdf`; erster Bauplan: `disco-tisch-display-bauplan.pdf`.

## Begriffe

App, Deck und Meldungen benutzen dieselben Wörter:

| Begriff | Bedeutung |
|---|---|
| Deck | das Board mit Display auf dem Tisch |
| Hostdienst | `host/deck.py`, verbindet Deck und Mac |
| Helfer | die Mac-App im Hintergrund (`--agent`), holt Fenster nach vorn |
| verbunden / getrennt | Zustand der USB-Verbindung, für Deck und Mac gleich |
| Kachel, Ziel | Feld auf der Startseite und was es öffnet (Sitzung, App, Kurzbefehl, Link) |
| Block | eine Fokuseinheit; „anhalten“ und „weiter“ unterbrechen ihn |
| Pause | nur die kurze Erholung nach einem Block |
| Wartet · Arbeitet · Fertig | Zustand einer Sitzung, in dieser Rangfolge |
| Musik | die Seite mit dem, was Spotify am Mac spielt: Cover, Titel, Zeitskala, Zurück, Wiedergabe/Pause, Weiter |
| Cover | das Albumbild auf der Musikseite; kommt nur über die Debug-Verbindung (ST-LINK) aufs Deck |
| Einstellungspfade | mit „›“, z. B. „Automation › Terminal“ |

## Teile

Drei Teile arbeiten zusammen:

- **Firmware** (`firmware/`) zeichnet die Oberfläche, zählt den Fokusblock und meldet Tipps.
- **Hostdienst** (`host/deck.py`, launchd `de.disco-desk.host`) spricht über den ST-LINK mit dem Board, liest Claude- und Codex-Sitzungen und leitet Tipps weiter.
- **Mac-App** (`~/Applications/Disco Desk.app`) ist der Deck-Editor. Mit `--agent` läuft sie zusätzlich als Hintergrund-Agent (launchd `de.disco-desk.agent`), den Helfer, der Apps und Terminal-Tabs nach vorn holt und erst nach geprüftem Erfolg „ok“ meldet. Nur der Agent braucht die macOS-Berechtigungen „Bedienungshilfen“ und „Automation › Terminal“, für die Musikseite außerdem „Automation › Spotify“.

## Am Deck

- **Start**: vier Kacheln, frei belegbar. Standard: die wichtigste Claude-Sitzung, die wichtigste Codex-Sitzung, Bambu Studio, Muse. „Wichtigste“ heißt: wartend vor arbeitend vor fertig. Ein Tipp zeigt sofort „öffne …“; das Häkchen erscheint erst, wenn der Mac das Fenster vorn gesehen hat. Fehler zeigen die Abhilfe, z. B. „Mac gesperrt · Am Mac entsperren“ oder „Sitzung beendet · Tippen setzt fort“.
- **Sitzungen**: alle laufenden Claude-Code- und Codex-Sitzungen, die neuesten zuerst, dazu höchstens vier kürzlich beendete. Senkrecht wischen blättert; oben rechts steht die Seite.
- **Fokus**: eine große Zeit über einer Skala von 0 bis 90 min; Wischen oder Tippen auf der Skala stellt die Länge in 5-min-Schritten, „Starten“ beginnt den Block. Während des Blocks läuft derselbe Zeiger zurück zur Null, ein grauer Strich markiert die Startlänge. Anhalten und Weiter liegen links, „Fertig“ rechts schließt nach einer Sekunde Halten ab. Danach beginnt von selbst eine kurze Pause: ein wechselnder Satz und die Sitzungen, die währenddessen gewartet haben, direkt antippbar. Der Block läuft auf dem Board weiter, auch ohne Mac; startet das Board neu, setzt der Mac den Block mit der richtigen Restzeit fort.
- **Musik**: was Spotify am Mac gerade spielt, links das Cover (200 px), rechts Titel, Künstler, Album, eine Zeitskala mit gespielter und ganzer Länge und drei Tasten: Zurück, Wiedergabe/Pause, Weiter. Hinter dem Cover leuchtet ein ruhiger Schein in dessen Farben; er steht still, wenn die Musik pausiert oder „Bewegung reduzieren“ an ist. Die Seite erscheint nur, solange Spotify am Mac offen ist und einen Titel geladen hat; sonst springt das Wischen über sie hinweg. Ein Tipp aufs Cover holt Spotify am Mac nach vorn, auch aus dem Dock oder mit geschlossenem Fenster. Die Daten holt der Helfer per AppleScript, alle 1,5 s und sofort, wenn Spotify einen Wechsel meldet; dafür braucht er „Automation › Spotify“.
- **Aussehen**: „Braun“, hell am Tag und dunkel in der Nacht, und wechselt bei Sonnenauf- und -untergang am eingestellten Ort; die Kacheln sind Tasten mit dem farbigen App-Icon oben rechts, der Zustand sitzt als Punkt an dessen Ecke (Orange wartet, Grün läuft). Sitzungen tragen das Icon von Claude oder Codex, Kurzbefehle das der Kurzbefehle-App, Links das der App, die sie öffnet.
- **Sperre**: Sperrst du den Mac, sperrt sich das Deck mit und zeigt nur noch die Uhr; Tippen und Wischen holen die Kacheln nicht zurück. Meldest du dich am Mac wieder an, gibt das Deck sie wieder frei.
- **Uhr** startet nach der eingestellten Zeit (Standard 2 min) oder per Wischen nach links von der letzten Seite. Spielt auf der Musikseite gerade Musik, bleibt sie stehen, statt zur Uhr zu wechseln. Drei Zifferblätter: Bahnhofsuhr mit gelbem Sekundenzeiger, große Ziffern über einer Sekundenskala und eine Wortuhr auf die Minute genau („ES IST SECHZEHN NACH SECHS“, „SIEBEN VOR HALB ACHT“); seitlich wischen wechselt das Zifferblatt, ein Tipp weckt das Deck. Während eines Fokusblocks steht die Restzeit unter der Uhr. „Bewegung reduzieren“ lässt den Sekundenzeiger springen statt gleiten und schaltet Überblendungen ab.
- **Navigation**: seitlich wischen wechselt die Seite, die Punkte unten zeigen, wo man ist; ein Tipp auf den Punktstreifen springt direkt.

Ein zweiter Tipp auf eine Kachel, die noch wechselt, wird ignoriert. Ohne Verbindung zeigt das Deck nach 8 s „getrennt“ und meldet Tipps sofort als „Mac getrennt“. Nach dem Wiederverbinden gleicht der Host Kacheln und Einstellungen automatisch ab.

## Auf dem Mac

- **Überblick** (⌘1): Live-Vorschau des Decks (gezeichnet vom selben C-Code wie die Firmware, Seiten umschaltbar, „Aufs Deck“ zeigt sie dort), letzter Wechsel, Fokus heute und die Sitzungen, die auf dich warten, jede mit „Holen“. Ein Problem steht oben mit Lösung.
- **Startseite** (⌘2): die vier Kacheln. Ziel aus der Liste auf eine Kachel ziehen oder Kachel anklicken und rechts wählen (automatisch, Sitzung, App, Kurzbefehl, Link). Kacheln untereinander ziehen tauscht sie, ⌘← / ⌘→ verschiebt, ⌘⌫ leert, „Am Mac testen“ (⌘T) löst sie aus wie das Deck. Änderungen werden sofort gespeichert, ⌘Z macht sie rückgängig.
- **Fokus** (⌘3): Block mit einem Tipp starten (15, 25, 50 oder 90 min, ⌥1–4), anhalten, fertig, Pause. Daneben die Zeit von heute und „Nicht stören“ mit Einrichtungshilfe für die beiden Kurzbefehle.
- **Uhr** (⌘4): das Zifferblatt (Zeiger, Ziffern oder Wortuhr, ← / →), wann die Uhr erscheint, „Bewegung reduzieren“, „Jetzt aufs Deck“. Wischt du am Deck das Zifferblatt weiter, übernimmt die App das.
- **Darstellung** (⌘6 oder ⌘,): Tag und Nacht (automatisch nach Sonnenstand, immer Tag, immer Nacht) und der Ort für Sonnenauf- und -untergang. Die App selbst folgt der Tageszeit. Unter „App anzeigen“: im Dock, in der Menüleiste (Fenster öffnen, Fokus starten und beenden, Beenden) oder beides.
- **Zustand** (⌘5): Hostdienst, Deck, Abgleich, Helfer, Bedienungshilfen, Automation und Kurzbefehle, jeweils mit einer Lösung.

Einstellungen und Status liegen in `~/Library/Application Support/DiscoDesk/` (`deck.json`, `status.json`, `host-state.json`). Unbekannte Schlüssel in `deck.json` bleiben erhalten.

## Nicht stören im Block

Der Hostdienst schaltet „Nicht stören“ ein, sobald ein Block läuft (die Pause zählt nicht), und wieder aus, wenn der Block angehalten wird, endet oder zurückgesetzt wird. Er schaltet nur aus, was er selbst eingeschaltet hat; ein von dir von Hand gesetzter Fokus bleibt unberührt. Dafür braucht er zwei Kurzbefehle, einmalig anlegen:

1. Kurzbefehle-App öffnen, ⌘N für einen neuen Kurzbefehl.
2. Namen exakt `Disco Desk Fokus an` vergeben, Aktion „Fokus festlegen“ hinzufügen und auf „Nicht stören“ · „Einschalten“ · „Bis zum Ausschalten“ stellen.
3. Zweiten Kurzbefehl `Disco Desk Fokus aus` mit derselben Aktion anlegen, aber „Ausschalten“.
4. Prüfen: `shortcuts run "Disco Desk Fokus an"` und `shortcuts run "Disco Desk Fokus aus"` im Terminal. macOS fragt beim ersten Lauf evtl. nach einer Freigabe.

Der Hostdienst prüft alle 5 Minuten, ob beide Kurzbefehle existieren, und meldet es in `status.json` unter `dnd` (`enabled`, `shortcuts`: `ok`/`missing`, `active`, `last_error`). Abschalten: `"focusDnd": false` in `deck.json` (Standard `true`).

## Build, Installation, Wiederherstellung

- Firmware: `uvx --from platformio==6.1.18 pio run -d firmware`. Bildschirmansichten ohne Hardware: `cc -O2 -Isrc tools/render.c -o render && ./render OUT` im Ordner `firmware` (`OUT` muss existieren).
- Mac-App: `mac/install-dev.sh` baut, signiert mit der lokalen Identität „Disco Desk Local“ (damit macOS die Berechtigungen über Neubauten hinweg behält) und startet den Agenten neu. `mac/build.sh` baut ohne Installation.
- Dienste: Helfer und Hostdienst liegen als Startdateien in der App (`Contents/Library/LaunchAgents`); `mac/install-dev.sh` meldet sie bei macOS an, die Anmeldeobjekte zeigen sie unter dem einen Eintrag „Disco Desk“.
- Hostdienst: Python-Abhängigkeiten in `host/requirements.txt` (`pyphen` liefert die Silbentrennung der Kachelnamen, `pyobjc-framework-Cocoa` die App-Icons; fehlt eines, bleiben Titel ungetrennt bzw. zeigen die Kacheln nur die Zustandslampe), installieren mit `uv pip install --python "$HOME/Library/Application Support/DiscoDesk/env/bin/python" -r host/requirements.txt`; Neustart mit `launchctl kickstart -k gui/$(id -u)/de.disco-desk.host`. Der Hostdienst meldet das USB-Laufwerk „DIS_F746NG“ des ST-LINK gleich nach dem Einstecken ab, damit macOS beim Trennen nicht warnt; den Namen legt die ST-LINK-Firmware fest. Auf dem Board am Schreibtisch ist das Laufwerk ganz abgeschaltet (ST-Werkzeug STSW-LINK007, „Change Type“ auf „STM32 Debug + VCP“); das Abmelden bleibt für ein frisches Board.

Die aktuelle Firmware ist `firmware/disco-desk.bin`. Frühere Stände: `firmware/recovery/deck-v1.bin`, `firmware/recovery/deck-v2.bin` und das ursprüngliche Flash-Abbild `firmware/recovery/original-internal-flash.bin`. Vor dem Flashen den Hostdienst stoppen (`launchctl bootout gui/$(id -u)/de.disco-desk.host`), dann `st-flash --connect-under-reset --reset write DATEI 0x08000000`, danach den Dienst wieder anmelden (`"$HOME/Applications/Disco Desk.app/Contents/MacOS/DiscoDesk" --register`). Flashen ändert keine Einstellungen; die liegen auf dem Mac.

Die Schrift ist Mona Sans unter der SIL Open Font License (`firmware/tools/fonts/`): Text in normaler Breite, Ziffern im breitesten, leichtesten Schnitt. Die Glyphen sind eingecheckt und lassen sich mit `uv run --with pillow python firmware/tools/make_font.py` neu erzeugen.

## Protokoll und Tests

Die Zeilen zwischen Mac und Deck und das Testwerkzeug `host/deckctl.py` stehen in [firmware/PROTOCOL.md](firmware/PROTOCOL.md). Flashen: Hostdienst stoppen, `st-info --serial` muss `066CFF535748775187141415` zeigen, flashen, Dienst wieder laden, nach etwa 8 s mit `PING` prüfen.

## Offen

- Kurzbefehle „Disco Desk Fokus an“ und „Disco Desk Fokus aus“ anlegen (Einrichtungshilfe unter „Fokus“ in der App).
- Echte Wechseltests mit Bambu Studio (nie beenden, ungesicherte Arbeit) und Claude Code im Terminal, Aufnahme, Schlafen und Aufwachen, Anmeldeobjekte prüfen.
- Silbentrennung trennt manchmal unschön („Produktentscheidun-gen“).
- Die beiden Bambu-Projekte in `versions/` wurden in Bambu Studio neu gespeichert, ohne fertigen Druckauftrag; vor dem Druck neu slicen.
- Braun-Pausenskala: Zeiger am Anfang wirkt klobig.
