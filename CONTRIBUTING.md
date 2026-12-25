# Mitmachen / Contributing

Danke für dein Interesse! Fehler melden, Vorschläge machen und Verbesserungen einschicken ist willkommen.

## Fehler melden und Ideen
- **Fehler:** über ein Issue mit der Vorlage „Fehler melden“. Bitte Firmware-Versionen und deinen Aufbau angeben.
- **Sicherheitslücken:** nicht öffentlich, siehe [SECURITY.md](SECURITY.md).
- **Ideen und Wünsche** gern als Issue. Bitte beschreiben, was du erreichen willst, nicht nur die Lösung.

## Änderungen einschicken
1. Repo forken, Zweig anlegen, ein Thema pro Pull Request.
2. `./tests/run.sh` ausführen, es muss „ALLE TESTS BESTANDEN“ melden.
3. Firmware bauen (PlatformIO): Sensor `esp32dev` in `sensor-esp`, Display `waveshare_7` in `display-esp-next`.
4. Texte am Display und in der Weboberfläche in Deutsch, Englisch und Niederländisch pflegen (`I18nData.inc`, `WebI18nData.inc`).
5. Das Funkprotokoll `BleLink.h` und die Dekodierer `MopekaDecode.h` und `Senso4sDecode.h` liegen in beiden Projekten und müssen gleich bleiben (der Test prüft das).
6. Bitte ehrlich angeben, was du am Gerät getestet hast und was nicht.

Hinweis: Dieses Projekt wird in der Freizeit gepflegt. Die Entwicklung läuft in einer privaten Arbeitskopie; angenommene Beiträge übernehme ich von Hand,
und die Antwort kann etwas dauern.

## Lizenz
Mit einem Beitrag stimmst du zu, dass er unter denselben Lizenzen wie das Projekt steht (siehe [LICENSE](LICENSE) und die Hinweise in der README).

---

# Contributing

Thanks for your interest! Bug reports, ideas and improvements are welcome.

- **Bugs:** open an issue with the "Fehler melden" (bug report) template; include firmware versions and your setup.
- **Security issues:** not in public, see [SECURITY.md](SECURITY.md).
- **Pull requests:** fork, one topic per pull request, run `./tests/run.sh` (must end with "ALLE TESTS BESTANDEN"), build the firmware (sensor `esp32dev`, display `waveshare_7`), keep the German/English/Dutch texts in sync, and keep `BleLink.h`, `MopekaDecode.h` and `Senso4sDecode.h` identical in both projects. Please say honestly what you tested on a device.

This is a hobby project developed in a private working copy; accepted contributions are taken over by hand, so replies may take a while.
By contributing you agree that your contribution is released under the same licenses as the project (see [LICENSE](LICENSE) and the README).
