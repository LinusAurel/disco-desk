# Disco Desk

Ein Touch-Display für den Schreibtisch, das neben dem Mac steht. Ein Tipp auf das Deck holt die App oder die Claude-Code- bzw. Codex-Sitzung nach vorn, an der du weiterarbeiten willst. Dazu kommen ein Fokus-Timer, eine Musikseite für Spotify und eine Uhr.

![Disco Desk neben einem MacBook auf dem Schreibtisch](case/desk-mockup.jpg)

Das Deck ist ein Entwicklungsboard von ST, das STM32F746G-DISCO, in einem gedruckten Keil. Es hängt per USB am Mac; die Oberfläche zeichnet die Firmware auf dem Board, den Rest erledigen ein Hostdienst und eine Mac-App.

## So sieht es aus

<table>
<tr><td width="50%"><img src="firmware/assets/screens/start.png" alt="Start: Kacheln für Apps, Sitzungen und Kurzbefehle; orange heißt „wartet auf dich“"><br><sub>Start: Kacheln für Apps, Sitzungen und Kurzbefehle; orange heißt „wartet auf dich“</sub></td><td width="50%"><img src="firmware/assets/screens/sessions.png" alt="Sitzungen: alle laufenden Claude-Code- und Codex-Sitzungen"><br><sub>Sitzungen: alle laufenden Claude-Code- und Codex-Sitzungen</sub></td></tr>
<tr><td width="50%"><img src="firmware/assets/screens/focus.png" alt="Fokus-Timer: Dauer wählen, starten, anhalten"><br><sub>Fokus-Timer: Dauer wählen, starten, anhalten</sub></td><td width="50%"><img src="firmware/assets/screens/break.png" alt="Pause: ein Vorschlag und die Sitzungen, die in der Zwischenzeit gewartet haben"><br><sub>Pause: ein Vorschlag und die Sitzungen, die in der Zwischenzeit gewartet haben</sub></td></tr>
<tr><td width="50%"><img src="firmware/assets/screens/music.png" alt="Musik: Spotify steuern"><br><sub>Musik: Spotify steuern</sub></td><td width="50%"><img src="firmware/assets/screens/clock.png" alt="Uhr, wenn das Deck nichts zu tun hat"><br><sub>Uhr, wenn das Deck nichts zu tun hat</sub></td></tr>
<tr><td width="50%"><img src="firmware/assets/screens/clock-words.png" alt="Uhr als Wortuhr"><br><sub>Uhr als Wortuhr</sub></td><td width="50%"><img src="firmware/assets/screens/start-day.png" alt="Tagfarben"><br><sub>Tagfarben</sub></td></tr>
</table>

## Was du brauchst

