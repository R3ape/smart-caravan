# App-Integration: Warnungen, Checkliste, CO2, Landstrom-Last

Diese Datei ist für den Chat, der die App umbaut. Sie beschreibt nur, was in der Display-Firmware auf dem Branch `erweiterung-phase-1` umgesetzt ist. Die Firmware ist gebaut und am Rechner getestet, **aber noch auf keinem Gerät gelaufen**.

**Wichtig für das Update der App:** Signierschlüssel (Android: der bisherige `debug.keystore`), Bundle-ID bzw. Paketname `de.smartcaravan.cockpit` bleiben unverändert, sonst lässt sich die neue Version nicht über die vorhandene installieren. Versionsnummer erhöhen (zuletzt 1.6.0).

## 1. Kurzfassung

Neu:

- zentrale Warnliste mit IDs, Stufen und Quittieren (`/api/warnings`)
- Frost- und Landstrom-Lastwarnung mit Einstellungen (`/api/config/warnings`)
- Abfahrts-Checkliste (`/api/checklist…`)
- CO2-Wert, CO2-Einstellungen und CO2-Verlauf
- zusätzliche Felder in `GET /api/telemetry`: `api_level`, `test_mode`, `co2`, `shore.fuse_a`, `shore.load_a`, `shore.free_w`

Die App muss: Warnungen anzeigen, melden und quittieren, die Checkliste bedienen, CO2 anzeigen, bei alter Firmware all das ausblenden.

Unverändert: alle bisherigen Endpunkte, Felder, Anmeldung, Kopplung und das BLE-Protokoll. Es wurde nur ergänzt. Die IR-Klimasteuerung gibt es nur am Display, **keine** Schnittstelle dafür.

## 2. Verbindung

Zwei Wege, dieselben Anfragen:

| | WLAN | Bluetooth |
|---|---|---|
| Adresse | `http://192.168.4.1` (WLAN des Displays) | Tunnel, siehe `docs/HANDY-PROTOKOLL.md` |
| Anmeldung | `POST /api/login` `{"password":"…"}` liefert das Cookie `sc` (30 Minuten ohne Nutzung gültig, höchstens 4 Sitzungen). HTTP-Basic geht weiterhin. | Kopplung einmalig, dann `POST /ble/auth` je Verbindung |
| Ohne Anmeldung | `telemetry`, `status`, `system`, `network`, `sensor/status`, `time`, **`warnings` (nur lesen)** | **nur** `telemetry` und `status`. `warnings` braucht die Anmeldung |

Fehler der Anmeldung über WLAN: 400 `Passwort fehlt`, 401 `Passwort falsch` bzw. `Anmeldung erforderlich`, 403 `Konfigurationspasswort zuerst am Display setzen` oder `fremder Origin`, 429 zu viele Fehlversuche. Alle Fehler haben die Form `{"error":"…"}`.

Empfohlene Abfragen (nur solange die App sichtbar ist, immer nur eine Anfrage gleichzeitig):

| Endpunkt | Wann |
|---|---|
| `/api/telemetry` | alle 2 s |
| `/api/warnings` | alle 5 s und nach jedem Quittieren |
| `/api/checklist` | beim Öffnen der Ansicht, dann alle 5 s |
| `/api/config/warnings` | beim Öffnen der Einstellungen |
| `/api/history` | beim Öffnen des Verlaufs |

Zeitüberschreitung: WLAN 2,5 s Verbindungsaufbau plus 8 s Antwort, Bluetooth 15 s. Danach als getrennt behandeln und neu verbinden (bei Bluetooth Notify einschalten und neu anmelden).

## 3. Firmware-Erkennung

`GET /api/telemetry` und `GET /api/status` enthalten `"api_level": 2`.

- Feld fehlt: alte Firmware. Warnliste, Checkliste, Landstrom-Last und CO2 ausblenden, die neuen Endpunkte nicht aufrufen.
- `api_level >= 2`: Warnliste, Warn-Einstellungen, Checkliste und Landstrom-Felder sind da.
- **CO2** zusätzlich nur zeigen, wenn das Objekt `co2` vorhanden ist. Es fehlt, wenn die Sensor-Box eine ältere Firmware hat oder keine Verbindung besteht.

## 4. Schnittstelle

### 4.1 `GET /api/telemetry`, neue Felder

