# App-Integration: Ladesteuerung und Klima-Automatik

Diese Datei ist für den Chat, der die App umbaut. Sie ergänzt `APP-INTEGRATION.md`; Anmeldung, WLAN/Bluetooth, Zeitüberschreitungen und Fehlerformat `{"error":"…"}` gelten unverändert.

Stand: Display-Firmware **2.7.0** (Vorabversion). Die Klima-Automatik wurde noch nie an einer echten Anlage betrieben.

## 1. Erkennung

`GET /api/telemetry` und `GET /api/status` liefern `"api_level": 3`. Bei kleinerem oder fehlendem Wert Ladesteuerung und Klima ausblenden und die Endpunkte nicht aufrufen.

Alle Anfragen hier brauchen die Anmeldung. Sie gehen über WLAN und über den Bluetooth-Tunnel. Abfragen: `/api/charge` und `/api/climate` alle 5 s, solange die Ansicht sichtbar ist.

## 2. Ladesteuerung

Das Display schaltet einen eigenen Shelly am Ladegerät nach dem Ladestand. Der Landstrom-Shelly (Gesamtverbrauch) ist ein anderes Gerät und wird nie geschaltet. Die App schaltet den Plug nie selbst, sie stellt nur ein.

### 2.1 `GET /api/charge`

```json
{"configured": true, "confirmed": true, "host": "192.168.4.2", "id": "shellyplugsg3-…", "model": "PlugMG3",
 "online": true, "wrong_device": false, "auth": false, "on": false, "wanted_on": false,
 "power": 0, "power_max": 118, "reason": 7, "finding": 1, "bms": true, "soc": 98,
 "profile": 2, "min": 30, "max": 100, "full_auto": true, "full_now": false, "days_since_full": 0,
 "departure": 0, "departure_target": 90, "charge_expected": 1800000000,
 "searching": false, "testing": false, "test_done": false,
 "found": [{"host": "192.168.4.3", "model": "Plus1PM", "id": "…", "switchable": true, "shore": true}]}
```

| Feld | Bedeutung |
|---|---|
| `configured` | ein Plug ist als Ladegerät zugeordnet |
| `confirmed` | Schalttest bestanden; erst dann sind Profile außer „Aus“ wählbar |
| `host`, `id`, `model` | der zugeordnete Plug |
| `online` | Plug antwortet |
| `wrong_device` | unter der Adresse antwortet ein anderes Gerät (feste IP prüfen) |
| `auth` | am Shelly ist ein Passwort gesetzt; muss dort entfernt werden |
| `on` / `wanted_on` | Plug ist an / soll an sein |
| `power` | W am Plug, `null` = nicht erreichbar |
| `power_max` | höchste bisher gemessene Leistung in W |
| `bms`, `soc` | BMS-Werte gültig, Ladestand in % (`null` ohne BMS) |
| `profile` | Tabelle 2.2 |
| `min`, `max` | Grenzen des Profils „Eigenes“ |
| `full_auto` | alle 21 Tage voll laden (nicht im Profil Winter) |
| `full_now` | „Jetzt voll laden“ ist aktiv |
| `departure` | geplante Abfahrt als Unixzeit (UTC), 0 = keine |
| `departure_target` | gewünschter Ladestand zur Abfahrt, 50 bis 100 % |
| `charge_expected` | Pause: voraussichtlicher nächster Ladebeginn als Unixzeit, **0 = unbekannt** |
| `searching`, `testing`, `test_done` | laufende Suche bzw. Schalttest |
| `found` | Treffer der letzten Suche. `switchable`: kann als Ladegerät dienen. `shore`: ist gerade als Landstromzähler eingetragen |

### 2.2 Zahlenwerte

`profile`: 0 Aus (Ladegerät immer an), 1 Standzeit 40–70 %, 2 Reisebereit 70–100 %, 3 Winter 40–60 %, 4 Eigenes (`min`–`max`).

`reason` (warum der Plug gerade an oder aus ist):

