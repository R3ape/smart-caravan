# Caravan Cockpit – Handy-App

**[Anleitung mit Bildern](ANLEITUNG.md)**

Verbindet sich mit dem WLAN des Displays (`http://192.168.4.1/`) und zeigt die
Werte unter Android und auf dem iPhone in eigenen Ansichten.

Beim ersten Start wählst du das WLAN des Displays und gibst das Passwort ein;
danach verbindet sich die App beim Öffnen von selbst. Unter Android erscheint eine
Liste der Netze in Reichweite (dafür fragt Android nach dem Standort; die App liest
keinen). Auf dem iPhone wird der Name eingetippt, weil iOS Apps keine WLAN-Suche
erlaubt.

## Ansichten

| Reiter | Inhalt |
| --- | --- |
| Übersicht | Lage, Frischwasser, Gas, Batterie, Solar, Temperaturen |
| Waage | Neigung quer und längs, Nullpunkt setzen |
| Energie | Urlaub (Kosten, Strom, Wasser, Gas), Batterie, Solar, Landstrom |
| Verlauf | Luftdruck, Temperatur, Batterie, Solar, Wasser für 24 Stunden oder 7 Tage |
| Setup | Ansicht der Übersicht, Einstellungen des Displays, Verbindung, Updates |

Unter *Setup* wählst du für die Übersicht **Kacheln**, **Wohnwagen** oder beides.
Am Display
ausgeschaltete Module werden ausgeblendet; fehlt ein Wert, steht „–“. Wasser- und
Gasverbrauch im Urlaub sowie der Luftdruck im Verlauf brauchen Cockpit ab 2.1.0.

Hat das Display einen Temperaturfühler und ist er für „Innen 1“ eingeschaltet, zeigt die Übersicht ihn als
eigene Kachel „Display-Sensor“. Der zweite Fühler heißt wie am Display („Innen 2“ oder „Vorzelt“). Unter
*Verlauf* lässt sich der Zeitraum als CSV-Datei speichern (Semikolon, Dezimalkomma).

## Einstellungen

Unter **Setup → Einstellungen des Displays**, nach Themen: Anzeige, Sensoren, Gas, Wasser und Waage,
Batterie und Strom, Verbindungen, System (mit Sicherung der Einstellungen als Datei). Sie laufen über
Bluetooth oder WLAN. Sprache und Fühlername starten das Display neu. Nur am Display gehen das Passwort der
Weboberfläche und die Zuordnung der Temperaturfühler zu „Außen“ und „Innen 2“. Die Weboberfläche braucht es
nur noch für das Funkupdate.

Die Werte sind ohne Anmeldung sichtbar. Für Verlauf, Nullpunkt und Urlaub fragt
die App einmal nach dem Einstellungs-Passwort und merkt es sich im privaten
Speicher der App (*Setup → Abmelden* löscht es).

## Verbindung

Die App verbindet sich zuerst über **Bluetooth** (Display ab Cockpit 2.2.0), sonst über das WLAN des Displays.

- **Koppeln (einmal je Handy):** am Display Einstellungen → WLAN und Handy → Koppeln, den Code
  unter **Setup → Mit Bluetooth koppeln** eingeben. Ein Webpasswort braucht das Handy danach nicht.
- Der Schlüssel liegt im Android Keystore bzw. im Schlüsselbund des iPhones.
- Im Hintergrund trennt die App, damit der Platz am Display frei wird (zwei Handys gleichzeitig).
- **Nur über WLAN:** das Funkupdate (Weboberfläche).

Protokoll: `docs/HANDY-PROTOKOLL.md` (ab Cockpit 2.2.0).

## Warnungen und Hintergrund

Ab der Display-Firmware mit `api_level` 2: Warnliste, Abfahrts-Checkliste, CO2 und Landstrom-Last (Ablauf in
ANLEITUNG.md). Android überwacht im Hintergrund mit einem Vordergrunddienst (`WatchService.java`), das iPhone
mit dem Hintergrundmodus `bluetooth-central` (`Info.plist`); beides nur über Bluetooth. Ab Cockpit 2.3.3 wird das Merkmal „Warnmeldung“ abonniert, davor abgefragt.

## Laden und Klima
Ab `api_level` 3: `/api/charge` und `/api/climate`, abgefragt alle 5 s, solange Karten oder Seiten sichtbar sind.
Code: `Charge.java` und `Charge.swift`.

