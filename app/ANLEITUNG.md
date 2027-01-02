# Caravan Cockpit – Anleitung für die Handy-App

Stand: Version 1.7.1, Android ab 10 und iPhone ab iOS 17. Die App spricht Deutsch, Englisch und Niederländisch
und folgt der Sprache des Handys; andere Sprachen erhalten Englisch.
Alle Bilder stammen aus dem Demo-Modus, die Werte darin sind erfunden.

## Installieren

- **Android:** die APK aus den [Releases](https://github.com/R3ape/smart-caravan/releases) unter „Handy-App“
  aufs Handy laden, antippen und „Installation aus dieser Quelle zulassen“.
- **iPhone:** mit Xcode aufspielen, siehe [README](README.md#iphone-ab-ios-17). Mit kostenlosem Apple-Konto
  läuft die App 7 Tage.

## Verbinden

<img src="anleitung/start-android.png" alt="Startbildschirm unter Android" width="240">

**Mit Bluetooth (empfohlen, Display ab Cockpit 2.2.0)**

1. Am Display *Einstellungen → WLAN und Handy → Koppeln* antippen. Es zeigt einen sechsstelligen Code.
2. In der App *Mit Bluetooth koppeln* wählen und den Code innerhalb von 2 Minuten eingeben.

Danach verbindet sich die App beim Öffnen von selbst. Ein Passwort ist nicht nötig.

**Ohne Bluetooth, über das WLAN des Displays**

- **Android:** *WLAN wählen*, das Netz des Displays antippen und das Passwort eingeben. Für die Liste der
  Netze fragt Android nach dem Standort; die App liest keinen.
- **iPhone:** *WLAN einrichten*, Name und Passwort eintippen. Ohne bezahltes Apple-Konto zusätzlich unter
  *Einstellungen → WLAN* mit dem Netz verbinden.

**Nur ansehen:** *Demo ansehen* zeigt die App mit erfundenen Werten, ganz ohne Display.

## Übersicht

<img src="anleitung/uebersicht.png" alt="Übersicht mit Wohnwagen und Kacheln" width="240">

Lage, Wasser, Gas, Batterie, Solar und Temperaturen auf einen Blick. Unter *Setup* wählst du **Kacheln**,
**Wohnwagen** oder beides. Module, die am Display ausgeschaltet sind, erscheinen nicht. Fehlt ein Wert,
steht „–“ (bei Solar „--“).

## Warnungen, Checkliste und CO2

Dafür braucht das Display die neue Firmware; mit älterer blendet die App diese Bereiche aus.

- **Warnungen** stehen ganz oben in der Übersicht (Frost, Landstrom, CO2, Feuchte, Gas, Sensoren). *Quittieren*
  bestätigt eine Meldung; sie bleibt in der Liste, bis die Ursache weg ist. Ist die Verbindung weg, zeigt die
  App, von wann der Stand ist.
- **Abfahrts-Check:** antippen, abhaken. *Liste bearbeiten* blendet Punkte aus oder fügt eigene hinzu.
  Solange Landstrom anliegt, lässt sich dieser Punkt nicht abhaken.
- **CO2** erscheint, wenn die Sensor-Box einen Sensor meldet. Messung und Kalibrieren stehen unter
  *Setup → Sensoren*. CO2 ist nicht CO und ersetzt keinen CO-Melder.
- **Landstrom:** *Energie* zeigt den Strom am Anschluss und die freie Leistung. Die Absicherung des
  Stellplatzes und die Frostgrenzen stellst du unter *Setup → Warnungen* ein.

### Meldungen aufs Handy

Jede neue Warnung kommt einmal als Mitteilung, solange die App offen ist. Für den Hintergrund schaltest du
unter *Setup* **Warnungen im Hintergrund** ein. Das geht nur mit Bluetooth-Kopplung und in Reichweite.

Ab Display-Firmware **2.3.3** meldet das Display neue Warnungen selbst; die App muss dann nicht dauernd
fragen, was Akku spart. Mit älterer Firmware fragt sie regelmäßig nach.

- **Android:** zeigt dauerhaft ein Symbol und braucht etwas Akku.
- **iPhone:** iOS kann die App trotzdem anhalten. Nach dem Wegwischen der App kommt nichts mehr.

Verlasse dich bei Frost und Sicherung nicht allein auf das Handy.

## Laden und Klima

Ab Cockpit 2.7.0 stehen in der Übersicht zwei Karten: **Klima** unter den Kacheln, **Laden** ganz unten
vor dem Abfahrts-Check. Beide brauchen die Anmeldung
(gekoppeltes Handy oder Einstellungs-Passwort).

### Ladesteuerung
Das Display schaltet einen eigenen Shelly-Plug am Ladegerät nach dem Ladestand. Die App stellt nur ein.

**Einrichten:**
1. Beide Shellys (Ladegerät und Landstrom) ins WLAN des Displays bringen und ihnen dort eine feste IP-Adresse geben.
2. Auf der Seite **Ladesteuerung** die Shellys suchen und den Plug am Ladegerät zuordnen.
3. **Schalttest** starten und nur bestätigen, wenn das Ladegerät wirklich aus- und wieder angegangen ist.
4. Ein Profil wählen.

Außerdem dort: eigene Grenzen, Vollladung, Abfahrt mit gewünschtem Ladestand und der Landstromzähler.
Dieselbe Shelly-Auswahl steht auch unter **Setup → Batterie und Strom**.
Die angezeigte Uhrzeit für den nächsten Ladebeginn ist eine Schätzung.

### Klima
Die Karte erscheint nur, wenn die Klimasteuerung am Display eingeschaltet ist. Einstellen lassen sich Automatik,
Wunschtemperatur, Nachtzeit, Lüfterstufen und Heizung. Die Infrarot-Befehle werden am Display angelernt.

Die Anlage meldet nichts zurück: Die App zeigt nur, was zuletzt gesendet wurde. Beim Einschalten fragt sie nach,
weil die Anlage dann auch ohne jemanden im Wagen starten kann.

Lädt das Ladegerät nicht oder ist der Plug nicht erreichbar, steht das bei den Warnungen und kommt als
Mitteilung aufs Handy. Wer ohne Landstrom steht, schaltet unter **Setup → Warnungen** *Autarkes Stehen* ein:
Dann gibt es keine Meldung, wenn ein Shelly fehlt.

## Waage

<img src="anleitung/waage.png" alt="Wasserwaage mit Neigung quer und längs" width="240">

Die App sagt, welche Seite du unterlegen und ob du das Stützrad anheben oder absenken musst.
**Nullpunkt setzen** speichert die aktuelle Lage als waagerecht. Nur drücken, wenn der Wagen gerade steht.

## Energie

<img src="anleitung/energie.png" alt="Urlaubskosten und Batterie" width="240">

- **Urlaub:** Kosten, Strom, Wasser und Gas. *Urlaub starten* setzt die Urlaubswerte auf null.
  Vorher fragt die App, ob der Strompreis stimmt; über *Preis ändern* gibst du den richtigen ein.
- **Batterie:** Ladestand, Spannung, Strom, Temperatur.
- **Solar:** Leistung, Ladephase, Ladestrom. Die PV-Spannung liefert der Victron nur mit VE.Direct-Kabel.

## Verlauf

<img src="anleitung/verlauf.png" alt="Luftdruckverlauf" width="240">

Luftdruck, Temperatur, Batterie, Solar und Wasser für 24 Stunden oder 7 Tage. **Als CSV sichern** speichert
den Zeitraum als Datei für Excel.

## Setup und Einstellungen

<img src="anleitung/setup.png" alt="Setup" width="240"> <img src="anleitung/sensoren-android.png" alt="Einstellungen der Sensoren" width="240">

| Thema | Inhalt |
| --- | --- |
| Anzeige | Helligkeit, nachts abdunkeln, Sprache des Displays, Name des zweiten Fühlers |
| Sensoren | Fühler am Display, Module ein und aus, Höhe über dem Meer |
| Gas | Waage, Mopeka oder Senso4s |
| Wasser und Waage | Tank einmessen, Fahrzeugmaße |
| Batterie und Strom | Kapazität, Strompreis, Landstrom-Messgerät (Shelly) |
| Verbindungen | Sensor-Box, Zubehör, WLAN |
| Warnungen | Frostgrenzen, Tank innen oder außen, Absicherung am Stellplatz |
| System | Versionen, Modulstatus, Uhr, Protokoll, Sicherung als Datei |

Sprache und Fühlername starten das Display neu. Das Passwort der Weboberfläche setzt du nur am Display.

**Temperaturfühler am Display:** Er erscheint erst, wenn er unter *Sensoren → Quelle für Innen 1* auf
„Mittelwert beider“ oder „Nur Display-Fühler“ steht.

## Firmware aktualisieren

Dafür braucht es das WLAN des Displays.

1. Zu Hause mit Internet unter *Setup* nach Updates suchen und die `.scu`-Datei aufs Handy laden.
2. Am Display unter *Setup → System* das Funkupdate freigeben.
3. In der App *Setup → Funkupdate → System*, Datei wählen und *Firmware aktualisieren*.

**Stabil oder Vorabversion:** Unter *Setup* den Schalter *Vorabversionen der Firmware* einschalten. Beim Suchen
stehen dann die neueste stabile und die neueste Vorabversion von Display und Sensor zur Wahl. Mit *Was ist neu*
liest du vorher die Release Notes (so, wie sie auf GitHub stehen, also auf Deutsch). Vorabversionen sind zum
Testen und können Fehler enthalten. Über *Stabil* kommst du wieder zurück. Die App selbst gibt es nur als
fertiges Release; Benachrichtigungen kommen nur für stabile Versionen.

## Wenn etwas nicht geht

- **Keine Verbindung:** Ist das Display an? Bluetooth am Handy eingeschaltet? Höchstens zwei Handys sind
  gleichzeitig verbunden.
- **Neu koppeln:** *Setup → Bluetooth-Kopplung entfernen* und wieder koppeln.
- **Warnungen kommen im Hintergrund erst spät nach einem Display-Update:** Bluetooth am Handy aus- und
  einschalten, notfalls das Display in den Bluetooth-Einstellungen entfernen und neu koppeln.
- **Werte veraltet:** unter *Setup → System* den Modulstatus ansehen.
