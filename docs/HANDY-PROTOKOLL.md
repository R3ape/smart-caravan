# Handy-Protokoll über Bluetooth (BLE)

Diese Beschreibung ist für alle, die eine App für das Smart-Caravan-Display bauen. Sie gilt ab **Cockpit 2.2.0**, Protokollversion **1**.

> **Stand:** Die Firmware-Seite ist gebaut und am Rechner getestet (Rahmen, Zerlegung, Kopplung). **Am echten Display mit einem Handy ist sie noch nicht erprobt.** Wer die App baut, ist der Erste, der es ausprobiert, bitte Auffälligkeiten melden.

## 1. Worum es geht

Die Handy-App sprach bisher nur über das WLAN des Displays (`http://192.168.4.1/`). Jetzt geht dasselbe über Bluetooth, ohne WLAN. Es gibt dafür **keinen zweiten Satz Funktionen**: die App schickt dieselben Anfragen wie die Weboberfläche (`GET /api/telemetry`, `PUT /api/config/brightness`, …), das Display reicht sie intern an seinen Webserver weiter und schickt die Antwort zurück. Was die Weboberfläche kann, kann die App, mit zwei Ausnahmen (Abschnitt 7).

Ein WebView geht über Bluetooth nicht. Die App braucht eine eigene Oberfläche, die die JSON-Antworten selbst darstellt.

## 2. Verbinden

Das Display wirbt unter dem Namen `CaravanDisplay` mit diesem Dienst:

| Was | UUID | Eigenschaften |
|---|---|---|
| Dienst | `5ca7ab20-0001-4b00-8b00-000000000001` | |
| Anfrage | `5ca7ab20-0002-4b00-8b00-000000000001` | Schreiben (mit und ohne Antwort), **verschlüsselt** |
| Antwort | `5ca7ab20-0003-4b00-8b00-000000000001` | Benachrichtigung (Notify), Lesen **verschlüsselt** (liefert einen leeren Wert) |
| Info | `5ca7ab20-0004-4b00-8b00-000000000001` | Lesen, ohne Verschlüsselung |
| Warnmeldung (ab 2.3.3) | `5ca7ab20-0005-4b00-8b00-000000000001` | Notify, Lesen **verschlüsselt**, siehe unten |

Ablauf in der App:

1. Nach dem Dienst suchen (Filter auf die Dienst-UUID), verbinden.
2. **MTU so groß wie möglich anfordern** (Android: `requestMtu(185)` oder mehr; Apple-Geräte verhandeln selbst). Das Display bevorzugt 185. Je größer die MTU, desto weniger Rahmen.
3. **Verschlüsselung herstellen**, bevor es weitergeht: Android `createBond()`, auf dem iPhone genügt es, den Wert der Antwort-Eigenschaft zu lesen, das löst die Kopplung aus. Erst danach Schritt 4, damit nichts unverschlüsselt läuft.
4. Die Antwort-Eigenschaft **abonnieren** (Notify einschalten).
5. Anfragen auf die Anfrage-Eigenschaft schreiben.

**Verschlüsselung:** Der erste verschlüsselte Zugriff (Schreiben auf Anfrage, Lesen der Antwort) löst die Kopplung des Betriebssystems aus (Just Works, ohne Code, Bonding). Android und iPhone zeigen dazu einen eigenen Dialog. Danach läuft alles verschlüsselt. Diese Betriebssystem-Kopplung ersetzt **nicht** die Kopplung der App mit dem Display in Abschnitt 5.

Das Display bedient **zwei Handys gleichzeitig**. Eine Anfrage nach der anderen: während das Display eine Anfrage bearbeitet, antwortet es auf eine weitere mit Status 429 (`beschaeftigt`). Dann kurz warten und erneut senden.

### Warnmeldung (ab Cockpit 2.3.3)

Damit die App nicht dauernd fragen muss, meldet das Display Änderungen der Warnliste selbst. Der Wert ist **9 Byte** groß, Zahlen mit dem niedrigsten Byte zuerst, ohne Rahmen:

| Byte | Inhalt |
|---|---|
| 0–3 | `list_id`, dieselbe wie in `GET /api/warnings` |
| 4–7 | Änderungszähler. Nur auf Ungleichheit prüfen: Er beginnt nach jedem Neustart bei einem zufälligen Wert |
| 8 | höchste offene (nicht quittierte) Stufe: 0 keine, 1 Hinweis, 2 Warnung, 3 Alarm |

- Benachrichtigt wird nur, wenn sich die offenen Warnungen ändern: neue Warnung (`seq`), neue Stufe, beendet, quittiert. Ein Messausfall allein löst nichts aus.
- Nur angemeldete Verbindungen (`/ble/auth`) bekommen Benachrichtigungen und Werte. Ohne Anmeldung ist der gelesene Wert leer.
- Texte holt die App danach wie bisher mit `GET /api/warnings`.
- Ablauf je Verbindung: verschlüsseln, anmelden, Warnmeldung abonnieren, **einmal lesen** und einmal `GET /api/warnings` holen. Änderungen während der getrennten Zeit werden nicht nachgeliefert.
- Fehlt das Merkmal (ältere Firmware), fragt die App wie bisher selbst. Sieht ein schon gekoppeltes Handy es nach dem Update nicht, hat es die Dienstliste zwischengespeichert: Bluetooth am Handy aus- und einschalten, notfalls das Display in den Bluetooth-Einstellungen entfernen und neu koppeln.

## 3. Rahmen

BLE-Pakete sind klein, Telegramme können größer sein. Deshalb wird jedes Telegramm (Anfrage wie Antwort) in **Rahmen** geschnitten.

```
Byte 0   Merker      0x80 = erster Rahmen, 0x40 = letzter Rahmen, 0xC0 = ein einziger Rahmen
Byte 1   Kennung     1 bis 255, wählt die App je Anfrage, die Antwort trägt dieselbe Kennung
Byte 2…  Nutzdaten
```

**Nutzbytes je Rahmen** = `min(MTU − 3, 244) − 2`. Bei MTU 23 sind das 18, bei MTU 185 sind es 180. Der letzte Rahmen darf kürzer sein.

Die App schneidet ihre Anfrage in Rahmen und schreibt sie der Reihe nach. Das Display setzt sie wieder zusammen. Zwischen zwei Rahmen darf höchstens **5 Sekunden** vergehen, sonst wird die halbe Anfrage verworfen. Ein neuer Rahmen mit gesetztem Anfangsmerker verwirft ebenfalls eine unvollständige Anfrage.

Eine Anfrage darf höchstens **1500 Byte** groß sein (zu große Anfragen bekommen Status 413).

## 4. Anfrage und Antwort

**Anfrage** (UTF-8, vor dem Schneiden in Rahmen):

```
METHODE PFAD[?ABFRAGE]
RUMPF
```

`METHODE` ist `GET`, `POST`, `PUT` oder `DELETE`. Der Pfad beginnt mit `/`, enthält keine Leerzeichen. Der Rumpf (meist JSON) folgt nach einem Zeilenumbruch und entfällt, wenn es keinen gibt.

Beispiele (`↵` ist der Zeilenumbruch `0x0A`):

```
GET /api/telemetry
GET /api/history?days=7
PUT /api/config/brightness↵{"value":70}
```

**Antwort:** die ersten **zwei Byte** sind der Statuscode (16 Bit, höherwertiges Byte zuerst), danach der Rumpf. Das ist der Statuscode, den die Weboberfläche per HTTP bekäme (200, 400, 401, 403, 404, 422, 502 …). Der Rumpf ist meist JSON. Die Antwort kommt als Rahmen über Notify, mit der Kennung der Anfrage.

Die Antwort darf bis **24 KB** groß sein. Größere Antworten ersetzt das Display durch Status 413.

### Prüfwerte

Antwort `200` mit dem Rumpf `{"ok":true}`, Kennung 5, MTU 13 (8 Nutzbytes je Rahmen). Das Display schickt zwei Rahmen:

```
80 05 00 c8 7b 22 6f 6b 22 3a
40 05 74 72 75 65 7d
```

Der erste trägt den Statuscode `00 c8` (200) und die ersten sechs Byte des Rumpfs. Mit `python3 docs/beispiele/handy_protokoll.py selftest` lassen sich diese Werte nachrechnen.

