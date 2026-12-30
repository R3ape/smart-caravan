# Smart Caravan Cockpit – Display-Firmware 1.50.0

**Deutsch** · [English](README.en.md)

Bedien- und Anzeigefirmware für das **Waveshare ESP32-S3-Touch-LCD-7B**, quer oder hochkant. Der Sensor muss zur
Fassung **1.17.x** passen: das BLE-Protokoll ist **10**, bei einer Änderung also **beide** Geräte aufspielen. Das
Zusammenspiel der Geräte beschreibt das [Handbuch](../docs/HANDBUCH.md), Hardware, Pins und Schnittstellen die
[Gerätedokumentation](docs/GERAET.md).

## Funktionen

- **Gas-Quelle wählbar (1.42.0):** *Aus*, *Waage* (HX711) oder *Mopeka Pro* (Funk). Gewählt wird
  unter Einstellungen → Zubehör und Zuordnung → Gas; die Wahl bleibt gespeichert. Bei *Aus* verschwindet die
  Gas-Kachel. Die Kachel zeigt Prozent und Kilogramm; die Unterzeile nennt „Gas – Waage“ oder
  „Gas – Mopeka“ und wird bei niedrigem Füllstand rot, bei schwacher Sensorbatterie gelb.
  Antippen öffnet die Messwerte (Füllhöhe, Temperatur, Batterie, Qualität, Empfang, Alter).
  Die Mopeka-Einstellungen bieten die Auswahlliste der Sensoren in Reichweite, Flaschentypen
  5 und 11 kg, Füllgewicht, Höhe leer/voll samt „Jetzt als LEER/VOLL“ und die Warnschwellen
  (Füllstand, Sensorbatterie). **Je Flaschengröße merkt sich das Display die Höhen leer/voll** (5 und 11 kg): Wer die Flasche
  wechselt und „5 kg“ oder „11 kg“ antippt, bekommt die zuletzt gespeicherten Werte dieser Flasche zurück. Solange noch nichts
  eingelernt ist, stehen grobe, gerechnete Startwerte da (11 kg voll an einer Flasche gemessen, 5 kg nur gerechnet; siehe
  `GasProfil.h`) – mit „Jetzt als VOLL/LEER“ nachstellen. Die Weboberfläche und `/api/telemetry` (`gas.source`, `gas.mopeka`, dort
  auch `profiles`)
  führen dieselben Werte; neu sind `PUT /api/gas/source`, `PUT /api/gas/mopeka` und
  `POST /api/gas/mark`. Technische Einzelheiten stehen im [Sensor-README](../sensor-esp/README.md).
