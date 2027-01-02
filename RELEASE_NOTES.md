> **Vorabversion (Pre-Release) zum Ausprobieren.** Die Ladesteuerung **schaltet dein Ladegerät** und ist noch neu. Die Klima-Automatik ist noch **nicht** an einer echten Klimaanlage geprüft. Wer auf Nummer sicher gehen will, bleibt bei 2.2.5.

### Behoben in Cockpit 2.7.4 und Sensor 1.21.1
- **Dauer-Neustarts durch eine defekte SD-Karte:** Eine lahme oder beschädigte Karte konnte das Display immer wieder neu starten. Es gibt jetzt beim Warten auf die Karte Rechenzeit ab und meldet die Karte nach dem dritten Hänger ab. Mit einer defekten Karte am Gerät geprüft. Die Karte solltest du dann tauschen.
- **Wasserwaage blieb auf „Neigung über 45°“ stehen:** Lieferte der Lagesensor keine Werte mehr, zeigte die Sensorbox den letzten Wert unbegrenzt weiter. Sie startet den Lagesensor jetzt selbst neu. Am Gerät noch nicht nachgestellt; bisher half ein Neustart der Sensorbox.

### Behoben in 2.7.2: Handy-App fand das Display nicht mehr
- Nach einer Weile außer Reichweite konnte sich die Handy-App erst nach einem Neustart des Displays wieder verbinden. Das Display sendete zwar, aber ohne die Kennung, nach der die App sucht. Die Kennung wird jetzt regelmäßig neu gesetzt. Am Gerät bisher nur kurz erprobt.
- Der Kopplungsdialog zeigt zusätzlich „sichtbar: ja/nein“.
- Die Vorabversion 2.7.0 wurde deshalb zurückgezogen. Wer sie installiert hat, sollte auf 2.7.2 aktualisieren.

### Neu seit 2.3.3

**Ladesteuerung (optional)**
- Das Cockpit schaltet das 230-V-Ladegerät über einen eigenen Shelly-Plug nach dem Ladestand. Profile: Aus, Standzeit (40–70 %), Reisebereit (70–100 %), Winter (40–60 %) und Eigenes.
- Abfahrt planen: Datum, Uhrzeit und gewünschten Ladestand eingeben, geladen wird rechtzeitig vorher.
- Anzeige, bis wann voraussichtlich pausiert wird.
- Sicherheit: Notladung unter 12,4 V oder 3,0 V je Zelle, Laden ohne BMS-Werte, regelmäßige Vollladung alle 21 Tage (abschaltbar) und keine Ladung unter 1 °C Batterietemperatur.

**Klima-Automatik (optional, Infrarot)**
- Wunschtemperatur einstellen, das Cockpit wählt Lüfterstufe und Modus, nachts leiser. Gedacht für die Dometic FreshJet, mit Anleitung zum Anlernen am Display.

**Bedienung**
- Shellys selbst zuordnen (Ladegerät oder Landstromzähler), Suche findet sie zuverlässiger.
- Pfeiltasten zum Scrollen, Assistent neu gruppiert mit Kurzanleitung (?) je Schritt und Auswahl der Zusatzsensoren.

**Warnungen**
- Neu: „Ladegerät lädt nicht“ und „Lade-Plug nicht erreichbar“.
- **Autarkes Stehen** (Warndreieck → Einstellungen): Ein fehlender Shelly wird nicht mehr gemeldet.

**Für die Handy-App**
- Ladesteuerung und Klima sind über die App bedienbar (ab App 1.8.0).

### Das brauchst du für die Ladesteuerung
- Ein **eigener** Shelly-Plug (Gen2 oder neuer, z. B. Plug M Gen3) nur für das Ladegerät, mit fester IP-Adresse im WLAN des Displays und ohne Passwort.
- Batteriewerte vom JBD-BMS.
- Ein Ladegerät, das nach Stromausfall von selbst im LiFePO4-Programm startet.
- Nach der Einrichtung den Schalttest machen, erst dann lässt sich ein Profil wählen.

### Hinweise
- Cockpit 2.7.4 und Sensor 1.21.1. Zum Aktualisieren genügt `CaravanUpdate-2.7.4.scu`.
- Die Versionen 2.4 bis 2.6, 2.7.1 und 2.7.3 waren Teststände und wurden nicht veröffentlicht.
- Am Gerät bestätigt: Shellys finden und zuordnen, Schalttest, Ladesteuerung, Anzeige der Pause, Schalter „Autarkes Stehen“.
- Noch offen: Notladung, Vollladung, Kältesperre und Abfahrt im echten Betrieb, die neuen Lade-Warnungen, Klima-Automatik, CO2-Sensor.