## 5. Mit dem Display koppeln (einmalig je Handy)

1. Am Display: **Einstellungen → WLAN → Handy-App (Bluetooth) → Koppeln**. Es zeigt einen **sechsstelligen Code**, der **2 Minuten** gilt. Schließt man den Dialog, erlischt der Code.
2. Der Nutzer tippt den Code in der App ein.
3. Die App schickt:

   ```
   POST /ble/pair↵{"code":"123456"}
   ```

4. Antwort bei Erfolg: `200` mit `{"ok":true,"key":"<32 Hexzeichen>"}`. Das ist der **Schlüssel** dieses Handys (16 Byte). **Er wird nur dieses eine Mal übertragen.** Die App speichert ihn sicher (Android Keystore, Schlüsselbund auf dem iPhone), niemals im Klartext in Einstellungen oder Protokollen.

Fehler:

| Status | Bedeutung |
|---|---|
| 403 `Code falsch` | Eingabe prüfen. Nach **5 falschen Codes** schließt das Display das Fenster. |
| 409 | Am Display ist kein Kopplungsfenster offen. |
| 429 | Zu viele Fehlversuche, am Display neu starten. |

Das Display merkt sich bis zu **3 Handys**. Ein viertes ersetzt das älteste.

## 6. Anmelden (bei jeder Verbindung)

Nach dem Verbinden und dem Einschalten von Notify meldet sich die App mit dem gespeicherten Schlüssel an:

```
POST /ble/auth↵{"key":"<32 Hexzeichen>"}
```

`200` heißt angemeldet, solange die Verbindung steht. `401` heißt: der Schlüssel ist dem Display unbekannt (Handy am Display entfernt oder Display zurückgesetzt), dann muss neu gekoppelt werden. **Nach 5 Fehlversuchen trennt das Display die Verbindung.**

**Ohne Anmeldung** erlaubt das Display nur `GET /api/telemetry`, `GET /api/status` und die Anfragen unter `/ble/`. Alles andere beantwortet es mit `401 Anmeldung erforderlich`.

Ein angemeldetes Handy braucht kein Webpasswort. Die Kopplung selbst verlangt den Code am Display, also körperlichen Zugriff.

## 7. Eigene Befehle unter `/ble/`

| Anfrage | Zweck |
|---|---|
| `GET /ble/info` | `{"proto":1,"fw":"2.2.0","pairing":false,"phones":1,"authed":true}`. Protokollversion, Display-Firmware, ob ein Kopplungsfenster offen ist, wie viele Handys gekoppelt sind, ob **diese** Verbindung angemeldet ist. Ohne Anmeldung erlaubt. |
| `POST /ble/pair` | Kopplung, siehe Abschnitt 5. |
| `POST /ble/auth` | Anmeldung, siehe Abschnitt 6. |
| `POST /ble/unpair` | Entfernt den Schlüssel **dieses** Handys am Display. Danach ist die Verbindung abgemeldet. Nur angemeldet. |

Fast dieselben Angaben (ohne `authed`) liefert das Lesen der Info-Eigenschaft, ohne Verschlüsselung und ohne Anmeldung. Damit lässt sich schon nach dem Verbinden prüfen, ob das Display ein Kopplungsfenster offen hat.

Alle Handys auf einmal entfernt man am Display (**Alle entfernen** im Kopplungsdialog).

## 8. Die Funktionen

Nach der Anmeldung stehen alle Routen der Weboberfläche zur Verfügung. Die Namen sind dieselben wie dort. Die genauen Felder der JSON-Rümpfe stehen im Quelltext der Weboberfläche (`display-esp-next/include/ConfigWebPage.h`, die Funktionen rufen die Routen auf) und im Handbuch. Eine App kann sie auch einfach ausprobieren, `GET /api/config` zeigt die aktuelle Einstellung.

