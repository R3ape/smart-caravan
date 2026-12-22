# Display-ESP, Gerätedokumentation — Waveshare ESP32-S3-Touch-LCD-7B

**Deutsch** · [English](GERAET.en.md)

Bedien- und Anzeigeeinheit des [Smart-Caravan-Systems](../../docs/HANDBUCH.md). Dieses Gerät zeigt die
Messwerte an, bedient sich über Touch, betreibt den eigenen Access Point mit Weboberfläche und
schreibt das Messwertprotokoll auf die microSD-Karte.

> **Wichtig zur Aufgabenteilung:** Dieses Gerät **misst selbst nichts**. Alle Fühlerwerte
> kommen über Bluetooth vom [Sensor-ESP](../../sensor-esp/README.md). Die einzige Messquelle des
> Displays ist der Shelly-Landstromzähler, den es über HTTP abfragt.
>
> Insbesondere laufen **JBD-BMS, Victron-BLE und VE.Direct NICHT über dieses Gerät**, sondern
> ausschließlich über den Sensor-ESP.

---

## Inhalt

- [Hardware](#hardware)
- [Pinbelegung](#pinbelegung)
- [Build-Umgebungen](#build-umgebungen)
- [Framework und Bibliotheken](#framework-und-bibliotheken)
- [Speicher und Partitionen](#speicher-und-partitionen)
- [Grafikausgabe und LVGL](#grafikausgabe-und-lvgl)
- [Startbildschirm](#startbildschirm)
- [WLAN und Access Point](#wlan-und-access-point)
- [Weboberfläche und HTTP-Schnittstelle](#weboberfläche-und-http-schnittstelle)
- [BLE-Verbindung zum Sensor-ESP](#ble-verbindung-zum-sensor-esp)
- [Shelly-Anbindung](#shelly-anbindung)
- [Einstellungen speichern](#einstellungen-speichern)
- [Datenprotokollierung](#datenprotokollierung)
- [Diagnose](#diagnose)
- [Sicherheitsmechanismen](#sicherheitsmechanismen)
- [Aufspielen](#aufspielen)
- [Bekannte Einschränkungen und offene Punkte](#bekannte-einschränkungen-und-offene-punkte)

---

## Hardware

| | |
|---|---|
| Board | **Waveshare ESP32-S3-Touch-LCD-7B** |
| Modul | ESP32-S3 (QFN56), Revision 0.2 |
| Anzeige | 7 Zoll, **1024 × 600** Pixel, RGB-Parallelanschluss |
| Touch | **GT911**, kapazitiv, über I²C, Adresse `0x5D` |
| I/O-Erweiterung | **CH32V003-basiert**, I²C-Adresse `0x24`, mit Registerprotokoll |
| Flash | 16 MB, Betriebsart **DIO** |
| PSRAM | 8 MB, Betriebsart **OPI** (oktal) |
| Speicherkarte | microSD über FSPI |

> **Zur I/O-Erweiterung:** Das 7B verwendet **nicht** den CH422G des älteren 7-Zoll-Modells,
> sondern einen CH32V003 mit eigenem Registerprotokoll. Beispielcode für das alte Board passt
> an dieser Stelle nicht.

*PSRAM = zusätzlicher Arbeitsspeicher außerhalb des Chips. Er ist langsamer als der interne
Speicher, aber groß genug für die beiden Vollbildpuffer der Anzeige.*

## Pinbelegung

### RGB-Anzeige

| Signal | GPIO |
|---|---|
| HSYNC | 46 |
| VSYNC | 3 |
| DE | 5 |
| PCLK | 7 |
| DISP | nicht belegt (−1) |

**Datenleitungen** (16 Bit, in dieser Reihenfolge):
`14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40`

**Zeitverhalten** (aus dem Waveshare-Referenzbeispiel übernommen):

| Parameter | Wert |
|---|---|
| Pixeltakt | 30 MHz |
| HSYNC Puls / hinten / vorn | 162 / 152 / 48 |
| VSYNC Puls / hinten / vorn | 45 / 13 / 3 |
| Bildwiederholrate | rund 32,7 Hz |

> Die Zeitwerte nur mit Sicht auf das Display ändern — ein falscher Pixeltakt äußert sich als
> zerrissenes Bild.

### I²C, Touch und Speicherkarte

| Signal | GPIO | Anmerkung |
|---|---|---|
| I²C SDA | 8 | gemeinsam für Touch und I/O-Erweiterung |
| I²C SCL | 9 | |
| Touch-Interrupt | 4 | |
| SD MOSI | 11 | FSPI |
| SD SCK | 12 | |
| SD MISO | 13 | |
| SD CS | **kein GPIO** | liegt an der I/O-Erweiterung, siehe unten |
| SD-Takt | — | 20 MHz |

Der SD-Bibliothek wird GPIO 15 als **Attrappe** übergeben, weil sie zwingend einen CS-Pin
verlangt. Dieser Pin ist nicht verdrahtet; die tatsächliche Auswahl der Karte übernimmt
`BoardDisplay::setSdSelected()` über die I/O-Erweiterung.

### Anschlüsse an der I/O-Erweiterung (`0x24`)

| Nummer | Funktion |
|---|---|
| 1 | Touch-Reset |
| 2 | Hintergrundbeleuchtung ein/aus |
| 3 | Display-Reset |
| 4 | Chip-Select der Speicherkarte |
| 5 | USB-Umschaltung |

| Register | Bedeutung |
|---|---|
| `0x02` | Betriebsart je Anschluss (Eingang/Ausgang) |
| `0x03` | Ausgangspegel |
| `0x04` | Eingangspegel |
| `0x05` | PWM — Helligkeitsregelung |
| `0x06` | Analogeingang |

> **Die PWM ist invertiert:** ein hoher Wert bedeutet dunkler. Die Firmware rechnet das um und
> begrenzt bei 247, damit die Beleuchtung nie ganz ausgeht.

## Build-Umgebungen

Es gibt **zwei** Umgebungen in `platformio.ini`:

| Umgebung | Definition | Verwendung |
|---|---|---|
| `waveshare_7` | vollständige Konfiguration | Standard (`default_envs`) |
| **`waveshare_7_knaus`** | `extends = env:waveshare_7`, **keine Abweichungen** | **Knaus-Display** |

Beide erzeugen die gleiche Firmware. `waveshare_7_knaus` existiert als Alias, damit
bestehende Aufrufe mit diesem Namen weiter funktionieren; die frühere eigenständige
Oberfläche liegt außerhalb des Builds im Archiv.

```bash
pio run -e waveshare_7_knaus              # bauen
pio run -e waveshare_7_knaus -t upload    # aufspielen
pio run -e waveshare_7_knaus -t uploadfs  # Startbild in die LittleFS-Partition
```

### Eigener Paketbaum

Das Display baut mit **`core_dir = .pio-core`** — einem eigenen PlatformIO-Paketbaum im
Projektordner. Zwei Gründe:

1. Der globale Paketbaum wird nicht mehr verändert. Display und Sensor benutzen
   unterschiedliche Arduino-Hauptversionen und haben sich zuvor gegenseitig den Core
   überschrieben.
2. Das Display braucht eine eigene, aus der Quelle gebaute ESP-IDF.

Der **erste** Build lädt die Pakete neu und baut die IDF vollständig — das dauert einige
Minuten und belegt etwa 6 bis 9 GB.

### Angepasste IDF-Konfiguration

| Option | Grund |
|---|---|
| `CONFIG_ESP32S3_DATA_CACHE_LINE_64B=y` | stabiler Betrieb der RGB-Ausgabe |
| `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y` | Programmcode aus dem PSRAM |
| `CONFIG_SPIRAM_RODATA=y` | konstante Daten aus dem PSRAM |
| `CONFIG_LCD_RGB_RESTART_IN_VSYNC=n` | behebt versetzte Bildreste, siehe unten |

> **Zur letzten Option:** Die vorkompilierte Arduino-IDF setzt sie auf `y`; die Vorgabe des
> Herstellers ist `n`. Mit `y` konnte die Bildausgabe beim Start um eine Pufferhöhe
> verrutschen und blasse Textreste hinterlassen. Der Fix ist in `platformio.ini` hinterlegt.

> **Stolperstelle bei Änderungen an `custom_sdkconfig`:** Ob die IDF überhaupt neu gebaut
> wird, entscheidet allein eine Prüfsumme im Kopf der erzeugten `sdkconfig.defaults`. Und
> `sdkconfig.<Umgebung>` wird nur erzeugt, wenn sie noch **nicht existiert**. Greift eine neue
> Option nicht, **beide** erzeugten Dateien löschen und neu bauen.

## Framework und Bibliotheken

| | Version |
|---|---|
| Plattform | pioarduino `55.03.311` |
| Arduino-Core | 3.3.11 |
| ESP-IDF | 5.5.x |
| Board-Kennung in PlatformIO | `esp32-s3-devkitc-1` |
| Speicherart | `dio_opi` (Flash DIO, PSRAM OPI) |

> **Zur Flash-Betriebsart:** Der Flash-Baustein des 7B startet **nur mit DIO**. Mit `qio_opi`
> bleibt der ROM-Lader nach dem ersten Segment hängen. Verifiziert am Werksabbild von
> Waveshare.

| Bibliothek | Version | Zweck |
|---|---|---|
| `lvgl/lvgl` | **9.5.0** | grafische Oberfläche |
| `bblanchon/ArduinoJson` | 6.21.6 | JSON für die HTTP-Schnittstelle |
| `h2zero/NimBLE-Arduino` | **2.5.1** | Bluetooth Low Energy |
| Wire, SPI, SD, FS, LittleFS | Core | I²C, Speicherkarte, Dateisysteme |
| WiFi, WebServer, DNSServer, HTTPClient | Core | Netzwerk und Weboberfläche |

> Der Sensor-ESP verwendet **NimBLE 1.4.3** — eine andere Hauptversion mit abweichender API.
> Beim Arbeiten an der BLE-Schicht immer prüfen, für welches Gerät der Code gilt.

## Speicher und Partitionen

`partitions16.csv` für 16 MB Flash:

| Name | Typ | Größe | Verwendung |
|---|---|---|---|
| `nvs` | Daten | 20 KB | Einstellungen |
| `otadata` | Daten | 8 KB | Wahl des aktiven App-Slots |
| `app0` / `app1` | Anwendung | **je 3 MB** | aktuelle und neue Firmware |
| `littlefs` | Daten | **9,9 MB** | Startbild und temporäres Updatepaket |
| `coredump` | Daten | 64 KB | Absturzabbild |

Aktuelle Firmware: rund 2,3 MB je App-Slot, etwa 64 KB internes RAM.

> `littlefs` behält bei der Umstellung den bisherigen Offset und die bisherige Größe;
> das Startbild bleibt erhalten. Die Partitionstabelle muss einmalig per USB geflasht werden.

Der LVGL-Arbeitsspeicher liegt mit **512 KB im PSRAM**, nicht im internen Speicher — sonst
blieben für WLAN, Bluetooth und Speicherkarte nur wenige Kilobyte übrig.

## Grafikausgabe und LVGL

| | |
|---|---|
| LVGL | 9.5.0 |
| Farbtiefe | RGB565 (16 Bit) |
| Zeichenmodus | `LV_DISPLAY_RENDER_MODE_DIRECT` |
| Bildpuffer | **zwei** Vollbildpuffer im PSRAM, ohne Kopieren genutzt |
| Bounce-Puffer | 5 Zeilen, zweimal im internen Speicher |
| Schriften | Montserrat 16/18/20/24, jeweils mit Umlaut-Ersatzschrift |

*Ein Bounce-Puffer ist ein kleiner Zwischenspeicher im schnellen internen RAM. Die
Bildausgabe liest daraus statt direkt aus dem langsameren PSRAM.* Ohne ihn zerreißt das Bild
bei 30 MHz — er ist nicht optional.

Die v8-Kompatibilitätsnamen von LVGL sind mit `LV_DISABLE_API_MAPPING=1` **abgeschaltet**.
Beispielcode aus dem Netz für LVGL 8 lässt sich hier nicht unverändert übernehmen: es heißt
`lv_obj_delete` statt `lv_obj_del`, `lv_obj_remove_flag` statt `lv_obj_clear_flag`.

## Startbildschirm

Beim Start erscheint das Logo mit einer Statuszeile, während Bluetooth, WLAN und
Speicherkarte hochlaufen. Es bleibt **mindestens 5 Sekunden** stehen und verschwindet
spätestens nach 10 Sekunden — der Hochlauf selbst braucht nur rund 3 Sekunden bis dorthin,
das Bild wartet also bewusst noch etwas.

Das Bild liegt als **rohes RGB565** unter `/bootlogo.rgb565` in der LittleFS-Partition — im
Programmspeicher wäre für 1,2 MB kein Platz. Erzeugt wird es aus `assets/bootlogo-source.png`:

```bash
python3 tools/make_bootlogo.py          # erzeugt data/bootlogo.rgb565
pio run -e waveshare_7_knaus -t uploadfs
```

Fehlt die Datei, startet das Gerät normal und zeigt nur den Schriftzug.

> **Fallstrick:** `LittleFS.begin()` sucht die Partition nach ihrer **Bezeichnung** und nimmt
> ohne Angabe `spiffs` an — unsere heißt `littlefs`. Ohne die ausdrückliche Angabe wird das
> Bild nicht gefunden, obwohl es da ist.

## WLAN und Access Point

| | |
|---|---|
| Betriebsart | `WIFI_AP_STA` — eigener Access Point immer, Verbindung ins fremde WLAN optional |
| Access-Point-Adresse | `192.168.4.1/24` |
| Vorgabename | `CaravanCockpit` |
| Passwort | pro Gerät beim ersten Start erzeugt (10 Zeichen, `esp_random()`), im NVS-Schlüssel `apPass`; sichtbar im Assistenten und im AP-Dialog; ein Wert aus `Secrets.h` oder ein selbst gesetztes Passwort hat Vorrang |
| Captive Portal | DNS läuft nur, solange ein Client am eigenen AP hängt |
| Modem-Sleep | **muss aktiv bleiben**, sonst bricht die Koexistenz von WLAN und BLE ab |

> **Der Access Point startet auch ohne externes WLAN und ohne Konfigurationspasswort.**
> Solange kein Konfigurationspasswort am Display gesetzt ist, bleiben die Web-Einstellungen
> gesperrt; Wasserwaage und Uhrzeitübernahme vom Handy funktionieren weiter.
>
> **Ausnahme:** Kommt die Anzeige nicht hoch, bleibt die Web-Konfiguration als Rettungsweg
> über das WLAN-Passwort des Access Points erreichbar.
>
> Die Betriebsart wird beim Start **einmal** festgelegt und im Betrieb nicht gewechselt.
> Die automatische STA-Wiederverbindung des Arduino-Cores ist abgeschaltet. Der eigene
> Verbindungsversuch pausiert bei verbundenem AP-Client und während der Netzsuche; nach
> zwei Fehlschlägen bleibt das externe WLAN bis zum Neustart oder zur manuellen Auswahl aus.
> Die Suche zeigt Scanfehler getrennt von leeren Ergebnissen an.
> Ein gespeichertes externes Netz lässt sich unter Setup → WLAN → Trennen oder auf der
> Web-Konfigurationsseite entfernen; der eigene Access Point bleibt dabei aktiv.

Das Captive Portal läuft bewusst nur bei verbundenem AP-Client: die verwendete
DNS-Bibliothek beantwortet sonst **jede** Anfrage mit `192.168.4.1` und würde im
Heim-WLAN als falsch antwortender DNS-Server auftreten.

## Weboberfläche und HTTP-Schnittstelle

| Pfad | Inhalt | Schutz |
|---|---|---|
| `/`, `/waage` | Wasserwaage und Messwerte | **offen** |
| `/konfig`, `/full` | umfangreiche Konfiguration; ohne Anmeldung erscheint eine Passwortseite | Passwort (Formular + Sitzungs-Cookie) |
| `/i18n.js` | Sprachdatei der Weboberfläche: Wörterbuch der gewählten Sprache und Übersetzer | **offen** |
| `/van-side.jpg`, `/van-rear.jpg` | Fahrzeuggrafiken | offen |
| Captive-Portal-Pfade | `/generate_204`, `/hotspot-detect.html`, `/ncsi.txt` … | offen |

**Ohne Anmeldung erreichbare API-Pfade** — bewusst kurz gehalten:
`/api/telemetry`, `/api/time`, `/api/status`, `/api/system`, `/api/network`,
`/api/sensor/status` und `/api/login` (die Anmeldung selbst).

**Alles andere unter `/api/` ist geschützt.** Die Prüfung läuft als Middleware **vor** dem
Routing nach dem Muster „alles geschützt außer dieser Liste" — eine später ergänzte Route ist
damit automatisch geschützt.

Wichtige geschützte Routen (Auswahl):

| Methode | Pfad | Zweck |
|---|---|---|
| GET | `/api/config` | gesamte Konfiguration lesen |
| PUT | `/api/config/ap` | Access Point ändern |
| PUT | `/api/config/brightness` | Helligkeit |
| PUT | `/api/config/language` | Sprache (0 Deutsch, 1 English, 2 Nederlands); das Display startet danach neu |
| POST | `/api/login` | Anmeldung: JSON `{"password": …}`, setzt das Sitzungs-Cookie `sc` (`HttpOnly`, `SameSite=Strict`, 30 min) |
| PUT | `/api/config/modules` | aktive Module |
| PUT | `/api/config/calibration` | Tank- und Fahrzeugmaße |
| PUT | `/api/config/shelly` | Shelly einrichten |
| GET/POST | `/api/ble/scan`, `/api/device/scan` | BLE-Suche |
| PUT | `/api/device/select`, `/api/device/clear` | BMS/Victron zuordnen |
| POST | `/api/level/zero` | Wasserwaage nullen |
| POST | `/api/gas/tare` | Gaswaage tarieren |
| GET | `/api/history`, `/api/history.csv` | Verlauf |
| GET | `/api/backup` | Einstellungen als JSON sichern |
| POST / GET | `/api/ota/upload`, `/api/ota/status` | signiertes Paket hochladen und Fortschritt lesen |
| PUT | `/api/wifi/connect` | externes WLAN verbinden |

## BLE-Verbindung zum Sensor-ESP

Das Display ist **Client (Central)**, der Sensor ist Server. Der gemeinsame Vertrag steht in
[`include/BleLink.h`](../include/BleLink.h) — diese Datei ist in beiden Projekten identisch. Ein
Vorabskript (`tools/check_blelink.py`) prüft das bei jedem Build.

| | |
|---|---|
| Eigener BLE-Name | `CaravanDisplay` |
| Zielgerät | `CaravanSensor` |
| MTU | 185 — damit die 180 Byte Telemetrie in ein Notify passen |
| Protokollfassung | 11 (`CARAVAN_BLE_VERSION`) |
| Empfangstakt | 1 Paket je Sekunde |
| Verschlüsselung | LE Secure Connections, **gekoppelt, ohne Passkey** („Just Works“) |

Für Sensor-Updates nutzt das Display die GATT-Charakteristiken `-0006-` (Blöcke) und `-0007-` (Status). Der Sensor prüft
die Signatur selbst. Ab Fassung 10 sendet das Display in Fenstern zu 12 Paketen ohne Einzelquittung; jedes Paket trägt seinen
Versatz im Image (`[5][Versatz u32 LE][Nutzdaten]`), danach liest es den Stand aus `-0007-` und setzt bei Lücken dort neu an
(`include/OtaTransfer.h`, Hosttest `test_ota_transfer`).

Die Kopplung läuft **ohne Passkey** („Just Works“, Fassung 11): beide Geräte handeln den Schlüssel selbst aus, im Quelltext
steht kein Geheimnis. Der Sensor nimmt ein neues Display nur an, solange er noch nirgends gekoppelt ist, oder fünf Minuten
nach einem Druck auf seine **BOOT-Taste**; das gekoppelte Display darf immer verbinden. Nach drei Fehlversuchen werfen
beide Seiten ihre Bindungen weg. Wurde das Display getauscht, den Sensor kurz per BOOT-Taste freigeben.

Ohne gespeicherte Gegenstelle wird **gar nicht erst gesucht** — sonst würde sich das Display
mit dem erstbesten Gerät koppeln, das den Dienst bewirbt.

Der BLE-Controller wird **vor** dem WLAN gestartet. Andersherum bricht die
Koexistenzprüfung der IDF ab.

Die Verbindungspflege läuft im eigenen Task `sensor-gateway` (Kern 0, 12 KB Stapel), damit
ein blockierender Suchlauf die Bedienoberfläche nicht anhält. Verbindungsabbrüche werden
gezählt und stehen unter `/api/system` als `ble_disconnects`.

## Shelly-Anbindung

Die **einzige** eigene Messquelle des Displays. Ein Shelly-Zwischenstecker im selben WLAN
wird über HTTP abgefragt.

| | |
|---|---|
| Abfragetakt | 5 s bei Erfolg |
| Bei Fehler | Verdopplung bis höchstens 60 s |
| Erkennung | Generation 1 und 2 werden automatisch unterschieden |
| Gemessen | Leistung, Spannung, Energiezähler |
| Berechnet | Kosten seit Start, aus dem eingestellten Strompreis |

> **Offener Prüfpunkt:** Bei Generation 1 wird der Energiezähler durch 60 geteilt, weil er
> laut Herstellerdokumentation in Wattminuten zählt. Das ist **an keinem Gerät überprüft**.
> Rohzählerstand und erkannte Generation stehen in `/api/telemetry` für die Gegenprobe.

## Einstellungen speichern

Alle Einstellungen liegen im **NVS** unter dem Namensraum `display`.

Beim Start prüft `deviceInitConfig()` eine Konfigurationsversion und ergänzt fehlende Felder
mit sicheren Vorgaben; bestehende Werte werden dabei **nie** überschrieben. Eine bereits
benutzte Installation gilt als eingerichtet, damit der Assistent sie nicht überfällt.

**Werkseinstellungen** (Setup → System, rot abgesetzt, mit Rückfrage) löschen den Speicher
des Displays. Bei bestehender BLE-Verbindung bekommt zuerst der Sensor den Löschbefehl;
er leert dann **alle drei Namensräume**. Ist er offline, behält er seine Einstellungen.
Die Messdaten auf der Karte bleiben erhalten.

## Datenprotokollierung

| | |
|---|---|
| Datei | `/logs/current.csv` auf der microSD |
| Takt | alle 30 Sekunden |
| Format | semikolongetrennt, mit Uhrzeit und Gültigkeitsfeld; **15 Spalten** |
| Spalten | `uptime_ms;epoch_s;valid;inside_c;outside_c;awning_c;pitch_mm;roll_mm;water_l;water_pct;battery_v;solar_w;shore_w;humidity_pct;dewpoint_c` |
| Rotation | bei 2 MB, Archivdatei mit Zeitstempel |
| Aufbewahrung | 30 Tage |
| Untergrenze | unter 32 MB frei pausiert die Protokollierung |
| Systemprotokoll | `/logs/system/JJJJ-MM-TT.log` |

Luftfeuchte und Taupunkt stehen **am Ende** der Zeile, nicht in der Mitte. Das ist kein
Schönheitsfehler, sondern Pflicht: Der Verlaufsleser wertet die Zeile mit einem festen
`sscanf`-Format über 13 Felder aus. Eine neue Spalte in der Mitte verschöbe alles dahinter —
die Feuchte stünde dann als Nickwinkel im Diagramm. Angehängt überliest `sscanf` sie einfach,
und vorhandene Dateien bleiben auswertbar.

Fehlt der Feuchtefühler, bleiben beide Spalten **leer** statt `nan` — eine leere Zelle ist
beim Auswerten eindeutig.

### Karte im Betrieb ziehen

Der Wiederanlauf ist am Gerät geprüft. Wird die Karte gezogen, erkennt das Display den Fehler
beim nächsten Schreibversuch (also spätestens nach 30 Sekunden) und versucht es danach mit
wachsendem Abstand erneut: 5, 10, 20, 40, 80 Sekunden. Jeder Versuch meldet im
Systemprotokoll, was er vorgefunden hat. Steckt die Karte wieder, erscheint `Karte bereit`
mit der tatsächlichen Größe — daran ist zu erkennen, dass der Treiber wirklich neu aufgesetzt
hat.

> **Drei Fallstricke stecken darin**, alle am Gerät aufgedeckt:
> `SD.begin()` gibt sofort `true` zurück, solange noch ein Kartentreiber registriert ist —
> ohne vorheriges `SD.end()` findet gar kein neuer Anlauf statt. Eine gezogene Karte meldet
> **0 Byte Gesamtgröße**, was nicht „voll" heißt, sondern „weg". Und nach einem gescheiterten
> Neuversuch muss der nächste ausdrücklich eingeplant werden, sonst gibt das Gerät bis zum
> Neustart auf.

Die Kartenzugriffe laufen **im Sensortask**, nicht in der Hauptschleife: das Anhängen an die
CSV blockiert bis zu 346 ms, wenn das Dateisystem einen neuen Block belegen muss — in der
Hauptschleife wäre das ein sichtbarer Ruckler in Touch und Weboberfläche. Alle Zugriffe teilen
sich eine Sperre mit Wartezeitbegrenzung.

## Diagnose

`/api/system` liefert unter anderem:

| Feld | Bedeutung |
|---|---|
| `heap_free`, `heap_min`, `heap_largest` | interner Speicher |
| `psram_free` | freier PSRAM |
| `uptime_ms` | Laufzeit |
| `sd_online`, `logging` | Zustand der Speicherkarte |
| `sensor_online`, `ble_disconnects` | Sensorverbindung |
| `ble_encrypted` | *nur auf dem Entwicklungszweig* |
| `lv_*` | LVGL-Speicher |
| `task_loop_hwm`, `task_sensor_hwm` | verbleibende Stapelreserve |
| `fb.frames`, `fb.late_writes` | Bildausgabe; `late_writes` muss 0 bleiben |

Zusätzlich schreibt das Gerät alle 10 Sekunden eine Kennzahlenzeile auf die serielle
Schnittstelle (115200 Baud), darunter die längsten Verweildauern für LVGL, Oberfläche, Web
und Speicherkarte.

**Safe-Mode:** Nach **vier** schnellen Neustarts in Folge startet das Gerät ohne Bluetooth und
ohne Shelly, damit die häufigste Absturzursache ausgeschlossen ist. Anzeige, WLAN und
Weboberfläche bleiben verfügbar. Nach 20 Sekunden stabiler Laufzeit wird der Zähler
zurückgesetzt.

## Sicherheitsmechanismen

| Mechanismus | Wirkung |
|---|---|
| Beschränkung auf den eigenen AP | alle Webzugriffe aus dem externen WLAN werden mit `403` abgewiesen, auch Anzeigeseiten und Telemetrie |
| Fail-closed-Middleware | läuft vor dem Routing; neue Routen sind automatisch geschützt |
| Passwort | im NVS als **gesalzener SHA-256**; Anmeldung über eine Formularseite mit Sitzungs-Cookie (`HttpOnly`, `SameSite=Strict`, 30 min), HTTP-Basic bleibt für Skripte gültig |
| Fehlversuchsbremse | nach fünf Fehlversuchen zeitweise Sperre (`429`); falsches Passwort liefert `401` |
| Web-Konfiguration ohne Passwort gesperrt | der AP und die Wasserwaage bleiben erreichbar; Rettungsweg bei ausgefallener Anzeige |
| CSRF-Prüfung | schreibende Anfragen prüfen den `Origin`-Kopf |
| Signierte Firmware | Upload nur aus dem eigenen AP, mit Web-Passwort und einmaliger Freigabe am Touchdisplay; Signatur und SHA-256 werden vor dem Schreiben geprüft |
| BLE gekoppelt | Telemetrie und Kommandos sind verschlüsselt |

## Aufspielen

```bash
cd display-esp-next
pio run -e waveshare_7 -t upload --upload-port /dev/cu.usbmodem1101
```

Diese OTA-fähige Version **einmalig über USB** aufspielen. Anschlussname unter macOS
`/dev/cu.usbmodem…`, unter Windows ein COM-Port. Danach signierte `.scu`-Pakete
über die Konfigurationsseite hochladen. Das Display schreibt den inaktiven App-Slot;
Sensor-Pakete leitet es über BLE weiter. Ein neues Display-Image wird erst nach
erfolgreichem Start von Anzeige, Access Point und LittleFS bestätigt; andernfalls
fordert es ein Rollback an.

Vor dem Upload unter **Setup → System** „Funkupdate 15 Min freigeben“ antippen. Eine Vollbildseite zeigt dann Bereitschaft,
Restzeit und während des Updates den Fortschritt (Sensor oder Display, Balken, Prozent, Kilobyte); „Abbrechen“ nimmt die
Freigabe zurück. Die Freigabe verfällt nach 15 Minuten und wird nach einem angenommenen Paket sofort verbraucht. Ein
abgelehnter Upload nennt den Grund (nicht freigegeben oder abgelaufen, anderes Update läuft, Anmeldung fehlgeschlagen,
Upload nur über das Caravan-WLAN). Die Versionsnummer des Pakets muss höher sein als die laufende.

> **Bekannte Eigenheit:** Nach dem Aufspielen verschwindet der USB-Anschluss gelegentlich.
> Kabel abziehen und wieder anstecken. Beim Öffnen des seriellen Monitors startet das Gerät
> neu — das ist normal für die USB-Serial/JTAG-Schnittstelle des ESP32-S3.

Bei einer Startschleife lässt sich das Gerät über **BOOT + RESET** in den Ladebetrieb
bringen.

## Bekannte Einschränkungen und offene Punkte

| Punkt | Zustand |
|---|---|
| **Kein HTTPS** | Anmeldung im Klartext, aber nur innerhalb des eigenen WPA2-Netzes |
| **Funkupdate** | Display- und Sensor-Update sind am Gerät erprobt; die Dauer des Sensor-Updates hängt vom Funk ab |
| **NVS unverschlüsselt** | WLAN-Passwort im Klartext; Flash-Verschlüsselung bewusst nicht aktiviert |
| **Kopplung ohne Passkey** | „Just Works“: verschlüsselt, aber ein aktiver Angreifer beim allerersten Koppeln wäre nicht erkennbar; neue Displays koppeln nur nach BOOT-Taste am Sensor |
| **Shelly Gen1** | Umrechnungsfaktor stützt sich allein auf die Herstellerdoku, kein Gen1-Gerät zum Prüfen vorhanden; erprobt ist ein Shelly Plus 1PM (Gen2) |
| **Kondensationswarnung** | braucht einen BME280; mit einem BMP280 fehlt die Luftfeuchte und die Warnung bleibt stumm |
| Betriebssystem | nur unter macOS erprobt |

---

## Verwandte Dokumentation

- [Gesamtsystem und Einsteigeranleitung](../../docs/HANDBUCH.md)
- [Sensor-ESP](../../sensor-esp/README.md)
- [Aufspielen beider Geräte](../../docs/HANDBUCH.md#komplettanleitung-von-null-bis-zum-laufenden-system)