| Feld | Typ | Bedeutung |
|---|---|---|
| `api_level` | Zahl, immer | 2 |
| `test_mode` | `true`, nur im Testmodus | Werte sind simuliert. Deutlich „TEST“ anzeigen |
| `shore.fuse_a` | Zahl | eingestellte Absicherung in A: 4, 6, 10, 13 oder 16 |
| `shore.load_a` | Zahl oder `null` | aktueller Strom in A; `null` = Shelly nicht erreichbar |
| `shore.free_w` | Zahl oder `null` | noch freie Leistung in W, nie negativ |
| `co2` | Objekt, optional | siehe unten |

`co2`:

| Feld | Typ | Werte |
|---|---|---|
| `state` | Text | `missing` (kein Sensor), `starting`, `ready`, `error`, `off` |
| `ppm` | Zahl oder `null` | nur bei `ready` und Alter bis 60 s |
| `level` | Text oder `null` | `green` (unter 1000), `orange` (ab 1000), `red` (ab 2000), mit 100 ppm Hysterese beim Zurückgehen. Die Stufe des Displays übernehmen, nicht selbst rechnen |
| `age_s` | Zahl oder `null` | Alter des Messwerts |
| `mode` | Text | `auto` oder `off` |
| `asc` | Bool | automatische Selbstkalibrierung |
| `run_s` | Zahl | Laufzeit der Messung in s (Kalibrieren erst ab 180 s) |
| `result.command` | Text | `none`, `calibrate`, `config` |
| `result.code` | Text | `none`, `ok`, `failed`, `too_early`, `no_sensor`, `busy` |
| `result.seq` | Zahl | ändert sich mit jedem neuen Ergebnis |

```json
{
  "api_level": 2,
  "shore": {"power": 920, "online": true, "configured": true, "fuse_a": 6, "load_a": 4.0, "free_w": 460},
  "co2": {"state": "ready", "ppm": 1240, "level": "orange", "age_s": 3, "mode": "auto", "asc": true,
          "run_s": 812, "result": {"command": "none", "code": "none", "seq": 0}}
}
```

(Ausschnitt; alle bisherigen Felder sind weiterhin da.)

### 4.2 `GET /api/warnings`

```json
{
  "list_id": 2863311530,
  "now_epoch": 1798700000,
  "now_uptime_s": 5400,
  "open": 1,
  "highest": "warning",
  "warnings": [
    {"id": "frost", "level": 2, "level_name": "warning", "title": "Frostwarnung",
     "action": "Heizen oder Wasser ablassen.",
     "detail": "Restwasser in Pumpe und Leitungen gefriert auch bei leerem Tank.",
     "seq": 7, "start_epoch": 1798699400, "start_uptime_s": 4800,
     "active": true, "acknowledged": false, "no_data": false}
  ],
  "no_data": ["co2"]
}
```

| Feld | Bedeutung |
|---|---|
| `list_id` | ändert sich nur nach Werkseinstellungen; dann alle gemerkten Meldungen verwerfen |
| `now_epoch` | Uhrzeit des Displays (Unixzeit), 0 = keine Uhrzeit |
| `now_uptime_s` | Sekunden seit Start des Displays |
| `open` | aktive und nicht quittierte Meldungen |
| `highest` | höchste offene Stufe: `none`, `hint`, `warning`, `alarm` |
| `warnings` | nur aktive, fertig sortiert (offene zuerst, höchste Stufe oben) |
| `level` / `level_name` | 1 `hint`, 2 `warning`, 3 `alarm` |
| `title`, `action`, `detail` | fertige Texte in der Sprache des Displays; `detail` kann leer sein |
| `no_data` (je Meldung) | die Meldung steht noch, aber aktuell fehlen Messwerte |
| `no_data` (Liste) | IDs, die gerade nicht geprüft werden können. Als „Keine Daten“ zeigen, nie als „alles in Ordnung“ |
| `test_mode` | nur im Testmodus vorhanden |

### 4.3 `POST /api/warnings/ack`

Rumpf `{"id":"frost"}`. Antwort 200 mit der neuen Liste (wie 4.2). Fehler: 400 `id required`, 404 `warning not active`, dazu die Anmeldefehler.

### 4.4 `GET` und `PUT /api/config/warnings`

```json
{"tank_outside": false, "frost_hint_c": 3, "frost_warn_c": 3, "frost_alarm_c": 1, "shore_fuse_a": 6}
```

| Feld | Werte |
|---|---|
| `tank_outside` | Tank liegt außen (`true`) oder innen (`false`) |
| `frost_hint_c`, `frost_warn_c`, `frost_alarm_c` | -10 bis 10 °C, Alarm nicht über Warnung |
| `shore_fuse_a` | 4, 6, 10, 13, 16 |

