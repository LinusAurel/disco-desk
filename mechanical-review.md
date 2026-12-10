# Mechanischer Review vor dem Erstdruck

Claude CLI, Opus 5.5, Denkstufe medium. Umfang: gespeicherte Varianten 1, 2 und 3. Der vollständige Bericht des Reviewers folgt unten.

## Gegenprüfung an den exportierten Dateien

- Im mittleren Längsschnitt der Dreiecks-STL endet die vordere Schalenlippe bei z = 4,52 mm. Der Boden reicht bis z = 3,40 mm. Damit ist der vordere Spalt von rund 1,1 mm in diesem Schnitt bestätigt. Seine Breite über die gesamte Front und die Federwirkung wurden nicht gemessen.
- Für alle drei 3MF-Dateien wurden die ZIP-Integrität und die eingebetteten H2C-Druckbahnen geprüft. Jede Platte enthält 415 Schichten. Die Zeiten sind 3:52, 4:07 und 4:08, die Materialschätzungen rund 135,4, 146,1 und 146,2 g.
- 8 mm Hakenbreite und 12 mm Taschenlänge stimmen. ±2 mm ist das rechnerische Spiel dieses Merkmals allein. Der tatsächliche Versatz im montierten Gerät ist unbekannt. Die Lage sollte unabhängig von Buchse und Display mechanisch bestimmt werden.
- Im bisherigen Kollisionsmodell ist der Abstandshalter-Ø 7,8 mm angenommen, der Sitz-Ø beträgt 9,1 mm. Das entspricht 0,65 mm radialem Spiel. Der vom Reviewer beispielhaft verwendete Ø von 5 mm ist kein vermessenes Boardmaß. Die 15 mm Höhe und das Boardmaß sind in der ST-Zeichnung dokumentiert.
- Die thermischen Zahlen und Kraftschätzungen im Agentenbericht sind unbestätigt. Eine Prüfung am realen Board fehlt. Die Schnittstelle der Kamera und die zwei Konzeptbilder sind separat in der README unter variants/triangle dokumentiert.

## Originalbericht von Opus 5.5

## Urteil

Keine der drei Varianten ist ohne Änderung druckreif. Option 1 ist die beste Basis. Vor dem Erstdruck müssen zwei Konstruktionsfehler behoben und vier Maße am echten Board gemessen werden. Option 2 hat zusätzlich einen offenen Schlitz über die ganze Front. Option 3 hat dieselben Probleme wie Option 2 und dazu eine Gravur, die vermutlich nicht lesbar wird.

Gerendert wurde nichts, weil OpenSCAD und Bash nicht verfügbar waren. Alle Maße stammen aus Handrechnung am Quelltext.

## Findings nach Priorität

**1. Kritisch: Die Schale ist gegenüber dem Boden nicht in y-Richtung zentriert** (Beleg)
- Der Clip ist 8 mm breit, die Tasche 12 mm lang (`cube([1.62,12,4])`, beide Dateien Z.~74). Damit hat die Schale ±2 mm Spiel. Sie liegt nur flach auf der Bodenplatte bei z 3,4 und hat sonst keine Führung.
- Folge: Verschiebt sich die Schale um 2 mm, wandert die USB-Innenhaut (y_b 41,25–42,25) um rund 1,6 mm auf das Board zu. Bei angenommener Board-Kante y_b 40 bleiben nur 1,25 mm Abstand, also drückt die Haut auf die Platine oder auf CN14. Auch der Fensterrand hat zum aktiven Displaybereich nur etwa 2 mm Rand pro Seite.
- Abhilfe: Taschenlänge auf Clipbreite + 0,3 mm verkleinern. Alternativ eine umlaufende Zentrierlippe oder zwei Stifte an der Trennfuge vorsehen.

**2. Hoch: Das Board ist in y-Richtung nicht formschlüssig gehalten** (Beleg plus Annahme zu μ)
- Die Abstandshalter stecken lose in Ø9,1-mm-Bohrungen (`r4.55`). Das Board liegt nur auf 1,05 mm breiten Ringen auf. Bei 35° Neigung und der Reibung PLA/FR4 rutscht es hangabwärts um (9,1 − Ø Abstandshalter)/2, bei Ø5 mm also etwa 2 mm.
- Die Steckkraft von Mini-B (bis ca. 35 N) geht über die Abstandshalter in die Bohrwände, und CN14 wandert vom Durchbruch weg.
- Abhilfe: Bohrung auf den gemessenen Abstandshalter-Ø + 0,3 mm. Dazu eine Anschlagrippe vor der Vorder- und Hinterkante der Platine.

