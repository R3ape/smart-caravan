### Neu
- **Lesegerät für Mopeka und Senso4s wählbar:** Du bestimmst, ob die Sensorbox (wie bisher) oder das Display die Funk-Gassensoren mithört, je nachdem, wo der Empfang besser ist. Umschalten geht im Gassensor-Dialog am Display oder im Browser unter Gas → „Gelesen von“. Das Display lauscht in kurzen Fenstern, damit WLAN und Sensor-Verbindung nicht leiden.
- **Flaschenprofile beim Mopeka:** 5-kg- und 11-kg-Flasche behalten jeweils ihre eigenen Werte für leer und voll. Wer die Flasche wechselt, verliert die eingelernten Werte der anderen nicht mehr.
- **Grobe Startwerte** für beide Flaschengrößen, solange noch nichts eingelernt ist (11 kg an einer Flasche gemessen, 5 kg nur gerechnet), danach mit „Jetzt als LEER/VOLL“ nachstellen.
- **Empfangsbalken im Gas-Detail** statt dBm-Wert; die Beschriftung nennt, wer mithört (Display oder Sensorbox).

### Geändert
- Die 33-kg-Flasche ist entfernt (Auswahl am Display und im Browser).
- Neuer Funkbefehl `0x13` für das Lesegerät; die Protokollversion bleibt gleich, ein altes Gerät ignoriert ihn.
- Die Senso4s-Konfiguration (Lesen, Schreiben, Nullabgleich) braucht eine Verbindung und geht nur, wenn die Sensorbox liest.

### Noch nicht erprobt
- **Senso4s** mit einem echten Sensor, ebenso das Mithören des Senso4s am Display.
- Weiterhin ungetestet: Victron-Solarregler (Bluetooth und Kabel). Genaueres in der README.