| Gebiet | Routen |
|---|---|
| Live-Werte | `GET /api/telemetry`, `GET /api/status`, `GET /api/system`, `GET /api/network`, `GET /api/sensor/status` |
| Verlauf | `GET /api/history?days=1\|7` (enthält Temperatur, Feuchte, Wasser, Gas, Batterie, Solar, Strom, Luftdruck) |
| Urlaubsmodus | `POST /api/trip/start`, `POST /api/trip/stop` (Kosten, kWh, Wasser, Gas stehen in `GET /api/telemetry` unter `trip`) |
| Einstellungen | `GET /api/config`, `PUT /api/config/{modules,inside,battery,victron_prio,brightness,language,awning_label,demo,shelly,calibration,energy,ap,altitude,dimming}` |
| Gas | `PUT /api/gas/{bottle,reader,source,mopeka,senso4s}`, `POST /api/gas/{tare,mark}` |
| Wasser | `POST /api/level/zero`, Wasserstand und Eichung unter `/api/config/calibration` |
| Zuordnen und suchen | `GET/POST /api/ble/scan`, `PUT /api/ble/select`, `GET/POST /api/device/scan`, `PUT /api/device/select`, `PUT /api/device/clear`, `GET/PUT /api/victron`, `GET/POST /api/shelly/detect` |
| WLAN des Displays | `GET /api/wifi/scan`, `PUT /api/wifi/connect`, `PUT /api/wifi/disconnect` |
| Uhrzeit | `PUT /api/time` (`{"epoch":<UTC-Sekunden>}`) |
| Protokoll und Sicherung | `GET/PUT /api/logging`, `GET /api/backup` |

**Solarregler (Victron) in `GET /api/telemetry`**, Objekt `solar`:

| Feld | Bedeutung |
|---|---|
| `power` | Leistung der Solarmodule in W |
| `current` | Ladestrom in A |
| `battery_voltage` | Batteriespannung am Regler in V |
| `pv_voltage` | Spannung der Solarmodule in V. **Kommt nur mit dem VE.Direct-Kabel**; über Bluetooth sendet der Regler sie nicht, dann ist das Feld `null` |
| `state` | Ladephase als deutscher Text: `Offline`, `Bulk`, `Absorption`, `Float`, `Lagerung`, `Ausgleich`, `Fehler`, `Start`, `Aktiv` |
| `state_id` | Dieselbe Ladephase als stabile Nummer: 0 aus/offline, 1 Bulk, 2 Absorption, 3 Float, 4 sonstige („Aktiv“), 5 Lagerung, 6 Ausgleich, 7 Fehler, 8 Start |

Die App sollte nach `state_id` unterscheiden und die Namen selbst (auch übersetzt) anzeigen. Ältere Firmware kennt nur 0 bis 4. Ob der Regler gerade erreichbar ist, steht in `GET /api/status` im Eintrag von `modules` mit dem Namen `Victron Solar` (`state`: `OK`, `Veraltet`, `Offline`, `Ungültig`, `Deaktiviert`, `Startet`; `message` nennt den Grund). Bei `Offline` und `Ungültig` sind die Solarwerte nicht aktuell, das Display zeigt dann „--“, und die App sollte es auch so halten.
| Funkupdate | `GET /api/ota/status` |

**Zwei Ausnahmen**, die über Bluetooth nicht gehen und mit Status **501** beantwortet werden:

- `POST /api/ota/upload` (Firmware aufspielen): die Dateien sind mehrere Megabyte groß. Das geht nur über das WLAN des Displays.
- `GET /api/history.csv`: die Datei ist zu groß. Dafür `GET /api/history` nehmen.

Andere Pfade als `/api/…` und `/ble/…` gibt es über Bluetooth nicht (404).

### 8.1 Einstellungen im Einzelnen

`GET /api/config` liefert alle Werte auf einmal. Geschrieben wird mit den Routen unten, jeweils mit einem JSON-Rumpf (`PUT` oder `POST`). Antwort bei Erfolg `200` mit `{"ok":true}`, bei fehlenden Feldern `400`, bei unzulässigen Werten `422`, bei Befehlen an die Sensor-Box, die gerade nicht verbunden ist, `502`.