| Nr. | Text | Ladegerät |
|---|---|---|
| 0 | Automatik aus | an |
| 1 | Keine Werte vom BMS, zur Sicherheit wird geladen | an |
| 2 | Notladung: Batterie fast leer | an |
| 3 | Lädt voll auf Wunsch | an |
| 4 | Regelmäßige Vollladung | an |
| 5 | Lädt bis zum oberen Ziel | an |
| 6 | Ladestand im Fenster | je nach Richtung |
| 7 | Ziel erreicht | aus |
| 8 | Solar liefert, Netzladen wartet | aus |
| 9 | Batterie zu kalt zum Laden | aus |
| 10 | Bereit zur Abfahrt | je nach Ladestand |

`finding` (was das Ladegerät wirklich tut): 0 unbekannt, 1 aus, 2 Ladegerät arbeitet, 3 Verbrauch frisst den Ladestrom auf, 4 Batterie voll / fertig, 5 Ladegerät lädt nicht. Bei 5 deutlich warnen.

Unbekannte Nummern neutral anzeigen, nicht abstürzen.

### 2.3 `PUT /api/charge`

Alle Felder optional. Antwort 200 = neuer Stand wie 2.1.

| Feld | Werte |
|---|---|
| `profile` | 0 bis 4 |
| `min`, `max` | 10 bis 90 bzw. bis 100, mindestens 10 Abstand; wird begrenzt |
| `full_auto`, `full_now` | `true` / `false` |
| `departure` | Unixzeit in der Zukunft, höchstens 366 Tage; 0 löscht |
| `departure_target` | 50 bis 100; wird begrenzt |

Fehler: 400 `bad json`, 409 `clock not set` (Display hat keine Uhrzeit; zuerst `PUT /api/time`), 422 `departure out of range`, 422 `run the switch test first`.

Bei mehreren Feldern wird der Reihe nach übernommen; nach einem Fehler neu laden.

### 2.4 `POST /api/charge/action`

| Rumpf | Wirkung |
|---|---|
| `{"action":"search"}` | Shellys suchen; dann `GET` wiederholen, bis `searching` false |
| `{"action":"assign","host":"192.168.4.2"}` | als Ladegerät zuordnen. War er Landstromzähler, nur mit `"from_shore":true` nach Rückfrage |
| `{"action":"shore","host":"192.168.4.3"}` | als Landstromzähler eintragen; leerer `host` entfernt ihn |
| `{"action":"test"}` | Plug 8 s aus, dann wieder an; warten, bis `test_done` true |
| `{"action":"confirm"}` | Nutzer hat gesehen, dass das Ladegerät reagiert hat |
| `{"action":"remove"}` | Zuordnung löschen, Plug wird vorher eingeschaltet |

Antwort 200 = neuer Stand, 422 `not possible`.

Vor `confirm` muss die App fragen, ob das Ladegerät wirklich aus- und wieder angegangen ist. Nie automatisch bestätigen.

### 2.5 Anzeige wie am Display

- Karte Energie: „Laden: Reisebereit / pausiert / bis ca. morgen 09:00“.
- Zustand: `online` false → „Plug nicht erreichbar“, sonst `on` → „lädt“, sonst „pausiert“.
- `charge_expected` auf Viertelstunden runden; „heute“, „morgen“, sonst „23.01. 03:45“. Es ist eine Schätzung.
- `charge_expected` 0 in einer Pause: „bis unter X %“ mit der unteren Grenze des Profils (nicht bei `reason` 9).
- `configured` false: Einrichtungshinweis statt der Werte. Beide Shellys brauchen eine feste IP im WLAN des Displays.

## 3. Klima-Automatik (Dometic FreshJet per Infrarot)

Das Display ist der Thermostat. Die Anlage meldet nichts zurück; die App darf nie behaupten, die Anlage laufe, sondern nur, was zuletzt gesendet wurde. Anlernen der IR-Befehle geht nur am Display.

### 3.1 `GET /api/climate`

```json
{"used": true, "sending": true, "learned": 15, "on": true, "state": 5, "last_command": 2,
 "inside": 26.4, "outside": 31.0, "night": false, "target": 23, "heating": false,
 "night_from": 22, "night_to": 7, "night_level": 2, "day_level": 3, "recommended": 0}
```