## Demo-Modus

*Demo ansehen* auf dem Startbildschirm oder der Schalter unter *Setup* zeigt alle Ansichten mit erfundenen
Werten, ohne Display, Funk oder Internet. Änderungen gelten nur bis zum Beenden; Funkupdate und Updatesuche
sind gesperrt. Die Werte stehen für beide Apps in `ios/CaravanCockpit/demo.json`.

## Sprachen

Deutsch, Englisch und Niederländisch, je nach Sprache des Handys (sonst Englisch). Alle Texte stehen in
`ios/CaravanCockpit/lang.json` für beide Apps; der deutsche Text ist der Schlüssel. **Neue Texte** im Code in
`L.t("…")` bzw. `tr("…")` setzen und dort eintragen. Fehlt ein Eintrag, erscheint der deutsche Text.

## „Was ist neu“

Beim ersten Start einer Version zeigt die App die Änderungen. **Bei jeder neuen Version** die Listen in
`android/src/de/smartcaravan/cockpit/WhatsNew.java` und `ios/CaravanCockpit/WhatsNew.swift` anpassen.

## Update-Meldungen

Die App fragt einmal am Tag die
[Releases](https://github.com/R3ape/smart-caravan/releases) ab und vergleicht sie
mit ihrer eigenen Version und mit den Versionen, die Display und Sensor zuletzt
gemeldet haben (dafür muss sie einmal verbunden gewesen sein). Ist etwas
veraltet, erscheint eine Benachrichtigung; antippen und *Herunterladen* legt die
Dateien unter „Downloads“ ab. Eine neue App lässt sich von dort direkt
installieren. Von Hand geht das unter **Setup → Nach Updates suchen**. Ab Cockpit
2.1.0 wird die Sammeldatei `CaravanUpdate-….scu` angeboten, sofern das Release
sie enthält.

Geprüft wird nur mit Internet, also nicht im reinen Caravan-WLAN.

**iPhone:** unter Setup → „Nach Firmware-Updates suchen“, außerdem höchstens einmal am Tag beim Öffnen (ohne
Benachrichtigung). Die Datei über „sichern“ in der App „Dateien“ ablegen und beim Funkupdate auswählen. Die
iPhone-App selbst wird weiter über Xcode aktualisiert.
 Den genauen
Zeitpunkt bestimmt Android. Installiert wird nichts von selbst.

## Android (ab Android 10)

Einmalig die Werkzeuge installieren (rund 500 MB, Googles SDK-Lizenz wird dabei
abgefragt):

```bash
brew install openjdk@21
brew install --cask android-commandlinetools
JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home sdkmanager "platforms;android-35" "build-tools;35.0.0"
```

Bauen:

```bash
app/android/build.sh
```

Fertig herunterladen: in den
[Releases](https://github.com/R3ape/smart-caravan/releases) unter „Handy-App“.
Wer selbst baut: `app/android/build/CaravanCockpit.apk` aufs Handy kopieren und antippen (dabei
„Installation aus dieser Quelle zulassen“). Beim ersten Verbinden fragt Android,
ob die App dem WLAN beitreten darf.

`app/android/debug.keystore` aufheben: Nur mit demselben Schlüssel lässt sich
die App später aktualisieren, ohne sie zu deinstallieren.

## iPhone (ab iOS 17)

1. Xcode aus dem App Store installieren.
2. `app/ios/CaravanCockpit.xcodeproj` öffnen, unter *Signing & Capabilities* das
   eigene Team wählen.
3. iPhone anschließen, als Ziel wählen, ▶.

**Automatisch verbinden** braucht ein bezahltes Apple-Entwicklerkonto: dort
zusätzlich *+ Capability → Hotspot Configuration* wählen. Ohne das Konto
einmal unter Einstellungen → WLAN mit dem Display verbinden; das iPhone merkt
sich das Netz. Mit kostenlosem Konto läuft die App 7 Tage und muss dann neu
aufgespielt werden.

## Funkupdate

1. Am Display unter Setup → System das Funkupdate freigeben.
2. In der App: *Setup → Funkupdate* → System → Datei wählen (`.scu`) →
   *Firmware aktualisieren*.

Die `.scu`-Datei muss schon **auf dem Handy liegen**; im Caravan-WLAN gibt es
kein Internet, Cloud-Dateien lassen sich dort nicht nachladen.
