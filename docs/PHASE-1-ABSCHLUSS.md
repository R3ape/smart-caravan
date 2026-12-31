# Phase 1: Abschluss

Branch `erweiterung-phase-1` (Basis: `main`, Stand 2.2.5). Nichts geflasht, nichts in `main` übernommen, nichts veröffentlicht.

Dazu: [ANSCHLUSS.md](../ANSCHLUSS.md), [APP-INTEGRATION.md](../APP-INTEGRATION.md).

## Was wo geändert wurde

| Bereich | Dateien |
|---|---|
| Warnliste | `Warnungen.h`, `WarnRegeln.h`, `Warnzentrale.h/.cpp`, `GasBatterie.h` |
| Checkliste | `Checkliste.h`, `ChecklisteSpeicher.h/.cpp` |
| CO2 (Sensorbox) | `Co2Machine.h`, `Co2Sensor.h/.cpp`, `App.h/.cpp`, `platformio.ini`, `BleLink.h` (beide gleich) |
| CO2 (Display) | `SensorLink`, `Telemetry.h`, `HistoryParse.h`, `DeviceApi.h`, `ConfigWebPage.h` |
| IR | `IrLogik.h`, `IrSteuerung.h/.cpp` |
| Testmodus | `Testmodus.h` |
| Oberfläche, Schnittstelle, Texte | `KnausUi.h/.cpp`, `main.cpp`, `I18nData.inc` |
| Tests | `test_warnungen`, `test_checkliste`, `test_co2`, `test_ir`, `test_testmodus`, `run.sh` |

## Builds und Speicher

Beide Firmwares bauen, `./tests/run.sh` meldet „ALLE TESTS BESTANDEN“.

| | RAM vorher | RAM nachher | Flash vorher | Flash nachher |
|---|---|---|---|---|
| Sensorbox | 12,0 % (39 248 B) | 12,0 % (39 328 B) | 38,8 % (762 697 B) | 39,1 % (768 117 B) |
| Display | 25,0 % (81 904 B) | 27,7 % (90 608 B) | 79,5 % (2 501 181 B) | 81,4 % (2 560 437 B) |

## Testliste (auf echter Hardware)

Grundlage
- [ ] Display flashen, startet ohne Neustartschleife, alte Einstellungen sind noch da
- [ ] Sensorbox flashen (ohne SCD41), alle bisherigen Werte wie vorher, kein Dauerfehler im Log
- [ ] Die jetzige App verbindet sich und zeigt alles wie vorher (WLAN und Bluetooth)

Oberfläche (noch nie am Gerät gesehen)
- [ ] Knopf „Abfahrt“, quer und hochkant
- [ ] Warnsymbol oben, Warnliste
- [ ] Verlauf mit sieben Reitern, Klima-Karte mit CO2 und Knopf „Klima“
- [ ] Einstellungen: Sensoren und Zubehör lassen sich bis unten wischen

Warnungen (Testmodus: Einstellungen → Gerät und Diagnose, 7× auf das Symbol)
- [ ] Frost: Hinweis, Warnung, Alarm; quittieren
- [ ] Landstrom-Last bei eingestellter Sicherung; Popup am Kreis „Landstrom“
- [ ] CO2 1200 und 2200 ppm
- [ ] Testende nach 10 Minuten und nach Neustart; danach keine TEST-Meldungen mehr
- [ ] Verlauf und Kosten zeigen keine simulierten Werte
- [ ] Einmal echt: Sensorbox ausschalten, Meldung kommt und geht

Checkliste
- [ ] Abhaken, Zurücksetzen, eigener Punkt, ausblenden, Neustart
- [ ] Mit Shelly: Landstrom-Punkt gesperrt, nach dem Ziehen frei