`PUT`: alle Felder optional, nicht genannte bleiben. Antwort 200 mit allen Werten. Fehler: 400 `bad json`, 422 `value out of range`.

### 4.5 Checkliste (alles mit Anmeldung)

`GET /api/checklist`:

```json
{"done": 1, "total": 2, "shore": "connected", "max_custom": 10,
 "items": [
  {"id": "truma", "title": "Truma-Heizung aus", "checked": true, "hidden": false, "custom": false, "locked": false, "hint": ""},
  {"id": "landstrom", "title": "Landstrom getrennt, Kabel verstaut", "checked": false, "hidden": false, "custom": false, "locked": true, "hint": "Landstrom noch verbunden"}
 ]}
```

(Beispiel gekürzt; die 14 Standardpunkte sind `truma`, `gas_zu`, `landstrom`, `fenster`, `schraenke`, `kuehlschrank`, `wasser`, `stuetzen`, `stuetzrad`, `kupplung`, `stecker`, `reifen`, `handbremse`, `vorzelt`. Eigene Punkte heißen `c1`, `c2`, …)

- `done`/`total` zählen nur sichtbare Punkte. Ausgeblendete (`hidden`) nur im Bearbeiten-Modus zeigen.
- `shore`: `connected`, `probably_disconnected`, `not_configured`.
- `locked`: Punkt lässt sich gerade nicht abhaken; `hint` erklärt warum.

| Anfrage | Rumpf | Fehler |
|---|---|---|
| `POST /api/checklist/item` | `{"id":"truma","checked":true}` und/oder `"hidden"` | 400 `id and checked or hidden required`, 404 `unknown item`, 409 `shore power still connected` |
| `POST /api/checklist/add` | `{"title":"Fahrradträger"}` (1 bis 47 Byte UTF-8) | 400 `title required`, 422 `title invalid or list full` |
| `POST /api/checklist/remove` | `{"id":"c1"}` (nur eigene) | 400 `id required`, 404 `unknown custom item` |
| `POST /api/checklist/reset` | leer; löst alle Haken | |

Jede Antwort 200 ist die ganze Liste.

### 4.6 CO2 (mit Anmeldung)

| Anfrage | Rumpf | Antwort |
|---|---|---|
| `PUT /api/config/co2` | `{"mode":"auto"}` / `{"mode":"off"}`, `{"asc":true}` | 202 `{"ok":true}` |
| `POST /api/co2/calibrate` | `{"ref_ppm":425}` (optional, 400 bis 2000, Standard 425) | 202 `{"ok":true}` |

202 heißt nur: an die Sensor-Box gesendet. Das Ergebnis steht danach in `co2.result` (auf eine neue `seq` warten). Fehler: 400 `mode or asc required`, 422 `mode must be auto or off` bzw. `ref_ppm 400-2000`, 409 `sensor box without co2 support or not connected`, 503 `sensor offline`. Vor dem Kalibrieren nachfragen: Der Sensor muss seit mindestens 3 Minuten an frischer Luft messen.

### 4.7 Verlauf

`GET /api/history` hat zusätzlich das Feld `co2` (Liste wie die anderen Reihen) sowie `co2_min` und `co2_max`; fehlende Werte sind `null`.

## 5. Alle Meldungen

Dauer = so lange muss die Bedingung anliegen, bevor die Meldung erscheint. Ende = so lange muss sie weg sein.