- **Weboberfläche im neuen Look (1.55.0):** Die drei Seiten (Konfiguration, Wasserwaage, Anmeldung) tragen eine gemeinsame Designschicht: helle und dunkle Farben über `prefers-color-scheme` (folgt dem Handy), Kopfleiste mit leichtem Blur, runde Schalter statt Kontrollkästchen, Eingabefelder und Knöpfe mindestens 48 Pixel hoch, Druckfeedback mit `transform: scale(.97)`, `prefers-reduced-motion` wird beachtet. Keine externen Dateien, nur Systemschriften. Der Blur sitzt nur auf der Kopfleiste, nicht auf den Karten.
- **Oberfläche im neuen Look (1.54.0):** Alle Farben stehen als benannte Werte in einem Block am Anfang von `KnausUi.cpp` (neutrale Grautöne, klare Akzentfarben (Grün, Blau, Orange, Rot)). Karten und Fenster haben Radius 22, Knöpfe 12, dazu feine 1-Pixel-Ränder. Alle Knöpfe sind mindestens 48 Pixel hoch; Karten, Knöpfe und Navigation geben über `pressFeedback()` in 150 ms sichtbar nach (nur Farbwechsel, kein Blur und keine Skalierung, damit das RGB-Display nicht belastet wird). Statische Flächen sind deckend vorgemischt, Transparenz gibt es nur für die Abdunklung hinter Fenstern.
- **Assistent mit Temperaturfühler-Schritt, Strompreis in den Einstellungen (1.54.0):** Der Assistent hat 12 Schritte; Schritt 10 öffnet die Fühlerzuordnung und zeigt live, wie viele Fühler gefunden und ob „Außen“ und „Innen 2“/„Vorzelt“ zugeordnet sind. Unter Einstellungen → Energie ändert „Strompreis ändern“ den Preis (0,01 bis 10,00 EUR/kWh) mit Zahlenfeld.
- **Lesegerät für Mopeka und Senso4s wählbar (1.53.0):** Im Dialog „Gassensor zuordnen“ (und in der Weboberfläche unter Gas →
  „Gelesen von“) bestimmt man, ob die **Sensorbox** (Vorgabe) oder das **Display** die Funk-Gassensoren mithört – je nachdem, wo
  der Empfang besser ist. Beide sendeten schon immer im Rundruf; das Display lauscht in kurzen Fenstern (2 s alle 6 s) und rechnet
  mit denselben Dekodierern (`MopekaDecode.h`, `Senso4sDecode.h` sind in beiden Projekten identisch, das prüft `tests/run.sh`).
  Liest das Display, hört die Sensorbox nicht mehr nach den Gassensoren. Leer-/Voll-Höhen, Flaschengröße und der gewählte Sensor
  werden am Display mitgeführt, sodass ein Umschalten ohne Neueinlernen geht. Die Senso4s-Konfiguration (Lesen/Schreiben,
  Nullabgleich) braucht eine Verbindung und geht nur mit der Sensorbox als Leser. Neu: Befehl `0x13` (`BLE_CMD_GAS_READER`),
  `PUT /api/gas/reader`, Feld `gas.reader` in `/api/telemetry`. **Am Gerät noch nicht erprobt.**
- **Vierte Gas-Quelle *Senso4s* (1.51.0):** Funk-Gasflaschenwaage, deren Füllstand, Batterie und Zustand der
  Sensor-ESP passiv aus dem Rundruf liest. Gewählt wird sie wie die anderen Quellen; die Auswahlliste,
  Leergewicht, Gasmenge, Nutzung, „Vom Sensor lesen“, „Auf Sensor schreiben“, „Nullabgleich“ und die Warnschwellen
  stehen im Dialog „Gas: Senso4s“ (der Nullabgleich braucht zwei Berührungen innerhalb von 8 Sekunden). Die Karte
  warnt bei niedrigem Füllstand, schwacher oder leerer Sensorbatterie und den Warnungen der PLUS-Ausführung. Neu in der
  Weboberfläche: die Quelle *Senso4s (Funk)* mit denselben Werten und Knöpfen und `PUT /api/gas/senso4s`
  (`action` = `read`, `write` mit `empty_kg`, `capacity_kg`, `usage`, oder `zero`); `/api/telemetry` führt
  `gas.senso4s` mit Batterie, Zustand, Warnungen, Konfiguration und dem Ergebnis der letzten Verbindung.
  **Noch nicht mit einem echten Sensor erprobt.**
- **Gasflasche auf „Wasser & Gas“ (ab 1.42.1):** Die Seite zeigt neben dem Frischwassertank eine Gasflasche
  mit Füllstand (bei niedrigem Stand rot), Kilogramm, Prozent und **Restreichweite in Tagen**. Die Reichweite
  ist Restgas geteilt durch den **tatsächlichen Verbrauch**: dem Rückgang der Restmenge über ein gleitendes
  Fenster der letzten 24 Stunden (ab 1.42.4; Zeitbasis ist die Laufzeit, die Uhr wird nicht gebraucht).
  Gas wird stoßweise verbraucht, deshalb zählt das Fenster erst nach und nach: unter 6 Stunden gilt der
  gespeicherte Langzeitmittel (oder die Annahme 0,4 kg/Tag), danach wird gemischt, ab 24 Stunden gilt nur
  noch das Fenster. Die Anzeige nennt die Grundlage: „(Annahme)“, „(Langzeit)“, „(wird gelernt)“ oder
  „(letzte 24 h)“. Aus jedem vollen Tag wird der Verbrauch in den Langzeitmittel übernommen (bleibt nach
  einem Neustart erhalten, der Verlauf selbst nicht). Nachfüllen oder Flaschentausch (Stand steigt um mehr
  als 0,5 kg) beginnt das Fenster neu. Bei *Gas aus* verschwindet die Flasche. Das Gas-Popup liegt neben der
  Navigation. Logik: [`GasVerbrauch.h`](include/GasVerbrauch.h), Hosttest `test_gasverbrauch`.
