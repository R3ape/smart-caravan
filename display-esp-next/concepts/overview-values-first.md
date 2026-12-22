# Übersichtsseite mit Messwerten im Vordergrund

Konzeptbild: [overview-values-first.png](overview-values-first.png). Die Zahlen und der Status im Bild sind **Beispielwerte**, keine Live-Daten. Das Layout ist seit Display-Firmware 1.41.0 umgesetzt; in 1.41.1 wurden anhand eines Panel-Fotos enge Beschriftungen gekürzt.

## Priorität und Inhalt

- Die Übersicht zeigt vier große Bereiche im Raster 2 × 2: **Batterie**, **Wasser & Gas**, **Wohnklima** und **Energie**. Batterie und Wasser stehen oben, weil ihre Vorräte für den laufenden Betrieb besonders wichtig sind.
- **Batterie:** SoC, Spannung, Strom und berechnete Restlaufzeit. Keine Restlaufzeit vortäuschen, wenn Strom oder Kapazität fehlen.
- **Wasser & Gas:** Liter, Tankprozent, Gasgewicht und Wasserreichweite. Gasart nicht behaupten; die Waage misst Gewicht, keine Zusammensetzung.
- **Wohnklima:** Innen 1, Innen 2 (bisheriger Vorzeltfühler) und Außen. Die bestehende Kondensationswarnung bleibt global sichtbar.
- **Energie:** Solarleistung, Landstromleistung, Shelly-Stromstärke sofern vorhanden und heutige Kosten. Kosten nur anzeigen, wenn Daten und Zeitbasis gültig sind.
- Die Wasserwaage erscheint **nicht dauerhaft auf der Übersicht**. Der Menüpunkt **Ausrichten** öffnet die volle Längs- und Queranzeige mit Korrekturhinweisen; die Weboberfläche behält ihre Wasserwaagen-Priorität.
- Die schmale Statuszeile zeigt nur tatsächlich bestätigte Verbindungen und Warnungen. Ohne gültige Sensordaten stehen Striche und ein konkreter Verbindungsstatus statt Beispielzahlen oder „alles bereit“.

## Umsetzung auf dem 1024 × 600-Display

- Linke Navigation und Seitenkopf bleiben als vertraute Orientierung erhalten. Die vier Messwertbereiche nutzen den bisher von der großen Stellplatzkarte belegten Platz.
- Anthrazit als Grundton, sparsame Mintakzente, klare weiße Zahlen; keine grüne Flächenfärbung.
- Alle vier Bereiche öffnen beim Antippen ihre vorhandenen Detailseiten. Klima führt zum Temperaturverlauf, Batterie und Energie zur Energieseite, Wasser und Gas zur Vorratsseite bzw. Gaskalibrierung.
- Für Sonderzeichen nur Glyphen verwenden, die der eingebettete LVGL-Font tatsächlich enthält; Trennpunkte nötigenfalls als eigenes kleines UI-Objekt zeichnen. Beschriftungen und Buttons müssen bei 1024 × 600 ohne Abschneiden passen.
