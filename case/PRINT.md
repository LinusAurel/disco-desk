# Gehäuse drucken

Das Gehäuse ist ein geschlossener Keil aus zwei Teilen: der Schale und dem Bodenträger. Die Platine liegt auf vier Auflagen im Träger, der Träger rastet mit vier Federnasen in die Schale. Schrauben braucht es nicht. Das Display steht 40° zur Tischplatte, der USB-Anschluss (CN14) ist von hinten zugänglich.

## Dateien

| Datei | Inhalt |
|---|---|
| `disco-desk-h2c-petg.3mf` | Bambu-Studio-Projekt mit fertigem G-Code für den Bambu Lab H2C |
| `disco-desk.stl` | Schale und Träger in Drucklage, für andere Drucker und Slicer |
| `disco-desk.scad` | OpenSCAD-Modell; `part` wählt `plate`, `shell`, `carrier` oder `assembled` |

## Mit dem H2C

1. `disco-desk-h2c-petg.3mf` in Bambu Studio öffnen. Das Projekt ist für die linke 0,4-mm-Düse geslict.
2. Im Druckdialog muss unter „Left Nozzle“ PETG von der externen Spule („Ext“, „L“) stehen.
3. Texturierte PEI-Platte einlegen und drucken. Bambu Studio rechnet mit rund 6 h 45 min und 148 g PETG (0,16 mm, „High Quality“).

## Mit anderen Druckern

`disco-desk.stl` importieren und mit PETG bei 0,16 mm Schichthöhe slicen. Die vier Auflagen im Träger brauchen Baumstützen von der Druckplatte (zwei Kontaktlagen, rund 0,24 mm oberer Abstand). Die Naht der Schale gehört auf die Seite gegenüber dem USB-Ausschnitt.

## Zusammenbau

1. Stützen am Träger entfernen und die vier Auflagen säubern.
2. Platine mit dem Display nach unten in die Schale legen, CN14 zum USB-Ausschnitt.
3. Träger einsetzen, bis alle vier Nasen einrasten. Lösen lässt er sich über die vier Zugänge im Boden.
4. USB-Kabel an CN14 (ST-LINK) stecken.

Die Firmware dreht Bild und Touch um 180°, passend zur Einbaulage.
