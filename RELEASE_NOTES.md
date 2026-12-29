### Neu
- **Innen am Display in der Weboberfläche.** Neue Karte unter „Einstellungen & Geräte“: den Sensor am Display ein- oder ausschalten, die Variante wählen (Mittelwert beider oder nur Display-Sensor), sehen, ob ein BME280 oder BMP280 erkannt wurde, und die aktuellen Werte ablesen.

- **Unplausible Werte sagen jetzt, warum.** Alle Module (Innen, Außen, Vorzelt, Wasser, Wasserwaage, Batterie, Solar, Landstrom, Gas) prüfen ihre Werte gegen sinnvolle Grenzen, zum Beispiel Batteriespannung 10 bis 16 V, Luftfeuchte 0 bis 100 % oder Temperatur -50 bis 125 °C. Bei einem Verstoß steht im Modulstatus „Ungültig“ mit dem Grund („Spannung außerhalb 10 bis 16 V“), und die Anzeigen zeigen „--“ statt des Werts, damit man ihn nicht für echt hält. Das gilt am Display und in der Weboberfläche (neue Karte „Modulstatus“ unter „Einstellungen & Geräte“). Das erleichtert die Fehlersuche.
- Beim Einmessen des Wassertanks wird ein Abstand in der Totzone (unter 30 mm) abgelehnt, statt als Voll- oder Leerpunkt gespeichert zu werden.

### Behoben
- **Die Modulliste fehlte in der Weboberfläche.** Unter „Sensoren / Module“ standen nur der Hinweis und der Speichern-Knopf. Die neun Schalter werden jetzt angezeigt, am Handy einzeln untereinander.
- **Der Wassersensor flackerte nahe 40 mm.** Das Ultraschallmodul schwankt knapp über seiner Totzone um etwa ±1 cm, und jedes einzelne Messpaket unter 40 mm schaltete das Tankmodul sofort auf offline. Jetzt gilt der Messbereich ab 30 mm, und einzelne schlechte Messpakete werden nur verworfen. Liefert der Sensor länger nur Werte in der Totzone (unter 30 mm, der Spiegel steht ganz oben), bleibt das Tankmodul online und der Tank gilt als voll: Das Display zeigt 100 % und im Modulstatus steht der Hinweis „Totzone: Füllstand gilt als voll“. Liegen die Werte dagegen über 3000 mm, gibt es keinen Füllstand („--“, „Abstand über 3000 mm“). Offline geht das Modul nur noch, wenn der Sensor wirklich nicht mehr antwortet (5 Sekunden ohne ein richtig aufgebautes Messpaket).

### Geändert
- Die Feuchtewarnung nennt den Abstand zum Taupunkt in „Grad“ statt „K“.
- Dokumentation: Mit einem ca. 40 mm hohen Schaumstoff-Kragen um den Wassersensor läuft er stabil und zuverlässig; der Hinweis auf einen möglichen Lasersensor entfällt.

### Hinweis
- Cockpit 2.0.2 und Sensor 1.20.1. Die Korrektur der Wassermessung steckt in der Sensor-Firmware, sie muss also auf der Sensor-Box ankommen (Funkupdate mit der Datei `CaravanSensor-1.20.1.scu`). Einstellungen, Messdaten und das Funkprotokoll (11) bleiben unverändert.
- Ein neues Display muss einmal per USB mit dem Web-Flasher aufgespielt werden (BOOT-Taste beim Einstecken gedrückt halten).
