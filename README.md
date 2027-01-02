<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.png">
    <img src="docs/logo.png" alt="Smart Caravan" width="460">
  </picture>
</p>

# Smart Caravan

**Deutsch** · [English](README.en.md)

Alle wichtigen Werte deines Wohnwagens auf einem Touch-Bildschirm: Batterie, Solar, Wasser, Gas,
Temperatur und die Neigung beim Aufstellen. Ohne Cloud, ohne Internet, ohne Konto.

> **Neu: Handy-App für Android und iPhone (iOS).** Die Werte und Einstellungen gibt es jetzt auch am Handy. Die **Anleitung zur App** (mit Bildern) liegt im Ordner [app](app/ANLEITUNG.md). Die Android-App steht fertig in den [Releases](https://github.com/R3ape/smart-caravan/releases) unter „Handy-App“; für das iPhone liegt der Quelltext in [app/ios](app/ios) zum Selbstbauen mit Xcode. Mehr dazu unter [Handy-App](#handy-app).

---

## Was kann es?

- **Alles auf einen Blick:** Batterie, Solarertrag, Landstrom, Frischwasser, Gasflasche mit Restmenge und
  Reichweite, Temperatur und Luftfeuchte innen und außen.
- **Gas, wählbar:** Du entscheidest in den Einstellungen, womit der Füllstand gemessen wird: mit einer
  **Gasflaschenwaage** (HX711 mit Wägezelle), einem **Mopeka-Pro-Sensor** oder einem **Senso4s** (beide per Funk).
  Angezeigt werden Prozent, Restmenge in Kilogramm und die voraussichtliche Reichweite.
- **Strom und Batterie:** Batterie (JBD-Batteriemanagement), Solarregler von Victron (per Bluetooth oder Kabel; die Panelspannung liefert nur das Kabel)
  und Landstrom über einen Shelly-Zwischenstecker.
- **Wasser und Klima:** Frischwasserstand, zwei Temperaturfühler (zum Beispiel innen und Vorzelt), Luftfeuchte
  und Luftdruck. Aus dem Luftdruck zeigt das Display eine **Wettertendenz** in Worten („Voraussichtlich wird das
  Wetter besser / schlechter“) und, wenn du deine Höhe einträgst, den Druck auf Meereshöhe wie im Wetterbericht.
  Für „innen“ lässt sich ein zweiter Klimasensor direkt am Display anschließen.
- **Nivellieren:** Das Display zeigt, wie schief der Wohnwagen steht und wie viele Millimeter du an welcher Seite
  auffahren musst.
- **Ladesteuerung** (optional, Vorabversion 2.7.4): schaltet das Ladegerät über einen eigenen Shelly-Plug nach dem
  Ladestand, mit Profilen, Abfahrtsplanung, Notladung und Kältesperre. [Mehr dazu](docs/HANDBUCH.md#ladesteuerung)
- **Klima-Automatik** (optional, Vorabversion 2.7.4): hält die Wunschtemperatur, indem das Display die Klimaanlage per
  Infrarot bedient. Noch nicht an einer echten Anlage erprobt. [Mehr dazu](docs/HANDBUCH.md#klima-automatik)
- **Warnungen:** zum Beispiel bei Kondensation (Tauwasser), niedrigem Gasstand oder schwacher Sensorbatterie.
- **Verlauf:** Die Werte werden auf einer microSD-Karte gespeichert, so siehst du den Tagesverlauf.
- **Auch am Handy:** Das Display baut ein eigenes WLAN auf. Damit rufst du die Werte im Browser ab und richtest
  alles ein.
- **Bequem:** Hoch- oder Querformat, Deutsch, Englisch und Niederländisch, Oberfläche im neuen Look (am Handy auch
  im Dunkelmodus), nachts dimmt das Display passend zum Sonnenstand. Neue Versionen lassen sich ohne Kabel einspielen.

## So ist es aufgebaut

Es gibt **zwei Geräte**, die per Bluetooth miteinander sprechen:

```mermaid
flowchart LR
    F["Fühler und Geräte<br/>Wassertank, Gas, Temperatur,<br/>Neigung, Batterie, Solar"] --> S["<b>Sensor-Box</b><br/>sammelt die Messwerte"]
    S -- Bluetooth --> D["<b>Display</b><br/>zeigt an, speichert, bedient"]
    D -- eigenes WLAN --> H["Handy oder Notebook"]
```

- Die **Sensor-Box** (ein ESP32) sitzt dort, wo die Fühler sind, und sammelt die Messwerte.
- Das **Display** (Waveshare 7 Zoll) hängt im Wohnwagen. Es zeigt alles an, speichert den Verlauf und bietet das WLAN.

## Was du brauchst

**Immer:**

| Teil | Hinweis |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B | das 7-Zoll-Display |
| ESP32-Entwicklungsboard (`esp32dev`) | die Sensor-Box |
| 5-Volt-Stromversorgung | für beide Geräte, belastbar genug fürs Display |
| 2 USB-Datenkabel | zum Aufspielen. Wichtig: **Datenkabel**, kein reines Ladekabel |
| microSD-Karte | nur für den Verlauf, ohne sie läuft alles andere |

**Je nachdem, was du messen willst:** Neigungssensor (BNO055 oder BNO08x), Klimasensor (BME280 oder BMP280),
zwei Temperaturfühler (DS18B20), Ultraschallsensor für den Wassertank (A02YYUW), Batterie-Management (JBD),
Victron-Solarregler, Shelly-Zwischenstecker für den Landstrom, und für Gas entweder eine Waage (HX711 mit
Wägezelle), ein Mopeka-Pro-Sensor oder ein Senso4s. Für die Ladesteuerung ein zweiter Shelly-Plug (Gen2 oder neuer)
nur am Ladegerät, für die Klima-Automatik IR-Empfänger und IR-Sender ([Anschluss](ANSCHLUSS.md)).

Platine und Gehäuseteile zum Selbstdrucken findest du im Ordner [`hardware/`](hardware/README.md).

Welcher Fühler an welchen Anschluss kommt, zeigen der [Schaltplan](sensor-esp/schaltplan.svg) und die
[Pinbelegung](sensor-esp/README.md#pinbelegung).

> **Sicherheit:** Vor jedem Anschließen die Spannung abschalten. Die Anschlüsse der ESP32 vertragen nur **3,3 Volt**.
> Arbeiten an Gasanlage und Bordnetz gehören in kundige Hände.

## Was ist schon getestet?

Das meiste läuft am echten Gerät. Einiges ist noch nicht ausprobiert oder hat bekannte Schwächen. Hier der ehrliche Stand:

| Funktion | Stand |
|---|---|
| Neigung und Nivellieren, Temperatur und Klima (auch die Temperaturfühler DS18B20), Batterie (JBD), Landstrom (Shelly), Verlauf auf der Karte, WLAN und Weboberfläche, Funkupdate, Kopplung, Sprachen, Hoch- und Querformat, Dimmen nach Sonnenstand | **Am Gerät erprobt** |
| Gas mit Waage (HX711) | **Am Gerät erprobt** |
| Zweiter Klimasensor am Display, Wettertendenz und Höhe | **Noch nicht getestet** (Oberfläche läuft, aber noch kein Sensor am Display angeschlossen; die Tendenz braucht Stunden Messung) |
| Frischwasser (Ultraschallsensor) | **Am Gerät erprobt:** mit einem ca. 40 mm hohen Schaumstoff-Kragen um den Sensor läuft er stabil und zuverlässig |
| Gas mit Mopeka-Sensor | **Am Gerät erprobt** (läuft). Die Messung ist nur auf wenige Prozent genau |
| Gas mit Senso4s-Sensor | **Noch nicht getestet** (der Sensor fehlt noch). Die Auswertung ist am Rechner geprüft, die Funkverbindung am Gerät noch nicht |
| Batterie (JBD) mit Anmeldung | **Am Gerät erprobt** an einem BMS mit neuer Firmware (DGJBD 4.4): Das Display meldet sich wie die JBD-App an, Werkspasswort 123123; ein eigenes Passwort trägt man im BMS-Dialog ein |
| Victron-Solarregler über Bluetooth | **Am Gerät erprobt** (Leistung, Strom und Batteriespannung). Die Panelspannung sendet der Regler per Bluetooth nicht, sie kommt nur über das Kabel |
| Victron-Solarregler über Kabel (VE.Direct) | **Noch nicht getestet** |
| Ladesteuerung (2.7.4): Shellys finden und zuordnen, Schalttest, Schalten nach Ladestand | **Am Gerät erprobt** |
| Ladesteuerung: Notladung, Vollladung, Kältesperre, Abfahrt, Lade-Warnungen | **Noch nicht im Betrieb erlebt** (am Rechner geprüft) |
| Klima-Automatik, CO2-Sensor | **Noch nicht getestet** |
| Türkontakt | **Nur vorbereitet**, ohne Funktion |

Was als „noch nicht getestet“ steht, ist programmiert, kann aber Fehler oder Komplikationen zeigen. Melde sie gern.

## Anleitung

### 1. Teile anschließen

Fühler an die Sensor-Box anschließen (siehe Schaltplan), beide Geräte noch nicht an den Strom.

### 2. Firmware aufspielen

Das geht direkt im Browser, ohne Programme zu installieren:

1. Öffne den **[Web-Flasher](https://r3ape.github.io/smart-caravan/)** in **Chrome oder Edge** am Computer.
2. Stecke **nur die Sensor-Box** per USB an, klicke beim Sensor auf **„Install“**, wähle den Anschluss und warte.
3. Ziehe sie ab, stecke das **Display** an und klicke dort auf **„Install“**. **Bei einem neuen Display** hältst du dabei die
   **BOOT**-Taste beim Einstecken gedrückt und lässt sie erst los, wenn der Fortschrittsbalken läuft.
4. Bei einem gebrauchten Gerät wähle im Dialog **„Löschen“**, damit keine alten Einstellungen bleiben.

Klappt die Verbindung nicht, halte beim Einstecken die **BOOT**-Taste des Geräts gedrückt.

### 3. Einschalten und einrichten

Beide Geräte an den Strom. Das Display zeigt das Startbild und dann den **Einrichtungsassistenten**. Er führt dich
durch alles Weitere:

- **Sensor-Box koppeln:** Im Schritt „BLE-Geräte“ die Suche starten und `CaravanSensor` auswählen.
- **Handy verbinden:** Am Handy das WLAN `CaravanCockpit` wählen. Das Passwort zeigt das Display im Schritt „WLAN“.
  Dann im Browser `http://192.168.4.1` öffnen.
- **Passwort für die Einstellungen setzen,** damit nicht jeder im WLAN etwas ändern kann.
- **Fühler einrichten:** Der Assistent fragt, welche Fühler angeschlossen sind, und lässt dich die Temperaturfühler
  (Außen, Innen 2 oder Vorzelt) zuordnen. Den Strompreis kannst du später unter Einstellungen → Energie ändern.

### 4. Neue Versionen

Der Web-Flasher installiert die letzte fertige Version. Vorabversionen wie 2.7.4 spielst du per Funkupdate mit dem
Sammelpaket `CaravanUpdate-….scu` aus den Releases ein.

Neue Versionen stehen auf der Seite der [Releases](https://github.com/R3ape/smart-caravan/releases). Am
einfachsten spielst du sie wieder mit dem Web-Flasher ein. Ohne Kabel geht es über das **Funkupdate**
(Setup → Wartung → „Funkupdate freigeben“), dort nimmt das Display nur Pakete an, die der Projektautor signiert hat.

## Handy-App

Die App zeigt die Werte des Displays in eigenen Ansichten (Übersicht, Waage, Energie, Verlauf) und stellt alle
Einstellungen des Displays ein. Sie läuft auf Android und auf dem iPhone und ist auf Deutsch, Englisch und
Niederländisch, je nach Sprache des Handys. Die **[Anleitung mit Bildern](app/ANLEITUNG.md)** liegt im Ordner `app`.

**Verbindung:** Die App verbindet sich über **Bluetooth** (Display ab Cockpit 2.2.0), ohne das WLAN des Handys zu
wechseln. Gekoppelt wird einmal mit einem sechsstelligen Code: am Display unter Einstellungen → WLAN und Handy
(oder im Einrichtungsassistenten), in der App unter Setup → Mit Bluetooth koppeln. Das WLAN des Displays bleibt als
Notlösung, und nur das Funkupdate läuft weiterhin über das WLAN. Der **Demo-Modus** zeigt alle Ansichten mit
erfundenen Werten, auch ganz ohne Display.

| Handy | Stand |
|---|---|
| Android (ab 10) | Fertig in den [Releases](https://github.com/R3ape/smart-caravan/releases) unter „Handy-App“; sie meldet neue Versionen von App und Firmware. Die WLAN-Verbindung samt Einstellungen und Funkupdate war **am Handy erprobt** (bis 1.3). Bluetooth und die Einstellungen in der App (ab 1.4) sind **noch nicht am echten Display erprobt** |
| iPhone (ab iOS 17) | Der Quelltext liegt in [app/ios](app/ios): selbst bauen mit Xcode; automatisches Verbinden braucht ein bezahltes Apple-Entwicklerkonto. Die **Bluetooth-Verbindung zum echten Display ist am iPhone erprobt** (Version 1.5), die Einstellungen der Version 1.6 **noch nicht am Gerät** |

**Eigene App oder Anbindung:** Das Protokoll, über das die App mit dem Display spricht, ist beschrieben
([HANDY-PROTOKOLL.md](docs/HANDY-PROTOKOLL.md)). Über Bluetooth lässt sich alles einstellen, was die
Weboberfläche kann, außer dem Funkupdate und dem Passwort.

## Etwas funktioniert nicht?

| Problem | Lösung |
|---|---|
| Web-Flasher zeigt keinen Anschluss | Anderes **Datenkabel** probieren, beim Einstecken **BOOT** gedrückt halten, Chrome oder Edge nehmen. Ein **neues Display** meldet sich am Computer erst, wenn **BOOT** beim Einstecken gedrückt ist; am Anschluss „USB“ anstecken, nicht an dem für den Strom |
| Sensor: „Failed to initialize“ im Web-Flasher | **BOOT** gedrückt halten, kurz **EN** antippen und loslassen, **BOOT** weiter halten, dann „Connect“ klicken, den Anschluss wählen und „Install“ bestätigen. **BOOT** erst loslassen, wenn der Fortschrittsbalken läuft |
| Display findet die Sensor-Box nicht | Hat sie Strom? Nicht weiter als etwa 10 Meter entfernt? Ist sie schon mit einem anderen Display gekoppelt, an der Sensor-Box die **BOOT**-Taste drücken (öffnet die Kopplung für 5 Minuten) |
| WLAN-Passwort vergessen | Im Display unter Setup → WLAN und Handy nachsehen, oder neu aufspielen mit „Löschen“ |
| Die Seite im Browser lädt nicht | Mit dem WLAN `CaravanCockpit` verbunden? Adresse mit `http://` (nicht `https://`) eingeben |

Weitere Hilfe steht im [Handbuch](docs/HANDBUCH.md#fehlerdiagnose).

## Mehr erfahren

- **[Handbuch](docs/HANDBUCH.md):** alle Einzelheiten, Fühler, Messwerte, Sicherheit, Selbst bauen und Releases
- [Display im Detail](display-esp-next/README.md) · [Sensor-Box im Detail](sensor-esp/README.md)
- **Selbst bauen** oder eigene Änderungen: [Handbuch, Abschnitt „Selbst bauen“](docs/HANDBUCH.md#selbst-bauen-für-entwickler-und-nachbauten)

**Lizenz:** Die Software steht unter der MIT-Lizenz, siehe [LICENSE](LICENSE). Platine und Gehäuse im Ordner [`hardware/`](hardware/README.md) stehen unter CC BY-SA 4.0. Die Nutzung geschieht auf eigene Verantwortung; Hinweise dazu stehen im
[Handbuch](docs/HANDBUCH.md#hinweise-zur-nutzung).
