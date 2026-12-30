### Behoben
- **Ein einzelner Temperaturfühler (DS18B20) wurde erkannt, aber sofort wieder vergessen.** Der Sensor las „Außen“ und „Vorzelt“ immer beide. Bei nur einem Fühler gab der leere zweite Platz −127 °C, das galt als Kabelbruch: Der Sensor vergaß den Fühler und suchte den Bus alle 10 Sekunden neu. Im Zuordnungsdialog blitzte der Fühler nur kurz auf. Jetzt gilt ein einzelner Fühler als „Außen“ und bleibt erhalten, „Vorzelt“ bleibt leer. Eine Zuordnung am Display wird nur noch bei mehreren Fühlern verlangt. Ein zugeordneter Fühler, der am Bus fehlt, bleibt ein Fehler.

### Hinweis
- Cockpit 2.2.5 und Sensor 1.20.9. Geändert ist nur der **Sensor**; das Display ist unverändert, seine Versionsnummer zählt nur mit. Zum Aktualisieren genügt `CaravanSensor-1.20.9.scu`. `CaravanUpdate-2.2.5.scu` spielt Sensor und Display zusammen ein.
- Wer nur einen Fühler und kein Vorzelt hat, schaltet das Modul „Vorzelt“ unter Setup → Module aus, sonst meldet die Statusliste dort „kein Messwert“.
- Am Gerät bestätigt an einem Sensor am Rechner: Der Fühler bleibt dauerhaft in der Liste. Die Rückmeldung eines Kunden steht noch aus.
