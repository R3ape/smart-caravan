#!/usr/bin/env python3
"""Baut die Dateien fuer den Web-Flasher aus den Buildergebnissen von PlatformIO.

    python3 scripts/build_site.py <ausgabeordner>

Voraussetzung: beide Firmwares sind gebaut, beim Display zusaetzlich das
LittleFS-Abbild (`pio run -e waveshare_7 -t buildfs`). Das Skript

  * kopiert die Einzelteile (Bootloader, Partitionstabelle, boot_app0, Firmware,
    beim Display das Startbild-Dateisystem) in <ausgabe>/sensor und /display,
  * schreibt die beiden Manifeste fuer ESP Web Tools,
  * schreibt die rohen Firmware-Dateien (die, die man zum Signieren eines
    Funkupdate-Pakets braucht) und eine Pruefsummenliste nach <ausgabe>/release,
  * bricht ab, wenn die Flash-Kopfzeilen nicht zu dem passen, was die
    Geraete erwarten, oder Dateien fehlen.

Der Web-Flasher spielt NUR diese Dateien ein; die Seite bietet keinen Upload an.
"""
import hashlib
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# (Ordner, PlatformIO-Env, Chip-Familie fuer ESP Web Tools, Name im Manifest, Teile)
# Offsets aus dem Upload-Befehl von PlatformIO; beim Display kommt das
# LittleFS-Abbild an den Beginn der Partition "littlefs" (partitions16.csv).
GERAETE = {
    "sensor": dict(
        projekt="sensor-esp", env="esp32dev", chip="ESP32",
        name="Smart Caravan Sensor", datei_praefix="CaravanSensor",
        boot_offset=0x1000, flashsize=0x20,   # 4 MB (Kopfzeilenbyte 3, obere Haelfte)
        teile=[("bootloader.bin", 0x1000), ("partitions.bin", 0x8000),
               ("boot_app0.bin", 0xE000), ("firmware.bin", 0x10000)],
    ),
    "display": dict(
        projekt="display-esp-next", env="waveshare_7", chip="ESP32-S3",
        name="Smart Caravan Cockpit (Display)", datei_praefix="CaravanDisplay-Cockpit",
        boot_offset=0x0, flashsize=0x40,      # 16 MB
        teile=[("bootloader.bin", 0x0), ("partitions.bin", 0x8000),
               ("boot_app0.bin", 0xE000), ("firmware.bin", 0x10000),
               ("littlefs.bin", 0x610000)],
    ),
}

def fehler(text):
    sys.exit(f"FEHLER: {text}")

def version_von(projekt):
    s = (ROOT / projekt / "include" / "Version.h").read_text(encoding="utf-8")
    m = re.search(r'#define\s+FIRMWARE_VERSION\s+"([^"]+)"', s)
    if not m:
        fehler(f"Version in {projekt}/include/Version.h nicht gefunden")
    return m.group(1)

def finde_boot_app0(projekt):
    kandidaten = [
        ROOT / projekt / ".pio-core" / "packages" / "framework-arduinoespressif32" / "tools" / "partitions" / "boot_app0.bin",
        Path.home() / ".platformio" / "packages" / "framework-arduinoespressif32" / "tools" / "partitions" / "boot_app0.bin",
    ]
    for k in kandidaten:
        if k.is_file():
            return k
    fehler(f"boot_app0.bin fuer {projekt} nicht gefunden")

def pruefe_kopf(pfad, geraet):
    d = pfad.read_bytes()[:4]
    if len(d) < 4 or d[0] != 0xE9:
        fehler(f"{pfad.name}: kein ESP-Image (Kennbyte 0xE9 fehlt)")
    if d[2] != 0x02:
        fehler(f"{pfad.name}: Flash-Modus {d[2]:#04x}, erwartet DIO (0x02)")
    if (d[3] & 0xF0) != geraet["flashsize"]:
        fehler(f"{pfad.name}: Flash-Groesse im Kopf {d[3] >> 4:#x}, erwartet {geraet['flashsize'] >> 4:#x}")

def sha256(p):
    h = hashlib.sha256()
    with p.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()

def main():
    if len(sys.argv) != 2:
        fehler("Aufruf: build_site.py <ausgabeordner>")
    aus = Path(sys.argv[1]).resolve()
    if aus.exists():
        shutil.rmtree(aus)
    (aus / "release").mkdir(parents=True)
    summen = []

    for schluessel, g in GERAETE.items():
        bau = ROOT / g["projekt"] / ".pio" / "build" / g["env"]
        version = version_von(g["projekt"])
        ziel = aus / schluessel
        ziel.mkdir()
        teile_manifest = []
        for dateiname, offset in g["teile"]:
            quelle = finde_boot_app0(g["projekt"]) if dateiname == "boot_app0.bin" else bau / dateiname
            if not quelle.is_file():
                fehler(f"{quelle} fehlt (Build nicht gelaufen?)")
            if dateiname in ("bootloader.bin", "firmware.bin"):
                pruefe_kopf(quelle, g)
            shutil.copy2(quelle, ziel / dateiname)
            teile_manifest.append({"path": f"{schluessel}/{dateiname}", "offset": offset})
            summen.append((f"{schluessel}/{dateiname}", sha256(ziel / dateiname)))

        # Das Display-Abbild mit leerer LittleFS-Partition waere sinnlos gross; das
        # Startbild muss aber hinein. Groesse gegen die Partition pruefen.
        if schluessel == "display":
            groesse = (ziel / "littlefs.bin").stat().st_size
            if groesse > 0x9E0000:
                fehler(f"littlefs.bin ({groesse} Byte) passt nicht in die Partition (0x9E0000)")

        manifest = {
            "name": g["name"],
            "version": version,
            "new_install_prompt_erase": False,
            "builds": [{"chipFamily": g["chip"], "parts": teile_manifest}],
        }
        (aus / f"manifest-{schluessel}.json").write_text(
            json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

        # Rohe Firmware fuer das Signieren eines Funkupdate-Pakets (.scu).
        roh = aus / "release" / f"{g['datei_praefix']}-{version}-firmware.bin"
        shutil.copy2(bau / "firmware.bin", roh)
        summen.append((f"release/{roh.name}", sha256(roh)))
        print(f"{schluessel}: Version {version}, {len(teile_manifest)} Teile")

    (aus / "release" / "SHA256SUMS").write_text(
        "".join(f"{h}  {n}\n" for n, h in summen), encoding="utf-8")
    print("Pruefsummen geschrieben:", len(summen), "Dateien")

if __name__ == "__main__":
    main()
