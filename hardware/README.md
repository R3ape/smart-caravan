# Hardware

[English](README.en.md)

Dateien zum Nachbauen: die Sensorplatine und die gedruckten Gehäuseteile. Die Firmware steht im Hauptordner, die
Anschlussbelegung im [Handbuch](../docs/HANDBUCH.md).

## Platine (`pcb/`)

Die Sensorplatine nimmt einen ESP32-DevKit auf (zwei Buchsenleisten mit je 19 Kontakten) und hat Schraubklemmen
für alle Sensoren. Entworfen mit KiCad 9.

| Datei | Inhalt |
|---|---|
| `Wohnwagen_PCB.zip` | Fertigungsdaten (Gerber und Bohrdateien) zum Hochladen bei einem Platinenhersteller |
| `Wohnwagen_PCB_bom.csv` | Stückliste |
| `Wohnwagen_PCB_positions.csv` | Bestückungspositionen |
| `Wohnwagen_PCB_designators.csv` | Bauteilbezeichner |
| `netlist.ipc` | Netzliste (IPC-D-356) |

Anschlüsse laut Stückliste: Wasserwaage (BNO055), Innensensor (BME280/BMP280), zwei Temperaturfühler (DS18B20),
Frischwasser (A02YYUW), Victron VE.Direct, Gaswaage (HX711) und 12-V-Eingang. Die Versorgung für den ESP32 liefert ein
Abwärtswandler-Modul (MP1584EN, 12 V auf 5 V).

Der Platinenentwurf liegt im Ordner `pcb/kicad/` (Projekt `SmartCaravan_SensorBoard.kicad_pro`, KiCad 9, mit den
eigenen Footprints; die 3D-Modelle der Bauteile liegen nicht bei). Die Fertigungsdaten oben wurden daraus erzeugt.

## Gehäuse (`case/`)

Teile für den 3D-Druck (STL):

| Datei | Teil |
|---|---|
| `CARAVANSENSOR Box.stl` | Gehäuse der Sensorbox |
| `CARAVANSENSOR Deckel.stl` | Deckel der Sensorbox |
| `Caravan Display Rahmen.stl` | Rahmen für das Display |
| `Caravan Display Halter.stl` | Halter für das Display |

Material, Schichtdicke und Füllung sind nicht festgelegt. Die Dateien sind nicht für andere Platinen oder Displays
geprüft.

## Lizenz

Platine und Gehäuse stehen unter **CC BY-SA 4.0** (Text in [LICENSE](LICENSE)): Du darfst sie nachbauen, ändern und
weitergeben, musst dabei den Urheber nennen (R3ape) und Änderungen unter derselben Lizenz weitergeben. Die Software im
Hauptordner steht unter der MIT-Lizenz. Es gibt keine Gewähr, und der Aufbau an Fahrzeug und 12-V-Anlage geschieht auf
eigene Verantwortung.
