# Caravan Cockpit – Handy-App

## 1.8.0 (Android und iPhone)

### Neu
- **Ladesteuerung:** Profile, eigene Grenzen, Vollladung, Abfahrt planen und die Shellys einrichten.
- **Klima-Automatik:** einschalten, Wunschtemperatur, Nachtruhe, Lüfterstufen und Heizung.
- **Warnungen fürs Laden:** „Ladegerät lädt nicht“ und „Plug nicht erreichbar“, mit Mitteilung aufs Handy.
- **Autarkes Stehen:** Schalter bei den Warn-Einstellungen. Dann gibt es keine Meldung, wenn ein Shelly fehlt.

### Geändert
- **Urlaub starten:** Wie am Display fragt die App, ob der Strompreis stimmt, und lässt ihn ändern.
- **Setup → Batterie und Strom:** Gefundene Shellys lassen sich als Ladegerät oder Landstromzähler zuordnen.
  Das ersetzt die alte Suche mit Adressfeld.
- **Übersicht:** Klima steht unter den Kacheln, Laden und Abfahrts-Check ganz unten.

### Behoben
- Android: Die Zurück-Taste führt von Warnungen, Checkliste und den neuen Seiten zur Übersicht,
  statt die App zu schließen.

### Gut zu wissen
- Ladesteuerung, Klima, die neuen Warnungen und die neue Shelly-Auswahl brauchen Cockpit 2.7.0. Das gibt es
  zurzeit als Vorabversion: Unter Setup die Vorabversionen einblenden. Mit älterer Firmware bleibt alles wie bisher.

### Erprobt
- Ladesteuerung, die neuen Warnungen und die Shelly-Zuordnung sind am echten Display getestet.

### Noch nicht erprobt
- Die Klima-Automatik lief bisher nur im Demo-Modus, weil am Testwagen noch Sensoren fehlen.

## 1.7.1 (Android und iPhone)

### Neu
- **Warnungen** stehen ganz oben in der Übersicht, mit Quittieren und Mitteilung aufs Handy.
- **Warnungen auch im Hintergrund** über Bluetooth, einschaltbar unter Setup.
- **Abfahrts-Checkliste** mit eigenen Punkten.
- **CO2** mit Warnstufen, Einstellungen, Kalibrieren und Verlauf.
- **Landstrom:** Strom am Anschluss und freie Leistung.
- **Wettertendenz farbig:** besser grün, schlechter dunkelorange, schnell schlechter dunkelrot.
- **Verlauf mit Zeitskala:** Uhrzeiten bei 24 Stunden, Wochentage bei 7 Tagen.
- **Firmware auswählen:** Unter Setup lassen sich Vorabversionen einblenden. Dann stehen Stabil und
  Vorabversion zur Wahl.
- **„Was ist neu“:** die Release Notes der Firmware lesen, bevor du sie lädst.

### Gut zu wissen
- Warnungen, Checkliste und CO2 brauchen Cockpit 2.3.2 oder neuer. Das gibt es zurzeit nur als Vorabversion.
  Mit älterer Firmware bleiben diese Bereiche ausgeblendet.
- Sofort gemeldet werden Warnungen ab Cockpit 2.3.3.
- Auf dem iPhone kann iOS die Überwachung im Hintergrund anhalten. Nach dem Wegwischen der App kommt nichts mehr.

### Noch nicht vollständig erprobt
- Warnungen, Checkliste, CO2 und die Überwachung im Hintergrund liefen bisher nur im Demo-Modus.
- Das Laden einer Vorabversion und der Weg zurück auf Stabil sind noch nicht am Gerät durchgespielt.

## 1.6.0 (Android und iPhone)

### Neu
- App auf Deutsch, Englisch und Niederländisch, je nach Sprache des Handys.
- **Alle Einstellungen des Displays in der App**, unter Setup nach Themen. Die Weboberfläche braucht es nur
  noch für das Funkupdate.
- Demo-Modus mit erfundenen Werten, um die App ohne Display anzusehen (Setup oder „Demo ansehen“).
- Eigene Kachel für den Temperaturfühler am Display.
- Verlauf als CSV und Sicherung der Einstellungen speichern.
- Über Bluetooth stellt die App die Uhr des Displays.

### Behoben
- Der zweite Temperaturfühler heißt wie am Display („Innen 2“ oder „Vorzelt“).
- Der Victron-Regler wird nicht mehr als „Offline“ gezeigt, wenn er nur nicht lädt. Ob er erreichbar ist,
  kommt jetzt aus dem Modulstatus; die Ladephase heißt dann „Aus“.