| Einstellung | Route und Rumpf | Hinweis |
|---|---|---|
| Helligkeit | `PUT /api/config/brightness` `{"value":70}` | 6 bis 100, wird begrenzt |
| Sprache | `PUT /api/config/language` `{"value":0}` | Index der Sprache. **Das Display startet danach nach etwa 2 s neu**, die App muss neu verbinden und anmelden |
| Bezeichnung Markise | `PUT /api/config/awning_label` `{"value":0}` | 0 oder 1, startet das Display ebenfalls neu |
| Module ein/aus | `PUT /api/config/modules` `{"mask":255}` | Bitmaske, aktuelle Belegung in `modules_mask` aus `GET /api/config` |
| Temperatur innen | `PUT /api/config/inside` `{"mode":1}` | 0 nur Sensor-Box, 1 Mittelwert, 2 nur Display-Sensor |
| Batterie | `PUT /api/config/battery` `{"capacity_ah":200,"reserve_pct":20}` | beide Felder einzeln möglich |
| Victron-Vorrang | `PUT /api/config/victron_prio` `{"prio":1}` | Zahl, siehe `victron_prio` in `GET /api/config` |
| Strompreis | `PUT /api/config/energy` `{"price":0.35}` | 0 bis 10 (€/kWh); `GET /api/config/energy` liest ihn |
| Shelly-Adresse | `PUT /api/config/shelly` `{"host":"192.168.1.50"}` | `POST /api/shelly/detect` sucht ihn, `GET /api/shelly/detect` liefert das Ergebnis |
| Wassertank, Fahrzeugmaße | `PUT /api/config/calibration` `{"tank":{"emptyMm":..,"fullMm":..,"capacityL":..},"level":{"lengthMm":..,"widthMm":..}}` | nur die Felder, die sich ändern; `GET` liest sie, `POST /api/level/zero` setzt die Wasserwaage auf null |
| Demo-Modus | `PUT /api/config/demo` `{"enabled":true}` | braucht die verbundene Sensor-Box |
| Display-WLAN (Access Point) | `PUT /api/config/ap` `{"ssid":"..","password":"..","open_network":false}` | SSID 1 bis 32, Passwort 8 bis 63 Zeichen; das Handy verliert danach die Verbindung zum WLAN, Bluetooth bleibt |
| Heim-WLAN | `GET /api/wifi/scan`, `PUT /api/wifi/connect` `{"ssid":"..","password":".."}`, `PUT /api/wifi/disconnect` | die Suche braucht mehrere Abfragen, bis `"scanning":false` kommt |
| Protokoll auf SD-Karte | `PUT /api/logging` `{"enabled":true}` | bleibt nach dem Neustart erhalten |
| Victron-Schlüssel | `PUT /api/victron` `{"key":"<32 Hexzeichen>"}` | gelesen wird er nie zurück |
| Sensor-Box wählen | `POST /api/ble/scan`, dann `GET /api/ble/scan`, dann `PUT /api/ble/select` `{"mac":"AA:BB:.."}` | |
| Zubehör zuordnen (BMS, Victron, Mopeka, Senso4s) | `POST /api/device/scan` `{"role":3}`, `GET /api/device/scan`, `PUT /api/device/select` `{"role":3,"mac":".."}`, `PUT /api/device/clear` `{"role":3}` | Rolle: 0 BMS, 1 Victron, 3 Mopeka, 4 Senso4s |
| Gas: Quelle | `PUT /api/gas/source` `{"source":"mopeka"}` | `off`, `hx711`, `mopeka`, `senso4s` |
| Gas: wer liest | `PUT /api/gas/reader` `{"reader":"display"}` | `sensorbox` oder `display` |
| Gas: Waage | `PUT /api/gas/bottle` `{"tare_kg":5.0,"capacity_kg":11.0}`, `POST /api/gas/tare` | |
| Gas: Mopeka | `PUT /api/gas/mopeka` `{"fill_kg":11,"empty_mm":..,"full_mm":..}`, `POST /api/gas/mark` `{"point":"full"}` | `point` ist `empty` oder `full` und merkt den aktuellen Messwert als Leer- oder Vollwert |
| Gas: Senso4s | `PUT /api/gas/senso4s` `{"action":"read"}` | `read`, `write` (mit `empty_kg`, `capacity_kg`, `usage`) oder `zero` |
| Urlaubsmodus | `POST /api/trip/start`, `POST /api/trip/stop` | |
| Höhe über dem Meer | `PUT /api/config/altitude` `{"meters":420}`, `{"meters":null}` löscht sie | -400 bis 5000 m; `GET` liest sie. Mit gesetzter Höhe rechnet das Display den Luftdruck auf Meereshöhe um und zeigt die Wettertendenz |
| Abdunkeln | `PUT /api/config/dimming` | Felder einzeln möglich: `brightness` (6 bis 100), `auto` (an/aus), `start_min` und `end_min` (Minuten seit Mitternacht, 30er-Raster), `night_pct` (10 bis 60), `sun` (Sonnenstand statt Zeiten), `place` (Index der Gegend, `GET` liefert den aktuellen), `offset_min` (0 bis 60, 15er-Raster). Das Display zeigt die neuen Werte sofort in seinen Einstellungen |