| ID | Stufe | Titel (deutsch) | Text / Auslöser | Dauer / Ende | Darstellung |
|---|---|---|---|---|---|
| `frost` | hint | Frost draußen | außen ≤ Hinweis-Grenze (3 °C) | 10 min / 2 min, +1 °C Hysterese | orange |
| `frost` | warning | Frostwarnung | Tank-Temperatur (innen oder außen je Einstellung) ≤ 3 °C | wie oben | orange |
| `frost` | alarm | Frostalarm | ≤ 1 °C | wie oben | rot |
| `landstrom_last` | warning | Landstrom stark belastet | Strom ≥ 80 % der Absicherung | 30 s / 10 s | orange |
| `landstrom_last` | alarm | Sicherung kann auslösen | ≥ 95 % | 5 s / 10 s | rot |
| `co2` | hint | Lüften empfohlen | ab 1000 ppm | 5 min / 1 min | orange |
| `co2` | warning | Jetzt lüften | ab 2000 ppm | 5 min / 1 min | orange |
| `feuchte` | warning | Feuchte wird kritisch | Feuchte-Bewertung des Displays (schon vorher vorhanden) | 1 min / 1 min | orange |
| `feuchte` | alarm | Kondenswasser | ebenso, akut | 1 min / 1 min | rot |
| `gas_niedrig` | warning | Gasvorrat niedrig | unter der eingestellten Gas-Warnschwelle | 1 min / 1 min | orange |
| `gas_sensor_batterie` | hint | Gassensor: Batterie schwach | Batterie des Funk-Gassensors unter Schwelle | 1 min / 1 min | orange |
| `batterie_reserve` | warning | Batterie: Reserve erreicht | Ladestand ≤ Reserve und nicht am Laden | 1 min / 1 min | orange |
| `sensor_offline` | warning | Keine Verbindung zur Sensor-Box | Funkverbindung Sensor-Box fehlt | 30 s / 5 s | orange |
| `modul_innen`, `modul_aussen`, `modul_vorzelt`, `modul_wasser`, `modul_waage`, `modul_bms`, `modul_victron`, `modul_landstrom`, `modul_gas` | warning | Name des Moduls (z. B. `JBD-BMS`) | „Sensor und Anschluss prüfen.“, `detail` nennt den Grund | 1 min / 15 s | orange |

Die Texte kommen fertig aus `title`, `action`, `detail`. Die Tabelle dient nur zur Orientierung.

## 6. Lebenslauf einer Meldung

1. **Neu:** Bedingung liegt lange genug an. Neue Nummer `seq`, `acknowledged: false`.
2. **Aktiv:** steht in `warnings`.
3. **Quittiert:** `acknowledged: true`, bleibt in der Liste.
4. **Höhere Stufe:** neue `seq`, wieder unquittiert.
5. **Niedrigere Stufe:** `seq` und Quittierung bleiben. Nicht erneut melden.
6. **Beendet:** verschwindet aus `warnings`.
7. **Erneut aufgetreten:** neue `seq`.

**Genau einmal melden:** Die App speichert dauerhaft die Paare `(list_id, id, seq)`, die sie schon gemeldet hat, und meldet nur unbekannte, unquittierte. Ändert sich `list_id`, alles Gespeicherte verwerfen.

**Neustart des Displays:** Eine vorher aktive Meldung erscheint nach der Mindestdauer wieder mit derselben `seq` und Quittierung, wenn die Bedingung noch zutrifft. Solange nicht, fehlt sie in der Liste.

**Zeitstempel:** `start_epoch` ist die Unixzeit des Beginns, **0**, wenn das Display da noch keine Uhr hatte. Dann das Alter als `now_uptime_s - start_uptime_s` anzeigen („seit 10 Minuten“). `start_uptime_s` zählt ab dem Start des Displays und ist kein Kalenderzeitpunkt.

## 7. Meldungen am Handy

Ab Cockpit 2.3.3 meldet das Display Änderungen über Bluetooth selbst (Merkmal `…-0005-…`, siehe `docs/HANDY-PROTOKOLL.md`); dann entfällt das regelmäßige Abfragen.

Ablauf: `/api/warnings` abfragen → neue `(list_id,id,seq)` mit `acknowledged:false` suchen → lokale Mitteilung mit `title` als Titel und `action` (plus `detail`) als Text → Paar speichern. Quittieren in App oder Mitteilung: `POST /api/warnings/ack`, bei 404 einfach neu laden. Meldungen, die verschwunden oder quittiert sind, aus der Mitteilungszentrale entfernen.

**Unbekannte IDs trotzdem anzeigen**, mit den gelieferten Texten und der Stufe aus `level`.

**iOS:** Berechtigung mit `UNUserNotificationCenter.requestAuthorization([.alert, .sound, .badge])`, am besten beim ersten Öffnen der Warnliste. `UNUserNotificationCenterDelegate` setzen, damit Mitteilungen auch bei geöffneter App erscheinen. Ton je Stufe: `hint` ohne Ton, `warning` Standardton, `alarm` Standardton (ein „kritischer“ Ton braucht eine Freigabe von Apple, nicht einplanen). Kennung der Mitteilung: `list_id-id`.

**Android:** ab Android 13 die Berechtigung `POST_NOTIFICATIONS` anfragen. Drei Kanäle: `hint` (IMPORTANCE_LOW), `warning` (IMPORTANCE_DEFAULT), `alarm` (IMPORTANCE_HIGH). Kennung der Mitteilung aus `id`, damit eine Hochstufung die alte ersetzt.

## 8. App im Hintergrund oder Handy gesperrt

