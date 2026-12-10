# Disco-Desk

Die Datei triangle.scad erzeugt den Dreieckskeil. Mit engraved = true entsteht die 0,55 mm tiefe Gravur. Beide H2C-Projekte enthalten Schale und Boden auf einer Platte. Die kompakte Fassung liegt separat unter versions/straight-back im Projekt.

## Lautsprecher und Wärme

Als Nachrüstteil ist ein austauschbarer Boden mit Halter an den beiden Laschen und verdecktem Schallaustritt vorgesehen. Die vorliegenden Böden sind geschlossen. Für den Halter fehlen Außenmaße, Bautiefe und Lochabstand des Lautsprechers. Vor der Konstruktion den Platz unter der schrägen Platine, den Hub der Membran und den Kabelweg prüfen. Vor dem Anschluss Nennimpedanz, Belastbarkeit, Steckertyp und Belegung mit dem Board abgleichen. JP3 und JP4 führen den rechten und linken Lautsprecherausgang. Quelle: [ST UM1907](https://www.st.com/resource/en/user_manual/um1907-discovery-kit-with-stm32f746ng-mcu-stmicroelectronics.pdf#page=20).

Für den Betrieb als Touchdisplay ist zunächst eine geschlossene Außenhaut vorgesehen. Eine Messung unter Dauerlast bei maximal vorgesehener Helligkeit steht aus.

## Vor dem Druck

Nach Auswahl der Fassung soll ein unabhängiger Review über die Claude CLI mit Opus 5.5 erfolgen. Zu prüfen sind insbesondere Boardrevision, Display- und Flexkabelfreiraum, USB-Einsteckweg, Rastung, Drucklage, PLA unter Dauerlast sowie die tatsächlich für den H2C exportierte Druckplatte.

## Ideen für Version 2

Die [Einsatzstudie](control-insert-options.jpg) zeigt dieselbe Position unter dem Display mit schwarzer Blindkappe oder drei Tastenkappen. Ein vereinfachter Prüfkörper von 52 × 10 × 8 mm hinter der Front überschnitt sich im CAD weder mit Boden noch mit Platinen- oder Cinch-Kontur. Bei 10 mm Tiefe beginnt die Überschneidung mit der Cinch-Kontur. Führung, Verriegelung, Schalter, Verdrahtung und Software sind offen. Die drei vorhandenen Druckprojekte enthalten die ursprünglichen Fronten.

Die [Kamerastudie](camera-study.jpg) vergleicht zwei optische Positionen. Objektivdurchmesser und Einbautiefe dienen der Illustration. Oben bleibt der Bereich für Tasten frei. Dort sind Display-Flexleitung, Ethernet-Buchse, Sichtfeld und Biegeradius des Kabels zu prüfen. Das vorhandene MB1897B führt MIPI CSI-2 auf einen 15-poligen Anschluss. Der 30-polige Anschluss P1 des F746 erwartet paralleles DCMI. Für das vorhandene Modul wäre eine aktive Umsetzung erforderlich. Ein für P1 geeignetes Kameramodul ist die einfachere Option. Quellen: [Schaltplan MB1897B](https://www.st.com/resource/en/schematic_pack/mb1897-csi-b01-schematic.pdf#page=2), [P1 im UM1907](https://www.st.com/resource/en/user_manual/um1907-discovery-kit-with-stm32f746ng-mcu-stmicroelectronics.pdf#page=24).
