# Disco Desk V4 · Entwurf zur Freigabe

Der Keil bleibt geschlossen und ohne Gravur. Der USB-Anschluss bleibt von außen zugänglich. Die Vorschau zeigt CAD-Geometrie mit einem angedeuteten Display. Die Oberflächen des Druckteils werden darin nicht simuliert.

| Profil | Display zur Tischplatte | Tiefe | Unterer Rahmen entlang der Front |
|---|---:|---:|---:|
| V3 als Referenz | 35° | 145 mm | 49 mm |
| A · Flacher Keil | 35° | 138 mm | 41 mm |
| B · Kompakter Keil | 40° | 132 mm | 34 mm |
| C · Symmetrischer Keil | 46° | 149 mm | 27 mm |

Der Rahmen ist in der Mitte vom unteren Rand der Displayöffnung bis zum Ende der ebenen Front gemessen. Empfehlung B kombiniert eine kürzere Front mit der kleinsten Standtiefe. Bei C haben die vordere und hintere Hauptfläche denselben Winkel zur Tischplatte. Dieser Verlauf legt den Platz für die rückwärtigen Anschlüsse weiter nach hinten.

## Basis für den nächsten Druck

Beim V3-Druck blockierte die beschädigte Vorderkante links den Bodenträger. Die rechte Seite war sauber und der Träger saß so weit eingerastet wie möglich. Die lange Linie neben USB entstand beim Druck ohne mechanische Belastung.

- **Bodenträger und Rastung (1, 3).** Seitliches Nennspiel am umlaufenden Sitz von 0,40 auf 0,80 mm pro Seite erhöht. Die Einführkante der Schale und die untere Trägerkante sind angefast. Die Rastung führt weiterhin über die vorgesehenen inneren Rastpunkte. Beim Zusammenbau sind Fuge, Sitz und Demontage zu prüfen.
- **Platinenauflagen (2).** Die Auflagegeometrie dient als Referenz. In der Druckvorschau gezielte Stützen am Träger für die geschädigten Überhänge prüfen. Nach dem Druck die vier Auflagen mit der echten Platine kontrollieren.
- **USB (4, 5).** Öffnung für die Metallzunge beibehalten, den Materialbereich hinter der Mulde breiter ausgeführt. Beim neuen Slicing die Naht aus der Öffnung und den großen Sichtflächen legen. Den vollständigen Steckweg mit dem vorhandenen Kabel prüfen.
- **Display (6).** Die äußere Fase um insgesamt 0,8 mm geöffnet. Das innere Fenster bleibt bei 99 × 57,8 mm. Sitz, freie Bildfläche und Berührung in den Ecken am montierten Gerät prüfen.
- **Sichtflächen (7–9).** Die Rundung läuft über einen gleichmäßigen Radius. Für die Druckfreigabe Druckbahnen an der linken Vorderkante, die erste Frontlage, die Naht und Überhänge in Bambu Studio prüfen. Die Oberflächenqualität lässt sich am realen PETG-Druck beurteilen.

OpenSCAD exportierte Schale und Träger für alle drei Profile als geschlossene Volumenkörper. Die digitale Schnittprüfung von Schale und Träger in Einbaulage ergab bei allen drei Profilen 0 mm³ Überlappung. Das Modell öffnet standardmäßig B in Druckorientierung. Der STL-Entwurf enthält die beiden Teile von B. Physische Passung und neues Druckprofil bleiben vor der endgültigen Abnahme offen.
