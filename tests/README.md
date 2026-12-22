# Hosttests

**Deutsch** · [English](README.en.md)

Diese Tests laufen auf dem Entwicklungsrechner, nicht auf dem ESP32. Sie
kompilieren, wo immer moeglich, **den echten Projektquelltext** (bzw. woertlich
daraus extrahierte Funktionen) gegen einen kleinen Arduino-Shim. Damit pruefen
sie das, was tatsaechlich auf dem Geraet laeuft - nicht eine Nachbildung.

    ./tests/run.sh

## Was abgedeckt ist

| Test | Befund | prueft |
|---|---|---|
| `test_a03` / `test_a03_healthy` | A03 | Veraltete Telemetrie: stummer Sensor wird offline; gesunder Sensor flattert nicht |
| `test_a07` / `test_pos` | A07 | Scanreport-Grenzen (ASan) und Normalfall |
| `test_a14` | A14 | JBD-Empfangspuffer (ASan) |
| `test_xss` | 1.3 | `sanitizeDeviceName`: Steuerzeichen, UTF-8, Laenge |
| `test_mac` | 2.3 | Strikter MAC-Parser, 16 Faelle |
| `test_access` | 1.1 | Zugriffsregel gegen die aus `main.cpp` extrahierte Routenliste |
| `test_origin` | — | Origin-Prüfung der Anmeldung und schreibender Anfragen: AP-Adresse und die festen Captive-Portal-Namen (captive.apple.com u. a.) erlaubt, fremde Namen, Präfix-/Endungs-Tricks, https und `null` abgelehnt |
| `test_cal` | 3.3 | Atomare Kalibrierungsuebernahme |
| `test_csv` | 8 | CSV-Abwaertskompatibilitaet (11, 13 und 15 Spalten). Prueft das LETZTE Feld mit - sonst faellt eine in der Mitte eingeschobene Spalte nicht auf |
| `test_scan` | 4.4 | BMS/Victron-Entkopplung, 7 Modulkombinationen |
| `test_feuchte` | — | Taupunkt, absolute Feuchte und Kondensationsstufen gegen Tabellenwerte; prueft auch, dass FEHLENDE Feuchte nicht warnt |
| `test_mopeka` | — | Mopeka-Dekodierung gegen ein von Hand gerechnetes Paket, ESPHome-Formel mit Rohtemperatur, Hardware-IDs, Qualitätsfilter, Median, Zeitüberwachung, Sensorauswahl |
| `test_lagerechnung` | — | Nick und Roll entkoppelt (inkl. Beleg, dass die alte `asin`-Formel bei 45° Nick abweicht), Nullpunkt als Bezugslage, Dreibein orthogonal |
| `test_pairing` | — | Kopplungsregel des Sensors: ohne Bindung immer, mit Bindung nur das bekannte Display oder bei offenem BOOT-Fenster; Fensterablauf, Überlauf der Millisekunden, Tasterentprellung |
| `test_drehung` | — | Drehrechnung fuer Hochkant: Punkte, Bereiche, Touch, Pixelkopie fuer alle vier Ausrichtungen |
| `test_sonnenstand` | — | Sonnenauf- und -untergang aus Datum und Ort gegen Almanachwerte (Berlin, München, Äquator), Polartag und -nacht, Nachtfenster über Mitternacht |
| `test_historyparse` | — | schneller Zeilenparser des Messwertprotokolls gegen die frühere sscanf-Auswertung (20 000 Zufallszeilen, kaputte, abgeschnittene, ungültige Zeilen, Zeitfenster-Grenzen) |
| `test_ota_transfer` | — | Sensor-Übertragung in Fenstern gegen einen simulierten Sensor: Paketverlust bis 15 %, Lesefehler, volle Sendewarteschlange, Verbindungsabbruch, Sensorfehler, unplausibler Stand; Versatzprüfung des Sensors |
| `test_i18n` | — | Übersetzungstabellen: sortiert, gleiche Platzhalter und Zeilenzahl in allen Sprachen, nur Zeichen, die die Anzeigeschrift kennt, Rückfall auf Deutsch |
| `test_gasverbrauch` | — | Gas-Restreichweite aus dem Fuellstandsverlauf: Fenster, Mischung unter 24 h, Nachfuellen, Zaehlerueberlauf, Langzeitwert |
| `gen2.py` + VE.Direct | A06 | Protokollkonforme Bloecke inkl. Pruefsummen-Byte 0x0A/0x0D |

Mehrere Tests extrahieren ihre Pruefkandidaten beim Lauf frisch aus dem
Quelltext (`needsAuth`, `sanitizeDeviceName`, `parseMac`, die Validatoren,
die Routenliste). Aendert sich der Code, aendert sich der Test automatisch mit.