- **Ausrichtung Quer / Hochkant (ab 1.43.0, vollständig ab 1.44.0):** Unter Setup → Sprache und Ausrichtung gibt es vier
  Knöpfe: Quer, Hochkant 90°, Quer 180°, Hochkant 270°. Die Wahl gilt nach dem Neustart (der Treiber legt Puffer und
  Auflösung beim Start fest, der Neustart läuft von selbst). Quer bleibt der unveränderte, bewährte Weg.
  Bei Hochkant (600 × 1024) rendert LVGL in einen eigenen Puffer, der Treiber dreht die geänderten Bereiche in
  die beiden Panel-Puffer, der Touch wird mitgedreht (`Drehung.h`, Hosttest `test_drehung`). Alle Seiten, alle Dialoge
  und der Einrichtungsassistent sind auch im Hochkantformat nutzbar. Die Seiten übernehmen die Panels der
  Querformat-Oberfläche und ordnen sie neu an; breite Dialoge (944 px) werden gruppenweise auf 568 px umgebrochen,
  der Assistent verbindet seine fest umbrochenen Textzeilen wieder zu Absätzen (`wizReflowHochkant`).
- **Empfangsbalken (1.44.0):** In den Listen der WLAN-Netze, der BLE-Geräte und der Peripherie steht statt der
  dBm-Zahl eine Anzeige mit vier Balken wie am Handy (ab −55 dBm vier, ab −67 drei, ab −78 zwei, ab −88 einer;
  bei einem Balken in Gelb). Auch im Gas-Detail zeigen vier Balken den Empfang, in den übrigen Texten (Systemstatus, Gas-Dialoge) steht statt der dBm-Zahl ein Wort (sehr gut, gut, mittel, schwach, kein Empfang). Die Weboberfläche zeigt dieselben Balken als Zeichen.
- **Abdunkeln nach Sonnenstand (ab 1.45.0):** Unter Setup → Helligkeit und Abdunkeln wählt „Automatisch abdunkeln“ zwischen
  *Feste Zeiten* (Start, Ende) und *Sonnenstand*. Der Sonnenstand wird aus Datum und Ort gerechnet
  ([`Sonnenstand.h`](include/Sonnenstand.h), vereinfachte NOAA-Formeln, ein bis zwei Minuten Abweichung), **ohne Internet**.
  Statt Koordinaten wählst du eine **Gegend** aus einer Liste (ab 1.45.1; 20 Einträge von Norddeutschland bis Südspanien,
  Vorgabe Mitteldeutschland) und einen Vorlauf von 0 bis 60 Minuten: Abgedunkelt wird ab Sonnenuntergang plus Vorlauf bis
  Sonnenaufgang minus Vorlauf. Die Zeitzone allein genügt nicht, weil sie nur die Länge grob festlegt, nicht die Breite
  und damit die Tageslänge. Die Hinweiszeile nennt die Zeiten von heute, bei Polartag oder -nacht entsprechend. Der
  Zeitversatz zu UTC kommt aus der eingestellten Zeitzone (Mitteleuropa mit Sommerzeit), die Liste enthält deshalb nur
  Gegenden darin. **Voraussetzung ist eine gültige Uhr** (NTP oder „Uhrzeit vom Handy übernehmen“); ohne sie bleibt die
  Anzeige hell und die Zeile weist darauf hin. Hosttest `test_sonnenstand`. Gespeichert in den Preferences (`dimSun`,
  `dimOrt` als Listenindex, `dimOff`), mit im Sicherungsauszug `/api/backup`.
