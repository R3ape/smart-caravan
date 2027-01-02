Import("env")
from pathlib import Path

# Der SD-Treiber von Arduino wartet in Schleifen auf die Karte, ohne je abzugeben. Bei einer
# lahmen Karte bekam der Leerlauf-Task auf Kern 0 keine Rechenzeit mehr und der Task-Watchdog
# startete das Display neu (am Geraet: Dauer-Neustarts, Absturzbericht in sdReadBytes).
# Deshalb gibt der Treiber in diesen Schleifen spaetestens alle 500 ms einen Takt ab.
datei = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32")) / "libraries/SD/src/sd_diskio.cpp"
MARKE = "sdAtempause"
HELFER = """static void sdAtempause() {
  static uint32_t letzte = 0;
  if (millis() - letzte >= 500) {
    vTaskDelay(1);
    letzte = millis();
  }
}

bool sdWait(uint8_t pdrv, int timeout) {"""

text = datei.read_text(encoding="utf-8")
if MARKE not in text:
    for alt, neu in (
        ("bool sdWait(uint8_t pdrv, int timeout) {", HELFER),
        ("    resp = s_cards[pdrv]->spi->transfer(0xFF);\n  } while (resp == 0x00",
         "    resp = s_cards[pdrv]->spi->transfer(0xFF);\n    sdAtempause();\n  } while (resp == 0x00"),
        ("    token = card->spi->transfer(0xFF);\n  } while (token == 0xFF",
         "    token = card->spi->transfer(0xFF);\n    sdAtempause();\n  } while (token == 0xFF"),
    ):
        if text.count(alt) != 1:
            raise SystemExit(f"patch_sd: {datei} passt nicht mehr")
        text = text.replace(alt, neu)
    datei.write_text(text, encoding="utf-8")
print("patch_sd: sd_diskio.cpp ok")