- **Board:** STM32F746G-DISCO (Platine MB1191B), mit fest verbautem 4,3-Zoll-Touchdisplay. Handbuch: [UM1907 bei ST](https://www.st.com/resource/en/user_manual/um1907-discovery-kit-for-stm32f7-series-with-stm32f746ng-mcu-stmicroelectronics.pdf).
- **Kabel:** USB-A auf Mini-B (oder USB-C auf Mini-B) zum Anschluss CN14, dem ST-LINK. Über dieses Kabel laufen Strom und Daten.
- **Gehäuse:** gedruckt aus PETG, siehe [case/PRINT.md](case/PRINT.md). Für den Bambu Lab H2C liegt ein fertig geslictes Projekt bei.
- **Mac** mit macOS 26 und den Xcode-Befehlszeilenwerkzeugen (`xcode-select --install`).
- **Homebrew-Pakete:** `brew install uv libusb stlink`.

## Einrichtung

1. **Firmware aufspielen.** Board per USB anschließen. `st-info --probe` muss das Board zeigen. Dann:

   ```bash
   st-flash --connect-under-reset --reset write firmware/disco-desk.bin 0x08000000
   ```

   Alternativ `firmware/disco-desk.bin` auf das Laufwerk „DIS_F746NG“ ziehen, das der ST-LINK im Finder zeigt.

2. **Python-Umgebung für den Hostdienst anlegen.**

   ```bash
   uv venv --python 3.13 "$HOME/Library/Application Support/DiscoDesk/env"
   ```

   ```bash
   uv pip install --python "$HOME/Library/Application Support/DiscoDesk/env/bin/python" -r host/requirements.txt
   ```

3. **Optional eine Signatur-Identität anlegen.** Ohne sie fragt macOS nach jedem Neubau der App die Berechtigungen neu ab. In der Schlüsselbundverwaltung › Zertifikatsassistent › Zertifikat erstellen: Name `Disco Desk Local`, Identitätstyp „Selbst signiertes Stammzertifikat“, Zertifikattyp „Codesignatur“.

4. **Mac-App bauen und Dienste anmelden.**

   ```bash
   mac/install-dev.sh
   ```

   Das legt `~/Applications/Disco Desk.app` an und meldet Helfer und Hostdienst bei macOS an. Der Hostdienst läuft direkt aus diesem Ordner; nach einem Verschieben des Repos das Skript erneut ausführen.

5. **Berechtigungen erteilen.** Die App unter „Zustand“ (⌘5) öffnen und den Hinweisen folgen: „Bedienungshilfen“ und „Automation › Terminal“ für den Helfer, für die Musikseite zusätzlich „Automation › Spotify“.

6. **Optional „Nicht stören“ einrichten**, siehe [unten](#nicht-stören-im-block).

Danach zeigt das Deck nach wenigen Sekunden die Uhr; ein Tipp öffnet die Startseite. Sitzungen erkennt der Hostdienst aus `~/.claude/sessions` (Claude Code) und `~/.codex` (Codex); Terminal-Sitzungen holt der Helfer in Terminal.app nach vorn.

## Am Deck

- **Start**: vier Kacheln, frei belegbar. Standard: die wichtigste Claude-Sitzung, die wichtigste Codex-Sitzung, Finder und Notizen. „Wichtigste“ heißt: wartend vor arbeitend vor fertig. Ein Tipp zeigt sofort „öffne …“; das Häkchen erscheint erst, wenn der Mac das Fenster vorn gesehen hat. Fehler zeigen die Abhilfe, z. B. „Mac gesperrt · Am Mac entsperren“ oder „Sitzung beendet · Tippen setzt fort“.
- **Sitzungen**: alle laufenden Claude-Code- und Codex-Sitzungen, die neuesten zuerst, dazu höchstens vier kürzlich beendete. Senkrecht wischen blättert; oben rechts steht die Seite.
- **Fokus**: eine große Zeit über einer Skala von 0 bis 90 min; Wischen oder Tippen auf der Skala stellt die Länge in 5-min-Schritten, „Starten“ beginnt den Block. Während des Blocks läuft derselbe Zeiger zurück zur Null, ein grauer Strich markiert die Startlänge. Anhalten und Weiter liegen links, „Fertig“ rechts schließt nach einer Sekunde Halten ab. Danach beginnt von selbst eine kurze Pause: ein wechselnder Satz und die Sitzungen, die währenddessen gewartet haben, direkt antippbar. Der Block läuft auf dem Board weiter, auch ohne Mac; startet das Board neu, setzt der Mac den Block mit der richtigen Restzeit fort.
- **Musik**: was Spotify am Mac gerade spielt, links das Cover (200 px), rechts Titel, Künstler, Album, eine Zeitskala mit gespielter und ganzer Länge und drei Tasten: Zurück, Wiedergabe/Pause, Weiter. Hinter dem Cover leuchtet ein ruhiger Schein in dessen Farben; er steht still, wenn die Musik pausiert oder „Bewegung reduzieren“ an ist. Die Seite erscheint nur, solange Spotify am Mac offen ist und einen Titel geladen hat; sonst springt das Wischen über sie hinweg. Ein Tipp aufs Cover holt Spotify am Mac nach vorn. Die Daten holt der Helfer per AppleScript, alle 1,5 s und sofort, wenn Spotify einen Wechsel meldet.
- **Aussehen**: hell am Tag und dunkel in der Nacht, der Wechsel folgt Sonnenauf- und -untergang am eingestellten Ort. Die Kacheln sind Tasten mit dem farbigen App-Icon oben rechts, der Zustand sitzt als Punkt an dessen Ecke (Orange wartet, Grün läuft). Sitzungen tragen das Icon von Claude oder Codex, Kurzbefehle das der Kurzbefehle-App, Links das der App, die sie öffnet.
- **Sperre**: Sperrst du den Mac, sperrt sich das Deck mit und zeigt nur noch die Uhr. Meldest du dich am Mac wieder an, gibt das Deck die Kacheln wieder frei.
- **Uhr** startet nach der eingestellten Zeit (Standard 2 min) oder per Wischen nach links von der letzten Seite. Spielt gerade Musik, bleibt die Musikseite stehen. Drei Zifferblätter: Bahnhofsuhr mit gelbem Sekundenzeiger, große Ziffern über einer Sekundenskala und eine Wortuhr auf die Minute genau („ES IST SECHZEHN NACH SECHS“); seitlich wischen wechselt das Zifferblatt, ein Tipp weckt das Deck. Während eines Fokusblocks steht die Restzeit unter der Uhr. „Bewegung reduzieren“ lässt den Sekundenzeiger springen statt gleiten und schaltet Überblendungen ab.
- **Navigation**: seitlich wischen wechselt die Seite, die Punkte unten zeigen, wo man ist; ein Tipp auf den Punktstreifen springt direkt.

Ein zweiter Tipp auf eine Kachel, die noch wechselt, wird ignoriert. Ohne Verbindung zeigt das Deck nach 8 s nur noch die Uhr mit dem Hinweis „getrennt“; Kacheln, Sitzungen und Musik brauchen den Mac und sind bis zum Wiederverbinden nicht erreichbar, das Zifferblatt lässt sich weiter wechseln. Uhrzeit und Datum hält das Board selbst in seiner eingebauten Uhr (RTC), auch über einen Neustart hinweg, solange es Strom hat; nach einem Stromausfall kennt es die Zeit erst wieder, wenn der Mac verbunden ist. Nach dem Wiederverbinden gleicht der Host Kacheln, Einstellungen und Uhrzeit automatisch ab; das Deck bleibt auf der Uhr, bis du tippst.

## Auf dem Mac

- **Überblick** (⌘1): Live-Vorschau des Decks (gezeichnet vom selben C-Code wie die Firmware, Seiten umschaltbar, „Aufs Deck“ zeigt sie dort), letzter Wechsel, Fokus heute und die Sitzungen, die auf dich warten, jede mit „Holen“. Ein Problem steht oben mit Lösung.
- **Startseite** (⌘2): die vier Kacheln. Ziel aus der Liste auf eine Kachel ziehen oder Kachel anklicken und rechts wählen (automatisch, Sitzung, App, Kurzbefehl, Link). Kacheln untereinander ziehen tauscht sie, ⌘← / ⌘→ verschiebt, ⌘⌫ leert, „Am Mac testen“ (⌘T) löst sie aus wie das Deck. Änderungen werden sofort gespeichert, ⌘Z macht sie rückgängig.
- **Fokus** (⌘3): Block mit einem Tipp starten (15, 25, 50 oder 90 min, ⌥1–4), anhalten, fertig, Pause. Daneben die Zeit von heute und „Nicht stören“ mit Einrichtungshilfe für die beiden Kurzbefehle.
- **Uhr** (⌘4): das Zifferblatt (Zeiger, Ziffern oder Wortuhr, ← / →), wann die Uhr erscheint, „Bewegung reduzieren“, „Jetzt aufs Deck“. Wischt du am Deck das Zifferblatt weiter, übernimmt die App das.
- **Zustand** (⌘5): Hostdienst, Deck, Abgleich, Helfer, Bedienungshilfen, Automation und Kurzbefehle, jeweils mit einer Lösung.
- **Darstellung** (⌘6 oder ⌘,): Tag und Nacht (automatisch nach Sonnenstand, immer Tag, immer Nacht) und der Ort für Sonnenauf- und -untergang. Die App selbst folgt der Tageszeit. Unter „App anzeigen“: im Dock, in der Menüleiste oder beides.

Einstellungen und Status liegen in `~/Library/Application Support/DiscoDesk/` (`deck.json`, `status.json`, `host-state.json`). Unbekannte Schlüssel in `deck.json` bleiben erhalten.

## Nicht stören im Block

Der Hostdienst schaltet „Nicht stören“ ein, sobald ein Block läuft (die Pause zählt nicht), und wieder aus, wenn der Block angehalten wird, endet oder zurückgesetzt wird. Er schaltet nur aus, was er selbst eingeschaltet hat; ein von dir von Hand gesetzter Fokus bleibt unberührt. Dafür braucht er zwei Kurzbefehle, einmalig anlegen:

1. Kurzbefehle-App öffnen, ⌘N für einen neuen Kurzbefehl.
2. Namen exakt `Disco Desk Fokus an` vergeben, Aktion „Fokus festlegen“ hinzufügen und auf „Nicht stören“ · „Einschalten“ · „Bis zum Ausschalten“ stellen.
3. Zweiten Kurzbefehl `Disco Desk Fokus aus` mit derselben Aktion anlegen, aber „Ausschalten“.
4. Prüfen: `shortcuts run "Disco Desk Fokus an"` und `shortcuts run "Disco Desk Fokus aus"` im Terminal. macOS fragt beim ersten Lauf evtl. nach einer Freigabe.

Der Hostdienst prüft alle 5 Minuten, ob beide Kurzbefehle existieren, und meldet es in `status.json` unter `dnd` (`enabled`, `shortcuts`: `ok`/`missing`, `active`, `last_error`). Abschalten: `"focusDnd": false` in `deck.json` (Standard `true`).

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
| wartet · arbeitet · fertig | Zustand einer Sitzung, in dieser Rangfolge |
| Musik | die Seite mit dem, was Spotify am Mac spielt |
| Cover | das Albumbild auf der Musikseite; kommt nur über die Debug-Verbindung (ST-LINK) aufs Deck |
| Einstellungspfade | mit „›“, z. B. „Automation › Terminal“ |

## Aufbau

- **Firmware** (`firmware/`) zeichnet die Oberfläche, zählt den Fokusblock und meldet Tipps. Das Display ist im Keil um 180° gedreht eingebaut; Bild und Touch sind passend gedreht.
- **Hostdienst** (`host/deck.py`, launchd `de.disco-desk.host`) spricht über den ST-LINK mit dem Board, liest Claude- und Codex-Sitzungen und leitet Tipps weiter. `host/deckctl.py` ist das Testwerkzeug dazu.
- **Mac-App** (`mac/`, installiert als `~/Applications/Disco Desk.app`) ist der Deck-Editor. Mit `--agent` läuft sie zusätzlich als Hintergrund-Agent (launchd `de.disco-desk.agent`), den Helfer, der Apps und Terminal-Tabs nach vorn holt und erst nach geprüftem Erfolg „ok“ meldet. Nur der Helfer braucht die macOS-Berechtigungen.
- **Gehäuse** (`case/`): OpenSCAD-Modell, STL und Bambu-Projekt, siehe [case/PRINT.md](case/PRINT.md).

## Entwicklung

- Firmware bauen: `uvx --from platformio==6.1.18 pio run -d firmware`. Das Ergebnis liegt unter `firmware/.pio/build/desk/firmware.bin`.
- Bildschirmansichten ohne Hardware: im Ordner `firmware` `cc -O2 -Isrc tools/render.c -o render && ./render OUT` (`OUT` muss existieren). Mit `DECK_ICONS=ORDNER` liest es App-Icons als `NAME.rgba` (26 × 26 px, RGBA).
- Mac-App ohne Installation bauen: `mac/build.sh [ZIEL.app]`. `mac/install-dev.sh` signiert mit der Identität „Disco Desk Local“ aus dem Anmelde-Schlüsselbund oder aus einem eigenen Schlüsselbund in `$DISCO_SIGNING_DIR` (Standard `~/Library/Application Support/DiscoDesk/signing`), sonst ad hoc.
- Hostdienst neu starten: `launchctl kickstart -k gui/$(id -u)/de.disco-desk.host`. `pyphen` liefert die Silbentrennung der Kachelnamen, `pyobjc-framework-Cocoa` die App-Icons; fehlt eines, bleiben Titel ungetrennt bzw. zeigen die Kacheln nur die Zustandslampe.
- Flashen bei laufendem Hostdienst: erst `launchctl bootout gui/$(id -u)/de.disco-desk.host`, dann flashen, danach `"$HOME/Applications/Disco Desk.app/Contents/MacOS/DiscoDesk" --register` und nach etwa 8 s mit `host/deckctl.py '{"cmd":"send","line":"PING"}'` prüfen. Flashen ändert keine Einstellungen; die liegen auf dem Mac.
- Das USB-Laufwerk „DIS_F746NG“ des ST-LINK meldet der Hostdienst gleich nach dem Einstecken ab, damit macOS beim Trennen nicht warnt. Dauerhaft abschalten lässt es sich mit dem ST-Werkzeug STSW-LINK007 („Change Type“ auf „STM32 Debug + VCP“).
- Protokoll zwischen Mac und Deck: [firmware/PROTOCOL.md](firmware/PROTOCOL.md).
- Schrift: Mona Sans unter der SIL Open Font License (`firmware/tools/fonts/`), Text in normaler Breite, Ziffern im breitesten, leichtesten Schnitt. Die Glyphen sind eingecheckt und lassen sich mit `uv run --with pillow python firmware/tools/make_font.py` neu erzeugen.

## Lizenz

Software und Firmware stehen unter der [MIT-Lizenz](LICENSE), die Gehäusedateien in `case/` unter [CC BY-SA 4.0](case/LICENSE). Die Schrift Mona Sans steht unter der [SIL Open Font License](firmware/tools/fonts/OFL.txt).