- **Startbild im Hochkantformat (1.45.0):** Der Startbildschirm hat zwei Bilder, `bootlogo.rgb565` (quer) und
  `bootlogo_h.rgb565` (hochkant: Zeichnung oben, Schriftzug darunter, gemeinsamer Maßstab). Welches erscheint,
  entscheidet die beim Start aktive Ausrichtung. `tools/make_bootlogo.py` erzeugt beide, `tools/bootlogo_vorschau.py`
  macht daraus eine PNG zum Ansehen; aufgespielt wird mit `uploadfs`. Fehlt die passende Datei, erscheint der Schriftzug.
- **Übersichtskarte „Wasser & Gas“ (1.42.3):** Zwei gleich gebaute Hälften. Oben stehen Wasser (Liter) und Gas
  (Kilogramm) groß nebeneinander, darunter je Füllstand in Prozent und Reichweite in Tagen. Die Unterzeile der
  Gashälfte wechselt bei niedrigem Stand auf „Gas - fast leer“ (rot) und bei schwacher Sensorbatterie auf
  „Gas - Batterie“ (gelb). Antippen der Gashälfte öffnet die Messwerte.
- **Lage (Sensor ab 1.16.1):** Roll wird entkoppelt gerechnet, der Nullpunkt setzt die Senkrechte
  neu. Nach dem Update den Nullpunkt einmal neu setzen.

- Die Display-Übersicht folgt dem freigegebenen Werte-Konzept: links die feste
  Navigation, oben Datum, Uhrzeit und Systemstatus, darunter eine schmale
  Verbindungszeile und vier große Karten für Batterie, Wasser & Gas, Wohnklima
  und Energie. Die Karten zeigen echte Messwerte und öffnen ihre Detailseiten.
  Bei fehlenden Daten erscheinen Striche statt scheinbar gültiger Nullwerte.
- Die schmalen Werte-Spalten verwenden kurze Beschriftungen und eine kompakte
  Restzeit, damit Text auf dem 1024 × 600-Panel nicht über Kartenränder läuft.
- Die Wasserwaage liegt auf der eigenen Display-Seite **Ausrichten** und auf
  der Web-Startseite im Vordergrund. Längs- und Querachse, Libelle und
  Korrekturrichtung zeigen echte
  Sensordaten; bei fehlender Messung erscheinen Striche statt erfundener Werte.
  Positiver Längswert bedeutet „Deichsel zu hoch“, positiver Querwert „rechte
  Seite zu hoch“; die Korrekturtexte berücksichtigen diese Sensor-Konvention.
- Die Fahrzeug-Draufsicht beim Ausrichten zeigt die Deichsel unten. Das Theme
  verwendet neutrales Anthrazit und wenige Mint-Akzente.
- Der bisherige Vorzelt-Temperaturkanal heißt in der Oberfläche **Innen 2**.
  Die BLE-Datenstruktur bleibt dabei unverändert.
- Energie zeigt Solar, Batterie, Landstrom, Shelly-Stromstärke sofern vorhanden,
  Tagesverbrauch und einen Urlaubsverbrauch mit Start- und Stopptaste. Das
  Startdatum wird nur angezeigt, wenn die Uhr beim Start gültig war.
- Der Verlauf bietet **24 Stunden oder 7 Tage** für Temperatur (Innen 1 und 2),
  Wasser, Solar, Landstrom und Batterie. Grundlage sind CSV-Messungen auf der
  microSD-Karte und eine gültige Uhr. Frühere CSV-Dateien haben noch keine
  Batterie-SoC-Spalte; dieser Verlauf beginnt erst mit dieser Firmware.
  Die Auswertung läuft **im Hintergrund** (eigener Task, Zwischenspeicher für 24 h und 7 Tage, 90 s frisch)
  und blockiert weder Anzeige noch Weboberfläche; beim ersten Aufruf steht kurz „Verlauf wird geladen …“,
  die Weboberfläche fragt dann alle 3 s nach. Die Zeilen werden mit einem schnellen Parser statt `sscanf`
  gelesen (`include/HistoryParse.h`, getestet gegen die frühere Auswertung); Zeilen außerhalb des Fensters
  kosten fast nichts. Vorher stand das Gerät bei sieben Tagen Protokoll eine halbe bis ganze Minute.
- Die CSV-Protokollierung schreibt typsicher und prüft vollständige
  Schreibvorgänge. Der SD-Start versucht bei Bedarf 8 MHz und wiederholt
  fehlgeschlagene Einbindungen automatisch.