**Nicht über Bluetooth (und auch nicht über das WLAN) einstellbar** ist das **Passwort** der Weboberfläche: Es wird bewusst nur am Touchdisplay gesetzt. Das gilt für die App genauso, sie braucht kein Passwort, die Kopplung ersetzt es.

## 9. Empfehlungen für die App

- **Telemetrie** alle 2 Sekunden abfragen reicht, solange die Seite sichtbar ist. Im Hintergrund seltener oder gar nicht. Jede Anfrage belegt Funkzeit und Strom.
- **`/api/history`** nur beim Öffnen des Verlaufs laden. Die Antwort ist groß (mehrere Kilobyte) und braucht bei kleiner MTU viele Rahmen.
- Immer nur **eine Anfrage gleichzeitig** offen halten. Auf Status 429 mit einer kurzen Pause (200 ms) antworten.
- Beim Verbindungsabbruch neu verbinden, Notify wieder einschalten und **neu anmelden**. Der Anmeldestatus gilt nur für die Verbindung.
- Der Name `CaravanDisplay` ist nicht eindeutig. Mehrere Displays in Reichweite unterscheidet man an der Adresse. Die App sollte das zuletzt benutzte Display merken.
- Eine Anfrage, auf die nach etwa **15 Sekunden** keine Antwort kam, abbrechen und die Verbindung neu aufbauen.

## 10. Sicherheit

- Der Schlüssel (16 Byte) ist das einzige Geheimnis. Wer ihn hat, kann das Display bedienen. Deshalb nur im sicheren Speicher des Handys ablegen.
- Schreiben und Lesen der Antwort laufen nur auf verschlüsselter Verbindung. Der Schlüssel wird nur einmal übertragen, beim Koppeln, und das nur innerhalb des 2-Minuten-Fensters, das jemand am Display geöffnet haben muss.
- Das Display prüft den Schlüssel in konstanter Zeit und trennt nach 5 falschen Versuchen.
- Der Weg ins Display führt über einen internen Webserver-Aufruf, der sich mit einem zufälligen Laufzeitschlüssel ausweist. Dieser entsteht bei jedem Start neu und verlässt das Display nie.
- Gekoppelte Handys und die Bluetooth-Kopplungen des Betriebssystems sind getrennt. Eine App sollte beim Abmelden `POST /ble/unpair` aufrufen und das Handy zusätzlich in den Bluetooth-Einstellungen vergessen.

## 11. Grenzen und was noch fehlt

- **Kein Funkupdate über Bluetooth** (siehe Abschnitt 8).
- **Zwei gleichzeitige Handys**, drei Kopplungen insgesamt.
- Die Sensor-Box läuft weiter wie bisher. Das Handy spricht **nur mit dem Display**, nie direkt mit der Sensor-Box.
- Das Display muss dafür eingeschaltet und im Sicherheitsmodus nicht gestartet sein. Im Sicherheitsmodus (nach wiederholten Abstürzen) ist Bluetooth für Handys abgeschaltet.
- Die Uhrzeit lässt sich über Bluetooth setzen (`PUT /api/time`). Die Weboberfläche im WLAN des Displays darf das weiterhin auch.

Die Python-Datei `docs/beispiele/handy_protokoll.py` zeigt Rahmenbau, Zusammensetzen, Kopplung und Anmeldung in etwa 150 Zeilen. Der Teil ohne `bleak` ist getestet, der Bluetooth-Teil ist als Vorlage gedacht.
