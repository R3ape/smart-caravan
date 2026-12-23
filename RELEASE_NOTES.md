### Neu
- **Gas-Quelle Senso4s (Funk):** Neben Waage (HX711) und Mopeka Pro lässt sich jetzt die Gasflaschenwaage Senso4s wählen. Füllstand, Sensorbatterie und Zustand liest das System passiv aus dem Funk-Rundruf, die Hersteller-App bleibt dabei frei.
- **Senso4s einrichten am Display und im Browser:** Leergewicht, Gasmenge und Nutzung lassen sich aus dem Sensor lesen und in ihn schreiben, und der Nullabgleich nach einem Flaschentausch geht ebenfalls von dort. Dafür verbindet sich die Sensor-Box nur für ein paar Sekunden.
- **Warnungen beim Senso4s:** niedriger Füllstand, schwache oder leere Sensorbatterie, fehlender Nullabgleich und die Warnungen der PLUS-Ausführung (Neigung, Bewegung, Temperatur).
- **Zweiter Temperaturfühler umbenennbar:** Er heißt wahlweise „Innen 2“ oder „Vorzelt“, einstellbar in den Einstellungen, auf dem Display und im Browser.
- **Übersicht der Funktionen** in der Haupt-README, mit allen wählbaren Gas-Sensoren.

### Geändert
- Die Gas-Karte zeigt beim Senso4s zusätzlich die Sensorbatterie und den Zustand des Sensors.
- Übersetzungen (Deutsch, Englisch, Niederländisch) und Dokumentation sind auf den neuen Stand gebracht.

### Behoben
- In der Weboberfläche war eine Schnittstelle für die Flaschengröße doppelt angelegt; die zweite wurde nie erreicht. Sie ist entfernt.

### Noch nicht erprobt
- **Senso4s:** Die Auswertung ist am Rechner mit von Hand gerechneten Beispielpaketen geprüft. Ein echter Sensor war noch nicht dabei, ebenso wenig die Verbindung für Konfiguration und Nullabgleich. Ob der Sensor dafür eine Kopplung verlangt, ist offen.
- **Sensor-Firmware 1.19.0:** gebaut und am Rechner getestet, im Funkbetrieb am Gerät aber noch nicht gelaufen. Das Display mit 1.51.0 läuft.
- Weiterhin ungetestet: Victron-Solarregler (Bluetooth und Kabel). Genaueres in der README.
- **Mopeka** läuft inzwischen am Gerät mit einem echten Sensor.
