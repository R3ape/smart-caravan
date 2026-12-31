> **Vorabversion (Pre-Release) zum Ausprobieren.** CO2-Sensor (SCD41) und Infrarot-Steuerung sind noch **nicht** an echter Hardware geprüft. Wer auf Nummer sicher gehen will, bleibt bei 2.2.5.

### Neu
- **Warnungen:** Warnliste mit Quittieren, unter anderem für Gas, Wasser, Batterie, Frost und Landstrom-Auslastung; Schwellen am Display einstellbar.
- **Checkliste zur Abfahrt und Ankunft** mit Vollbild-Ansicht.
- **CO2 in der Sensorbox (SCD41, optional):** Anzeige, Warnstufen und Verlauf. *Ungetestet mit echtem Sensor.*
- **Infrarot-Fernbedienung (optional, GPIO 6 am Display):** Befehle anlernen und senden. *Ungetestet mit echter Hardware.*
- **Testmodus:** Werte simulieren, um Warnungen ohne Hardware zu prüfen (siebenmal auf das Symbol neben „Gerät und Diagnose“ tippen).
- Für Apps: `api_level` 2 und `/api/warnings`, beschrieben in `APP-INTEGRATION.md`.

### Geändert
- **Kein Captive Portal mehr.** Beim Verbinden mit dem Caravan-WLAN öffnet sich kein „Anmelden“-Fenster mehr; die Oberfläche erreichst du unter `http://192.168.4.1`. Meldet das Handy „kein Internet“, die Verbindung beibehalten.
- Der Systemstatus oben rechts steckt jetzt im Warnsymbol; der Dialog ist über die Warnliste erreichbar.

### Behoben
- Das Display startete in den Testständen dieser Version beim Öffnen des Verlaufs neu.

### Hinweis
- Cockpit 2.3.2 und Sensor 1.21.0. Zum Aktualisieren genügt `CaravanUpdate-2.3.2.scu` (Sensor und Display zusammen).
- Anschluss der neuen Teile: `ANSCHLUSS.md`. Testliste: `docs/PHASE-1-ABSCHLUSS.md`.
- Am Gerät bestätigt (Stand 2.3.1): Display läuft stabil, Verlauf, Warnliste, Testmodus, bisherige App. Noch offen: CO2-Sensor, Infrarot und der Wegfall des Captive Portals.