CO2
- [ ] SCD41 anschließen (ANSCHLUSS.md), Werte erscheinen nach etwa 1 Minute
- [ ] Sensor abziehen und wieder stecken, nichts hängt
- [ ] BMS, Victron und Gassensor bleiben verbunden
- [ ] Automatisch/Aus, Selbstkalibrierung, Kalibrieren an Frischluft
- [ ] Ein Tag Beobachtung wegen Neustarts (Stromspitzen)

Infrarot
- [ ] Empfänger anstecken, „Aus“ zweimal anlernen (klappt 38 kHz am Pin?)
- [ ] Alle weiteren Befehle anlernen, auch die langen Telegramme
- [ ] Sender anstecken, Anlage reagiert; Reichweite und Ausrichtung
- [ ] 3-Minuten-Sperre, Countdown, Warnung bei zu wenig Landstrom
- [ ] „Vermutlich gestartet“ mit Shelly
- [ ] Nach Neustart wird nichts von selbst gesendet; Befehle noch da
- [ ] Werkseinstellungen (nur wenn gewollt) löschen auch die IR-Befehle

## Offene Punkte

- Nichts davon ist auf Hardware getestet. Die Rechenregeln sind am Rechner getestet, Oberfläche, RMT-Senden/-Empfangen und SCD41 nicht.
- Versionsnummern sind noch nicht angehoben (`VERSION` steht auf 2.2.5). Vor einem Update-Paket erhöhen.
- Ein Funkupdate ändert nichts an den Speicherbereichen; das Display ist zu 81 % belegt.
- Die IR-Trägerfrequenz wird nicht gemessen (ein Empfängermodul liefert sie nicht), sondern eingestellt, Standard 38 kHz.
- Meldungen erreichen ein gesperrtes Handy nicht (BLE-Alarm ist ein späterer Auftrag).
- `feuchte`, Gas- und Batterie-Meldungen lassen sich mit dem Testmodus nicht gezielt auslösen.
- Die App-Anleitung im Handbuch und `HANDY-PROTOKOLL.md` kennen die neuen Routen noch nicht; `APP-INTEGRATION.md` enthält sie.

## Abweichungen vom Auftrag und von der Beschreibung

- Stecker am Display: beschriftet „GPIO“ (J8), nicht „Sensor“. GPIO 6 ist frei, laut Schaltplan ohne Bauteile dazwischen.
- Sensorbox: 1 oder 2 DS18B20; die Wasserwaage kann ein BNO08x statt BNO055 sein; der BME280 auch ein BMP280.
- Tank ab Werk 120 l (einstellbar), nicht 45 l.
- Das Display hat zusätzlich einen eigenen Klimasensor.
- SCD41: die lange dauernden Befehle (Stopp, Kalibrieren) werden direkt gesendet, weil die Sensirion-Bibliothek dabei blockiert.
- Landstrom-Abfrage des Shelly: 4 s statt 5 s.
- Im Testmodus sind die Wartezeiten der Meldungen auf 3 s verkürzt (sonst käme Frost erst nach 10 Minuten).
- Das GitHub-Repository meldet beim Push einen neuen Namen (`smart-caravan-software-Privat`). Der Push klappt über die Weiterleitung; die Adresse habe ich nicht geändert.

## Entwurf Release-Text (nicht veröffentlicht)

**Smart Caravan 2.3.0**

- **Warnungen an einem Ort:** neues Symbol oben, Liste mit Stufen und Quittieren.
- **Frostwarnung** mit einstellbaren Grenzen und **Landstrom-Lastwarnung** passend zur Sicherung am Stellplatz.
- **Abfahrts-Checkliste** mit eigenen Punkten.
- **CO2-Anzeige** mit dem optionalen Sensor SCD41, inklusive Verlauf und Lüftungshinweis. CO2 ist nicht CO und ersetzt keinen CO-Melder.
- **Klimaanlage per Infrarot** anlernen und vom Display aus bedienen (IR-Empfänger und -Sender erforderlich).
- Die bisherige App funktioniert unverändert weiter.

Bitte Sensorbox und Display gemeinsam aktualisieren.