- Bei fehlender Sensorverbindung zeigen Wasserwaage, Tank, Batterie und Solar
  keine scheinbar gültigen Nullwerte; die Ausrichtanzeige meldet fehlende Daten.
- Bestehende Einrichtungs-, Sensor-, Netzwerk-, Sicherheits- und OTA-Funktionen
  bleiben über das Display und `/konfig` erreichbar. Die Web-Wasserwaage liegt
  unter `/` und `/waage`.
- **Sensor-OTA (Protokoll 10):** Das Image wird in Fenstern zu 12 Paketen **ohne Einzelquittung** gesendet;
  jedes Paket trägt seinen Versatz im Image. Danach liest das Display den Stand des Sensors. Fehlt etwas, nimmt
  der Sensor spätere Pakete nicht an, meldet aber seinen Stand, und das Display setzt genau dort neu an - ein
  verlorenes Paket kostet ein Fenster statt den ganzen Transfer (`include/OtaTransfer.h`, getestet mit
  simuliertem Sensor bei Paketverlust, Lesefehlern und voller Sendewarteschlange). Während der Übertragung
  fordert das Display kurzes Verbindungsintervall und große Pakete an, der Sensor hält seinen Funk frei
  (kein Scan, keine BMS-Abfragen), und das Display lässt WLAN-Wiederverbindungen ruhen. `/api/ota/status`
  zeigt `ble_sent`, `sensor_received` und `sensor_error`; das Ergebnis (Dauer, wiederholte Bytes) steht im
  seriellen Log. Ein Upload, der abgelehnt wird, nennt den **Grund** (nicht freigegeben, anderes Update läuft,
  Anmeldung, falscher Weg ins WLAN, ...) in der Antwort und im Systemlog.

- **Funkupdate im Vollbild (ab 1.47.0):** Sobald am Display „Funkupdate freigeben“ gedrückt wird, deckt eine
  Vollbildseite die Oberfläche ab: *bereit* mit Anleitung und Restzeit der Freigabe, dann *Datei wird empfangen*,
  *Update wird vorbereitet*, *Sensor wird aktualisiert* oder *Display wird aktualisiert* mit Balken, Prozent und
  Kilobyte, am Ende *abgeschlossen* (grün, verschwindet nach 8 Sekunden) oder *fehlgeschlagen* (rot, mit Grund,
  bleibt bis „Schließen“). Während des Hochladens und Schreibens bedient die Oberfläche auch die Anzeige. „Abbrechen“
  nimmt die Freigabe zurück.
- **Anmeldung per Formular (ab 1.47.0):** Der Browser-Dialog von HTTP-Basic erscheint im Captive-Portal-Fenster des
  Handys nicht. Deshalb zeigt `/konfig` ohne Anmeldung eine Passwortseite; nach `POST /api/login` gilt ein
  Sitzungs-Cookie (`HttpOnly`, `SameSite=Strict`, 30 Minuten ohne Aktivität, höchstens vier Sitzungen). Ein neues
  Passwort oder „Schutz aus“ beendet alle Sitzungen. Die Origin-Prüfung (CSRF) lässt neben der AP-Adresse die festen
  Namen der Captive-Portal-Erreichbarkeitsprüfungen zu (z. B. `captive.apple.com`), weil das Portalfenster die Seite
  darunter lädt (ab 1.47.2; vorher kam dort „fremder Origin“). HTTP-Basic bleibt für Skripte gültig; die Fehlversuchsbremse
  gilt für beide Wege.
- **WLAN-Passwort pro Gerät (ab 1.49.0):** Es gibt kein festes Standardpasswort mehr. Beim ersten Start ohne gespeichertes
  Passwort und ohne `CARAVAN_AP_PASSWORD` in `Secrets.h` erzeugt das Display zehn Zeichen aus `esp_random()` (Kleinbuchstaben
  und Ziffern ohne `0 o 1 l`, 50 Bit), legt sie im NVS (`apPass`) ab und zeigt sie im Einrichtungsassistenten (Schritt
  „WLAN“) und im Dialog „AP-Name / Passwort ändern“ an. Ein selbst gesetztes Passwort und der Wert aus `Secrets.h` gelten
  unverändert. Die Erzeugung liegt als reine Funktion in `include/ApPassword.h` (Test: `tests/host/test_appassword.cpp`).
