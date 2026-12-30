# Sensor-ESP — Messknoten des Smart-Caravan-Systems

**Deutsch** · [English](README.en.md)

Erfassungseinheit des [Smart-Caravan-Systems](../docs/HANDBUCH.md). Dieses Gerät liest alle
Messfühler und Fremdgeräte aus, prüft die Werte auf Plausibilität und schickt sie im
Sekundentakt über Bluetooth an den [Display-ESP](../display-esp-next/README.md).

**Firmware 1.20.8** · BLE-Protokollfassung 11

> **Dieses Gerät hat kein WLAN und keine Bedienoberfläche.** Es ist ausschließlich über
> Bluetooth erreichbar. Alle Einstellungen kommen als Kommando vom Display. Zum Aufspielen
> und zur Diagnose gibt es die serielle Schnittstelle über USB.

---

## Inhalt

- [Hardware](#hardware)
- [Build-Umgebung](#build-umgebung)
- [Framework und Bibliotheken](#framework-und-bibliotheken)
- [Pinbelegung](#pinbelegung)
- [Angeschlossene Geräte](#angeschlossene-geräte)
- [Erfasste Messwerte](#erfasste-messwerte)
- [Plausibilitätsprüfung und Gültigkeit](#plausibilitätsprüfung-und-gültigkeit)
- [BLE-Verbindung zum Display](#ble-verbindung-zum-display)
- [Übertragene Daten](#übertragene-daten)
- [Einstellungen speichern](#einstellungen-speichern)
- [Aufspielen](#aufspielen)
- [Diagnose](#diagnose)
- [Fehlerverhalten](#fehlerverhalten)
- [Bekannte Einschränkungen und offene Punkte](#bekannte-einschränkungen-und-offene-punkte)

---

## Hardware

| | |
|---|---|
| Chip | klassischer **ESP32** (ESP32-D0WD-V3, Revision 3.1) |
| Flash | 4 MB |
| PlatformIO-Board | `esp32dev` |
| USB-Schnittstelle | je nach Board CP2102 oder CH340 |
| Serielle Diagnose | 115200 Baud |

> **Nicht mit dem Display-ESP verwechseln.** Der Display-ESP ist ein ESP32-**S3** mit
> integrierter USB-Schnittstelle. Unter macOS meldet sich der Sensor als
> `/dev/cu.usbserial…`, das Display als `/dev/cu.usbmodem…`.

## Build-Umgebung

Es gibt genau **eine** Umgebung: **`esp32dev`**.

```bash
cd sensor-esp
pio run -e esp32dev              # bauen
pio run -e esp32dev -t upload    # aufspielen
pio device monitor -b 115200     # Diagnoseausgabe mitlesen
```

| | |
|---|---|
| Plattform | `espressif32 @ 6.6.0` |
| Arduino-Core | 2.0.14 |
| Partitionstabelle | `min_spiffs.csv` (Standardtabelle von PlatformIO, nicht im Projekt) |
| Debug-Ausgaben des Cores | abgeschaltet (`CORE_DEBUG_LEVEL=0`) |

Aktuelle Belegung: rund **33 %** des Programmbereichs, etwa 37 KB RAM — reichlich Reserve.

## Framework und Bibliotheken

| Bibliothek | Version | Zweck |
|---|---|---|
| `h2zero/NimBLE-Arduino` | **1.4.3** | Bluetooth: Server zum Display, Client zum BMS |
| `adafruit/Adafruit BNO055` | 1.6.4 | Lagesensor BNO055 |
| `sparkfun/SparkFun BNO080 Cortex Based IMU` | 1.1.12 | Lagesensor BNO08x (SHTP) |
| `adafruit/Adafruit Unified Sensor` | 1.1.15 | Unterbau für die Adafruit-Treiber |
| `adafruit/Adafruit BusIO` | 1.17.4 | I²C-/SPI-Unterbau |
| `adafruit/Adafruit BME280 Library` | 2.3.0 | Klimasensor mit Luftfeuchte |
| `adafruit/Adafruit BMP280 Library` | 2.6.8 | Klimasensor ohne Luftfeuchte |
| `paulstoffregen/OneWire` | 2.3.8 | OneWire-Bus |
| `milesburton/DallasTemperature` | 3.11.0 | DS18B20 |
| Wire, SPI, Preferences | Core | I²C, Einstellungsspeicher |

> **Achtung bei BLE-Arbeiten:** Das Display verwendet **NimBLE 2.5.1** — eine andere
> Hauptversion mit abweichender API. Beispielcode aus dem einen Projekt lässt sich nicht
> unverändert in das andere übernehmen.

## Pinbelegung

Alle Angaben stammen aus [`include/Config.h`](include/Config.h).

| Funktion | GPIO | Schnittstelle | Anmerkung |
|---|---|---|---|
| I²C SDA | **21** | I²C | BNO055 und Klimasensor gemeinsam |
| I²C SCL | **22** | I²C | |
| Wassertank RX | **16** | UART2 | TX des A02YYUW hierher |
| Wassertank TX | **17** | UART2 | optional, für Betriebsartwahl |
| OneWire | **27** | OneWire | DS18B20, **4,7 kΩ nach 3,3 V erforderlich** |
| VE.Direct RX | **26** | UART1 | **nur Empfang**, TX ist nicht belegt |
| HX711 DT | **34** | GPIO | Dateneingang; GPIO 34 ist **nur Eingang** |
| HX711 SCK | **32** | GPIO | Taktausgang |

### Belegung der UARTs

| UART | Verwendung | Baudrate | Format |
|---|---|---|---|
| **UART0** | serielle Diagnose über USB | 115200 | 8N1 |
| **UART1** | VE.Direct vom Victron-Regler | **19200** | 8N1, nur Empfang |
| **UART2** | A02YYUW-Ultraschallsensor | **9600** | 8N1 |

> ### ⚠️ Elektrische Hinweise
>
> - **ESP32-Eingänge vertragen keine 5 V.** Alle Signale müssen 3,3-V-Pegel haben. Ein
>   5-V-Ausgang braucht einen Pegelwandler.
> - **Gemeinsame Masse** zwischen ESP32, Fühlern, BMS und Solarregler ist zwingend.
> - **VE.Direct** ist kein RS232, sondern 3,3-V-Logik. Nur die vorgesehene Leitung verwenden.
> - **GPIO 34 ist nur Eingang** und hat keinen internen Pull-up.
> - **Vor jeder Änderung an der Verdrahtung die Versorgung abschalten.**

### Schaltplan

![Schaltplan des Sensor-ESP mit Stromversorgung, I²C-Bus, OneWire, Ultraschallsensor, VE.Direct und HX711](schaltplan.svg)

Die Zeichnung stammt aus diesem Projekt und stimmt mit der Tabelle oben überein.

## Angeschlossene Geräte

### I²C-Geräte

| Gerät | Adresse | Misst | Status |
|---|---|---|---|
| **BNO055** oder **BNO08x** | `0x28`/`0x29` bzw. `0x4A`/`0x4B` | Fahrzeugneigung | implementiert, Abtastung alle 200 ms; der Baustein wird beim Start selbst erkannt |
| **BME280** oder **BMP280** | `0x76` oder `0x77` | Innentemperatur und Luftdruck; Luftfeuchte **nur beim BME280** | implementiert, alle 3000 ms |

> **Welcher Baustein verbaut ist, entscheidet der Sensor selbst.** Beim Start liest er
> Register `0xD0` an beiden üblichen Adressen: `0x60` ist ein BME280, `0x58` ein BMP280.
> Danach startet er den passenden Treiber und meldet den Fund über die serielle
> Schnittstelle.
>
> Das ist keine Spielerei: **HW-611-Platinen werden als BME280 verkauft, tragen aber meist
> einen BMP280.** Die Adafruit-BME280-Bibliothek prüft die Kennung und verweigert dann den
> Start — ohne diese Unterscheidung läge auch keine *Temperatur* an, obwohl der BMP280 sie
> sehr wohl liefert.
>
> Beim BMP280 bleibt die Luftfeuchte `NAN`, also ausdrücklich „nicht vorhanden". Eine 0 wäre
> ein Messwert und damit gelogen.
>
> Gemessen wird im **Einzelmessbetrieb** (`MODE_FORCED`). Die Vorgabe der Bibliothek wäre
> Dauerlauf mit 16-facher Überabtastung — der erwärmt den Baustein spürbar selbst und ließ
> ihn rund 1 °C zu warm messen.

> **Auch hier gilt: die Aufschrift lügt.** Module mit dem Aufdruck „GY-BNO055" tragen häufig
> einen **BNO08x** (BNO080/BNO085/BNO086) — ein anderer Hersteller, ein anderes Protokoll.
> Erkennen lässt er sich zweifelsfrei an der Adresse (`0x4A`/`0x4B` statt `0x28`/`0x29`) und
> daran, dass er **gar keine Register kennt**: Jede Registerabfrage liefert denselben Wert,
> weil man in Wahrheit immer den Kopf desselben SHTP-Pakets liest.
>
> Zwei Fallstricke dabei, beide am Gerät erlebt:
>
> 1. **Die Lötbrücken auf dem Modul müssen stimmen.** Ab Werk stand unseres in einer
>    nicht-I²C-Betriebsart, in der der Datenanschluss ein *aktiv treibender* Ausgang ist —
>    damit war der ganze Bus tot, auch für den Klimasensor. Ein einzelner falsch
>    eingestellter Baustein legt alle lahm.
> 2. **Den BNO08x nicht mit Registerabfragen ansprechen.** Er gerät davon aus dem Tritt und
>    lässt sich danach nicht mehr starten. Die Busabfrage erkennt ihn deshalb allein an der
>    Adresse.
>
> Benutzt wird die SparkFun-Bibliothek; die von Adafruit ließ sich mit diesem Baustein nicht
> starten, obwohl die Übertragung nachweislich einwandfrei lief.

Die **Einbaulage** wird am Display in zwei Schritten eingelernt: zuerst die ruhende
Referenz aufnehmen, danach das Vorderteil mit dem Stützrad leicht anheben und nach etwa
4 Sekunden erneut messen. Die Richtung wird bereits ab 0,3° erkannt, sofern das
Messrauschen klein genug ist; die Oberfläche zeigt Bewegung und benötigte Schwelle an.
Wenn sich das Fahrzeug nicht ausreichend bewegen lässt, kann stattdessen eine am Sensor
markierte Achse (`+X`, `-X`, `+Y`, `-Y`, `+Z`, `-Z`) gewählt werden, die zur Deichsel
zeigt. Das setzt eine entsprechend ausgerichtete Montage voraus. Bei einem beliebig
verdrehten Sensor ist die Bewegungsmessung genauer. Fehlversuche verändern die
gespeicherte Einbaulage nicht. Nach erfolgreichem Einlernen die Wasserwaage auf einer
waagerechten Fläche nullen. Einbaulage und Nullpunkt überstehen Neustarts.
Sind nach dem Einlernen sowohl vorn/hinten als auch links/rechts umgekehrt, dreht
**„Beide umkehren“** im Einlern-Dialog die gespeicherten Richtungen um 180°.
Danach den Nullpunkt erneut setzen; das Stützrad muss dafür nicht bewegt werden.

**Rechenweg der Lage** ([`include/LageRechnung.h`](include/LageRechnung.h), Hosttest `test_lagerechnung`):
Aus dem beruhigten Schwerkraftvektor und den drei Fahrzeugachsen. Nick ist `atan2(g·vorn, √(g·rechts² + g·oben²))`,
Roll ist `atan2(g·rechts, −g·oben)`. Die frühere Formel `asin(g·rechts)` ließ den Rollwert mit dem
Nickwinkel schrumpfen (Faktor cos(Nick)); bei kleinen Winkeln fiel das nicht auf. Der **Nullpunkt**
wird nicht mehr als Winkel abgezogen, sondern setzt die Senkrechte neu (`nullup`); die eingelernte
Längsrichtung bleibt. Ein früher gespeicherter Winkelversatz gilt nicht mehr: nach dem Update
den Nullpunkt **einmal neu setzen**.
Beim **BNO055** kommt der Neigungswert aus dem Beschleunigungssensor im Modus
`ACCONLY`, mit kurzer Glättung für die Anzeige. Die Gyro-/Magnetometer-Fusion
wird für die stationäre Wasserwaage nicht mehr verwendet. Der BNO08x benutzt
weiterhin seinen Gravity-Bericht.

### OneWire

| Gerät | Anschluss | Status |
|---|---|---|
| **DS18B20** (2 Stück) | GPIO 27 | implementiert, alle 5000 ms |

*OneWire ist ein Bus, auf dem mehrere Fühler an einer einzigen Datenleitung hängen. Jeder
Fühler hat eine feste, weltweit eindeutige ROM-Adresse.*

Welcher Fühler „außen" und welcher „Vorzelt" ist, hängt an seiner ROM-Adresse und wird
**am Display** zugewiesen (Einstellungen → Sensoren → Temperaturfühler zuordnen). Die
Zuordnung liegt im Sensorspeicher (`dsOut`, `dsAwn`) und übersteht Neustarts.

> Die Reihenfolge am Bus taugt dafür **nicht**: sie kann sich beim Wiederanlauf ändern und
> würde die Fühler vertauschen, ohne dass es jemandem auffällt. Ist keine Adresse zugewiesen,
> greift sie ersatzweise, damit überhaupt Werte erscheinen — der Sensor meldet sich dann aber
> ausdrücklich als „nicht zugeordnet".

Der Zuordnungsdialog zeigt zu jeder Adresse den laufenden Messwert: einen Fühler in die Hand
nehmen, der steigende Wert ist es. Solange er offen ist, misst der Sensor alle 900 ms statt
alle 5000 ms — sonst dauerte die Reaktion auf Handwärme bis zu 6,5 Sekunden.

### Frischwassertank

| | |
|---|---|
| Sensor | **A02YYUW**, Ultraschall, misst den Abstand zur Wasseroberfläche |
| Anschluss | UART2, 9600 Baud |
| Rahmen | 4 Byte: Kopfbyte `0xFF`, zwei Datenbytes, Prüfsumme |
| Prüfsumme | Summe der ersten drei Bytes, unterste 8 Bit |
| Gültiger Bereich | 30 bis 3000 mm (darunter beginnt die Totzone des Moduls) |
| Einbauhinweis | Mit einem ca. 40 mm hohen Schaumstoff-Kragen um den Sensor läuft er stabil und zuverlässig |
| Zeitüberwachung | ohne gültigen Rahmen gilt der Sensor nach 5 s als offline |

Aus dem Abstand rechnet die Firmware über die gespeicherten Werte für „leer", „voll" und
Kapazität den Füllstand in Litern und Prozent aus.

### JBD-Batteriemanagement

| | |
|---|---|
| Anbindung | **BLE, der Sensor-ESP ist Client** |
| Dienst-UUID | `0000ff00-0000-1000-8000-00805f9b34fb` |
| Abfragetakt | 3000 ms |
| Offline nach | 15000 ms ohne gültige Antwort |
| Adresse | wird im NVS unter `bmsAddr` gespeichert |

Die Zuordnung erfolgt über die BLE-Suche am Display, nicht über eine fest eingetragene
Adresse. Im Quelltext ist bewusst **keine** gerätespezifische MAC hinterlegt.

### Victron Solar

Zwei Wege, die sich gegenseitig ergänzen:

| Weg | Anschluss | Besonderheit |
|---|---|---|
| **Instant Readout** | BLE, **passiv mitlesend** | verschlüsselt, Schlüssel erforderlich |
| **VE.Direct** | UART1, 19200 Baud, nur Empfang | Klartextprotokoll, kein Schlüssel nötig |

Beim BLE-Weg verbindet sich der Sensor **nicht**, sondern liest die Rundrufe mit. Diese sind
AES-verschlüsselt; der 32-stellige Hexadezimalschlüssel steht in der VictronConnect-App unter
*Produktinfo → Instant readout details → Encryption data*. Die Entschlüsselung nutzt `mbedtls`.

Welche Quelle Vorrang hat, legt das Kommando `0x0A` fest (gespeichert unter `vicPrio`).

### Gasfüllstand: Waage, Mopeka oder Senso4s

Die Gasquelle ist **wählbar**: *Aus*, *Waage* (HX711, unten), *Mopeka Pro* (Funk) oder *Senso4s* (Funk). Gewählt
wird am Display (Setup → Sensoren → Gas) oder in der Weboberfläche; der Sensor merkt sich die
Wahl (`gasSrc`). Der Sensor-ESP rechnet beide Quellen auf dieselben Werte um (Prozent,
Kilogramm, gültig ja/nein, Alter), das Display kennt nur diese.

| | |
|---|---|
| Bauteil | **Mopeka Pro** (Ultraschall unter der Flasche), nur Funk, keine Verdrahtung |
| Empfang | **passiv**: der Sensor liest die Werbepakete mit, es gibt weder Verbindung noch Kopplung |
| Erkennung | Hersteller-ID `0x0059`, 10 Byte Nutzdaten, Hardware-ID `0x03`, `0x06`, `0x08` oder `0x0C`; andere werden abgelehnt |
| Auswahl | am Display aus der Liste der Mopeka-Sensoren in Reichweite (MAC, Empfang); nur der gewählte wird ausgewertet (`mopMac`) |
| Filter | Messqualität 0 und 1 wird verworfen, dann Median über 5 Werte |
| Zeitüberwachung | 30 Minuten ohne gültiges Paket → „keine Daten" statt eines alten Werts |
| Kalibrierung | Höhe bei **leer** und **voll** (`mopEmp`, `mopFull`), per Knopf aus der aktuellen Messung; Prozent und Kilogramm ergeben sich daraus und aus dem Füllgewicht (`gasCap`) |
| Code | [`include/MopekaDecode.h`](include/MopekaDecode.h), ohne Arduino-Abhängigkeit; Hosttest `tests/host/test_mopeka.cpp` |

Die Dekodierung folgt der ESPHome-Komponente `mopeka_pro_check`. Die **Temperatur** geht in die
Höhenformel als **Rohwert** ein (°C + 40), nicht in °C; mit °C wäre die Höhe bei 20 °C rund
ein Drittel falsch. Die Messung ist nur auf **wenige Prozent** genau und wird durch Rost oder
Schmutz am Flaschenboden ungenauer. Ungeprüft: die Bedeutung von Bit 7 im Temperaturbyte
(wird nur ausmaskiert) und die Bytes 5 bis 9 (Beschleunigung, MAC-Anteil).

Der Mopeka teilt sich den Funkscan mit BMS und Victron (ein gemeinsamer passiver Scan); ist
das Gas-Modul auf Mopeka gestellt und ein Sensor gewählt, läuft der Scan auch ohne Victron.
Im Demo-Betrieb läuft der Mopeka-Wert als Simulation durch (Dreieck 8 bis 100 %), im
Normalbetrieb ist das aus.

#### Senso4s (Funk)

| | |
|---|---|
| Bauteil | **Senso4s** (BASIC oder PLUS), Gasflaschenwaage mit Funk; rechnet selbst in Prozent |
| Empfang | **passiv**: Füllstand, Batterie, Nutzung und Warnungen stehen im Rundruf (alle 500 ms gesendet, alle 15 Minuten neu gemessen). Hersteller-ID `0x09CC` (ältere Geräte `0x0059`), danach 12 Byte: Byte 0 Modell und Nutzung, Byte 1 Füllstand (0 bis 100, sonst `0xFF` Nullabgleich fehlt, `0xFE` Batterie leer, `0xFC` Einrichtungsfehler, `0xF1…0xF7` Anlaufwarnung), Byte 4 Batterie in Prozent, Byte 6 bis 11 Adresse |
| Mehrdeutige ID | `0x0059` ist Nordics Chip-ID und gilt nur, wenn der Name `SENSO4S` lautet oder alle Felder stimmen **und** die Adresse im Paket zur Absenderadresse passt |
| Auswahl | am Display aus der Liste der Senso4s in Reichweite (MAC, Empfang); nur der gewählte zählt (`senMac`) |
| Verbindung | nur für Befehl `0x12`: Konfiguration lesen (`…7083…`: Leergewicht und Gasmenge in 1/100 kg, Nutzung), schreiben (nach dem Schreiben wird zurückgelesen) und Nullabgleich (`…7086…`: `0x01` schreiben, Antwort `0x00` = Erfolg). Eine **eigene kurze Aufgabe** verbindet; der Haupttask (VE.Direct, Telemetrie) wird nie angehalten. Gewartet wird auf einen gehörten Rundruf (höchstens eine Minute alt) |
| Gültigkeit | Rundruf älter als 20 Minuten: „keine Daten“ |
| Wertebereiche | Leergewicht 3 bis 45 kg, Gasmenge 0,5 bis 30 kg, Nutzung 1 bis 5 (Caravanning nur beim PLUS); der Sensor prüft sie ebenfalls |
| Code | [`include/Senso4sDecode.h`](include/Senso4sDecode.h) (Auswertung, Telegramme und Zustand, ohne Arduino-Abhängigkeit; Hosttest `tests/host/test_senso4s.cpp`), [`src/Senso4s.cpp`](src/Senso4s.cpp) (Funk) |

Es kann immer nur **ein** Gerät mit dem Senso4s verbunden sein; solange der Sensor-ESP verbunden ist
(Sekunden), sendet der Senso4s nicht und die Hersteller-App kommt nicht heran. Das Protokoll stammt aus
dem Projekt `ksanislo/senso4s_ble` (Apache-2.0, Home-Assistant-Integration) und der Beschreibung
`NorbertRoller/Sensos4-BLE-ESP32`; dessen Code ist nicht übernommen (ohne Lizenz), der Code hier ist
eigen. **Ungeprüft** (kein Sensor zur Hand): die Byte-Reihenfolge der Adresse im Rundruf (die Quelle
lässt sie offen, beide gelten), ob Schreiben und Nullabgleich eine Kopplung verlangen, und der
Adresstyp des Sensors. Den Messbeginn (`…7087…`) setzt der Sensor-ESP nicht, weil er keine Uhrzeit kennt; ob der Senso4s
ohne ihn richtig rechnet, ist offen. Im Demo-Betrieb läuft der Wert als Simulation durch.

### Gaswaage (HX711)

| | |
|---|---|
| Bauteil | **HX711** mit Wägezelle |
| Anschluss | DT → GPIO 34, SCK → GPIO 32 |
| Abtastung | alle 2000 ms |
| Status | implementiert; am Gerät in Betrieb genommen |

Ein- und ausgeschaltet wird die Waage über die **Modulmaske am Display** (`MOD_GAS`), nicht
mehr im Quelltext: sonst müsste man zum Nachrüsten neu bauen. Die Werte in `Config.h` sind
nur noch Anfangswerte; im Betrieb gelten die am Display eingestellten und im NVS abgelegten
(`gasOff`, `gasScale`, `gasTare`, `gasCap`).

**Kalibriert wird am Display:** leer tarieren (`0x07`), Flaschendaten eintragen (`0x08`),
dann ein bekanntes Gewicht auflegen und dessen Kilogramm melden (`0x0D`). Daraus ergibt sich
der Faktor „Rohwerte je Kilogramm". Der Sensor bricht ab, wenn der HX711 nicht antwortet, das
Referenzgewicht unter 0,5 kg liegt oder sich der Rohwert kaum von der Tara unterscheidet.

> Der Faktor wird in der Telemetrie mitgeschickt (`gasScale`), damit das Display den Erfolg
> **belegen** kann statt ihn zu behaupten. Aus dem Kilogrammwert allein ginge das nicht: Der
> wird bei negativem Rest auf 0 begrenzt, eine geglückte Kalibrierung mit einem Gewicht
> unterhalb des Flaschen-Leergewichts sähe also wie ein Fehlschlag aus.

## Erfasste Messwerte

| Bereich | Werte | Quelle |
|---|---|---|
| Lage | Nickwinkel, Rollwinkel (roh und nullpunktkorrigiert), Auffahrhöhe in mm, Fahrzeugmaße | BNO055 |
| Innenklima | Temperatur, Luftdruck; Luftfeuchte nur beim BME280 | BME280/BMP280 |
| Außenklima | Außentemperatur, Vorzelttemperatur | DS18B20 |
| Wasser | Liter, Prozent, gemessener Abstand in mm | A02YYUW |
| Batterie | Spannung, Ladezustand, Strom, Leistung, Temperatur, Zellspannung min/max/Differenz, Zellzahl, Ladezyklen | JBD-BMS |
| Solar | Leistung, Strom, PV-Spannung, Batteriespannung, Ladezustand | Victron |
| Gas | Prozent, Kilogramm; Rohwert und Kalibrierfaktor (Waage) bzw. Höhe, Temperatur, Sensorbatterie, Qualität, Empfang (Mopeka) | HX711 oder Mopeka Pro |
| Diagnose | freier Speicher des Sensors, Firmwarestand | intern |

**Berechnete Werte:** Auffahrhöhe in Millimetern aus Neigung und Fahrzeugmaßen; Füllstand in
Litern und Prozent aus Abstand und Tankmaßen; Batterieleistung aus Spannung und Strom;
Zelldifferenz aus Minimum und Maximum; Gasprozent aus Gewicht, Flaschentara und Füllgewicht.

## Plausibilitätsprüfung und Gültigkeit

Jeder Fühler führt einen eigenen Zustand mit Zeitstempel. Das ist der Unterschied zwischen
„der Wert ist null" und „es kommt nichts" — das Display zeigt im zweiten Fall `--` statt einer
erfundenen Null.

| Prüfung | Wirkung |
|---|---|
| A02YYUW-Prüfsumme | fehlerhafter Rahmen wird verworfen; er zählt nicht als Lebenszeichen des Sensors |
| A02YYUW-Bereich | Abstände außerhalb 30…3000 mm gelten als unplausibel. Einzelne Pakete werden verworfen; kommen länger nur Werte unter 30 mm (Totzone), bleibt das Modul online und der Tank gilt als voll (100 %, das Display zeigt den Hinweis „Totzone: Füllstand gilt als voll“); bei Werten über 3000 mm gibt es keinen Füllstand und das Display zeigt „Abstand über 3000 mm“ |
| A02YYUW-Zeitüberwachung | erst 5 s ohne einen Rahmen mit richtiger Prüfsumme → offline |
| BMS-Zeitüberwachung | 15 s ohne Antwort → offline |
| Victron-Zeitüberwachung | 15 s ohne Rundruf → offline |
| I²C-Erkennung | nicht gefundene Bausteine werden als offline gemeldet |

Der Zustand wandert als **`online`-Bitfeld** in jedes Telemetriepaket:

| Bit | Bedeutung |
|---|---|
| `1 << 0` | JBD-BMS |
| `1 << 1` | Victron |
| `1 << 2` | Frischwassertank |
| `1 << 3` | BNO055 |
| `1 << 4` | Klimasensor (BME280/BMP280) |
| `1 << 5` | DS18B20 |

## BLE-Verbindung zum Display

Der Sensor ist **Server (Peripheral)**, das Display ist Client.

| | |
|---|---|
| BLE-Name | **`CaravanSensor`** |
| Dienst-UUID | `5ca7ab00-0001-4b00-8b00-000000000001` |
| Sendetakt | **1 Paket je Sekunde** |
| Protokollversion | 11 (`CARAVAN_BLE_VERSION`) |
| Verschlüsselung | LE Secure Connections mit Bonding, **ohne Passkey** („Just Works“); neue Displays nur nach **BOOT-Taste** (5 Minuten) oder solange nichts gekoppelt ist |

| Charakteristik | UUID (Endung) | Zugriff | Inhalt |
|---|---|---|---|
| Telemetrie | `-0002-` | Lesen + Notify | alle Messwerte |
| Kalibrierung | `-0003-` | Lesen + Schreiben | Tank- und Fahrzeugmaße |
| Kommando | `-0004-` | Schreiben | Steuerbefehle |
| Gerätesuche | `-0005-` | Lesen + Notify | Ergebnis der BLE-Suche |
| OTA-Daten | `-0006-` | verschlüsseltes Schreiben, auch ohne Antwort | signierte Firmware-Blöcke (Operation 5: mit Versatz) |
| OTA-Status | `-0007-` | verschlüsseltes Lesen | Fortschritt und Fehler |
| Gas | `-0008-` | verschlüsseltes Lesen + Notify | Gasbericht (`BleGasReport`, 36 Byte): Quelle, Flags, Füllstand, Mopeka-Höhe, Temperatur, Batterie, Qualität |

Trennt das Display die Verbindung, startet der Sensor die Werbung von selbst neu.

> **Der Sensor ist gleichzeitig Client**, nämlich gegenüber dem JBD-BMS. Beide Rollen laufen
> im selben BLE-Stapel. Das ist beim Ändern globaler BLE-Einstellungen zu beachten: sie
> wirken auf beide Rollen.

Der gemeinsame Vertrag steht in [`include/BleLink.h`](include/BleLink.h) — diese Datei muss in
beiden Projekten **byteweise identisch** sein. `tools/check_blelink.py` prüft das bei jedem
Build.

## Übertragene Daten

Die Telemetrie ist eine **gepackte Binärstruktur** von 180 Byte, kein JSON — nur so passt
sie in ein einzelnes Notify-Paket. Aufbau (gekürzt, vollständig in `BleLink.h`):

```c
struct BleTelemetry {
  uint8_t version;      // Protokollversion, derzeit 11
  uint8_t flags;        // Simulationsbetrieb, Laderichtung, …
  uint8_t online;       // welcher Fühler liefert (Bitfeld, siehe oben)
  uint8_t solarState;   // 0 offline, 1 Bulk, 2 Absorption, 3 Float
  float pitchMm, rollMm, rawPitchDeg, rawRollDeg, pitchDeg, rollDeg;
  float vehicleLengthMm, vehicleWidthMm;
  float insideC, outsideC, awningC, humidity, pressure;
  float waterLiters, waterPercent, waterDistanceMm, fill2Percent;
  float batteryV, batterySoc, batteryA, batteryPower, batteryTemp;
  float cellMin, cellMax, cellDiff;
  uint16_t batteryCycles;  uint8_t cellCount;  uint8_t reservedB;
  float solarW, solarA, solarPvV, solarBattV;
  float gasPercent, gasKg;
  float reserved0, reserved1;   // ACHTUNG: NICHT frei, siehe unten
  float gasRaw;                 // HX711-Rohwert, auch ohne Kalibrierung
  float gasScale;               // Rohwerte je kg; 0 oder 1 = nicht kalibriert
  float levelLearnDeg;          // Nachweis der eingelernten Einbaulage
  float sensorFreeKb;      // freier Speicher des Sensors, Diagnose
  char  firmware[12];
  uint16_t levelLearnRevision; // Antwortzaehler der Kalibrierung
  uint8_t levelLearnState, levelLearnReserved;
  float levelMotionDeg, levelRequiredDeg;
};
```

Die Struktur ist **180 Byte** groß und passt damit bei MTU 185 in ein einziges Notify.

> **`reserved0` und `reserved1` sind trotz ihres Namens NICHT frei.** Sie tragen seit
> Protokollfassung 3 die Rest- und Gesamtkapazität der Batterie in Amperestunden für die
> Restlaufzeitschätzung. Der Name blieb nur, damit die Reihenfolge der Felder unverändert
> bleibt. Wer sie für etwas Neues benutzt, zerstört die Restlaufzeitanzeige.

**Tatsächlich ohne Funktion** sind `fill2Percent` (ein zweiter Füllstandssensor) und
`reservedB`. Sie sind vorgesehen, werden aber von keinem Fühler befüllt.

**Zustandsbits in `flags`:**

| Bit | Bedeutung | Status |
|---|---|---|
| `1 << 0` | Simulationsbetrieb | implementiert |
| `1 << 1` | Gaswert bekannt | implementiert |
| `1 << 2` / `1 << 3` | Tür offen / Türzustand bekannt | **nur vorbereitet** — wird ausschließlich im Simulationsbetrieb gesetzt, es gibt keinen Türkontakt |
| `1 << 4` / `1 << 5` | Batterie lädt / entlädt | implementiert |
| `1 << 6` | zweiter Füllstand bekannt | **Reserve** |
| `1 << 7` | Gasgewicht in kg bekannt | implementiert bei gültiger HX711-Messung |

**Simulationsbetrieb:** Über Kommando `0x02` lassen sich erfundene, plausible Werte erzeugen,
um die Oberfläche ohne angeschlossene Fühler zu prüfen. Das Bit `BLE_FLAG_SIMULATION` ist
dabei gesetzt, damit erkennbar bleibt, dass es keine echten Messwerte sind.

## Einstellungen speichern

Alles liegt im **NVS**, verteilt auf **drei** Namensräume:

| Namensraum | Inhalt |
|---|---|
| `caravan` | `bmsAddr`, `vicAddr`, `vicKey`, `vicPrio`, `modMask`, `demo`, `gasOff`, `gasScale`, `gasTare`, `gasCap`, `gasSrc`, `mopMac`, `senMac`, `mopEmp`, `mopFull`, `dsOut`, `dsAwn` |
| `level-zero` | Nullpunkt (`nullup`, dazu `x`/`y` nur zur Anzeige), Einbaulage (`achsen`) und Fahrzeugmaße (`length`, `width`) |
| `tank-cal` | Tankmaße: `empty`, `full`, `capacity` |

Die Werte in `Config.h` sind nur **Vorgaben für den Erstbetrieb**. Sobald über das Display
etwas eingestellt wurde, gilt der gespeicherte Wert.

Die optionale, nicht versionierte Datei `include/Secrets.h` kann Adresse und Schlüssel des
Victron-Reglers vorbelegen; eine Vorlage liegt als `Secrets.example.h` bei. Nötig ist sie
nicht — beides lässt sich auch am Display eintragen.

## Aufspielen

```bash
cd sensor-esp
pio run -e esp32dev -t upload --upload-port /dev/cu.usbserial-0001
```

Diese OTA-fähige Version **einmalig über USB** aufspielen. Danach nimmt der Sensor
signierte Firmware-Blöcke über die bestehende, verschlüsselte BLE-Verbindung vom
Display an. Er baut weiterhin **kein WLAN** auf. Während der Übertragung hält er seinen Funk frei (kein Scan,
keine BMS-Abfragen) und nimmt ein Datenpaket nur an, wenn sein Versatz genau an den bisherigen Stand
anschließt; das Display liest den Stand und setzt bei Lücken dort neu an. Ab Version 1.17.0 (Protokoll 10)
muss dazu **auch der Sensor einmal per USB** aktualisiert werden. Signatur und SHA-256-Prüfsumme
werden im Sensor selbst geprüft; das neue Image landet im inaktiven App-Slot.
Der Sensor bestätigt das neue Image nach erfolgreicher Initialisierung; stürzt
es zuvor ab, kann der Bootloader auf das bisherige Image zurückfallen. Für Fehler
nach bestätigtem Start bleibt USB als Rettungsweg.

Lässt sich das Board nicht ansprechen, beim Start des Vorgangs die **BOOT**-Taste gedrückt
halten.

## Diagnose

Die serielle Schnittstelle (115200 Baud) gibt beim Start und im Betrieb Klartext aus:

```bash
pio device monitor -b 115200
```

Darin unter anderem: gefundene I²C-Bausteine, Zustand von BMS und Victron, Ergebnisse der
BLE-Suche, Verbindungs- und Trennmeldungen des Displays, Fehlermeldungen der
Plausibilitätsprüfung.

Beim Start steht dort auch, ob am I²C-Bus etwas antwortet; fehlen die Bausteine (Aufbau ohne Fühler, vertauschte SDA/SCL), heißt
es „NICHTS antwortet“, und Neigung und Innenklima bleiben leer. Nach dem Flashen erscheint „BLE advertising as 'CaravanSensor'“,
sobald der Sensor für das Display sichtbar ist. Wird er trotzdem nicht gefunden, hilft kurzes Trennen vom Strom; auch USB-Kabel
und Netzteil prüfen.

Zusätzlich meldet der Sensor seinen **freien Speicher** (`sensorFreeKb`) und seinen
**Firmwarestand** in jedem Telemetriepaket; beides ist am Display unter `/api/system`
sichtbar.

## Fehlerverhalten

| Fall | Verhalten |
|---|---|
| Fühler antwortet nicht | betroffener Wert wird als offline gemeldet, der Rest läuft weiter |
| Unplausibler Messwert | Rahmen wird verworfen, letzter gültiger Wert bleibt stehen, danach Zeitüberwachung |
| BMS nicht erreichbar | Wiederverbindungsversuche; nach 15 s gilt es als offline |
| Display trennt die Verbindung | Werbung startet neu, Messung läuft unverändert weiter |
| Modul am Display abgeschaltet | der Fühler wird gar nicht mehr abgefragt |

Ein einzelner ausgefallener Fühler legt also **nie** das ganze Gerät lahm.

## Bekannte Einschränkungen und offene Punkte

| Punkt | Zustand |
|---|---|
| **Mopeka Pro** | am Rechner geprüft und **am Gerät mit einem echten Sensor erprobt** |
| **Senso4s** | gebaut und am Rechner geprüft, **noch nicht mit einem echten Sensor erprobt** (Rundruf, Verbindung für Konfiguration und Nullabgleich, Kopplung und Adresstyp offen) |
| **Funkupdate des Sensors** | über BLE am Gerät erprobt (Protokoll 10, Fenster mit Versatz); die Dauer hängt vom Funk ab |
| **Türkontakt** | im Protokoll vorbereitet, **nicht implementiert** |
| **Zweiter Füllstand** | `fill2Percent` steht im Protokoll, wird von keinem Fühler befüllt |
| **Luftfeuchte** | nur mit einem BME280; ein BMP280 hat keinen Feuchtefühler |
| **Kopplung ohne Passkey** | „Just Works“: verschlüsselt, aber ein aktiver Angreifer beim allerersten Koppeln wäre nicht erkennbar; neue Displays koppeln nur nach BOOT-Taste (5 Minuten) |
| **Bibliothek** | `Adafruit BMP280 Library` ist zusätzlich eingebunden, damit beide Bausteine laufen |

---

## Verwandte Dokumentation

- [Gesamtsystem und Einsteigeranleitung](../docs/HANDBUCH.md)
- [Display-ESP](../display-esp-next/README.md)
- [Schaltplan der Messfühler](schaltplan.svg)
