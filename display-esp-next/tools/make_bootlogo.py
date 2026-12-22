#!/usr/bin/env python3
"""Erzeugt aus dem Quell-Logo das Startbild fuer die LittleFS-Partition.

    python3 tools/make_bootlogo.py [quelle.png]

Ergebnis (beide genau 1.228.800 Byte, rohes RGB565, Little Endian):
  data/bootlogo.rgb565    1024 x 600  fuer Querformat
  data/bootlogo_h.rgb565   600 x 1024 fuer Hochkant: Zeichnung oben, Schriftzug
                           darunter, damit das Logo den schmalen Schirm fuellt
Kein Dekoder noetig: das Display schiebt die Datei beim Start direkt in den
Framebuffer.

Warum nicht in den Programmspeicher? 1,2 MB passen dort nicht - es sind nur
noch rund 950 KB frei. Die LittleFS-Partition hat dagegen 9,6 MB und lag bisher
voellig ungenutzt (siehe partitions16.csv).

Der Zuschnitt passiert automatisch: das Skript sucht den Bildinhalt (alles, was
sich vom Rand abhebt), schneidet ihn heraus und legt ihn mittig auf eine Flaeche
in der Hintergrundfarbe des Bildes. Ein quadratisches Logo landet so ohne
Verzerrung auf dem 16:9-nahen Panel.

Braucht `sips` (auf macOS vorhanden) - PIL ist hier nicht installiert.
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

BREITE, HOEHE = 1024, 600
PROJEKT = Path(__file__).resolve().parent.parent
VORGABE_QUELLE = PROJEKT / "assets" / "bootlogo-source.png"
ZIEL = PROJEKT / "data" / "bootlogo.rgb565"
ZIEL_H = PROJEKT / "data" / "bootlogo_h.rgb565"
H_BREITE, H_HOEHE = 600, 1024


def bmp_lesen(pfad: Path):
    """Liest ein 24- oder 32-Bit-BMP und liefert (breite, hoehe, pixel(x,y))."""
    d = pfad.read_bytes()
    off = struct.unpack_from("<I", d, 10)[0]
    w = struct.unpack_from("<i", d, 18)[0]
    h = struct.unpack_from("<i", d, 22)[0]
    bpp = struct.unpack_from("<H", d, 28)[0]
    if bpp not in (24, 32):
        raise SystemExit(f"BMP mit {bpp} Bit wird nicht unterstuetzt")
    von_oben = h < 0
    hoehe = abs(h)
    px = bpp // 8
    stride = ((w * px + 3) // 4) * 4

    def pixel(x, y):
        zeile = y if von_oben else hoehe - 1 - y
        q = off + zeile * stride + x * px
        return d[q + 2], d[q + 1], d[q]          # BMP speichert BGR

    return w, hoehe, pixel


def inhalt_finden(w, h, pixel, toleranz=18):
    """Begrenzungsrahmen alles dessen, was sich vom Rand abhebt."""
    rand = pixel(1, 1)

    def anders(x, y):
        r, g, b = pixel(x, y)
        return (abs(r - rand[0]) > toleranz or abs(g - rand[1]) > toleranz
                or abs(b - rand[2]) > toleranz)

    zeilen = [y for y in range(h) if any(anders(x, y) for x in range(0, w, 4))]
    spalten = [x for x in range(w) if any(anders(x, y) for y in range(0, h, 4))]
    if not zeilen or not spalten:
        return 0, 0, w - 1, h - 1
    return spalten[0], zeilen[0], spalten[-1], zeilen[-1]


def rgb565(rgb):
    r, g, b = rgb
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def teile_finden(w, h, pixel, x1, y1, x2, y2, toleranz=18):
    """Zerlegt den Inhalt an der groessten leeren Spalte in zwei Teile.

    Liefert zwei Rahmen (x1, y1, x2, y2): links die Zeichnung, rechts der
    Schriftzug - jeweils auf ihre eigene Hoehe zugeschnitten.
    """
    rand = pixel(1, 1)

    def anders(x, y):
        r, g, b = pixel(x, y)
        return (abs(r - rand[0]) > toleranz or abs(g - rand[1]) > toleranz
                or abs(b - rand[2]) > toleranz)

    belegt = [any(anders(x, y) for y in range(y1, y2 + 1)) for x in range(x1, x2 + 1)]
    # Die erste Luecke von mindestens 8 Pixeln nach einem breiten Anfangsstueck
    # (der Zeichnung, mindestens 200 Pixel) trennt Zeichnung und Schriftzug.
    # Die groesste Luecke taugt nicht: zwischen den Buchstaben gibt es ebenso
    # breite.
    luecke_von = luecke_bis = None
    i = 200
    while i < len(belegt):
        if not belegt[i]:
            j = i
            while j < len(belegt) and not belegt[j]:
                j += 1
            if j - i >= 8:
                luecke_von, luecke_bis = i, j
                break
            i = j
        else:
            i += 1
    if luecke_von is None:
        raise SystemExit("Zeichnung und Schriftzug lassen sich nicht trennen")
    teile = []
    for a, b in ((x1, x1 + luecke_von - 1), (x1 + luecke_bis, x2)):
        zeilen = [y for y in range(y1, y2 + 1) if any(anders(x, y) for x in range(a, b + 1))]
        spalten = [x for x in range(a, b + 1) if any(anders(x, y) for y in range(y1, y2 + 1))]
        teile.append((spalten[0], zeilen[0], spalten[-1], zeilen[-1]))
    return teile


def bilinear(pixel, w, h, fx, fy):
    """Farbwert an einer Kommastelle (gewichtetes Mittel der vier Nachbarn)."""
    x0, y0 = int(fx), int(fy)
    x1, y1 = min(x0 + 1, w - 1), min(y0 + 1, h - 1)
    tx, ty = fx - x0, fy - y0
    p00, p10, p01, p11 = pixel(x0, y0), pixel(x1, y0), pixel(x0, y1), pixel(x1, y1)
    return tuple(
        int((p00[k] * (1 - tx) + p10[k] * tx) * (1 - ty) + (p01[k] * (1 - tx) + p11[k] * tx) * ty + 0.5)
        for k in range(3))


def hochkant_bauen(w, h, pixel, rahmen, grund):
    """Setzt Zeichnung (oben) und Schriftzug (unten) auf 600 x 1024 Pixel."""
    (ax1, ay1, ax2, ay2), (bx1, by1, bx2, by2) = teile_finden(w, h, pixel, *rahmen)
    aw, ah = ax2 - ax1 + 1, ay2 - ay1 + 1
    bw, bh = bx2 - bx1 + 1, by2 - by1 + 1
    # Gemeinsamer Massstab, damit die Schriftgroesse zur Zeichnung passt. Das
    # breitere Stueck fuellt die Breite bis auf einen Rand von 40 Pixeln.
    massstab = (H_BREITE - 80) / max(aw, bw)
    luecke = 70
    haw, hah = round(aw * massstab), round(ah * massstab)
    hbw, hbh = round(bw * massstab), round(bh * massstab)
    gesamt = hah + luecke + hbh
    oben_a = (H_HOEHE - gesamt) // 2
    oben_b = oben_a + hah + luecke
    links_a, links_b = (H_BREITE - haw) // 2, (H_BREITE - hbw) // 2
    print(f"Hochkant: Massstab {massstab:.2f}, Zeichnung {haw}x{hah} bei y={oben_a}, "
          f"Schriftzug {hbw}x{hbh} bei y={oben_b}")
    fuell = rgb565(grund)
    aus = bytearray()
    for y in range(H_HOEHE):
        for x in range(H_BREITE):
            wert = fuell
            if oben_a <= y < oben_a + hah and links_a <= x < links_a + haw:
                fx = ax1 + (x - links_a) / massstab
                fy = ay1 + (y - oben_a) / massstab
                wert = rgb565(bilinear(pixel, w, h, min(fx, ax2), min(fy, ay2)))
            elif oben_b <= y < oben_b + hbh and links_b <= x < links_b + hbw:
                fx = bx1 + (x - links_b) / massstab
                fy = by1 + (y - oben_b) / massstab
                wert = rgb565(bilinear(pixel, w, h, min(fx, bx2), min(fy, by2)))
            aus += struct.pack("<H", wert)
    return bytes(aus)


def main():
    quelle = Path(sys.argv[1]) if len(sys.argv) > 1 else VORGABE_QUELLE
    if not quelle.exists():
        raise SystemExit(f"Quellbild fehlt: {quelle}")

    with tempfile.TemporaryDirectory() as tmp:
        bmp = Path(tmp) / "quelle.bmp"
        if subprocess.run(["sips", "-s", "format", "bmp", str(quelle), "--out", str(bmp)],
                          capture_output=True).returncode != 0:
            raise SystemExit("sips konnte das Bild nicht umwandeln")
        w, h, pixel = bmp_lesen(bmp)
        x1, y1, x2, y2 = inhalt_finden(w, h, pixel)
        iw, ih = x2 - x1 + 1, y2 - y1 + 1
        print(f"Quelle {w}x{h}, Inhalt {iw}x{ih} bei ({x1},{y1})")
        if iw > BREITE or ih > HOEHE:
            raise SystemExit(
                f"Der Bildinhalt ist mit {iw}x{ih} groesser als {BREITE}x{HOEHE}. "
                "Bitte das Quellbild vorher verkleinern.")

        # Hintergrundfarbe aus dem Inhaltsbereich, nicht vom aeusseren Rand:
        # das Logo liegt auf einem farbigen Band, der Rand daneben ist weiss.
        grund = pixel(min(x1 + 2, w - 1), min(y1 + 2, h - 1))
        links = (BREITE - iw) // 2
        oben = (HOEHE - ih) // 2
        print(f"Zielflaeche {BREITE}x{HOEHE}, Rand {links} links/rechts, "
              f"{oben} oben/unten, Grundfarbe {grund}")

        fuell = rgb565(grund)
        aus = bytearray()
        for y in range(HOEHE):
            for x in range(BREITE):
                qx, qy = x - links, y - oben
                wert = rgb565(pixel(x1 + qx, y1 + qy)) if 0 <= qx < iw and 0 <= qy < ih else fuell
                aus += struct.pack("<H", wert)

        hoch = hochkant_bauen(w, h, pixel, (x1, y1, x2, y2), grund)

    ZIEL.parent.mkdir(parents=True, exist_ok=True)
    ZIEL.write_bytes(bytes(aus))
    erwartet = BREITE * HOEHE * 2
    if ZIEL.stat().st_size != erwartet:
        raise SystemExit(f"Groesse stimmt nicht: {ZIEL.stat().st_size} statt {erwartet}")
    print(f"Geschrieben: {ZIEL} ({ZIEL.stat().st_size} Byte)")
    ZIEL_H.write_bytes(hoch)
    if ZIEL_H.stat().st_size != erwartet:
        raise SystemExit(f"Groesse stimmt nicht: {ZIEL_H.stat().st_size} statt {erwartet}")
    print(f"Geschrieben: {ZIEL_H} ({ZIEL_H.stat().st_size} Byte)")
    print("Auf das Geraet bringen mit:  pio run -e waveshare_7 -t uploadfs")


if __name__ == "__main__":
    main()
