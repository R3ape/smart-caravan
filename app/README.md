# Caravan Cockpit – Handy-App

Verbindet sich mit dem WLAN des Displays und zeigt dessen Weboberfläche
(`http://192.168.4.1/`), einschließlich Einstellungen und Funkupdate. Die
Oberfläche kommt weiterhin vom Display; bei Firmware-Änderungen muss die App
nicht neu gebaut werden.

Beim ersten Start wählst du das WLAN des Displays und gibst das Passwort ein;
danach verbindet sich die App beim Öffnen von selbst. Über den Knopf **WLAN**
lässt sich das Netz später ändern. Unter Android erscheint eine Liste der Netze
in Reichweite (dafür fragt Android nach dem Standort; die App liest keinen).
Auf dem iPhone wird der Name eingetippt, weil iOS Apps keine WLAN-Suche erlaubt. Das Einstellungs-Passwort (`admin`) fragt sie erst, wenn die
Seite es verlangt, und merkt es sich auf Wunsch.

## Update-Meldungen (Android)

Die App fragt einmal am Tag die
[Releases](https://github.com/R3ape/smart-caravan/releases) ab und vergleicht sie
mit ihrer eigenen Version und mit den Versionen, die Display und Sensor zuletzt
gemeldet haben (dafür muss sie einmal verbunden gewesen sein). Ist etwas
veraltet, erscheint eine Benachrichtigung; antippen und *Herunterladen* legt die
Dateien unter „Downloads“ ab. Eine neue App lässt sich von dort direkt
installieren. Von Hand geht das über den Knopf **Updates**.

Geprüft wird nur mit Internet, also nicht im reinen Caravan-WLAN. Den genauen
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
2. In der App: Einstellungen → System → Datei wählen (`.scu`) →
   *Firmware aktualisieren*.

Die `.scu`-Datei muss schon **auf dem Handy liegen**; im Caravan-WLAN gibt es
kein Internet, Cloud-Dateien lassen sich dort nicht nachladen.