| Feld | Bedeutung |
|---|---|
| `used` | Klimasteuerung am Display eingeschaltet; bei `false` in der App ausblenden |
| `sending` | IR-Anschluss steht auf „Senden“ |
| `learned` | Bit je Befehl: Bit 0 Aus, 1 Kühlen 1, 2 Kühlen 2, 3 Kühlen 3, 4 Heizen, 5 Kühlen 4, 6 Lüften |
| `on` | Automatik ist an (nach einem Neustart des Displays immer aus) |
| `state` | 0 aus, 1 Anschluss nicht auf „Senden“, 2 nicht angelernt (mindestens Aus und eine Kühlstufe), 3 kein Landstrom, 4 keine Temperatur, 5 läuft, 6 Landstrom zu knapp |
| `last_command` | -1 nichts, 0 Aus, 1 Kühlen 1, 2 Kühlen 2, 3 Kühlen 3, 4 Heizen, 5 Kühlen 4, 6 Lüften |
| `inside`, `outside` | °C oder `null`; `inside` ist der Mittelwert der vorhandenen Fühler |
| `night` | Nachtzeit aktiv |
| `target` | Wunschtemperatur 19 bis 28 |
| `heating` | Anlage hat eine Heizung |
| `night_from`, `night_to` | Stunden 0 bis 23 |
| `night_level`, `day_level` | höchste Lüfterstufe 1 bis 4 |
| `recommended` | bei großer Hitze empfohlene Wunschtemperatur, 0 = kein Hinweis |

### 3.2 `PUT /api/climate`

Felder: `on`, `target`, `heating`, `night_from`, `night_to`, `night_level`, `day_level`, alle optional. Antwort 200 = neuer Stand.

Fehler: 400 `bad json`, 422 `value out of range` (dann wird nichts übernommen), 409 `climate control not in use`.

`on: true` wird auch angenommen, wenn noch etwas fehlt; `state` sagt dann, was. `on: false` schickt der Anlage „Aus“. Der IR-Befehl geht erst einige Sekunden später raus.

Vor dem Einschalten aus der Ferne in der App nachfragen.

## 4. Warnungen (ab 2.7.0)

Zwei neue Einträge in `/api/warnings`, mit `seq`, Quittieren und Notify wie alle anderen:

| ID | Stufe | Auslöser |
|---|---|---|
| `ladegeraet_laedt_nicht` | 2 `warning` | `finding` 5 seit 1 Minute (die Ladesteuerung stellt das selbst erst nach 5 Minuten fest) |
| `ladeplug_offline` | 1 `hint` | Plug eingerichtet und getestet, Profil nicht „Aus“, 5 Minuten nicht erreichbar |

`ladeplug_offline` kommt nicht, wenn der Landstrom-Shelly selbst nicht erreichbar ist oder „Autarkes Stehen“ an ist. Ist kein Landstrom-Shelly eingetragen, kann das Display fehlenden Landstrom nur am Schalter erkennen.

### „Autarkes Stehen“

`GET`/`PUT /api/config/warnings` hat das neue Feld `off_grid` (Bool, Vorgabe `false`). Ist es an, entfallen die Meldungen `modul_landstrom` und `ladeplug_offline`; alle anderen bleiben. In der App als Schalter „Autarkes Stehen“ bei den Warn-Einstellungen anbieten, mit dem Hinweis „Keine Meldung, wenn ein Shelly fehlt“. Fehlt das Feld (ältere Firmware), den Schalter ausblenden.

## 5. Testfälle

| Nr. | Test | Erwartung |
|---|---|---|
| 1 | Alte Firmware (`api_level` < 3) | nichts Neues sichtbar |
| 2 | Profil in der App wechseln | Display zeigt dasselbe, und umgekehrt |
| 3 | Abfahrt in der App setzen und löschen | erscheint im Dialog „Ladesteuerung“ am Display |
| 4 | Abfahrt in der Vergangenheit | 422, Meldung in der App |
| 5 | Plug stromlos | „Plug nicht erreichbar“, keine alte Leistung |
| 6 | Wunschtemperatur 18 senden | 422, Wert bleibt |
| 7 | Klima nicht eingerichtet | Bereich ausgeblendet |
| 8 | Verbindung weg | „Keine Verbindung“, nichts als aktuell anzeigen |

Beim Testen am echten Wohnwagen `test`, `remove`, `assign` und `on: true` nur nach Absprache mit dem Nutzer auslösen: Sie schalten echte Geräte.
