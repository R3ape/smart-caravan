#!/usr/bin/env python3
"""Wandelt ein RGB565-Startbild in eine PNG-Vorschau (zum Ansehen am Rechner).

    python3 tools/bootlogo_vorschau.py data/bootlogo_h.rgb565 600 1024 vorschau.png
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    pfad, w, h, ziel = Path(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), Path(sys.argv[4])
    d = pfad.read_bytes()
    if len(d) != w * h * 2:
        raise SystemExit(f"{len(d)} Byte statt {w * h * 2}")
    zeilen = []
    for y in range(h - 1, -1, -1):                      # BMP: unterste Zeile zuerst
        z = bytearray()
        for x in range(w):
            v = d[(y * w + x) * 2] | (d[(y * w + x) * 2 + 1] << 8)
            r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
            z += bytes((b << 3 | b >> 2, g << 2 | g >> 4, r << 3 | r >> 2))
        z += b"\0" * (-len(z) % 4)
        zeilen.append(bytes(z))
    daten = b"".join(zeilen)
    kopf = b"BM" + struct.pack("<IHHI", 54 + len(daten), 0, 0, 54)
    kopf += struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(daten), 2835, 2835, 0, 0)
    with tempfile.TemporaryDirectory() as t:
        bmp = Path(t) / "v.bmp"
        bmp.write_bytes(kopf + daten)
        subprocess.run(["sips", "-s", "format", "png", str(bmp), "--out", str(ziel)],
                       capture_output=True, check=True)
    print(f"Vorschau: {ziel}")


if __name__ == "__main__":
    main()