**Mit dem jetzigen Stand kommen dann keine verlässlichen Meldungen an.** Die Firmware schickt nichts von sich aus; die App muss abfragen. iOS hält normale WLAN-Abfragen im Hintergrund an. Android kann die App jederzeit schlafen legen; ein Vordergrunddienst ist nicht Teil dieses Auftrags. Ein BLE-Alarm vom Display zum Handy ist **nicht** umgesetzt und folgt in einem späteren Auftrag. Die App soll das nicht anders versprechen, sondern beim Öffnen sofort die Warnliste laden.

## 9. Verbindungsabbruch

Nach einer fehlgeschlagenen oder abgelaufenen Abfrage „Keine Verbindung“ anzeigen, Werte ausgrauen oder durch „--“ ersetzen, die Warnliste als „Stand von hh:mm“ kennzeichnen und nie „keine Warnungen“ melden. `sensor_online: false` heißt: Display erreichbar, aber Werte der Sensor-Box sind alt. `null` bei `ppm`, `load_a`, `free_w` immer als „--“ zeigen.

## 10. Checkliste und CO2 in der App

**Checkliste:** Fortschritt `done/total`, Haken je Punkt, `locked`-Punkte gesperrt mit `hint`, Zurücksetzen mit Rückfrage, Bearbeiten-Modus zum Ausblenden, Hinzufügen und Löschen eigener Punkte. Antwort der POST-Anfrage direkt als neuen Stand übernehmen.

**CO2:** grün/orange/rot nach `level`. Ohne Objekt `co2` oder bei `state: "missing"` die Karte ausblenden, bei `off` „Aus“, bei `starting` „startet“, bei `error` „Fehler“. In den Einstellungen Automatisch/Aus, Selbstkalibrierung, Kalibrieren. Hinweistext: CO2 ist nicht CO und ersetzt keinen CO-Melder.

## 11. Umsetzung in Schritten

| Nr. | Aufgabe | Fertig, wenn |
|---|---|---|
| 1 | `api_level` auswerten, Demo-Daten ergänzen | alte Firmware: App wie bisher; neue: neue Bereiche sichtbar |
| 2 | Warnliste mit Symbol, Stufen, „Keine Daten“, Quittieren (Android, iOS) | Test 1 bis 4 unten bestehen |
| 3 | Lokale Mitteilungen mit Merkliste | jede Meldung genau einmal, auch nach App-Neustart |
| 4 | Warn-Einstellungen und Landstrom-Last | Werte stimmen mit dem Display überein, 422 wird erklärt |
| 5 | Checkliste | Abhaken in App erscheint am Display und umgekehrt |
| 6 | CO2 mit Einstellungen und Verlauf | ohne Sensor erscheint nichts Falsches |
| 7 | „TEST“-Kennzeichnung bei `test_mode` | sichtbar auf der Übersicht |

## 12. Testfälle

Testmodus am Display: **Einstellungen → Gerät und Diagnose**, siebenmal auf das Symbol neben der Überschrift tippen, Werte wählen, „Test starten“. Er endet nach 10 Minuten oder nach einem Neustart. Im Test erscheinen und enden Meldungen nach etwa 3 Sekunden.

| Nr. | Test | Erwartung |
|---|---|---|
| 1 | Außen -5 °C, innen 0 °C, Wasser 50 % | `frost` alarm; quittieren; Werte wieder warm → verschwindet |
| 2 | Absicherung 6 A, Landstrom 1200 W, dann 1400 W | `landstrom_last` warning, dann alarm mit neuer `seq` |
| 3 | CO2 1200, dann 2200 ppm | `co2` hint, dann warning |
| 4 | Test beenden | im Test entstandene Meldungen sind weg |
| 5 | Ohne Sensor-Box testen | zusätzlich `modul_…`-Meldungen, verschwinden mit dem Testende |
| 6 | WLAN bzw. Bluetooth trennen | „Keine Verbindung“, keine alten Werte als aktuell |
| 7 | Alte Display-Firmware | neue Bereiche ausgeblendet |
| 8 | Display neu starten, während eine Meldung ansteht | keine zweite Mitteilung |

`feuchte`, `gas_niedrig`, `gas_sensor_batterie` und `batterie_reserve` lassen sich mit dem Testmodus **nicht** gezielt auslösen (dafür braucht es die echten Sensoren bzw. eine passende Schwelle). `sensor_offline` entsteht durch Ausschalten der Sensor-Box ohne Testmodus. Checkliste und CO2-Befehle arbeiten auch im Testmodus mit den echten Geräten.
