# Schwarzes Tischgehäuse für das STM32F746G-DISCO

Öffne **desk-console-h2c.3mf** in Bambu Studio. Auf der Platte liegen das einteilige Außengehäuse mit der Displayseite nach unten und der Boden mit seinen vier Platinenaufnahmen. Die Oberfläche der Druckplatte bestimmt die Textur der sichtbaren Front.

## Drucken

1. Im Projekt sind **Bambu Lab H2C, 0,4-mm-Standarddüse, strukturierte PEI-Platte und schwarzes Generic PLA** eingestellt. Prüfe am Gerät, ob Düse und Platte dazu passen. Bei abweichender Ausstattung wähle sie im Projekt aus und slice die Platte erneut.
2. Wähle „Druckplatte drucken“, deinen H2C und den tatsächlich mit schwarzem PLA belegten Materialplatz. Das Profil ist für normales PLA ausgelegt.
3. Der vollständige Druck braucht laut Bambu Studio **3 h 52 min und 135,4 g PLA**. Beide Teile werden gemeinsam ohne Stützmaterial gedruckt. Nach dem Abkühlen lösen.

## Zusammenbau

1. Ziehe das USB-Kabel ab. Stelle den gedruckten Boden mit den vier Aufnahmen nach oben auf den Tisch. Die beiden höheren Aufnahmen gehören nach hinten.
2. Halte das Board mit dem Display nach oben, der Mini-USB-Buchse CN14 nach hinten und parallel zur Neigung der Aufnahmen. Führe die vier serienmäßigen Kunststoff-Abstandshalter in die vier Bohrungen. Die Platine soll an allen vier Ecken aufliegen.
3. Setze das Außengehäuse von oben auf. Die einzige Öffnung gehört über die Mini-USB-Buchse. Drücke auf die Seitenwände nahe dem Boden, bis die vier verdeckten Haken einrasten. Das Displayglas bleibt beim Zusammenbau druckfrei.
4. Stecke das USB-Kabel von außen ein. Für den späteren Ausbau ziehe das Kabel ab und löse die seitlichen Haken mit einem dünnen Kunststoffplättchen durch die Bodenfuge.

## Konstruktion

Das montierte Gehäuse misst rund **137 × 117 × 77 mm**. Die Front steht **35° zur Tischfläche**. Front, Rückwand und Seiten sind eine Schale mit umlaufend gerundeten Außenkanten. Die Rückwand läuft in einer Ebene vom oberen Radius bis zur Bodenfuge. Die Bodenplatte trägt das Board und verrastet seitlich. Die Montage kommt ohne weitere Schrauben, Kleber oder zusätzliche Hardware aus.

Die STL enthält beide Teile in Drucklage. In der OpenSCAD-Datei zeigt der Parameter `part` die Druckplatte, das Außengehäuse (`shell`), den Boden (`carrier`) oder die Montage (`assembled`).

Die Konstruktion berücksichtigt die Platine mit 130 × 80 mm, das Lochraster von 122 × 72 mm und die 15-mm-Abstandshalter. Die engste Stelle des Displayfensters misst 99 × 57,8 mm. Die ebene Rahmenfläche bis zum Beginn der Außenrundung misst links und rechts 14,8 mm, oben 17,2 mm und unten 14,1 mm. Der USB-Durchbruch misst 9,8 × 5,8 mm. Der Griff des Kabels liegt außerhalb des Gehäuses in einer flachen Vertiefung. Die Positionen von Fenster und USB-Buchse leiten sich aus den Boardansichten ab. Die Prüfung umfasst geschlossene Netze, die Montagegeometrie mit vereinfachten Bauteilkonturen und den geraden USB-Einsteckweg. Die tatsächliche Rastkraft und die Passung am konkreten Gerät sind erst beim Zusammenbau feststellbar.

Grundlagen sind [UM1907, Kapitel 6](https://www.st.com/resource/en/user_manual/um1907-discovery-kit-with-stm32f746ng-mcu-stmicroelectronics.pdf#page=15), die [Bestückungsansichten des MB1191B](https://indico.kit.edu/event/460/contributions/5488/attachments/2862/4150/user-manual.pdf) und die [Modulmaße von Rocktech](https://www.rocktech.com.hk/lcd-product/rk043fn48h-ct672b/).
