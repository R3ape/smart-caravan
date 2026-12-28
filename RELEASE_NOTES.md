### Neu
- **Klima-Übersicht.** Ein Tipp auf die Wohnklima-Karte öffnet eine Übersicht mit allen Temperaturen, Luftfeuchte, Taupunkt, Luftdruck und der Kondensationsbewertung. Der Verlauf ist ein Knopf darin.
- **Wettertendenz.** Aus dem Luftdruck zeigt die Übersicht in Worten, ob das Wetter voraussichtlich gleich bleibt, besser oder (schnell) schlechter wird. Das ist eine Tendenz, keine Vorhersage. Sie gilt am ruhenden Standort und erscheint etwa eine Stunde nach dem Start.
- **Höhe über Meer.** Unter Wohnklima → Höhe einstellen rechnest du den Luftdruck auf Meereshöhe um und kannst ihn mit dem Wetterbericht vergleichen.
- **Zweiter Innensensor am Display.** An den freien I²C-Anschluss des Displays kann ein BME280 oder BMP280 (das Display erkennt selbst, welcher). Unter Einstellungen → Sensoren → Innen am Display schaltest du ihn ein und wählst, ob Innen 1 den Sensor der Sensor-Box, den Mittelwert beider oder nur den Display-Sensor zeigt.
- **Luftfeuchte** steht jetzt unter Innen 1 auf der Wohnklima-Karte und je Sensor in der Klima-Übersicht. Der Luftdruck wird im Messwertprotokoll mitgeschrieben.
- **„SD-Karte neu suchen“** unter Einstellungen → System: Wer die Karte erst später einsteckt, lässt sie damit per Knopfdruck erkennen, ohne Neustart.
- Die Sensoren-Seite in den Einstellungen ist neu geordnet und passt wieder komplett auf den Bildschirm, der Knopf „Werkseinstellungen“ ist kleiner.

### Behoben
- **Display ruckelt nicht mehr ohne SD-Karte.** Ohne microSD-Karte hat das Display bisher alle rund 12 Sekunden nach ihr gesucht und dabei jedes Mal 1 bis 2 Sekunden lang nicht reagiert. Jetzt sucht es nur beim Start und in der ersten Minute danach und hört dann auf. Fällt eine laufende Karte aus, versucht es wie bisher von selbst, sie wieder einzubinden.

### Hinweis
- Die Sensor-Firmware bleibt bei 1.20.0, nur das Cockpit (Display) ist neu.

### Noch nicht erprobt
- **Wettertendenz** und der **zweite Innensensor am Display**: Die Oberfläche läuft, aber es war noch kein Sensor am Display angeschlossen, und die Tendenz lässt sich erst nach mehreren Stunden Messung beurteilen.
- **Senso4s** mit einem echten Sensor, ebenso das Mithören des Senso4s am Display.
- Weiterhin ungetestet: Victron-Solarregler (Bluetooth und Kabel). Genaueres in der README.
