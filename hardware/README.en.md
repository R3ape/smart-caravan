# Hardware

[Deutsch](README.md)

Files for building it yourself: the sensor board and the printed enclosure parts. The firmware is in the top-level
folder; the wiring is in the [handbook](../docs/HANDBUCH.en.md).

## Board (`pcb/`)

The sensor board takes an ESP32 DevKit (two female headers with 19 contacts each) and has screw terminals for all
sensors. Designed with KiCad 9.

| File | Contents |
|---|---|
| `Wohnwagen_PCB.zip` | Manufacturing data (Gerber and drill files) to upload to a board maker |
| `Wohnwagen_PCB_bom.csv` | Bill of materials |
| `Wohnwagen_PCB_positions.csv` | Placement positions |
| `Wohnwagen_PCB_designators.csv` | Reference designators |
| `netlist.ipc` | Netlist (IPC-D-356) |

Connections according to the bill of materials: level sensor (BNO055), indoor sensor (BME280/BMP280), two temperature
probes (DS18B20), fresh water (A02YYUW), Victron VE.Direct, gas scale (HX711) and 12 V input. A step-down module
(MP1584EN, 12 V to 5 V) supplies the ESP32.

The board design is in the `pcb/kicad/` folder (project `SmartCaravan_SensorBoard.kicad_pro`, KiCad 9, with the
custom footprints; the 3D models of the parts are not included). The manufacturing data above was generated from it.

## Enclosure (`case/`)

Parts for 3D printing (STL):

| File | Part |
|---|---|
| `CARAVANSENSOR Box.stl` | Sensor box body |
| `CARAVANSENSOR Deckel.stl` | Sensor box lid |
| `Caravan Display Rahmen.stl` | Display frame |
| `Caravan Display Halter.stl` | Display holder |

Material, layer height and infill are not specified. The files have not been checked for other boards or displays.

## License

The board and the enclosure are under **CC BY-SA 4.0** (text in [LICENSE](LICENSE)): you may build, modify and
share them, as long as you credit the author (R3ape) and share changes under the same license. The software in the
top-level folder is under the MIT license. There is no warranty, and installing it in a vehicle and its 12 V system is at
your own risk.
