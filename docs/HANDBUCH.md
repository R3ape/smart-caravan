# Smart Caravan – Handbuch

**Deutsch** · [English](HANDBUCH.en.md) · [Zur Kurzanleitung](../README.md)

Wohnwagen-Überwachung aus zwei ESP32-Geräten: einem **Display-ESP** mit 7-Zoll-Touchscreen
im Innenraum und einem **Sensor-ESP**, der die Messfühler und die Fremdgeräte einsammelt.

| | |
|---|---|
| Display-ESP | Waveshare ESP32-S3-Touch-LCD-7B · **Cockpit-Oberfläche 2.2.5**, quer oder hochkant · [Details](../display-esp-next/README.md) · [Gerätedokumentation](../display-esp-next/docs/GERAET.md) |
| Sensor-ESP | klassischer ESP32 (`esp32dev`) · Firmware **1.20.9** · [Details](../sensor-esp/README.md) |
| Lizenz | MIT · [Web-Flasher und Releases](#release-und-web-flasher) |
| Verbindung | Bluetooth Low Energy, Telemetrie im Sekundentakt, Protokollfassung **11** |
| Sprachen | Deutsch, English, Nederlands (Anzeige und Weboberfläche) |
| Aufspielen | einmalig über USB, danach signierte Funkupdates über Display-WLAN und BLE |

---

## Inhalt

- [Ziel und Nutzen](#ziel-und-nutzen)
- [Die beiden Geräte](#die-beiden-geräte)
- [Systemarchitektur](#systemarchitektur)
- [Kommunikation zwischen Sensor und Display](#kommunikation-zwischen-sensor-und-display)
- [Unterstützte Sensoren und Fremdgeräte](#unterstützte-sensoren-und-fremdgeräte)
- [Verfügbare Messwerte](#verfügbare-messwerte)
- [Bedienoberfläche und Weboberfläche](#bedienoberfläche-und-weboberfläche)
- [Kondensationswarnung](#kondensationswarnung)
- [Ladesteuerung](#ladesteuerung)
- [Klima-Automatik](#klima-automatik)
- [Warnungen zum Laden und autarkes Stehen](#warnungen-zum-laden-und-autarkes-stehen)
- [WLAN, Access Point und BLE](#wlan-access-point-und-ble)
- [Projektstruktur](#projektstruktur)
- [Benötigte Hardware](#benötigte-hardware)
- [Softwarevoraussetzungen](#softwarevoraussetzungen)
- [Komplettanleitung: von null bis zum laufenden System](#komplettanleitung-von-null-bis-zum-laufenden-system)
- [Selbst bauen (für Entwickler und Nachbauten)](#selbst-bauen-für-entwickler-und-nachbauten)
- [Grundkonfiguration](#grundkonfiguration)
- [Datenprotokollierung und Diagnose](#datenprotokollierung-und-diagnose)
- [Fehlerdiagnose](#fehlerdiagnose)
- [Bekannte Einschränkungen](#bekannte-einschränkungen)
- [Sicherheit und Wartung](#sicherheit-und-wartung)
- [Hinweise zur Nutzung](#hinweise-zur-nutzung)
- [Release und Web-Flasher](#release-und-web-flasher)
- [Änderungsverlauf](#änderungsverlauf)

---

## Ziel und Nutzen

Im Wohnwagen sind die interessanten Werte über viele Geräte verstreut: das Batterie-Management
im Staufach, der Solarregler unter der Sitzbank, der Frischwassertank im Boden, die Gasflasche
in der Deichselbox. Jedes davon hat bestenfalls eine eigene App.

Smart Caravan fasst das auf **einem Bildschirm** zusammen:

- **Ein Blick statt fünf Apps** — Batterie, Solar, Landstrom, Wasser, Temperaturen und die
  Fahrzeugneigung auf einer Übersichtsseite.
- **Nivellieren ohne Wasserwaage** — der Neigungssensor rechnet die Schräglage direkt in
  Millimeter Auffahrhöhe um.
- **Verlauf statt Momentaufnahme** — alle 30 Sekunden schreibt das Display die Messwerte auf
  eine microSD-Karte; die Historienseite zeigt daraus den Tagesverlauf.
- **Eigenständig** — das System braucht keine Cloud, kein Internet und kein Fremdkonto. Der
  eigene Access Point genügt.

## Die beiden Geräte

Die Aufgabenteilung ist strikt: der Sensor-ESP **misst**, der Display-ESP **zeigt an,
speichert und bedient**.

| Aufgabe | Sensor-ESP | Display-ESP |
|---|:---:|:---:|
| Messfühler auslesen (I²C, OneWire, UART) | ✅ | — |
| JBD-Batteriemanagement über BLE | ✅ | — |
| Victron Solar über BLE und VE.Direct | ✅ | — |
| Gasfüllstand: Waage (HX711), Mopeka Pro (Funk) **oder** Senso4s (Funk), wählbar | ✅ | — |
| Plausibilitätsprüfung der Messwerte | ✅ | — |
| Touchbedienung, LVGL-Oberfläche | — | ✅ |
| WLAN, Access Point, Weboberfläche | — | ✅ |
| Shelly-Landstrommessung über HTTP | — | ✅ |
| Protokollierung auf microSD | — | ✅ |
| Einstellungen dauerhaft speichern | ✅ (eigene) | ✅ (führend) |
| Uhrzeit über NTP | — | ✅ |

**Der Sensor-ESP hat kein WLAN.** Er ist ausschließlich über Bluetooth erreichbar. Alle
Einstellungen erreichen ihn als Kommando vom Display.

## Systemarchitektur

```mermaid
flowchart LR
    subgraph Fremdgeraete["Fremdgeräte im Wohnwagen"]
        BMS["JBD-BMS<br/>Batteriemanagement"]
        VIC["Victron<br/>Solarregler"]
        SHELLY["Shelly<br/>Landstrommessung"]
    end

    subgraph Fuehler["Messfühler am Sensor-ESP"]
        BNO["BNO055 / BNO08x<br/>Neigung"]
        BME["BME280 / BMP280<br/>Innenklima"]
        DS["2x DS18B20<br/>Außen / Vorzelt"]
        TANK["A02YYUW<br/>Frischwasser"]
        HX["HX711<br/>Gaswaage"]
    end

    SENSOR["<b>Sensor-ESP</b><br/>ESP32<br/>Firmware 1.20.9"]
    DISPLAY["<b>Display-ESP</b><br/>ESP32-S3 + 7-Zoll-Touch<br/>Cockpit 2.2.5"]
    SD[("microSD<br/>Messwertprotokoll")]
    BROWSER["Handy / Notebook<br/>Weboberfläche"]

    BNO -->|I²C| SENSOR
    BME -->|I²C| SENSOR
    DS -->|OneWire| SENSOR
    TANK -->|UART2| SENSOR
    HX -->|GPIO| SENSOR
    BMS -->|BLE| SENSOR
    VIC -->|"BLE + VE.Direct (UART1)"| SENSOR

    SENSOR <==>|"<b>BLE</b><br/>Telemetrie 1x/s"| DISPLAY
    SHELLY -->|"WLAN / HTTP"| DISPLAY
    DISPLAY --> SD
    DISPLAY <-->|"eigener Access Point"| BROWSER
```

Der Sensor-ESP ist dabei **gleichzeitig BLE-Server und BLE-Client**: Server gegenüber dem
Display, Client gegenüber dem JBD-BMS. Die Victron-Daten liest er passiv aus den
Bluetooth-Rundrufen mit, ohne sich zu verbinden.

## Kommunikation zwischen Sensor und Display

Die Verbindung läuft über **BLE GATT**. Der Sensor betreibt einen Dienst mit sieben
Charakteristiken; der gemeinsame Vertrag steht in `include/BleLink.h` — diese Datei ist in
**beiden** Projekten (Sensor und Cockpit) byteweise identisch und muss es bleiben.

*GATT = das Datenmodell von Bluetooth Low Energy. Ein „Dienst" bündelt mehrere
„Charakteristiken"; das sind einzelne Datenpunkte, die gelesen, geschrieben oder als
„Notify" von selbst gesendet werden können.*

| Charakteristik | UUID (Kurzform) | Zugriff | Inhalt |
|---|---|---|---|
| Telemetrie | `…0002…` | Lesen + Notify | alle Messwerte, 180 Byte, **jede Sekunde** |
| Kalibrierung | `…0003…` | Lesen + Schreiben | Tankmaße und Fahrzeugmaße |
| Kommando | `…0004…` | Schreiben | Steuerbefehle vom Display |
| Gerätesuche | `…0005…` | Lesen + Notify | Ergebnis der BLE-Suche nach BMS/Victron |
| Update-Daten | `…0006…` | verschlüsseltes Schreiben | Firmware-Blöcke für den Sensor, ab Fassung 10 mit Versatz im Paket |
| Update-Status | `…0007…` | verschlüsseltes Lesen | empfangene Bytes, Fehlercode; das Display liest ihn, um nach Lücken dort fortzusetzen |
| Gas | `…0008…` | verschlüsseltes Lesen + Notify | Gasbericht (Quelle, Füllstand, Mopeka-Details), 36 Byte |

Dienst-UUID: `5ca7ab00-0001-4b00-8b00-000000000001`, die Charakteristiken enthalten
`-0002-` bis `-0008-`. Die aktuelle Protokollversion (`CARAVAN_BLE_VERSION`) ist **11**. Fassung 9 brachte die
Gas-Charakteristik, Fassung 10 die Sensor-Übertragung mit Versatz (siehe unten), Fassung 11 die Kopplung ohne Passkey.

Die Telemetrie ist eine **gepackte Binärstruktur**, kein JSON — nur so passt sie in ein
einzelnes Notify-Paket (MTU 185). Sie enthält neben den Messwerten drei Statusfelder:

- `online` — welcher Fühler gerade Daten liefert (BMS, Victron, Tank, BNO055, Klimasensor, DS18B20),
- `flags` — Zusatzzustände wie Simulationsbetrieb oder Lade-/Entladerichtung,
- `solarState` — Ladezustand des Solarreglers (offline, Bulk, Absorption, Float).

Damit erkennt das Display den Unterschied zwischen „0 gemessen" und „nichts empfangen" und
zeigt im zweiten Fall `--` statt einer erfundenen Null.

Sensor und Display prüfen die Protokollversion: passen die Fassungen nicht zusammen, kommt
keine Telemetrie an. Nach einer Protokolländerung müssen deshalb **beide** Geräte
aufgespielt werden.

**Sensor-Update über BLE (ab Fassung 10).** Das Display sendet das Image in **Fenstern zu 12 Paketen ohne
Einzelquittung**; jedes Datenpaket (`[5][Versatz u32][Nutzdaten ≤ 176 Byte]`) trägt seinen Versatz im Image. Nach
jedem Fenster liest das Display den Stand des Sensors. Der Sensor nimmt ein Paket nur an, wenn sein Versatz genau dem
bisher Empfangenen entspricht; fehlt etwas, meldet er seinen Stand, und das Display setzt genau dort neu an. Ein
verlorenes Paket kostet damit höchstens ein Fenster statt den ganzen Transfer. Während der Übertragung sucht der Sensor
nicht nach Victron oder Mopeka und fragt das BMS nicht ab, das Display fordert ein kurzes Verbindungsintervall und große
Pakete an und lässt WLAN-Wiederverbindungen ruhen. Der Ablauf ist am Rechner gegen einen simulierten Sensor getestet
(`test_ota_transfer`: Paketverlust bis 15 %, Lesefehler, volle Sendewarteschlange). Am Gerät sind Sensor- und
Display-Update erprobt; im seriellen Log steht danach „Sensor-OTA: … Byte in … ms“ mit Dauer und wiederholten Bytes.

**Kommandos vom Display an den Sensor** (Auszug, vollständig in `BleLink.h`):

| Code | Bedeutung |
|---|---|
| `0x01` | Wasserwaage auf null setzen |
| `0x04` / `0x05` / `0x06` | BLE-Gerät suchen / auswählen / löschen |
| `0x07` / `0x08` | Gaswaage tarieren / Flaschendaten setzen |
| `0x09` | aktive Module setzen (welche Fühler abgefragt werden) |
| `0x0A` | Victron-Quelle festlegen (BLE oder VE.Direct) |
| `0x0B` | Werkseinstellungen — löscht alle drei Namensräume des Sensors |
| `0x0C` | DS18B20 zuordnen (Rolle + ROM-Adresse) |
| `0x0D` | Gaswaage kalibrieren (Referenzgewicht in kg) |
| `0x0E` | Einbaulage: ruhende Referenz und kleine Nickbewegung oder manuell gewählte Vorwärtsachse |
| `0x0F` | Gasquelle wählen (0 aus, 1 Waage, 2 Mopeka, 3 Senso4s) |
| `0x10` | Mopeka: Höhe bei leer und voll setzen |
| `0x11` | Mopeka: aktuelle Höhe als leer (0) oder voll (1) übernehmen |
| `0x12` | Senso4s kurz verbinden: Byte 1 = Aktion (0 Konfiguration lesen, 1 schreiben mit Leergewicht, Gasmenge und Nutzung, 2 Nullabgleich) |
| `0x13` | Lesegerät für Mopeka/Senso4s: 0 = Sensorbox (Vorgabe), 1 = Display. Bei 1 hört die Sensorbox nicht mehr nach den Gassensoren |

## Unterstützte Sensoren und Fremdgeräte

| Gerät | Angebunden an | Schnittstelle | Status |
|---|---|---|---|
| BNO055 **oder** BNO08x Lagesensor | Sensor-ESP | I²C, `0x28`/`0x29` bzw. `0x4A`/`0x4B` | implementiert; der Baustein wird beim Start selbst erkannt |
| BME280 **oder** BMP280 Klimasensor | Sensor-ESP | I²C, `0x76` oder `0x77` | implementiert; der Baustein wird beim Start selbst erkannt. Ein BMP280 hat **keinen Feuchtefühler** |
| BME280 **oder** BMP280 als zweiter Innensensor | Display | I²C-Anschluss des Displays (SDA GPIO 8, SCL GPIO 9), `0x76` oder `0x77` | implementiert, **noch nicht am Gerät erprobt**; ein- und ausschaltbar unter Einstellungen → Sensoren → „Innen am Display“; der Baustein wird selbst erkannt, ein BMP280 hat keinen Feuchtefühler |
| DS18B20 (1 oder 2 Stück) | Sensor-ESP | OneWire, GPIO 27 | implementiert, **am Gerät erprobt**; **ein einzelner Fühler genügt**: er gilt als „Außen“, „Vorzelt“ bleibt leer (das Modul Vorzelt dann unter Setup → Module ausschalten); bei zwei Fühlern Zuordnung Außen/zweiter Fühler **am Display**, im Sensorspeicher abgelegt; der zweite Fühler heißt wahlweise „Innen 2“ oder „Vorzelt“ |
| A02YYUW Ultraschall | Sensor-ESP | UART2, 9600 Bd | implementiert und am Gerät in Betrieb; mit einem ca. 40 mm hohen **Schaumstoff-Kragen** um den Sensor läuft er stabil und zuverlässig |
| JBD-BMS | Sensor-ESP | BLE (Client) | implementiert, **am Gerät erprobt**; ein BMS mit neuer Firmware (z. B. DGJBD 4.x) schweigt ohne Anmeldung, der Sensor meldet sich dann wie die JBD-App an (Werkspasswort 123123, ein eigenes Passwort trägt man im BMS-Dialog des Displays ein) |
| Victron Solar (Instant Readout) | Sensor-ESP | BLE (passiv mitlesend) | implementiert, **am Gerät erprobt** (Leistung, Strom, Batteriespannung; der Funk-Datensatz enthält **keine PV-Spannung**) |
| Victron Solar (VE.Direct) | Sensor-ESP | UART1, 19200 Bd, nur Empfang | implementiert, **noch nicht am Gerät erprobt** |
| HX711 Gaswaage | Sensor-ESP | GPIO 34 (DT) / 32 (SCK) | implementiert; am Display kalibrierbar; am Gerät in Betrieb genommen (Wägezellen neu verschaltet) |
| Mopeka Pro Gassensor | Sensor-ESP | BLE, **nur passives Mitlesen** | implementiert, Hosttest vorhanden, **am Gerät mit einem echten Sensor erprobt** |
| Senso4s Gasflaschenwaage | Sensor-ESP | BLE, **passiv**: Füllstand, Batterie und Zustand stehen im Rundruf; nur Konfiguration und Nullabgleich verbinden **kurz** | implementiert, Hosttest vorhanden, **noch nicht am Gerät mit einem echten Sensor erprobt** |
| Shelly Landstromzähler | **Display-ESP** | WLAN / HTTP | implementiert; am Gerät erprobt mit einem **Shelly Plus 1PM (Gen2)**; der Gen1-Faktor stützt sich nur auf die Herstellerdokumentation |
| Türkontakt | — | — | **nur vorbereitet**, keine Auswertung |

## Verfügbare Messwerte

| Bereich | Werte |
|---|---|
| Lage | Nick- und Rollwinkel in Grad, Auffahrhöhe in Millimetern, Fahrzeugmaße |
| Klima | Innentemperatur, Luftdruck, Außentemperatur, Vorzelttemperatur; Luftfeuchte und daraus der **Taupunkt** nur mit einem BME280. Innen 1 kann aus der Sensor-Box, einem Sensor am Display oder dem Mittelwert beider kommen (siehe unten) |
| Wasser | Füllstand in Litern und Prozent, gemessener Abstand in Millimetern |
| Batterie | Spannung, Ladezustand, Strom, Leistung, Temperatur, Zellspannung min/max/Differenz, Zellzahl, Ladezyklen |
| Solar | Leistung, Strom, PV-Spannung, Batteriespannung, Ladezustand des Reglers |
| Landstrom | Leistung, Spannung, Energie, Kosten heute und seit Reisebeginn |
| Gas | Prozent und Kilogramm; bei der Waage der Rohwert und der Kalibrierfaktor, beim Mopeka Füllhöhe, Temperatur, Sensorbatterie, Signalqualität, Empfang und Alter, beim Senso4s Füllstand, Sensorbatterie, Zustand, Warnungen, Empfang und Alter — *nur bei aktiviertem Modul* |
| Diagnose | freier Speicher beider Geräte, Firmwarestände, Verbindungsabbrüche |

### Wettertendenz und Höhe

Aus dem Luftdruck zeigt die **Klima-Übersicht** (Tipp auf die Wohnklima-Karte) eine Wettertendenz in Worten:
„Voraussichtlich bleibt das Wetter gleich“, „… wird das Wetter besser“, „… schlechter“ oder „… schnell schlechter“.
Das ist eine **Tendenz, keine Vorhersage**. Das Display wertet aus, wie sich der Druck in den letzten drei Stunden
verändert hat (Ausgleichsgerade durch Werte im 10-Minuten-Abstand):

| Druckänderung in 3 Stunden | Anzeige |
|---|---|
| zwischen −1,5 und +1,5 hPa | bleibt gleich |
| ab +1,5 hPa | wird besser |
| ab −1,5 hPa | wird schlechter |
| ab −4 hPa | wird schnell schlechter (grob: Wetterumschwung, Wind) |

Die erste Aussage kommt etwa **eine Stunde** nach dem Start; vorher steht dort, dass noch Messwerte fehlen.
Die Druckwerte stehen im Messwertprotokoll (neue Spalte `pressure_hpa`). Nach einem Neustart lädt das Display die
letzten Stunden daraus nach, **sobald die Uhrzeit bekannt ist** (WLAN mit Internet). Ohne Uhrzeit beginnt die
Messung nach einem Neustart neu.

Der Trend ist nur am **ruhenden Standort** aussagekräftig. Beim Fahren oder bei einem Höhenwechsel verändert sich
der Druck ohne Wetter; springt er dabei um mehr als 6 hPa in 10 Minuten oder fehlen mehr als eine Stunde Messwerte,
beginnt die Auswertung neu.

**Höhe und Druck auf Meereshöhe:** Ein Wetterbericht nennt den Druck umgerechnet auf Meereshöhe, ein Sensor misst ihn
aber am Standort. Unter **Wohnklima → Höhe einstellen** gibst du die Höhe deines Platzes in Metern ein (von einer Karte
oder einer Ortsangabe, −400 bis 5000 m). Danach zeigt die Übersicht den Luftdruck auf Meereshöhe und du kannst ihn mit dem
Wetterbericht vergleichen. Die Höhe gilt, bis du sie änderst; beim Platzwechsel neu eintragen. Die Tendenz hängt nicht von
der Höhe ab. Die Sensoren messen den absoluten Druck nur auf etwa ±1 hPa genau, die Änderung aber deutlich genauer.

### Zweiter Innensensor am Display

Am freien I²C-Anschluss des Displays (SDA GPIO 8, SCL GPIO 9) kann ein BME280 oder BMP280 hängen. Welcher
Baustein es ist, erkennt das Display selbst. Unter **Einstellungen → Sensoren → Innen am Display → Einstellen** (oder in der Weboberfläche unter **Einstellungen & Geräte → Innen am Display**) schaltest du den Sensor ein oder aus, siehst, ob und welcher Baustein erkannt wurde, und wählst:

| Wahl | Innen 1 zeigt |
|---|---|
| Aus (Standard) | nur den Sensor der Sensor-Box; der Display-Sensor wird nicht gelesen |
| Mittelwert beider | den Mittelwert; fällt einer aus, gilt der andere |
| Nur Display-Sensor | den Sensor am Display; fällt er aus, steht dort „--“ (kein stilles Ersetzen) |

Die Luftfeuchte gehört immer zur Temperatur **ihres** Sensors. Der Taupunkt wird deshalb nie aus der Feuchte des
einen und der Temperatur des anderen gerechnet. Hat der gewählte Sensor keine Feuchte (BMP280), kommt sie vom
anderen. Tippst du auf die Innen-Kachel, stehen bei zwei Sensoren beide Einzelwerte darunter. Der Display-Sensor
sitzt am besten mit etwas Kabel **abseits** des Displays, dessen Abwärme die Messung sonst nach oben treibt. Er wird
im Einzelmessbetrieb alle 10 Sekunden gelesen, damit er sich nicht selbst erwärmt.

## Bedienoberfläche und Weboberfläche

**Am Display** (Cockpit, LVGL 9.5.0): sechs Seiten über eine schwebende Navigationsleiste mit Symbolen —
Übersicht · Ausrichten · Wasser & Gas · Energie · Verlauf · Setup. Die Leiste steht im Quer- und im
**Hochkantformat** (Setup → Sprache und Ausrichtung) unten, die aktive Seite ist blau hinterlegt.
Die Übersicht zeigt Batterie, Wasser und Gas als Batteriezelle, Tank und Gasflasche in einer Karte (abgeschaltete
Sensoren verschwinden, die übrigen teilen sich die Breite), daneben das Wohnklima als Tabelle mit Wettertendenz und
unten einen Energiestreifen mit Solar, Verbrauch, Landstrom und Batteriestrom; bei Gas zeigt sie Kilogramm groß und die Restreichweite in Tagen, berechnet aus dem
tatsächlichen Verbrauch der letzten 24 Stunden. Fehlende Werte erscheinen als Striche.
Ein Tipp auf die Wohnklima-Karte öffnet eine **Klima-Übersicht** mit Innen 1, Innen 2 oder Vorzelt, Außen, Luftfeuchte,
Taupunkt und Luftdruck sowie der Kondensationsbewertung; von dort führt ein Knopf zum Verlauf.

Die **Einstellungen** sind wie auf dem Handy aufgebaut: acht große Kacheln mit Symbol und dem aktuellen Zustand,
und jede öffnet eine Unterseite mit wenigen Einträgen. Der runde Zurück-Knopf oben links führt zur Liste; ein erneuter Tipp auf
„Setup“ ebenfalls. Im Hochformat stehen die Bedienelemente unter ihrem Titel und die Unterseite lässt sich wischen, im
Querformat sitzen sie rechts in derselben Zeile.

| Zeile | Inhalt |
|---|---|
| Helligkeit und Abdunkeln | Helligkeit, automatisches Abdunkeln (feste Zeiten oder Sonnenstand, siehe Cockpit-README) |
| Sprache und Ausrichtung | Sprache, Quer- oder Hochkantformat |
| Sensoren | Schalter für Innen, Außen, Vorzelt und Gas; Innen am Display |
| Zubehör und Zuordnung | BLE-Geräte koppeln, BMS und Victron suchen, Temperaturfühler zuordnen, Gas einrichten |
| WLAN | eigener Access Point, externes Netz, Passwort |
| Energie | Victron-Quelle, Shelly suchen, Strompreis (auch beim Start eines Urlaubs) |
| Gerät und Diagnose | Messwerte von Display, SD-Karte, Sensor-ESP und Firmware (nur Anzeige) |
| Wartung | Funkupdate freigeben, Assistent erneut starten, SD-Karte neu suchen, Demo-Daten, Werkseinstellungen |

Damit lassen sich unter anderem Helligkeit und automatische Nachtabdunkelung,
Sensor-Module, BLE-Geräte, WLAN, Victron-Quelle und Shelly einstellen. „Wasser & Gas"
kalibriert den Tank und richtet die Gasquelle ein; „Ausrichten" bietet Fahrzeugmaße,
Einbaulage und Nullpunkt. Listen mit Funknetzen und Geräten zeigen den Empfang als vier
Balken wie am Handy. Weitere Einstellungen wie Batterie-Nennkapazität und Reserve für die
Restlaufzeit stehen in der Webkonfiguration.

Beim ersten Start — und nach einem Zurücksetzen — führt ein **dreizehnstufiger
Einrichtungsassistent** durch Grundeinstellungen (Helligkeit, **Sprache**), WLAN, Module, BLE-Kopplung, BMS, Victron,
Tank, Wasserwaage, Temperaturfühler, Strompreis und die Kopplung der Handy-App. Der erreichte Schritt wird gespeichert, ein Stromausfall
setzt also nicht zurück. Der Assistent und alle Dialoge sind auch im Hochkantformat nutzbar.

**Sprachen.** Die gesamte Anzeige und die Weboberfläche gibt es auf **Deutsch, English und Nederlands**. Gewählt wird im
Assistenten, unter Setup → Sprache und Ausrichtung oder in der Weboberfläche (Karte „Display“); danach startet das
Display von selbst neu. Wo eine Übersetzung fehlt, bleibt der deutsche Text stehen. Die Schrift der Anzeige kennt nur
Umlaute und ß, die Übersetzungen kommen deshalb ohne ë, é und ï aus.

**Funkupdate im Vollbild.** Sobald unter Setup → Wartung „Funkupdate 15 Min freigeben“ gedrückt wird, deckt eine
Vollbildseite die Oberfläche ab: bereit (mit Anleitung und Restzeit), Datei empfangen, vorbereiten, Sensor oder Display
aktualisieren (Balken, Prozent, Kilobyte), am Ende „abgeschlossen“ (grün) oder „fehlgeschlagen“ (rot, mit Grund).
„Abbrechen“ nimmt die Freigabe zurück.

**Verlauf.** Die Auswertung der SD-Protokolle läuft in einem eigenen Task mit Zwischenspeicher; Anzeige und Weboberfläche
bleiben bedienbar (beim ersten Aufruf steht kurz „Verlauf wird geladen …“).

**Urlaubsmodus.** Der Dialog zeigt seit Reisebeginn die Kosten, den Landstrom in kWh, den Wasserverbrauch in Litern und den Gasverbrauch in kg. Wasser und Gas werden aus dem Füllstand berechnet: gezählt werden nur Abnahmen, Nachfüllen und Flaschenwechsel zählen nicht, Schwappen und Rauschen werden herausgefiltert (Median über zehn Minuten, Schwelle 1 L beziehungsweise 0,1 kg). Eine einzelne Abnahme von mehr als 40 L oder 3 kg gilt als Ablassen, nicht als Verbrauch. Ohne Gassensor steht beim Gas „--“. Die Werte stehen auch in der Weboberfläche und unter `trip` in `/api/telemetry`.

**Im Browser** (nur über den eigenen Access Point erreichbar):

| Pfad | Inhalt | Schutz |
|---|---|---|
| `/` und `/waage` | Wasserwaage und Messwertanzeige | offen |
| `/konfig` und `/full` | umfangreiche Konfiguration; ohne Anmeldung erscheint eine **Passwortseite** | **passwortgeschützt** |
| `/i18n.js` | Sprachdatei der Weboberfläche (Wörterbuch der gewählten Sprache) | offen |
| `/api/…` | JSON-Schnittstelle | nur über den eigenen AP; Änderungen und Exporte zusätzlich passwortgeschützt |

Die Anzeigeseite ist im eigenen AP ohne Anmeldung erreichbar: beim Nivellieren soll das
Handy die Werte sofort zeigen. Über das Heim- oder Campingplatz-WLAN werden auch diese
Seite und die Telemetrie nicht ausgeliefert. Konfiguration und Historie erfordern im
eigenen AP zusätzlich eine Anmeldung: eine Formularseite (`POST /api/login`) setzt ein Sitzungs-Cookie, das 30 Minuten
ohne Aktivität gilt. HTTP-Basic bleibt für Skripte gültig.

### Startbildschirm

Beim Hochfahren zeigt das Display ein Vollbild aus der LittleFS-Partition: im Querformat
`data/bootlogo.rgb565` (1024×600), im Hochkantformat `data/bootlogo_h.rgb565` (600×1024, die
Zeichnung oben, der Schriftzug darunter). Es steht **mindestens 5 und höchstens 10 Sekunden**,
darunter eine Statuszeile. Fehlt die Datei, erscheint stattdessen ein einfarbiger Schirm mit
Schriftzug — der Start scheitert daran nicht.

Beide Bilder erzeugt `tools/make_bootlogo.py` aus einer PNG (der Ordner `data/` ist nicht
versioniert); aufgespielt werden sie einmalig mit `pio run -e waveshare_7 -t uploadfs`. Sie
überleben normale Updates.

### Kondensationswarnung

Ein **großflächiger roter Balken** meldet, wenn sich Kondenswasser niederschlägt oder kurz
davorsteht. Er liegt auf der obersten Ebene und ist damit auf jeder Seite sichtbar; ein
Antippen klappt ihn weg, ein Zustandswechsel holt ihn zurück.

Der eigentliche Wert steckt nicht in der Warnung, sondern in der **Handlungsempfehlung**:

| Lage | Empfehlung |
|---|---|
| Außenluft kann selbst bei 100 % weniger Wasser tragen als drinnen vorhanden ist | **Querlüften** — das trocknet sicher |
| sonst | **Entfeuchten oder heizen** — Lüften brächte nichts |

Dahinter steckt, dass beim Lüften die *absolute* Feuchte ausgetauscht wird, nicht die
relative: 80 % bei 5 °C sind **weniger** Wasser als 50 % bei 20 °C. Ein Außen-Feuchtefühler
fehlt dem System — deshalb rechnet es mit der Obergrenze, was die Außenluft überhaupt tragen
kann. Liegt schon die unter dem Innenwert, ist die Aussage unabhängig vom Wetter belastbar.

Gewarnt wird, wenn der Taupunkt die geschätzte kälteste Innenfläche erreicht oder ihr näher
als 2 K kommt. Die Physik steht in `display-esp-next/include/Feuchte.h` und wird vom Hosttest
`test_feuchte` gegen Tabellenwerte geprüft.

**Ohne Luftfeuchte keine Warnung.** Mit einem BMP280 bleibt der Balken aus — das ist so
gewollt, denn ohne Feuchtewert lässt sich nichts aussagen.

## Ladesteuerung

*Ab Cockpit 2.7.0, zurzeit als Vorabversion.*

Wer dauerhaft am Landstrom steht, hält seine Batterie immer voll. Die Ladesteuerung schaltet deshalb das
230-V-Ladegerät nach dem Ladestand ein und aus. Sie ist freiwillig und ab Werk aus.

> **Wichtig:** Das Cockpit schaltet damit ein echtes Gerät. Prüfe in den ersten Tagen, ob das Ladegerät wie erwartet
> ein- und ausschaltet. Sie ersetzt weder das Batteriemanagement noch die Schutzfunktionen des Ladegeräts.

### Was du brauchst

- Einen **eigenen** Shelly-Plug (Gen2 oder neuer, zum Beispiel Plug M Gen3), in dem **nur** das Ladegerät steckt.
  Der Shelly, der den gesamten Landstrom misst, ist ein anderes Gerät und wird nie geschaltet.
- Batteriewerte vom JBD-BMS.
- Ein Ladegerät, das nach dem Einschalten der 230 V **von selbst** wieder im LiFePO4-Programm lädt. Viele tun das,
  aber nicht alle: Vorher einmal ausprobieren.
- Die Leistung des Ladegeräts muss zum Plug passen.

### Einrichten

1. Shelly einstecken. Er öffnet ein eigenes WLAN „Shelly…“. Mit dem Handy verbinden und `192.168.33.1` öffnen.
2. Unter Wi-Fi Name und Passwort des Display-WLANs eintragen.
3. Dort **„Static IP“** wählen, zum Beispiel IP `192.168.4.200`, Netzmaske `255.255.255.0`, Gateway `192.168.4.1`.
   Für den Landstrom-Shelly eine andere Adresse nehmen, zum Beispiel `192.168.4.201`.
4. **Kein Passwort** auf dem Shelly setzen.
5. Ladegerät in den Plug stecken.
6. Am Display **Einstellungen → Energie und Laden → Shellys**: den Plug als **„Ladegerät“**, den Stromzähler als
   **„Landstrom“** zuordnen.
7. **Schalttest** starten. Das Ladegerät geht 8 Sekunden aus und wieder an. Nur wenn du das gesehen hast,
   mit **„Ja, hat reagiert“** bestätigen. Erst danach lässt sich ein Profil wählen.

Dasselbe geht im Einrichtungsassistenten (Schritt „Ladesteuerung“).

### Profile

Öffnen unter **Einstellungen → Energie und Laden → Ladesteuerung** oder durch Antippen der Zeile „Laden: …“ auf der
Energie-Seite.

| Profil | Laden unter | Abschalten bei | Gedacht für |
|---|---|---|---|
| Aus | – | – | Ladegerät bleibt immer an |
| Standzeit | 40 % | 70 % | der Wagen steht länger am Strom |
| Reisebereit | 70 % | 100 % | du willst bald los |
| Winter | 40 % | 60 % | Winterlager |
| Eigenes | wählbar | wählbar | eigene Grenzen |

Zwischen zwei normalen Schaltungen liegen mindestens 30 Minuten. Liefert ein Solarregler Ertrag, wartet das
Netzladen und beginnt erst 10 Prozentpunkte unter der unteren Grenze.

**Vollladung:** Alle 3 Wochen lädt das Ladegerät einmal voll und hält eine Stunde (abschaltbar, nicht im Profil
Winter). **„Jetzt voll laden“** macht das sofort.

**Abfahrt planen:** Datum und Uhrzeit über das Ziffernfeld eingeben und den gewünschten Ladestand wählen. Das
Display beginnt rechtzeitig vorher, mit einer Reserve für das langsame Ende der Ladung. Dafür braucht es die Uhrzeit.

**Anzeige:** Auf der Energie-Seite steht Profil und Zustand, in einer Pause auch „bis ca. …“. Das ist eine
**Schätzung** aus dem Verbrauch der Pausen, der geplanten Abfahrt und der nächsten Vollladung. Heizung,
Kühlschrank oder Solar können sie deutlich verschieben.

### Sicherheit

| Fall | Verhalten |
|---|---|
| Batterie unter **12,4 V** oder eine Zelle unter **3,0 V**, länger als 2 Minuten | **Notladung**, auch mitten in einer Pause. Sie endet, wenn wieder mindestens 13,2 V anliegen und die untere Grenze erreicht ist |
| 5 Minuten keine Werte vom BMS | Das Ladegerät wird eingeschaltet |
| Batterie unter **1 °C** | Es wird **nicht** geladen, auch nicht im Notfall, weil LiFePO4 dabei Schaden nimmt. Ab 3 °C geht es weiter |
| Display fällt aus oder verliert das WLAN | Der Shelly schaltet sich nach spätestens 30 Minuten selbst wieder ein |
| Profil „Aus“ | Das Ladegerät ist immer an, auch bei Frost |

Ohne Landstrom kann nichts geladen werden.

## Klima-Automatik

*Ab Cockpit 2.7.0. Noch **nicht an einer echten Klimaanlage erprobt**.*

Das Display ersetzt die Fernbedienung: Es misst die Temperatur innen und schickt der Klimaanlage per Infrarot die
passenden Befehle. Gedacht ist das für die Dometic FreshJet, angelernt werden können die Tasten anderer Anlagen ebenso.
Die Anlage meldet nichts zurück: Das Display weiß nur, was es gesendet hat.

### Was du brauchst

Einen IR-Empfänger (nur zum Anlernen) und einen IR-Sender mit Transistor am Anschluss **GPIO** des Displays.
Anschluss und Teile stehen in [ANSCHLUSS.md](../ANSCHLUSS.md). Der Anschluss kann nur eines von beidem: Zum Anlernen
steckt der Empfänger, danach der Sender.

### Anlernen

Unter **Einstellungen → Sensoren und Klima → Klimaanlage (Infrarot)**. Das **„?“** dort zeigt diese Anleitung am Gerät.
Die Fernbedienung schickt mit **„SET“** alles auf einmal: Modus, Temperatur und Lüfterstufe.

1. „Anlernen“ wählen, Empfänger anstecken.
2. Fernbedienung vom Display wegdrehen, Modus, Temperatur und Lüfterstufe einstellen.
3. Beim passenden Befehl auf „Anlernen“ tippen, auf den Empfänger richten, „SET“ drücken, auf Nachfrage noch einmal.

| Befehl | Einstellung an der Fernbedienung |
|---|---|
| Kühlen Stufe 1, 2, 3 (und 4) | Modus Kühlen, 19 °C, jeweilige Lüfterstufe |
| Lüften | Modus Lüften |
| Heizen (nur mit Heizung) | Modus Heizen, 26 °C |
| Aus | siehe unten |

**„Aus“:** Die Ein/Aus-Taste schickt abwechselnd aus und ein. Bei laufender Fernbedienung: auf den Empfänger richten
und Ein/Aus drücken. Wegdrehen, Ein/Aus (wieder an). Auf den Empfänger richten, Ein/Aus.

Mindestens **„Aus“ und eine Kühlstufe** müssen angelernt sein. Danach den Sender anstecken, „Senden“ wählen und
prüfen, ob „Kühlen Stufe 1“ die Anlage auch aus dem Stand-by einschaltet.

### Bedienen

Über den Knopf **„Klima“** in der Karte „Wohnklima“ auf der Übersicht.

- **Wunschtemperatur** 19 bis 28 °C.
- Je weiter es innen darüber liegt, desto höher die Lüfterstufe. Höchstens die gewählte Stufe tags, und eine eigene,
  leisere für die **Nachtruhe** (Vorgabe 22 bis 7 Uhr, höchstens Stufe 2).
- Innen zählt der Mittelwert aus Sensor-Box und Sensor am Display.
- Ist das Ziel erreicht, wälzt die Anlage tags leise um (wenn „Lüften“ angelernt ist), nachts geht sie aus.
- Der Kompressor bleibt mindestens 10 Minuten in einem Zustand.
- Unter 16 °C außen wird nicht gekühlt.
- Bei 30 °C und mehr draußen schlägt das Display eine höhere Wunschtemperatur vor.
- Ohne Landstrom wartet die Automatik, ebenso wenn an der Absicherung nicht genug frei ist.
- **Nach einem Neustart ist die Automatik immer aus.** Fehlt 5 Minuten lang die Innentemperatur, schickt sie „Aus“.

## Warnungen zum Laden und autarkes Stehen

| Meldung | Wann |
|---|---|
| Ladegerät lädt nicht | Die Ladesteuerung stellt fest, dass das Ladegerät trotz Strom nicht lädt |
| Lade-Plug nicht erreichbar | Profil aktiv, Plug seit 5 Minuten weg (nicht, wenn auch der Landstrom-Shelly weg ist) |

**Autarkes Stehen:** Ohne Landstrom sind die Shellys stromlos. Damit das Display sie nicht jedes Mal meldet, unter
**Warndreieck → Einstellungen** den Schalter **„Autarkes Stehen“** auf „An“ stellen. Dann entfallen die Meldungen zu
Landstrom-Shelly und Lade-Plug, alle anderen Warnungen bleiben. Wieder am Strom, den Schalter zurück auf „Aus“.

## WLAN, Access Point und BLE

| Funktion | Gerät | Zustand |
|---|---|---|
| Eigener Access Point | Display | implementiert — startet unabhängig vom externen WLAN |
| Verbindung ins Heim-/Campingplatz-WLAN | Display | optional; nach zwei erfolglosen Versuchen pausiert die Wiederverbindung bis zum Neustart oder zur manuellen Auswahl |
| Uhrzeit über NTP oder Handy | Display | implementiert; am Handy über `http://192.168.4.1` auch ohne Internet stellbar |
| BLE zum Sensor | Display | implementiert |
| BLE-Verschlüsselung und Bonding | beide | implementiert und am Gerät nachgewiesen |
| BLE zum Handy (App ohne WLAN) | Display | mit einer selbst gebauten App am Display erprobt; Protokoll in [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md), Kopplung unter Einstellungen → WLAN und Handy → Handy-App (Bluetooth) oder im Einrichtungsassistenten |
| WLAN am Sensor | Sensor | **nicht vorhanden** |

**Die BLE-Verbindung ist verschlüsselt und gekoppelt** (LE Secure Connections mit Bonding, ab
Protokollfassung 11 **ohne Passkey**, „Just Works“). Im Quelltext steht deshalb kein Geheimnis, und
dieselben Programmdateien lassen sich für alle bauen oder über einen Web-Flasher verteilen. Den
Schlüssel handeln beide Geräte beim ersten Koppeln selbst aus; danach läuft alles verschlüsselt, Mitlauschen
bringt nichts. Offen bleibt nur ein *aktiver* Angreifer, der exakt beim ersten Koppeln dazwischenfunkt. Dagegen
gilt am Sensor:

- **Noch nichts gekoppelt:** Der Sensor nimmt das erste Display sofort an. Es gibt keine Zeitgrenze.
- **Schon gekoppelt:** Nur das gekoppelte Display darf verbinden. Ein neues Display (Display getauscht, Sensor
  getauscht) wird abgewiesen, bis am Sensor die **BOOT-Taste** gedrückt wurde. Das öffnet für fünf Minuten
  ein Kopplungsfenster; wer sich darin koppelt, ersetzt die alte Bindung, danach schließt es sich.
- **Werkseinstellungen** (am Display) löschen die Bindung ebenfalls.

Die Firmware bleibt zusätzlich durch die Signatur geschützt, auch gegen einen Angreifer beim Koppeln.

Scheitert das Koppeln dreimal hintereinander, werfen **beide** Seiten ihre gespeicherten
Bindungen weg und fangen von vorn an. Das ist die Absicherung gegen eine halbseitig
gelöschte Bindung, bei der sich Display und Sensor dauerhaft aussperren würden.

Für die erste Installation der OTA-fähigen Firmware ist USB erforderlich. Danach
nimmt das Display signierte Updatepakete über den eigenen Access Point an; den
Sensor aktualisiert es über die bestehende BLE-Verbindung. Beide Geräte schreiben
in einen zweiten App-Slot. Misslingt der erste Start der neuen Firmware, kann
der Bootloader auf die vorherige Anwendung zurückfallen.

## Projektstruktur

```
smart-caravan/
├── README.md                     Kurzanleitung für alle
├── LICENSE                       MIT-Lizenz
├── VERSION                       Version des Gesamtsystems (= Cockpit-Version)
├── display-esp-next/             Firmware des Display-ESP: Cockpit-Oberfläche (die einzige Display-Firmware)
│   ├── README.md                 gerätespezifische Dokumentation
│   ├── docs/GERAET.md            Hardware, Pins, Schnittstellen
│   ├── platformio.ini            Build-Umgebungen waveshare_7 / waveshare_7_knaus
│   ├── partitions16.csv          Partitionslayout für 16 MB Flash
│   ├── include/                  Header, u. a. Config.h, BleLink.h, Drehung.h, OtaTransfer.h, I18n.h
│   ├── src/                      Quelltext (main, KnausUi, BoardDisplay, SensorLink, I18n …)
│   ├── i18n/                     Übersetzungstabellen (Deutsch → English, Nederlands) für Anzeige und Web
│   ├── assets/                   Bildquellen (Fahrzeuggrafik, Startlogo)
│   ├── data/                     erzeugte Startbilder für LittleFS (nicht versioniert)
│   └── tools/                    Hilfsskripte (Startbild, Symbole, Schrift, make_i18n.py)
├── sensor-esp/                   Firmware des Sensor-ESP
│   ├── README.md                 gerätespezifische Dokumentation
│   ├── schaltplan.svg            Schaltplan
│   ├── platformio.ini            Build-Umgebung esp32dev
│   ├── include/                  Header, u. a. Config.h und BleLink.h
│   ├── src/                      Quelltext (App, I2cSensors, JbdBms, VeDirect …)
│   └── tools/                    Hilfsskripte für den Build
├── docs/HANDBUCH.md              ← diese Datei
├── web/                          Seite des Web-Flashers
├── scripts/                      build_site.py: stellt den Web-Flasher zusammen
├── .github/workflows/            CI und Release (GitHub Actions)
└── tests/                        Hosttests, laufen auf dem PC (./tests/run.sh)
```

## Benötigte Hardware

**Zwingend:**

| Teil | Anmerkung |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B | 7 Zoll, 1024 × 600, kapazitiver Touch |
| ESP32-Entwicklungsboard | klassischer ESP32, PlatformIO-Board `esp32dev` |
| microSD-Karte | für das Messwertprotokoll; ohne Karte läuft alles außer der Historie |
| 5-V-Versorgung | ausreichend belastbar; das Display zieht beim Einschalten spürbar Strom |
| 2 USB-Kabel | zum Aufspielen; **Datenkabel**, kein reines Ladekabel |

**Je nach gewünschtem Funktionsumfang:**
BNO055 oder BNO08x, BME280 oder BMP280, zwei DS18B20 mit 4,7-kΩ-Widerstand,
A02YYUW-Ultraschallsensor, JBD-BMS, Victron-Solarregler, Shelly-Zwischenstecker, HX711 mit
Wägezelle, Mopeka-Pro- oder Senso4s-Gassensor.

## Softwarevoraussetzungen

| | |
|---|---|
| **PlatformIO** | als VS-Code-Erweiterung oder als `pio`-Kommandozeilenwerkzeug |
| **Python 3** | bringt PlatformIO mit; zusätzlich für die Hilfsskripte |
| **USB-Treiber** | für den Sensor-ESP meist CP2102 oder CH340, je nach Board |
| Betriebssystem | entwickelt und getestet unter macOS; Linux und Windows sind nicht erprobt |

Die Bibliotheken lädt PlatformIO beim ersten Bauen selbst; sie sind in den beiden
`platformio.ini` auf feste Versionen festgelegt.

---

## Komplettanleitung: von null bis zum laufenden System

Diese Anleitung führt Schritt für Schritt durch die gesamte Inbetriebnahme. Wer nur fertige Firmware aufspielen will,
braucht dafür nur Schritt 3 (der [Web-Flasher](#release-und-web-flasher)); selbst bauen steht im Abschnitt [Selbst bauen](#selbst-bauen-für-entwickler-und-nachbauten).

> ### ⚠️ Vor jedem Handgriff an der Hardware lesen
>
> - **Spannung abschalten**, bevor irgendetwas umgesteckt oder angeschlossen wird. Auch beim
>   Umstecken eines einzelnen Fühlers.
> - **ESP32-Eingänge vertragen keine 5 Volt.** Sie arbeiten mit 3,3 V. Ein 5-V-Signal an
>   einem GPIO zerstört den Eingang — oft nicht sofort, sondern schleichend. Sensoren mit
>   5-V-Ausgang brauchen einen Pegelwandler.
> - **Gemeinsame Masse.** Alle Geräte müssen dieselbe Masse (GND) haben, sonst sind
>   Messwerte zufällig oder es fließen Ausgleichsströme. Das gilt besonders für den
>   Solarregler und das BMS.
> - **VE.Direct ist kein RS232.** Der Anschluss arbeitet mit 3,3-V-Logik und darf nur über
>   die dafür vorgesehene Leitung angeschlossen werden.
> - **Versorgung nicht aus dem USB-Anschluss des Rechners** für den Dauerbetrieb. Zum
>   Programmieren ist es in Ordnung.
> - **GPIO 34 ist nur Eingang.** Er hat keinen internen Pull-up und kann nichts schalten.

### 1. Hardware zusammenstellen

Alles aus [Benötigte Hardware](#benötigte-hardware) bereitlegen. Für den ersten Test genügen
die beiden ESP32 und die Kabel — Fühler lassen sich später ergänzen.

### 2. Die beiden Geräte sicher unterscheiden

Verwechslung ist der häufigste Anfängerfehler, weil beide „ESP32" heißen.

| | Display-ESP | Sensor-ESP |
|---|---|---|
| Aussehen | großes Board mit 7-Zoll-Bildschirm | kleines Board ohne Bildschirm |
| Chip | ESP32-**S3** | klassischer ESP32 |
| USB-Chip | im ESP32-S3 integriert („USB JTAG/serial") | separater CP2102 oder CH340 |
| Anschlussname (macOS) | `/dev/cu.usbmodem…` | `/dev/cu.usbserial…` |
| Anschlussname (Windows) | eigener COM-Port | eigener COM-Port |

Nur **ein** Gerät anstecken und nachsehen, welcher Anschluss erscheint — dann das andere.

```bash
ls /dev/cu.*
```

### 3. Firmware aufspielen

Den [Web-Flasher](#release-und-web-flasher) in Chrome oder Edge öffnen (`https://r3ape.github.io/smart-caravan/`) und die
Geräte **nacheinander** aufspielen:

1. Nur den **Sensor-ESP** per USB-Datenkabel anstecken, beim Sensor auf „Install“ klicken, Port wählen, abwarten.
2. Danach das **Display** anstecken (den Sensor abziehen) und dort auf „Install“ klicken.
3. Bei einem gebrauchten Gerät mit altem Stand im Dialog **„Löschen“** wählen, damit keine alten Einstellungen und
   Kopplungen übrig bleiben. Danach erzeugt das Display sein WLAN-Passwort neu.
4. Klappt die Verbindung nicht, beim Einstecken die **BOOT**-Taste des Geräts gedrückt halten.

Wer die Firmware ändern, selbst bauen oder mit einem eigenen Update-Schlüssel betreiben will, folgt stattdessen dem
Abschnitt [Selbst bauen](#selbst-bauen-für-entwickler-und-nachbauten).

### 4. Fühler an den Sensor-ESP anschließen

**Zuerst die Versorgung trennen.** Die vollständige Pinbelegung steht in der
[Sensor-README](../sensor-esp/README.md#pinbelegung); ergänzend gibt es
den Schaltplan [`sensor-esp/schaltplan.svg`](../sensor-esp/schaltplan.svg).

Kurzfassung:

| Fühler | Anschluss am ESP32 |
|---|---|
| BNO055, BME280 | SDA → GPIO 21, SCL → GPIO 22, beide 3,3 V |
| DS18B20 | Daten → GPIO 27, dazu 4,7 kΩ nach 3,3 V |
| A02YYUW | dessen TX → GPIO 16 |
| VE.Direct | dessen TX → GPIO 26 |
| HX711 | DT → GPIO 34, SCK → GPIO 32 |

Der 4,7-kΩ-Widerstand am DS18B20 ist **nicht optional** — ohne ihn bleibt der Bus stumm.

### 5. Display-Peripherie kontrollieren

Am Display ist nichts zu verdrahten. Zu prüfen sind nur:

- sitzt das Flachbandkabel des Displays fest,
- steckt die microSD-Karte (FAT32 formatiert),
- ist die 5-V-Versorgung ausreichend belastbar.

### 6. Erster Start

Beide Geräte mit Strom versorgen. Erwartet:

1. Das Display zeigt das **Startlogo** mit einer Statuszeile darunter (mindestens
   5 Sekunden, höchstens 10).
2. Danach erscheint der **Einrichtungsassistent**.
3. Der Sensor meldet sich über Bluetooth; im Assistenten lässt er sich koppeln.

Bleibt der Bildschirm dunkel, hilft der serielle Monitor:

```bash
cd display-esp-next && pio device monitor -b 115200
```

### 7. Mit dem Access Point verbinden

Der eigene Access Point startet unabhängig davon, ob ein Heim- oder Campingplatz-WLAN
erreichbar ist. Vergib im Assistenten unter „WLAN" → „Einstellungen schützen" ein
Konfigurationspasswort: Bis dahin ist die Web-Konfiguration gesperrt; die Wasserwaage
bleibt erreichbar. Das WLAN-Passwort des Access Points erzeugt jedes Display beim ersten Start selbst; es steht im
Assistenten unter „WLAN“ und lässt sich dort ändern.

Anschließend am Handy oder Notebook das WLAN mit dem eingestellten Namen (Vorgabe:
`CaravanCockpit`) auswählen und im Browser **`http://192.168.4.1`** aufrufen. Seit Cockpit 2.3.2 gibt es
kein Captive Portal mehr: Es öffnet sich kein „Anmelden“-Fenster. Meldet das Handy „kein Internet“, die Verbindung
beibehalten.

### 8. Externes WLAN einrichten

Im Assistenten oder unter Einstellungen → WLAN und Handy → „Netz wählen" das Heim- oder
Campingplatz-WLAN auswählen und das Passwort eingeben. Das ist **optional** und wird nur für
die Uhrzeit über NTP und für einen Shelly im selben Netz gebraucht. Ohne externes WLAN
auf der Wasserwaage-Seite im Browser „Uhrzeit vom Handy übernehmen“ antippen. Der Access Point bleibt
erreichbar; seine Clients haben beim Wiederverbinden Vorrang. Unter **Setup → WLAN und Handy →
Trennen** lässt sich ein gespeichertes externes Netz entfernen, damit das Display unterwegs
nicht weiter versucht, sich damit zu verbinden.

### 9. Sensor-ESP über Bluetooth koppeln

Im Assistenten Schritt „BLE-Geräte": Suche starten, den Eintrag **`CaravanSensor`** auswählen.
Die Adresse wird gespeichert; danach verbindet sich das Display von selbst.

Findet die Suche nichts: Sensor mit Strom versorgt? Weiter als etwa zehn Meter entfernt?
Läuft das Display im Safe-Mode (nach vier schnellen Neustarts in Folge wird Bluetooth
abgeschaltet)?

### 10. Fühler und Fremdgeräte einrichten

Nacheinander im Assistenten:

- **Module** — welche Fühler überhaupt abgefragt werden. Abgeschaltete Module kosten keine Zeit.
- **JBD-BMS** — über die BLE-Suche auswählen. Antwortet das BMS nicht, meldet sich der Sensor wie die JBD-App an (Werkspasswort 123123); ist ein eigenes Passwort gesetzt, trägt man es im BMS-Dialog unter „Passwort“ ein. Der Knopf „Bericht“ zeigt, was das BMS gemeldet hat.
- **Victron** — entweder über BLE (dann wird der Verschlüsselungsschlüssel aus der
  VictronConnect-App gebraucht) oder über VE.Direct-Kabel. **Die Panelspannung (PV-Spannung) liefert nur das Kabel:**
  der Bluetooth-Rundruf des Solarreglers enthält nur Batteriespannung, Strom und Leistung. Per Bluetooth zeigt das Display
  deshalb keine PV-Spannung (im Zuordnungsdialog steht dann Leistung, Strom und Batteriespannung); es schätzt keinen Wert.
- **Frischwassertank** — Abstand bei leerem und vollem Tank sowie die Kapazität eintragen.
- **Wasserwaage** — bei verdreht eingebautem Lagesensor zuerst auf der Seite „Ausrichten“
  die Einbaulage einlernen. Zeigen beide Richtungen danach genau umgekehrt, im
  Einlern-Dialog „Beide umkehren“ antippen. Anschließend Fahrzeug waagerecht
  stellen und „Aktuelle Position als Nullpunkt“ antippen.
- **Temperaturfühler** — die beiden DS18B20 sehen gleich aus. Welcher „außen“ und welcher „Vorzelt“ ist, hängt an der
  ROM-Adresse, *nicht* an der Reihenfolge am Bus: die kann sich beim Wiederanlauf ändern und würde die Fühler
  vertauschen. „Fühler zuordnen“ öffnet den Dialog mit dem laufenden Messwert zu jeder Adresse — einen Fühler in die
  Hand nehmen, der steigende Wert ist es. Die Zuordnung liegt im Sensorspeicher und übersteht Neustarts. Dieselbe Seite
  gibt es später unter Einstellungen → Zubehör und Zuordnung.
- **Landstrom** — Shelly automatisch suchen lassen und den Strompreis eintragen. Den Preis kann man später unter
  **Einstellungen → Energie → Strompreis ändern** anpassen, ohne den Assistenten zu wiederholen.

Nur unter **Einstellungen → Zubehör und Zuordnung** (nicht im Assistenten):

- **Mopeka einrichten** — unter Einstellungen → Zubehör und Zuordnung → Gas die Quelle *Mopeka* wählen,
  „Sensor wählen“ antippen und den Mopeka aus der Liste bestätigen, Flaschengröße oder
  Füllgewicht eintragen, dann bei leerer Flasche „Jetzt als LEER“ und bei voller „Jetzt als
  VOLL“ antippen.
- **Senso4s einrichten** — unter Einstellungen → Zubehör und Zuordnung → Gas die Quelle *Senso4s* wählen,
  „Sensor wählen“ antippen und den Senso4s aus der Liste bestätigen. Füllstand, Batterie und Zustand
  sendet der Sensor selbst im Rundruf (alle 15 Minuten neu gemessen); dafür muss nichts verbunden werden.
  Mit „Vom Sensor lesen“ holt man Leergewicht, Gasmenge und Nutzung aus ihm, mit „Auf Sensor schreiben“
  stellt man sie ein (Leergewicht 3 bis 45 kg, Gasmenge 0,5 bis 30 kg). Nach einem Flaschentausch
  gleicht man mit „Nullabgleich“ die **leere Waage** ab: Flasche abnehmen, antippen (der erste Druck
  macht ihn scharf, der zweite führt ihn aus), danach die Flasche wieder aufstellen. Nur dabei verbindet
  sich der Sensor-ESP für Sekunden; währenddessen kann die Hersteller-App nicht verbunden sein.
  Die Karte warnt bei niedrigem Füllstand, schwacher oder leerer Sensorbatterie und bei den Warnungen
  der PLUS-Ausführung (Neigung, Bewegung, Temperatur).
- **Gaswaage kalibrieren** — leer tarieren, Flaschen-Leergewicht und Größe eintragen, dann
  ein bekanntes Gewicht auflegen und dessen Kilogramm melden. Der Dialog **belegt** den
  Erfolg über den ermittelten Faktor, statt ihn zu behaupten: Greift die Kalibrierung nicht,
  sagt er das ausdrücklich.

### 11. Messwerte kontrollieren

Auf der Übersichtsseite müssen plausible Werte stehen. **`--` bedeutet: kein Wert empfangen**
— das ist keine Null, sondern ein fehlender Fühler. Zur Gegenprobe im Browser:

```
http://192.168.4.1/api/telemetry
```

### 12. Displayseiten und Weboberfläche prüfen

Alle sechs Seiten durchklicken. Im Browser `http://192.168.4.1/` (Wasserwaage, offen) und
`http://192.168.4.1/konfig` (Konfiguration, Passwort erforderlich).

### 13. Updates aufspielen

Die erste Installation einer OTA-fähigen Version erfolgt per USB, wie im Web-Flasher oder unter „Selbst bauen“. Danach geht es
**ohne Kabel**:

1. Am Touchdisplay unter **Setup → Wartung** „Funkupdate 15 Min freigeben“ antippen. Das Display zeigt sofort die
   Vollbildseite „Funkupdate bereit“ mit der Restzeit. Eine Freigabe gilt für ein Update.
2. Das Handy oder den Rechner mit dem Caravan-WLAN verbinden, **`http://192.168.4.1/konfig`** öffnen, anmelden
   (Passwortseite) und unter **System → Firmware aktualisieren** die signierte `.scu`-Datei hochladen. Dazu muss am Display ein
   Konfigurationspasswort gesetzt sein; Hochladen geht nur über den eigenen Access Point.
3. Das Display zeigt den Fortschritt: Datei empfangen, vorbereiten, dann „Sensor wird aktualisiert“ oder „Display wird
   aktualisiert“. Bei einem Display-Update startet es danach selbst neu. Für den Sensor ist kein WLAN nötig; das Image
   läuft über die BLE-Verbindung (je nach Funkverhältnissen einige Minuten, siehe oben).

   **Sammelpaket:** Eine einzelne `.scu`-Datei kann Sensor und Display zugleich enthalten. Das Display prüft beide Teile, installiert zuerst den Sensor, wartet kurz auf dessen Neustart und installiert danach sich selbst. Es genügt ein Upload. Voraussetzung: Das Display läuft bereits mit Cockpit 2.1.0 oder neuer; ein älteres Display kennt das Format nicht und braucht die beiden Einzeldateien. Erzeugen mit `tools/make_bundle.py` aus den beiden signierten Einzelpaketen.
4. Das Ergebnis erscheint auf der Vollbildseite („abgeschlossen“ in Grün oder „fehlgeschlagen“ in Rot mit Grund). Wird ein
   Upload abgelehnt, nennt die Antwort den **Grund**: nicht freigegeben oder abgelaufen, anderes Update läuft, Anmeldung
   fehlgeschlagen, falscher Weg ins WLAN.

**Die Versionsnummer muss steigen.** Das neue Paket muss eine höhere Firmware-Version tragen als die laufende, sonst
erkennt man am Gerät nicht, ob es eingespielt wurde. Die Version steht in `include/Version.h` des jeweiligen Projekts.

Die signierten `.scu`-Pakete (Format: `OtaFormat.h`) erzeugt der Autor mit einem eigenen Werkzeug, das nicht Teil dieses
Repositorys ist; Signatur und SHA-256-Prüfsumme prüft das Gerät selbst. Der private Signierschlüssel liegt ausschließlich
lokal unter `.ota-private/` und ist von Git ausgeschlossen. **Sichere ihn separat:** Geht er verloren, können neue Pakete
mit dieser installierten Firmware nicht mehr signiert werden; dann ist erneut USB nötig. Binärdateien ohne gültige
Signatur werden abgelehnt. Der Ordner `release/` mit fertigen Paketen ist nicht versioniert.

> **Ändert sich die Protokollfassung, müssen BEIDE Geräte aufgespielt werden.** Sonst passen
> Sensor und Display nicht zusammen und es kommt gar keine Telemetrie mehr an. Die aktuelle
> Fassung steht in `BleLink.h` (`CARAVAN_BLE_VERSION`).

Vor einem Update kann `/api/backup` einen **Auszug** der Einstellungen als JSON-Datei
herunterladen (Anmeldung erforderlich). Ein automatischer Import ist nicht implementiert;
Passwörter, BLE-Bindungen und weitere Einstellungen sind darin nicht enthalten.

### 14. Protokollierung und Diagnose nutzen

- **Verlauf am Display:** Seite „Verlauf“ (24 Stunden oder 7 Tage) mit den Reitern Temperatur, Wasser, Solar, Landstrom, Batterie und Druck. Der Druck-Reiter zeigt den Luftdruck auf Meereshöhe, sobald unter „Sensoren“ die Höhe eingestellt ist, sonst den Wert vor Ort.
- **Rohdaten herunterladen:** `http://192.168.4.1/api/history.csv`
- **Systemzustand:** `http://192.168.4.1/api/system` — Speicher, Laufzeit, Bildzähler,
  BLE-Abbrüche.
- **Systemprotokoll:** auf der microSD unter `/logs/system/JJJJ-MM-TT.log`.

Die Protokollierung lässt sich über die geschützte API `/api/logging` pausieren oder
wieder einschalten.

### 15. Typische Fehler

Siehe [Fehlerdiagnose](#fehlerdiagnose).

---

## Selbst bauen (für Entwickler und Nachbauten)

Nur nötig, wenn die Firmware verändert oder mit einem **eigenen Update-Schlüssel** betrieben werden soll. Für die
normale Inbetriebnahme genügt der Web-Flasher (Schritt 3 der Komplettanleitung).

### Entwicklungsumgebung installieren

1. **Visual Studio Code** installieren.
2. Darin die Erweiterung **PlatformIO IDE** installieren (Seitenleiste → Erweiterungen → „PlatformIO IDE").
3. VS Code neu starten. PlatformIO richtet sich beim ersten Start selbst ein, das dauert einige Minuten.

### Projekt öffnen

Das Projektverzeichnis `smart-caravan-software` in VS Code öffnen. **Wichtig:** Display und
Sensor sind zwei eigenständige PlatformIO-Projekte in den Unterordnern `display-esp-next` und
`sensor-esp`. PlatformIO erkennt beide, sobald der übergeordnete Ordner geöffnet ist.

**Update-Schlüssel (bei einem Nachbau).** In `include/OtaPublicKey.h` (in beiden Projekten byteweise gleich) steckt der
öffentliche Prüfschlüssel des ursprünglichen Autors; dessen privater Schlüssel liegt nicht im Repository. Eigene
Funkupdates lassen sich damit nicht signieren. Ein Nachbau ersetzt den Schlüssel durch einen eigenen RSA-2048-Schlüssel
(`openssl genrsa -out .ota-private/signing-key.pem 2048`, den öffentlichen Teil mit `openssl rsa -in … -pubout` in beide
`OtaPublicKey.h` eintragen) und spielt beide Geräte einmal per USB auf. Ein Werkzeug, das die `.scu`-Pakete erzeugt, gehört
nicht zu diesem Repository; das Paketformat steht in `OtaFormat.h`. Wer kein eigenes Werkzeug baut, aktualisiert beide
Geräte per USB (Abschnitte „Sensor-ESP aufspielen“ und „Display-ESP aufspielen“ weiter unten).

### Umgebung für den Sensor-ESP wählen

Der Sensor hat genau eine Umgebung: **`esp32dev`**.

```bash
cd sensor-esp
pio run -e esp32dev
```

### Umgebung für das Display wählen

Das Display hat **zwei** Umgebungen:

| Umgebung | Bedeutung |
|---|---|
| `waveshare_7` | Standardumgebung |
| `waveshare_7_knaus` | **Knaus-Umgebung** |

Beide erzeugen die gleiche Firmware: `waveshare_7_knaus` ist in der `platformio.ini` als
`extends = env:waveshare_7` angelegt und ändert nichts daran. Sie existiert, damit ältere
Flash-Befehle mit diesem Namen weiter funktionieren. Für das Knaus-Display ist
**`waveshare_7_knaus`** der vorgesehene Name.

```bash
cd display-esp-next
pio run -e waveshare_7_knaus
```

### Sensor-ESP aufspielen

1. Sensor-ESP **allein** per USB anstecken.
2. Aufspielen:

```bash
cd sensor-esp && pio run -e esp32dev -t upload
```

Klappt es nicht, beim Start des Vorgangs die **BOOT**-Taste gedrückt halten. Manche Boards
brauchen das.

### Display-ESP aufspielen

1. Display-ESP anstecken.
2. Firmware aufspielen:

```bash
cd display-esp-next && pio run -e waveshare_7_knaus -t upload
```

3. Einmalig die Startbilder (quer und hochkant) erzeugen und in die LittleFS-Partition schreiben:

```bash
cd display-esp-next
python3 tools/make_bootlogo.py
pio run -e waveshare_7_knaus -t uploadfs
```

*LittleFS ist ein kleines Dateisystem im Flash-Speicher. Das Startlogo liegt dort, weil es
mit 1,2 MB nicht in den Programmspeicher passt.*

> **Bekannte Eigenheit:** Nach dem Aufspielen verschwindet der USB-Anschluss des Displays
> gelegentlich. Kabel abziehen und wieder anstecken hilft.

## Grundkonfiguration

Fast alles wird **am Gerät** eingestellt und im NVS gespeichert (*NVS = der
Einstellungsspeicher des ESP32, übersteht Stromausfall und Neustart*).

| Was | Wo | Gespeichert in |
|---|---|---|
| Konfigurationspasswort | nur am Display | Display-NVS, gesalzener SHA-256 |
| Access-Point-Name und -Passwort | Display oder Weboberfläche | Display-NVS |
| Externes WLAN | Display oder Weboberfläche | Display-NVS |
| Helligkeit, automatische Abdunkelung (feste Zeiten oder Sonnenstand mit Gegend und Vorlauf) | Display; Helligkeit auch Weboberfläche | Display-NVS |
| Sprache (Deutsch, English, Nederlands) | Assistent, Display oder Weboberfläche, gilt nach dem automatischen Neustart | Display-NVS |
| Ausrichtung (Quer, Hochkant, jeweils um 180° gedreht) | nur am Display, gilt nach dem Neustart | Display-NVS |
| Gas-Quelle, Flaschendaten, Warnschwellen | Display oder Weboberfläche | Display-NVS und Sensor-NVS |
| Aktive Module | Display oder Weboberfläche | beide (Display führend) |
| Tank- und Fahrzeugmaße | Display oder Weboberfläche | Sensor-NVS über BLE |
| Einbaulage und Nullpunkt der Wasserwaage | Display; Nullpunkt auch Weboberfläche | Sensor-NVS |
| BMS- und Victron-Adresse | Display oder Weboberfläche | Sensor-NVS |
| Strompreis, Shelly | Display oder Weboberfläche | Display-NVS |
| Ladesteuerung (Plug, Profil, Abfahrt) | Display, Weboberfläche oder Handy-App | Display-NVS |
| Klima-Automatik | Display oder Handy-App; Anlernen nur am Display | Display-NVS |
| „Autarkes Stehen“ | Display oder Handy-App | Display-NVS |
| Batterie-Nennkapazität und Reserve | Weboberfläche | Display-NVS |

Die Dateien `include/Secrets.h` (beide Projekte) sind **optional** und nicht versioniert.
Sie enthalten Vorbelegungen für WLAN, Shelly und Victron; ohne sie gelten die Vorgaben
aus `Config.h`. Vorlagen liegen als `Secrets.example.h` bei. Steht in `Secrets.h` ein `CARAVAN_AP_PASSWORD`, gilt dieses;
andernfalls erzeugt das Display beim ersten Start ein eigenes (siehe unten).

## Datenprotokollierung und Diagnose

| | |
|---|---|
| Messwerte | alle 30 s nach `/logs/current.csv`, Semikolon-getrennt |
| Rotation | bei 2 MB wird die Datei mit Zeitstempel weggelegt |
| Aufbewahrung | Archivdateien älter als 30 Tage werden gelöscht |
| Platzreserve | unter 32 MB freiem Speicher pausiert die Protokollierung |
| Systemereignisse | `/logs/system/JJJJ-MM-TT.log`, ältere Dateien werden aufgeräumt |
| Kennzahlen | `/api/system` — Heap, Laufzeit, Bildzähler, Stapelreserven, BLE-Abbrüche |

Fällt eine Karte im Betrieb aus, versucht das Display sie in wachsenden Abständen erneut
einzubinden (5, 10, 20, 40, 80, 160 s, danach alle 5 Minuten). Ist beim Start gar keine Karte da, sucht es
nur kurz (in der ersten gut einer Minute) und hört dann auf, damit die Oberfläche nicht ruckelt. Eine später
eingesteckte Karte findet das Display mit **Einstellungen → Wartung → „SD-Karte neu suchen“** oder nach einem Neustart.
Ohne Karte läuft alles andere normal weiter.

## Fehlerdiagnose

| Beobachtung | Wahrscheinliche Ursache | Prüfen | Abhilfe |
|---|---|---|---|
| Display bleibt dunkel | Versorgung zu schwach, Flachband lose | serieller Monitor | kräftigeres Netzteil, Kabel prüfen |
| Kein eigenes WLAN | AP-Start fehlgeschlagen oder falsche SSID gesucht | Displaymeldung, Serienprotokoll | SSID unter Setup → WLAN und Handy prüfen; Display neu starten und AP-Start im Log prüfen |
| Netzsuche leer | kein 2,4-GHz-Netz in Reichweite oder Scan fehlgeschlagen | Scanmeldung am Display | Netzsuche erneut starten; WLAN des Routers/Hotspots auf 2,4 GHz prüfen |
| Sensor offline | nicht gekoppelt, stromlos, Safe-Mode | `/api/system` → `sensor_online` | koppeln, Versorgung prüfen |
| Alle Werte `--` | Sensor sendet, Module abgeschaltet | `/api/telemetry` | Module unter Setup aktivieren |
| Einzelner Wert `--` | Fühler antwortet nicht | `online`-Bits in `/api/telemetry` | Verdrahtung, Adresse, Pull-up prüfen |
| Wasserwaage driftet oder springt | lose Montage, tatsächliche Bewegung oder instabiler Beschleunigungssensor | Rohwinkel über `/api/telemetry` über mehrere Minuten vergleichen | Sensor fest verschrauben, nach kurzer Beruhigung neu nullen; bleibt der Rohwinkel im Stand instabil, Sensor prüfen |
| Keine Historie | Karte fehlt, voll oder defekt | `/api/system` → `sd_online` | Karte neu formatieren (FAT32) |
| Landstrom bleibt leer | Shelly nicht erreichbar | `/api/telemetry` | Shelly und Display im selben WLAN? |
| Suche findet keinen Shelly | Shelly nicht im WLAN des Displays | `http://<Adresse>/shelly` im Browser am Display-WLAN | Adresse muss mit `192.168.4.` beginnen; feste IP prüfen, dann „Neu suchen“ |
| Ladegerät bleibt aus | Pause laut Profil oder Batterie zu kalt | Grund im Dialog „Ladesteuerung“ | „Jetzt voll laden“ oder Profil „Aus“ |
| Display startet ständig neu | nach vier schnellen Neustarts Safe-Mode | Serienprotokoll | Ursache beheben; im Safe-Mode bleiben BLE und Shelly aus |
| Sensor wird per BLE nicht gefunden | Sensor hängt nach einem USB-Flash oder hat wackelige Versorgung | serielles Log des Sensors: „BLE advertising as 'CaravanSensor'“? | Sensor kurz vom Strom trennen, USB-Kabel und Netzteil prüfen; das Display koppelt danach von selbst |
| Display zeigt „Verschlüsselung fehlgeschlagen“, Sensor meldet „unbekanntes Gerät abgewiesen“ | Sensor ist schon mit einem anderen Display gekoppelt (z. B. nach Display-Tausch) | Am Sensor die **BOOT-Taste** drücken (5 Minuten Kopplungsfenster), dann koppelt das Display neu |
| Funkupdate wird abgelehnt | nicht freigegeben, abgelaufen, anderes Update läuft, falscher Weg | Grund in der Antwort und im Systemlog | am Display neu freigeben und über den eigenen Access Point hochladen |
| Verlauf zeigt „keine Daten“ | Uhr ungültig oder Protokoll leer | Uhrzeit prüfen | Uhrzeit per NTP oder „Uhrzeit vom Handy übernehmen“ stellen |

## Bekannte Einschränkungen

- **Kein HTTPS.** Die Anmeldung läuft im Klartext, aber ausschließlich innerhalb des eigenen
  WPA2-verschlüsselten Access Points; Zugriffe aus anderen Netzen werden mit `403` abgewiesen.
- **NVS ist unverschlüsselt.** Wer das Gerät physisch hat, kann den Flash auslesen. Das
  Konfigurationspasswort liegt als gesalzener Hash vor, das WLAN-Passwort im Klartext.
- **Mopeka: Genauigkeit.** Der Mopeka läuft am Gerät mit einem echten Sensor. Die Messung ist nur auf
  wenige Prozent genau; Rost oder Schmutz am Flaschenboden können sie zusätzlich verfälschen. Der
  Sendeabstand und die Reichweite im Gaskasten hängen vom Einbau ab.
- **Senso4s noch nicht mit einem echten Sensor erprobt.** Rundruf, Dienst und Merkmale stammen aus dem
  Projekt `ksanislo/senso4s_ble` (Apache-2.0) und der Beschreibung `NorbertRoller/Sensos4-BLE-ESP32`
  (ohne Lizenz, daher kein Code übernommen); die Umsetzung ist eigen. Beim ersten Test prüfen: wird der
  Sensor in der Liste gefunden (Hersteller-ID `0x09CC`, ältere Geräte `0x0059`), stimmen Prozent und
  Batterie mit der Hersteller-App überein, gelingen „Vom Sensor lesen“, „Auf Sensor schreiben“ und
  „Nullabgleich“, verlangt der Sensor dafür eine Kopplung, und in welcher Byte-Reihenfolge steht die
  Adresse im Rundruf (die Quelle lässt das offen, beide gelten).
- **Kondensationswarnung braucht einen BME280.** Mit einem BMP280 fehlt die Luftfeuchte;
  ohne sie lässt sich kein Taupunkt berechnen, und die Warnung bleibt dann bewusst stumm.
  Die abgeschätzte kälteste Innenfläche (Faktor 0,3 in `Feuchte.h`) unterstellt ein schlecht
  gedämmtes Fenster — sie ist eine Schätzung, keine Messung.
- **Shelly Gen1** — der Umrechnungsfaktor stützt sich allein auf die Herstellerdokumentation
  und ist an keinem Gerät geprüft. Erprobt ist nur ein Shelly Plus 1PM (Gen2).
- **Ladesteuerung:** Finden, Zuordnen, Schalttest und Schalten nach Ladestand laufen am Gerät. Notladung, Vollladung,
  Kältesperre und Abfahrt sind am Rechner geprüft, im echten Betrieb noch nicht erlebt.
- **Klima-Automatik** ist noch nicht an einer echten Klimaanlage erprobt.
- **Türkontakt** ist nur im Protokoll vorgesehen, es gibt keine Auswertung.
- **Zweiter Wassertank** (`fill2Percent`) steht im Protokoll, wird aber von keinem Fühler
  befüllt.
- **Funkupdates** sind an den Geräten erprobt (Display und Sensor); wie lange das Sensor-Update über BLE dauert,
  hängt vom Funk ab und lässt sich nur am Gerät messen. Bei einem Fehler nach bestätigtem Start bleibt USB der Rettungsweg.
  Mit den Protokollfassungen 10 und 11 mussten beide Geräte einmalig per USB aufgespielt werden; nach Fassung 11
  muss das Display neu mit dem Sensor gekoppelt werden (alte Bindungen gelten nicht mehr).
- **Sonnenstand-Abdunkeln** rechnet mit der fest eingestellten Zeitzone (Mitteleuropa mit Sommerzeit); Gegenden in anderen
  Zeitzonen fehlen in der Liste. Die Abweichung der Rechnung liegt bei ein bis zwei Minuten.
- **Noch nicht am Gerät erprobt:** der Gassensor Senso4s und die Victron-Anbindung über das VE.Direct-Kabel. Sie sind
  programmiert und, soweit möglich, am Rechner geprüft, können aber Fehler oder Komplikationen zeigen.
- **Frischwasser:** Der Ultraschallsensor läuft mit einem ca. 40 mm hohen Schaumstoff-Kragen um den Sensor stabil und
  zuverlässig.
- **Gas-Reichweite** beruht erst nach etwa einem Tag Laufzeit auf dem gemessenen Verbrauch; der Verlauf der letzten 24 Stunden
  liegt nur im Arbeitsspeicher und beginnt nach einem Neustart neu.
- **Sprachen:** Die Schrift der Anzeige kennt keine ë, é und ï. Wo eine Übersetzung fehlt, erscheint der deutsche Text.
- Entwickelt und geprüft unter **macOS**; andere Betriebssysteme sind nicht erprobt.

## Sicherheit und Wartung

- **Webzugriff nur über den eigenen AP.** Auch Wasserwaage, Telemetrie und Diagnose werden
  aus dem externen WLAN abgewiesen. Die STA-Verbindung dient nur ausgehenden Abrufen wie
  NTP und Shelly. Die Administration ist zusätzlich passwortgeschützt.
- **Fail-closed.** Der Schutz greift vor dem Routing: eine später ergänzte API-Route ist
  automatisch geschützt, statt versehentlich offen zu stehen.
- **Fehlversuchsbremse.** Nach fünf falschen Anmeldungen wird die Anmeldung zeitweise
  gesperrt (`429`); ein falsches Passwort liefert `401`. Angemeldet wird über eine **Formularseite**
  (`/api/login`) mit Sitzungs-Cookie (`HttpOnly`, `SameSite=Strict`, 30 Minuten ohne Aktivität). HTTP-Basic bleibt für
  Skripte gültig.
- **Origin-Prüfung (CSRF).** Schreibende Anfragen und die Anmeldung müssen den Origin der AP-Adresse tragen;
  alle anderen Namen werden abgelehnt. Getestet in `test_origin`.
- **AP und Web-Konfiguration getrennt.** Der eigene Access Point startet immer. Ohne lokal
  gesetztes Konfigurationspasswort ist die Web-Administration gesperrt, während die
  Wasserwaage erreichbar bleibt. Kommt die Anzeige nicht hoch, bleibt die Administration
  als Rettungsweg über das WLAN-Passwort des Access Points erreichbar.
- **BLE ist verschlüsselt und gebunden, aber ohne Passkey („Just Works“).** Mitlauschen bringt nichts. Ein
  *aktiver* Angreifer, der genau beim ersten Koppeln dazwischenfunkt, könnte sich als Display ausgeben. Dagegen nimmt
  der Sensor ein neues Gerät nur an, solange er noch nirgends gekoppelt ist, oder fünf Minuten nach einem Druck auf die
  BOOT-Taste. Das Gerät zeigt Sensorwerte, keine Zahlungsdaten; Firmware bleibt durch die Signatur geschützt.
- **Werkseinstellungen** löschen das Display vollständig und senden bei bestehender
  BLE-Verbindung auch dem Sensor den Löschbefehl für seine drei Namensräume. Ist der
  Sensor offline, behält er seine Einstellungen. Die Messdaten auf der Karte bleiben.
- **Sicherungsauszug** über `/api/backup` als JSON; kein automatischer Import.
- **Flash-Verschlüsselung und Secure Boot sind bewusst nicht aktiviert**, eFuses sind
  unberührt.

---

## Hinweise zur Nutzung

- **Bereitstellung ohne Gewähr.** Dieses Projekt ist ein Eigenbau. Es ersetzt keine Sicherheitseinrichtung: Verlassen Sie
  sich für Gas, Batterie, Kondensation und Frischwasser nicht allein auf die Anzeige, und prüfen Sie Verdrahtung und
  Absicherung (Batterie, Gasanlage, 12-V-Netz) selbst. Arbeiten an Gasanlage und Bordnetz gehören in kundige Hände.
- **Eigene Schlüssel und Passwörter.** Bei einem Nachbau einen eigenen Update-Schlüssel erzeugen (Abschnitt „Selbst bauen“), ein
  Konfigurationspasswort setzen und das WLAN-Passwort des Access Points ändern. Die BLE-Kopplung kommt ohne Passkey aus (siehe oben), im Quelltext steht kein BLE-Geheimnis.
- **Marken.** Waveshare, Victron, Shelly, Mopeka, Senso4s, JBD, Adafruit, SparkFun, Espressif, Knaus und weitere genannte Namen sind
  Marken ihrer jeweiligen Inhaber und dienen hier nur der Beschreibung der Kompatibilität. Das Projekt steht in keiner
  Verbindung zu diesen Herstellern.
- **Fremde Bibliotheken** lädt PlatformIO beim ersten Bauen; sie gelten unter ihren eigenen Lizenzen.

---

## Release und Web-Flasher

**Ohne Entwicklungsumgebung aufspielen.** Zu jedem Release baut GitHub Actions beide Firmwares aus dem Quelltext
dieser Repo und veröffentlicht sie als **Web-Flasher** auf GitHub Pages
(`https://r3ape.github.io/smart-caravan/`). Dort wählt man Sensor oder Display, steckt das Gerät per USB an und
klickt auf „Install“. Das braucht Chrome oder Edge am Computer (Web Serial). Der Web-Flasher spielt **nur die dort
hinterlegten Dateien** ein und bietet keinen Datei-Upload. Beim Display ist das Startbild enthalten.

- **WLAN-Passwort:** Es gibt kein festes Standardpasswort. Jedes Display erzeugt beim allerersten Start ein eigenes aus zehn
  gut lesbaren Zeichen (Hardware-Zufallsgenerator) und speichert es. Es steht im Einrichtungsassistenten unter „WLAN“ und
  im Dialog „AP-Name / Passwort ändern“; dort lässt es sich auch durch ein eigenes ersetzen. Neu einspielen behält es,
  „Löschen“ im Web-Flasher oder ein Werksreset erzeugt beim nächsten Start ein neues.
- **Updates danach** laufen über das Funkupdate des Displays (Schritt 13). Es nimmt nur Pakete (`.scu`) an, die mit
  dem Schlüssel des Projekts signiert sind; der öffentliche Schlüssel steckt in `OtaPublicKey.h`. Wer eigene Firmware
  bauen will, erzeugt einen eigenen Schlüssel (Abschnitt „Selbst bauen“) und baut beide Geräte selbst.
- **Grenze:** Per USB lässt sich jede Datei auf ein Gerät schreiben, wenn man den Chip selbst anspricht. Das Signieren
  schützt den Funkweg, nicht den Zugriff am USB-Anschluss. Secure Boot wäre unumkehrbar und ist nicht aktiviert.

**Für den Betreuer der Repo – ein Release veröffentlichen:**

1. Versionen in `sensor-esp/include/Version.h` und `display-esp-next/include/Version.h` anheben, Änderungsverlauf ergänzen,
   auf `main` übernehmen.
2. Tag setzen und pushen, z. B. `git tag v1.48.0 && git push origin v1.48.0`. Der Workflow `Release` (`.github/workflows/release.yml`)
   baut beide Firmwares (der Display-Build dauert lange: IDF und Arduino werden aus dem Quelltext gebaut), legt ein
   GitHub-Release mit den rohen Firmware-Dateien und `SHA256SUMS` an und aktualisiert den Web-Flasher.
3. Das Funkupdate-Paket **lokal** aus der rohen Firmware-Datei des Releases signieren und ans Release hängen.
   Der Signierschlüssel (`.ota-private/`) liegt nie in GitHub.

Der Workflow `CI` führt bei jedem Push auf `main` die Hosttests aus und baut die Sensor-Firmware. Die
Display-Firmware wird nur im Release-Workflow gebaut. Lokal lässt sich der Web-Flasher mit
`python3 scripts/build_site.py site` aus den Buildergebnissen zusammenstellen.

**Lizenz:** MIT (siehe `LICENSE`).

## Änderungsverlauf

Die Versionen der letzten Tage (Details im [Cockpit-README](../display-esp-next/README.md)):

| Version | Inhalt |
|---|---|
| Cockpit 2.7.0, Sensor 1.21.0 (Vorabversion) | Ladesteuerung über einen eigenen Shelly-Plug, Klima-Automatik über Infrarot, Shellys selbst zuordnen, Pfeiltasten zum Scrollen, Warnungen zum Laden, Schalter „Autarkes Stehen“ |
| Cockpit 2.3.x, Sensor 1.21.0 (Vorabversionen) | Warnliste mit Quittieren, Abfahrts-Checkliste, CO2-Sensor (optional), Infrarot-Fernbedienung, Testmodus, Warnungen per Bluetooth an die App; kein „Anmelden“-Fenster mehr beim WLAN |
| Cockpit 2.2.5, Sensor 1.20.9 | Ein einzelner DS18B20 wird erkannt und behalten. Bisher las der Sensor „Außen“ und „Vorzelt“ immer beide, wertete den leeren zweiten Platz als Kabelbruch, vergaß den Fühler und suchte alle 10 Sekunden neu: Er blitzte im Zuordnungsdialog nur kurz auf. Jetzt gilt ein einzelner Fühler als „Außen“, „Vorzelt“ bleibt leer, und eine Zuordnung wird nur bei mehreren Fühlern verlangt. Ein zugeordneter Fühler, der am Bus fehlt, bleibt ein Fehler. Das Display ist unverändert, seine Versionsnummer zählt nur mit |
| Cockpit 2.2.4, Sensor 1.20.8 | Victron-Solarregler: Die Energie-Seite zeigt die Ladephase (Bulk, Absorption, Float, Lagerung, Ausgleich, Fehler, Start, Aus; Fehler rot, ohne Verbindung „--“). Der Sensor reicht jetzt alle Phasen weiter (bisher kamen Lagerung, Ausgleich, Fehler und Start nur als „Aktiv“ an). `GET /api/telemetry` hat dazu `solar.state_id` (Nummer 0 bis 8, siehe [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md)); `solar.state` bleibt als deutscher Text erhalten |
| Cockpit 2.2.3, Sensor 1.20.7 | JBD-BMS mit Anmeldung: Ein BMS mit neuer Firmware (z. B. DGJBD 4.x) schweigt, bis man sich wie mit der JBD-App angemeldet hat; der Sensor tut das jetzt selbst (Werkspasswort 123123, einmal automatische Wiederholung), ein eigenes Passwort trägt man im BMS-Dialog ein (Befehl `0x14`); neuer Knopf „Bericht“ mit Diensten, Werten und Ablauf der Anmeldung; Ursachencode „Anmeldung abgelehnt“. Victron: einzelne fehlerhafte Datensätze setzen den Regler nicht mehr auf offline, der Sensor hört alle 9 statt alle 18 Sekunden zu, offline gilt erst nach 3 Minuten; der Zuordnungsdialog zeigt kein „PV nan V“ mehr; die Statusliste nennt den Grund statt „nicht erreichbar“. Die Panelspannung liefert nur das VE.Direct-Kabel |
| Cockpit 2.2.0, Sensor 1.20.2 | Handy-Zugang über Bluetooth: das Display bietet den Dienst an, die App koppelt sich mit einem Code vom Display und kann danach dasselbe wie die Weboberfläche (ohne Funkupdate); neu: Uhrzeit, Höhe über dem Meer, Helligkeit und Abdunkeln lassen sich auch aus der App einstellen (`/api/time`, `/api/config/altitude`, `/api/config/dimming`); die Einstellungsseite „WLAN“ heißt jetzt „WLAN und Handy“; der Einrichtungsassistent hat einen Schritt zum Koppeln der Handy-App; neues Protokoll [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md); das Display behält jetzt bis zu 8 Bluetooth-Kopplungen (Sensor und Handys). Mit einer selbst gebauten App am Gerät erprobt |
| Cockpit 2.1.0, Sensor 1.20.2 | Luftdruck als Reiter im Verlauf (Display und Weboberfläche, auf Meereshöhe umgerechnet, wenn die Höhe gesetzt ist); Urlaubsmodus zählt zusätzlich Wasser und Gas seit Reisebeginn; Funkupdate mit Sammelpaket (eine Datei für Sensor und Display, erst Sensor, dann Display) |
| Cockpit 2.0.3, Sensor 1.20.2 | BMS und Victron: Der Sensor wählt die Schreibart der BMS-Abfrage nach den Fähigkeiten des BMS (bisher immer „ohne Bestätigung“; ein BMS, das nur „mit Bestätigung“ kann, verband sich, antwortete aber nie). Victron-BLE erkennt Solarregler-Datensätze unabhängig von der Produktkennung. Beim Zuordnen nennt das Display jetzt den Grund, wenn keine Daten kommen |
| Cockpit 2.0.2, Sensor 1.20.1 | Weboberfläche: die Modulliste unter „Sensoren / Module“ wird angezeigt (der Aufruf fehlte), neue Karte „Innen am Display“ (Sensor ein/aus, Variante, Erkennung BME280/BMP280, Livewerte); Wassermessung der Sensor-Box toleriert einzelne schlechte Messpakete (Untergrenze 30 statt 40 mm; liefert der Sensor nur Werte außerhalb des Messbereichs, etwa bei vollem Tank, bleibt er online und der Tank gilt als voll: 100 % mit dem Hinweis „Totzone: Füllstand gilt als voll“; offline nur ohne jede Antwort); alle Module prüfen ihre Werte auf Plausibilität, bei einem Verstoß steht im Modulstatus der Grund und die Anzeigen zeigen „--“ (neue Karte „Modulstatus“ in der Weboberfläche); Feuchtewarnung nennt den Taupunkt-Abstand in „Grad“; Doku: Schaumstoff-Kragen am Wassersensor |
| Cockpit 2.0.1 | Setup-Unterseiten im neuen Look (Kopf mit rundem Zurück-Knopf, Karten, größere Knöpfe; quer kompakt, hochkant eine Spalte mit Wischen); Diagnose mit Zustandskapseln; abgeschaltete Module (Solar, Landstrom, Batteriestrom) verschwinden von Übersicht und Energie-Seite; der Hinweis „Live-Daten“ steht quer unten rechts am Rand |
| Cockpit 2.0.0 | Neue Bedienoberfläche am Display und in der Weboberfläche: schwebende Navigationsleiste mit Symbolen, Übersicht mit Batterie-, Wasser- und Gasform in einer Karte, Wohnklima als Tabelle mit Wettertendenz, neu gestaltete Seiten Ausrichten, Wasser & Gas, Energie, Verlauf und Setup (Kacheln statt Liste) sowie Einrichtungsassistent; „Urlaub starten“ fragt vorher den Strompreis ab; Weboberfläche mit Navigation unten und Symbolen je Karte; die Auswahl „Klassisch“ entfällt |
| Cockpit 1.58.1 | Der Stapel des Hauptprozesses ist von 8 auf 16 KB vergrößert: Beim Aufbau der Oberfläche war er knapp bemessen, und je nach gespeichertem Zustand konnte das Display in einer Neustartschleife hängen bleiben |
| Cockpit 1.58.0 | Einstellungen neu geordnet wie auf dem Handy (Einstiegsliste mit acht Zeilen und Unterseiten, „< Zurück“); ungefähre Höhe oben rechts auf der Wohnklima-Karte |
| Cockpit 1.57.0 | Wettertendenz aus dem Luftdruck in Worten, Höhe über Meer einstellbar (Druck auf Meereshöhe), Luftfeuchte unter Innen 1 und je Sensor in der Klima-Übersicht, Druck im Messwertprotokoll (Spalte `pressure_hpa`) |
| Cockpit 1.56.0 | Klima-Übersicht beim Tipp auf die Wohnklima-Karte (statt direkt der Verlauf); Sensoren-Seite kompakter, Werkseinstellungen-Knopf schmaler; zweiter Innensensor (BME280/BMP280) am I²C-Anschluss des Displays, wählbar: nur Sensor-Box, Mittelwert beider oder nur Display-Sensor; Baustein wird selbst erkannt |
| Cockpit 1.55.1 | Ohne microSD-Karte suchte das Display alle ~12 Sekunden (je 1 bis 2 Sekunden Stillstand der Oberfläche). Jetzt sucht es nur beim Start und kurz danach; neuer Knopf „SD-Karte neu suchen“ unter Einstellungen → System. Fällt eine laufende Karte aus, wächst der Abstand der Versuche bis 5 Minuten |
| Cockpit 1.55.0 | Weboberfläche im neuen Look: hell und dunkel (folgt dem Handy), Glas-Kopfleiste, runde Schalter, Knöpfe mindestens 48 Pixel, Druckfeedback; gilt für Konfiguration, Wasserwaage und Anmeldung |
| Cockpit 1.54.0 | Oberfläche im neuen Look (ruhige Grautöne, klare Akzentfarben, großzügige Rundungen, feine Ränder, Druckfeedback); alle Knöpfe mindestens 48 Pixel hoch; Assistent mit eigenem Schritt „Temperaturfühler“; Strompreis auch unter Einstellungen → Energie änderbar |
| Cockpit 1.53.1 | Die Weboberfläche setzt das Sprachattribut der Seite passend zur gewählten Sprache |
| Cockpit 1.50.0 | Der zweite Temperaturfühler heißt wahlweise „Innen 2“ (Standard) oder „Vorzelt“: Auswahl im Fenster „Temperaturfühler zuordnen“ am Display und in der Web-Konfiguration (Bereich Display); gilt nach dem Neustart |
| Cockpit 1.49.0 | WLAN-Passwort des Access Points pro Gerät zufällig statt festem `change-me`; Anzeige im Assistenten und im AP-Dialog |
| Cockpit 1.48.0, Sensor 1.18.0 | BLE-Kopplung ohne festen Passkey („Just Works“, Protokoll 11); neue Displays koppeln nur nach BOOT-Taste am Sensor |
| Cockpit 1.47.2 | Anmeldung funktioniert im Captive-Portal-Fenster (Origin-Prüfung kennt die Portal-Namen) |
| Cockpit 1.47.0, Sensor 1.17.2 | Funkupdate im Vollbild mit Fortschritt, Anmeldung per Formular und Sitzungs-Cookie, Sprachen English und Nederlands |
| Cockpit 1.46.0, Sensor 1.17.0 | Verlauf im Hintergrund (kein Einfrieren mehr), Sensor-OTA in Fenstern mit Versatz (Protokoll 10), Grund bei abgelehntem Upload |
| Cockpit 1.45.1 | Abdunkeln nach Sonnenstand mit Gegend statt Koordinaten, festes Raster der Einstellungszeile |
| Cockpit 1.45.0 | Startbild im Hochkantformat, Abdunkeln nach Sonnenstand (ohne Internet) |
| Cockpit 1.44.x | Einrichtungsassistent in Hochkant, Empfangsbalken statt dBm |
| Cockpit 1.43.x | Ausrichtung Quer / Hochkant (90°, 180°, 270°), alle Seiten und Dialoge in Hochkant |
| Cockpit 1.42.4 | Gas-Restreichweite aus dem tatsächlichen Verbrauch der letzten 24 Stunden |
| Cockpit 1.42.1 – 1.42.3 | Gasflasche mit Reichweite auf „Wasser & Gas“, Übersichtskarte mit großem Gaswert |
| Cockpit 1.42.0, Sensor 1.16.0, Protokoll 9 | Gas-Quelle wählbar: Aus, Waage (HX711) oder Mopeka Pro (Funk) |
| Sensor 1.16.1 | Lagerechnung: Roll entkoppelt, Nullpunkt als neue Bezugslage |
| Cockpit 1.51.0, Sensor 1.19.0 | Vierte Gas-Quelle: Senso4s (Funk, passiv aus dem Rundruf; Konfiguration und Nullabgleich per kurzer Verbindung); Protokoll unverändert (11) |
| Cockpit 1.45.1 | Die klassische Display-Oberfläche ist aus dem Repository entfernt; das Cockpit ist die einzige Display-Firmware |

---

## Weiterführende Dokumentation

| Datei | Inhalt |
|---|---|
| [display-esp-next/README.md](../display-esp-next/README.md) | Display-ESP, Cockpit-Oberfläche: Seiten, Hochkant, Gas, Bauen und Flashen |
| [display-esp-next/docs/GERAET.md](../display-esp-next/docs/GERAET.md) | Display-ESP im Detail: Hardware, Pins, LVGL, Weboberfläche, Schnittstellen |
| [sensor-esp/README.md](../sensor-esp/README.md) | Sensor-ESP im Detail: Fühler, Pins, Messwerte, BLE |
| [tests/README.md](../tests/README.md) | Hosttests, die auf dem PC laufen |
| [sensor-esp/schaltplan.svg](../sensor-esp/schaltplan.svg) | Schaltplan für die Messfühler |