- **Sprachen Deutsch, English, Nederlands (ab 1.47.0):** Gewählt wird im Einrichtungsassistenten (Grundeinstellungen)
  oder unter Setup → Sprache und Ausrichtung sowie in der Weboberfläche (Karte „Display“). Die Wahl gilt nach
  einem Neustart des Displays, der automatisch folgt. Der deutsche Text im Quelltext ist der Schlüssel; die
  Übersetzungen stehen in `i18n/*.py` und werden von `tools/make_i18n.py` in `src/I18nData.inc` und
  `src/WebI18nData.inc` erzeugt (die erzeugten Dateien sind eingecheckt, der Bau braucht kein Python). Fehlt eine
  Übersetzung, bleibt der deutsche Text stehen. Die Schrift der Oberfläche kennt nur Umlaute und ß, deshalb dürfen
  die Übersetzungen kein ë, é oder ï enthalten (`tests/host/test_i18n.cpp` prüft das). Die Weboberfläche lädt
  `/i18n.js` mit dem Wörterbuch der gewählten Sprache; ein Übersetzer ersetzt Texte, Platzhalter und später von
  Skripten gesetzte Meldungen im Browser.

## Bauen und flashen

In VS Code den Ordner `display-esp-next` als eigenes PlatformIO-Projekt öffnen (Environment `waveshare_7`;
`waveshare_7_knaus` ist ein Alias und baut dasselbe). Die lokale Paketumgebung `.pio-core` gehört diesem
Projekt allein.

```bash
cd display-esp-next
pio run -e waveshare_7
pio run -e waveshare_7 -t upload --upload-port /dev/cu.usbmodemXXXX
```

Der Upload-Port hängt vom Rechner ab (`ls /dev/cu.usbmodem*`) und kann sich nach dem Flashen ändern. Bei einem
USB-Flash der vier Komponenten bleiben NVS und LittleFS erhalten; trotzdem vorher Einstellungen und Kalibrierung
notieren.

Das Startbild liegt in LittleFS und wird einmalig erzeugt und aufgespielt:

```bash
python3 tools/make_bootlogo.py
pio run -e waveshare_7 -t uploadfs
```

Für Funkupdates am Display unter **Setup → Wartung** ein Update für 15 Minuten freigeben und das signierte
Paket (privater Schlüssel unter `.ota-private/`, nicht im Repository) unter `/konfig`
hochladen. Weder Display- noch Sensor-Firmware wird durch das Bauen automatisch aufgespielt.

## Prüfumfang

Die Version **2.2.4** baut für `waveshare_7` und `waveshare_7_knaus`; auch Sensor 1.20.8 baut. Alle Hosttests laufen
(`./tests/run.sh`).

**Am Gerät bestätigt:** alle Seiten, Dialoge und der Assistent in Hochkant, Gasflasche und Reichweite im Demo-Modus,
Empfangsbalken, das Startbild in Hochkant, die Einstellungszeile für das Abdunkeln nach Sonnenstand, der Verlauf ohne
Einfrieren, **Funkupdate von Display und Sensor** (Protokoll 10), die Sensorverbindung nach dem Flashen und die **Sprachen
English und Nederlands**.

**Gebaut und am Rechner getestet, am Gerät nicht ausdrücklich bestätigt:** die Kopplung ohne Passkey (Protokoll 11, Regel
in `test_pairing`: nur beim ersten Koppeln oder nach BOOT-Taste am Sensor), das erneute Koppeln nach Display-Tausch und, neu in 2.1.0, der Druck-Reiter im Verlauf, der Wasser- und Gasverbrauch im Urlaubsmodus (`test_verbrauch`) sowie das Sammelpaket für das Funkupdate (`test_otabundle`, Aufbau in `OtaBundle.h`).

**Nicht geprüft:** der Senso4s mit einem echten Sensor und die Gasreichweite über mehrere Tage am Wohnwagen.
