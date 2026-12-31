# Anschluss: CO2-Sensor SCD41 und Infrarot

Alle Arbeiten bei ausgeschalteter Versorgung.

## SCD41 an der Sensorbox

| SCD41-Modul | Sensorbox (ESP32 DevKit C) |
|---|---|
| VDD / 3V3 | 3V3 |
| GND | GND |
| SDA | GPIO 21 (vorhandener I2C-Bus) |
| SCL | GPIO 22 |

- Adresse `0x62`, kollidiert nicht mit den vorhandenen Sensoren.
- **Stromspitzen:** Der SCD41 zieht beim Messen kurz bis etwa 205 mA. Aus dem 3,3-V-Regler des DevKit kommen gleichzeitig die Funkspitzen des ESP32 und die übrigen Sensoren. Bei 5 V Eingang reicht der übliche Regler rechnerisch meist, wird aber warm; welcher auf deinem Board sitzt, ist nicht geprüft. Einen Elko 100 µF plus 100 nF direkt an VDD/GND des Moduls setzen und nach dem Einbau beobachten: Neustarts („Brownout“ im Log) oder Aussetzer anderer Sensoren heißen, dass der SCD41 eine eigene 3,3-V-Versorgung braucht (Massen verbinden).
- Kurze Leitungen. Module mit eigenen Pull-ups sind in Ordnung, solange nicht zu viele Module am Bus hängen.
- Nicht direkt neben ESP32 oder Spannungsregler und nicht in ein dichtes Gehäuse: sonst misst er nicht die Raumluft.

## Infrarot am Display (Waveshare 7B)

Stecker **J8**, auf der Platine beschriftet **3V3, GND, GP6** (im Schaltplan „GPIO“). Laut Schaltplan geht GPIO 6 direkt auf den Stecker, ohne Spannungsteiler, Widerstand oder Kondensator. Ob 38 kHz sauber durchkommen, zeigt erst der Test.

Es gibt nur diesen einen Pin: zum Anlernen steckt der Empfänger, zum Bedienen der Sender.

### Empfänger (nur zum Anlernen)

Fertiges 38-kHz-Empfängermodul **für 3,3 V** (z. B. mit TSOP38238 oder VS1838B an 3,3 V).

| Modul | J8 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| OUT | GP6 |

**Nie mit 5 V versorgen**, sonst liegen 5 V am Pin.

### Sender

Am einfachsten ein fertiges IR-Sendemodul mit Transistor, 3,3 V tauglich: VCC an 3V3, GND an GND, Signal an GP6. **Die IR-LED nie direkt an den GPIO.**

Selbstbau:

```
3V3 ── 33 Ω ── IR-LED ── Kollektor NPN (z. B. 2N2222)
GP6 ── 1 kΩ ── Basis
Basis ── 10 kΩ ── GND      (Pulldown, LED beim Start aus)
Emitter ── GND
```

Die Werte sind Richtwerte (etwa 50 mA Spitze). Vor dem Löten mit dem Datenblatt der LED prüfen. Ein Modul mit „active low“-Eingang passt nicht: die Firmware schaltet bei High.

Die LED mit freier Sicht auf den Empfänger der Klimaanlage ausrichten.