- Ladephase mit allen Stufen und Farben wie am Display, dazu Ladestrom und Spannung am Regler.
- Ohne VE.Direct-Kabel steht bei der PV-Spannung „nur mit VE.Direct-Kabel“.

### Noch nicht erprobt
- Die neuen Einstellungen liefen nur gegen ein nachgestelltes Display, nicht am echten Gerät und nicht über
  Bluetooth.

## 1.5.0 (Android und iPhone)

### Neu
- **Verbindung über Bluetooth** (Display ab Cockpit 2.2.0), ohne das WLAN zu wechseln. Einmal unter Setup
  mit dem sechsstelligen Code vom Display koppeln. Das WLAN bleibt als Notlösung.
- **„Was ist neu“** beim ersten Start jeder Version; das Fenster schließt nur über „Verstanden“.
- **iPhone: Prüfung auf neue Firmware** für Display und Sensor, mit Herunterladen und Sichern in „Dateien“.
- Einstellungen und Funkupdate brauchen weiterhin das WLAN.

### Noch nicht erprobt
- Bluetooth mit einem echten Display (Koppeln, Werte, Wiederverbinden), auf beiden Systemen.

## 1.4.0 (Android und iPhone)

### Neu
- **Eigene Ansichten statt Weboberfläche:** Übersicht, Wasserwaage, Energie mit Urlaubsbilanz, Verlauf und
  Setup. Die Übersicht gibt es als Kacheln, als Wohnwagen-Zeichnung oder beides.
- Updates: Die Sammeldatei `CaravanUpdate-….scu` wird ab Cockpit 2.1.0 erkannt.
- Einstellungen und Funkupdate öffnen wie bisher die Weboberfläche.

### Noch nicht erprobt
- Die neuen Ansichten liefen bisher nur im Emulator gegen ein nachgestelltes Display
  (Android-Emulator und iPhone-Simulator).

## 1.3.2 (Android)

### Neu
- App-Symbol mit dem Wohnwagen aus dem Smart-Caravan-Logo.

## 1.3.1 (Android)

### Behoben
- Die Beschriftungen der unteren Leiste stehen jetzt mittig unter den Symbolen.
- Beim ersten Start gibt es einen deutlichen Knopf „WLAN wählen“.

## 1.3.0 (Android)

**Installieren:** `CaravanCockpit-1.3.0.apk` aufs Handy laden, antippen und die Installation aus dieser
Quelle zulassen. Wer schon eine selbst gebaute Fassung mit anderem Schlüssel hat, deinstalliert sie vorher.

### Neu
- **Neues Design** passend zur Weboberfläche, hell und dunkel: Werkzeugleiste unten, Karten statt alter
  Dialoge, neuer Verbindungsbildschirm und neues App-Symbol.
- **Die App meldet auch ihre eigenen Updates** und bietet die neue APK direkt zur Installation an. Über den
  Knopf „Updates“ siehst du, ob sie aktuell ist.
- **Update-Meldungen.** Die App prüft täglich, ob es neuere Firmware für Display oder Sensor gibt, und meldet
  das mit einer Benachrichtigung. Antippen lädt die `.scu`-Datei unter „Downloads“. Auch von Hand über den
  Knopf „Updates“.

### Noch nicht erprobt
- Update-Meldungen, Download und Installation aus der App heraus.

## 1.1.0 (Android)

Erste Fassung der App. Sie zeigt die Weboberfläche des Displays, ohne dass du den Browser öffnen musst.

### Neu
- **WLAN aus der Liste wählen.** Du tippst das Netz des Displays an und gibst das Passwort ein. Die App merkt
  sich beides und verbindet sich beim Öffnen von selbst. Über den Knopf „WLAN“ änderst du das Netz später.
- **Einstellungen und Funkupdate** laufen in der App: Anmeldung, Rückfragen und Auswahl der `.scu`-Datei.
- **Der Bildschirm bleibt an,** solange die App offen ist, damit ein Update nicht unterbrochen wird.

### Gut zu wissen
- Android ab Version 10. Für die Netzliste fragt Android nach dem Standort; die App liest ihn nicht aus.
- Die `.scu`-Datei muss vorher auf dem Handy liegen, im Caravan-WLAN gibt es kein Internet.

### Noch nicht erprobt
- Die iPhone-Fassung: nur Quelltext, noch nie gebaut.