**3. Hoch: Der USB-Stecker steckt möglicherweise nicht voll ein** (fehlende Messung)
- Durch den Durchbruch 9,8×5,8 mm passt nur die Metallnase. Die Kunststoff-Umspritzung des Kabels stößt außen auf die Haut bei y_b 42,25. Bei vielen Mini-B-Kabeln ist die freie Nasenlänge zu kurz, vor allem wenn Befund 2 das Spiel noch vergrößert. Ein Wackelkontakt ist dann wahrscheinlich.
- Messen: wie weit CN14 über die Platinenkante steht oder dahinter zurückliegt, und die freie Nasenlänge des tatsächlich genutzten Kabels.
- Abhilfe: Durchbruch auf das Umspritzungsmaß + 1 mm vergrößern oder die Haut lokal zurücknehmen.

**4. Hoch: Schnapphaken mit Bruchrisiko, Ausbau wie in PRINT.md beschrieben nicht möglich** (Beleg plus Abschätzung)
- `spring_clip`: Armstärke 1,75 mm, freie Länge etwa 10 mm, Hinterschnitt 0,55 mm. Daraus ergibt sich rund 1,4 % Randdehnung quer zu den Druckschichten, an einer scharfen Wurzel. Für stehend gedrucktes PLA ist das grenzwertig. Kriechen ist kein Thema, weil der Haken ohne Vorspannung sitzt.
- Die Rückhaltefläche steht etwa 24° zur Horizontalen, der Ausbau braucht also viel Kraft. PRINT.md beschreibt den Ausbau „mit Plättchen durch die Bodenfuge“, aber es gibt keine Fuge: Die Platte liegt bündig, und die Haken sitzen 10 mm höher. Die Anleitung widerspricht also der Geometrie.
- Abhilfe: Arm 1,3 mm stark und länger, Wurzelradius ≥ 0,8 mm, Hinterschnitt 0,4 mm, seitlich ein Entriegelungsloch Ø 2 mm auf Hakenhöhe.

**5. Hoch: Option 2 und 3 haben vorn einen offenen Schlitz und eine Messerkante** (Beleg, `triangle.scad` Z.39–51, 98–110)
- Die Frontwand endet an der Nase bei world z ≈ 4,5 mm als dünne Kreissegment-Kante. Zur Bodenplatte (3,4 mm) bleibt ein durchgehender Schlitz von etwa 1,1 mm Höhe über rund 131 mm Breite. Die Schale liegt vorn nicht auf.
- Folge: Die Front federt beim Antippen, sieht unsauber aus, und die dünne Kante bricht leicht.
- Abhilfe: Den Keil innen begrenzen wie bei der Innenfront von Option 1, oder die Bodenplatte vorn mit einem Steg bis zur Lippe hochziehen.

**6. Hoch: Board-Maße und Bauteillage noch nicht gemessen** (fehlende Messung)
- Platinenaußenmaß: Bei 131,8 mm Innenbreite bleiben bei angenommenen 130 mm nur 0,9 mm pro Seite.
- Lage der Displayglas-Oberkante über der Platine gegen die Fensterebene z_b 7,8, sonst stimmt die Aussage „Displayglas druckfrei“ nicht.
- Freiraum für die Flex-Schlaufe des Displays am Rand.
- Bauteile auf der Oberseite im Bereich der Stopper (x ±60,4–63,6, y ±28,3), etwa Taster oder LEDs.
- Bauteile auf der Unterseite gegen den Sitzrand r 5,6 und die Ausläufer der hinteren Sitze (bis etwa 6,6 mm zur Mitte hin).
- Weitere Buchsen an der Hinterkante bei x 35–54.
- Länge der Abstandshalter: Die Bohrtiefe lässt bis zu 17,5 mm zu, PRINT.md nennt 15 mm.

