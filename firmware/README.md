# Disco Desk

Das Display ist für den Keil mit USB an der Rückseite ausgerichtet. Die native Mac-App liegt unter `~/Applications/Disco Desk.app`. Der USB-Dienst startet bei der Anmeldung und läuft auch bei geschlossenem Appfenster. Der Mac muss für Live-Sitzungen und Kurzbefehle wach sein.

## Am Display

- **Atelier** zeigt Codex, Claude Code, Muse und die Hauptaktion (standardmäßig Bambu Studio). Die Uhr und der Status stammen vom Mac. Muse zeigt neue macOS-Mitteilungen.
- **Wechsel** im Kopfbereich oder ein senkrechter Wisch schaltet zwischen Übersicht, vier Codex-Chats, vier Claude-Sitzungen und vier Aktionstasten. Ein Tipp auf eine belegte Kachel öffnet das Ziel. Codex nutzt Chat-Links, Claude versucht den passenden Tab in Apple Terminal zu aktivieren.
- **Fokus** läuft auch ohne Mac, solange die Platine Strom hat. Die linke Taste startet und pausiert. Die rechte wechselt vor dem Start die Dauer. Während einer Sitzung muss sie zum Zurücksetzen kurz gehalten werden. Nach Abschluss lässt sich eine fünfminütige Pause starten.
- **System** zeigt Verbindung und CPU-Auslastung des Mac und startet die Ambient-Ansicht. Sie startet auch nach der eingestellten Ruhezeit. Die erste Berührung weckt nur das Deck.

## Auf dem Mac

Unter **Tasten** lassen sich die vier Aktionstasten benennen und macOS-Kurzbefehlen zuweisen. Ein leerer Kurzbefehl verwendet die jeweilige Standard-App. Unter **Ambient** zeigt die App dieselben animierten Szenen wie die Firmware. „Auf dem Deck zeigen“ speichert und öffnet die gewählte Szene. Fokusdauer und Ruhezeit lassen sich ohne Flashen ändern. Die App bestätigt die Übernahme anhand der vom Board zurückgesendeten Einstellungsrevision.

## Build und Wiederherstellung

Die Firmware lässt sich mit `pio run -d firmware` erstellen. Die Schrift ist Inter Medium unter der SIL Open Font License. Die generierten Glyphen sind eingecheckt. Zur Neugenerierung dient `firmware/tools/make_font.py` mit Pillow und einer lokalen Inter-Medium-Schriftdatei.

`mac/build.sh` baut und signiert die Mac-App lokal. Der Mac-Dienst verwendet die Bibliotheken in `host/requirements.txt`. Das Board bietet über denselben ST-LINK-Port eine USB-Schnittstelle für den Datenaustausch im laufenden Betrieb und eine serielle Rückfallebene. Der Dienst installiert keine Firmware. Einstellungen und Status liegen in `~/Library/Application Support/DiscoDesk/`.

Die aktuelle Firmware ist `firmware/disco-desk.bin`. Das erste Deck ist als `firmware/recovery/deck-v1.bin` gesichert, das ursprüngliche interne Flash-Abbild als `firmware/recovery/original-internal-flash.bin`. Vor manuellem Flashen den USB-Dienst stoppen. Ein Wiederherstellen mit `st-flash --connect-under-reset --reset write DATEI 0x08000000` ersetzt die laufende Firmware.
