> **Vorabversion (Pre-Release) zum Ausprobieren.** CO2-Sensor (SCD41) und Infrarot-Steuerung sind noch **nicht** an echter Hardware geprüft. Wer auf Nummer sicher gehen will, bleibt bei 2.2.5.

### Neu in 2.3.3
- **Verlauf mit Skalen:** links die Werte mit Einheit, unten die Uhrzeit (Heute) oder das Datum (7 Tage).
- **Warnungen per Bluetooth:** Das Display meldet Änderungen der Warnliste selbst an die Handy-App. Die App muss das unterstützen.

### Behoben in 2.3.3
- Das Display konnte beim Verbinden eines Handys neu starten. Davon ist vermutlich auch 2.3.2 betroffen.
- Ein zweites Handy konnte das Display nicht finden, solange schon eines verbunden war.
- „Wetter: schnell schlechter“ war in der Übersicht abgeschnitten.
- Eine Meldung im Gas-Dialog zeigte statt „übernehmen“ falsche Zeichen.

### Was seit 2.2.5 passiert ist
**2.3.0** (Teststand, nicht veröffentlicht)
- Warnliste mit Quittieren für Gas, Wasser, Batterie, Frost und Landstrom, Schwellen am Display einstellbar
- Checkliste für Abfahrt und Ankunft
- CO2 in der Sensorbox (SCD41, optional) mit Warnstufen und Verlauf
- Infrarot-Fernbedienung (optional, GPIO 6 am Display) zum Anlernen und Senden
- Testmodus, um Warnungen ohne Hardware zu prüfen (siebenmal auf das Symbol neben „Gerät und Diagnose“ tippen)
- Für Apps: `api_level` 2 und `/api/warnings`, beschrieben in `APP-INTEGRATION.md`

**2.3.1** (Teststand, nicht veröffentlicht)
- Neustart beim Öffnen des Verlaufs behoben
- Der Systemstatus oben rechts steckt jetzt im Warnsymbol

**2.3.2** (Vorabversion)
- Kein „Anmelden“-Fenster (Captive Portal) mehr beim Verbinden mit dem Caravan-WLAN. Die Oberfläche erreichst du unter `http://192.168.4.1`. Meldet das Handy „kein Internet“, die Verbindung beibehalten.

### Hinweise
- Cockpit 2.3.3 und Sensor 1.21.0. Zum Aktualisieren genügt `CaravanUpdate-2.3.3.scu` (Sensor und Display zusammen). Der Sensor ist seit 2.3.0 unverändert.
- Anschluss der neuen Teile: `ANSCHLUSS.md`. Testliste: `docs/PHASE-1-ABSCHLUSS.md`.
- Am Gerät bestätigt: Verlauf mit Skalen, Handy verbinden und trennen ohne Neustart, Warnmeldung in der App, Betrieb ohne Captive Portal, Warnliste, Testmodus, Sensorwerte.
- Noch offen: CO2-Sensor, Infrarot und ein zweites Handy gleichzeitig.
