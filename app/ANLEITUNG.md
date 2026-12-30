# Caravan Cockpit – Anleitung für die Handy-App

Stand: Version 1.6.0, Android ab 10 und iPhone ab iOS 17. Die App spricht Deutsch, Englisch und Niederländisch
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

## Waage

<img src="anleitung/waage.png" alt="Wasserwaage mit Neigung quer und längs" width="240">

Die App sagt, welche Seite du unterlegen und ob du das Stützrad anheben oder absenken musst.
**Nullpunkt setzen** speichert die aktuelle Lage als waagerecht. Nur drücken, wenn der Wagen gerade steht.

## Energie

<img src="anleitung/energie.png" alt="Urlaubskosten und Batterie" width="240">

- **Urlaub:** Kosten, Strom, Wasser und Gas. *Urlaub starten* setzt die Urlaubswerte auf null.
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
| System | Versionen, Modulstatus, Uhr, Protokoll, Sicherung als Datei |

Sprache und Fühlername starten das Display neu. Das Passwort der Weboberfläche setzt du nur am Display.

**Temperaturfühler am Display:** Er erscheint erst, wenn er unter *Sensoren → Quelle für Innen 1* auf
„Mittelwert beider“ oder „Nur Display-Fühler“ steht.

## Firmware aktualisieren

Dafür braucht es das WLAN des Displays.

1. Zu Hause mit Internet unter *Setup* nach Updates suchen und die `.scu`-Datei aufs Handy laden.
2. Am Display unter *Setup → System* das Funkupdate freigeben.
3. In der App *Setup → Funkupdate → System*, Datei wählen und *Firmware aktualisieren*.

## Wenn etwas nicht geht

- **Keine Verbindung:** Ist das Display an? Bluetooth am Handy eingeschaltet? Höchstens zwei Handys sind
  gleichzeitig verbunden.
- **Neu koppeln:** *Setup → Bluetooth-Kopplung entfernen* und wieder koppeln.
- **Werte veraltet:** unter *Setup → System* den Modulstatus ansehen.
