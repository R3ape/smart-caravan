### Behoben
- **Neustartschleife des Displays.** Der Stapel des Hauptprozesses war beim Aufbau der Oberfläche knapp bemessen. Je nach gespeichertem Zustand konnte das Display deshalb in einer Neustartschleife hängen bleiben. Er ist jetzt doppelt so groß (16 statt 8 KB).

### Hinweis
- Nur das Cockpit (Display) ist neu, die Sensor-Firmware bleibt bei 1.20.0.
- Ein Display, das schon in der Schleife hängt, erreicht kein Funkupdate mehr: Es muss einmal per USB mit dem Web-Flasher aufgespielt werden (BOOT-Taste beim Einstecken gedrückt halten).