**7. Mittel: Druckbild an der Sichtkante** (Beleg)
- Gedruckt wird mit der Front auf dem Bett. Die r4-Rundung an der Bettkante erzeugt auf den ersten etwa 1,2 mm Überhänge über 45°, also eine aufgewölbte, unsaubere Frontkante. Abhilfe: bettseitig eine 45°-Fase statt der Rundung.
- Das Dach der USB-Außenmulde steht etwa 29° zur Horizontalen. Das ist kurz und betrifft nur die Optik. Sonst ist der Druck ohne Support plausibel.
- Die hinteren Sitze sind 62 mm hoch bei 1,05 mm Rohrwand. Das ist druckbar, und die Last wirkt axial.

**8. Mittel: Gravur in Option 3** (Beleg plus Erfahrungswert)
- Arial in 4,2 mm Höhe ergibt eine Strichstärke von etwa 0,4 mm, also ungefähr eine Linienbreite. Die Tiefe von 0,55 mm ist kein Vielfaches der Schichthöhe 0,2 mm. Auf texturiertem PEI und in schwarzem PLA wird das kaum lesbar. Ist Arial auf dem System nicht installiert, setzt OpenSCAD stillschweigend eine Ersatzschrift ein.
- Abhilfe: mindestens 6 mm Schrifthöhe, fette Schrift, 0,6 mm Tiefe, Schrift explizit festlegen.

**9. Gering: Kippen und Rutschen** (Beleg plus Annahme)
- Ein Tipp senkrecht oben aufs Display wirkt so, dass die Kraftlinie den Boden bei y ≈ 63 mm trifft, also vor der Hinterkante bei 72 mm. Beide Formen sind damit kippsicher. Die Dreiecksform steht mit rund 140 mm Tiefe statt 116 mm stabiler.
- Zum Rutschen: Bei 5 N Tippkraft und rund 235 g Gesamtgewicht braucht es einen Reibwert von etwa 0,45. Gummifüße einplanen.

**10. Offen: Wärme** (fehlende Messung)
- Das Gehäuse ist geschlossen. Geschätzt fallen 2–3 W an, die Luft innen wird schätzungsweise 5–10 K wärmer. PLA erweicht ab 55–60 °C. Schwarzes PLA in der Sonne ist ein Risiko. Die Dauerlast-Messung, die die README ankündigt, steht noch aus.

**11. Nicht konstruiert:** Die Taster B1/B2 sind nicht erreichbar, ein Reset geht nur über ST-LINK per USB. Lautsprecher und Wechseleinsatz existieren nur als Konzept (README, `control-insert-concept.png` nicht geprüft).

## Urteil je Variante

| Option | Urteil |
|---|---|
| 1 straight-back | Bevorzugt. Nach den Befunden 1, 2 und 4 und den Messungen aus 3 und 6 druckbar. |
| 2 triangle, ohne Gravur | Wie Option 1, zusätzlich muss Befund 5 behoben werden. Steht stabiler, braucht mehr Material. |
| 3 triangle, mit Gravur | Wie Option 2, zusätzlich Befund 8. In der jetzigen Form nicht empfehlenswert. |

Die Aussagen in PRINT.md „druckfrei“, „Ausbau durch die Bodenfuge“ und „geprüft“ (es wurden nur vereinfachte Konturen geprüft) sind durch den Quelltext nicht gedeckt.

## Was du tun musst (mit Messschieber am echten Board)

1. Platinenaußenmaß (L × B) und Ø der Abstandshalter.
2. Lage von CN14 zur Platinenkante und die freie Nasenlänge deines Mini-B-Kabels.
3. Höhe der Displayglas-Oberkante über der Platine und Lage der Flex-Schlaufe.
4. Bauteilhöhen an den Stopper- und Sitzpositionen, oben und unten.

## Geprüfte Artefakte

- Gelesen und ausgewertet: `versions/straight-back/desk-console.scad`, `versions/straight-back/PRINT.md`, `variants/triangle/triangle.scad`, `variants/triangle/README`.
- Nur festgestellt, dass sie existieren, nicht inhaltlich geprüft: alle STL- und 3MF-Dateien (H2C-Profile, Slicer-Einstellungen), `desk-console-preview.png`, `engraving.png`, `control-insert-concept.png`, die `desk-console.scad` und `PRINT.md` im Repo-Hauptverzeichnis.

Keine Dateien wurden geändert.
