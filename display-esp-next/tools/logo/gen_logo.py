#!/usr/bin/env python3
"""Zeichnet das 'Signal'-Logo (Caravan + aufsteigende Funkbögen) farbig mit Pillow,
erzeugt eine Vorschau-PNG und das LVGL-9-Bild (RGB565A8, 3 B/px).
Erst Vorschau prüfen, dann mit --emit das C-File schreiben."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

W, H = 100, 50          # finale Logo-Groesse (px)
S = 5                   # Supersampling fuer glatte Kanten
CYAN = (67, 214, 234, 255)
MINT = (99, 219, 162, 255)
DARK = (14, 33, 41, 255)
PROJ = Path(__file__).resolve().parents[2]


def draw_logo():
    img = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def sc(*p):
        return [v * S for v in p]

    lw = round(2.4 * S)
    # Caravan-Koerper (gerundeter Retro-Body) mit dunkler Fuellung + Cyan-Kontur
    d.rounded_rectangle(sc(8, 20, 74, 43), radius=9 * S, fill=DARK, outline=CYAN, width=lw)
    # Front leicht anschraegen: kleine Fuellung links unten (kaschiert die Symmetrie)
    # Fenster
    d.rounded_rectangle(sc(15, 26, 33, 37), radius=3 * S, outline=CYAN, width=round(1.6 * S))
    # Rad
    d.ellipse(sc(20, 38, 32, 50), fill=(7, 16, 20, 255), outline=CYAN, width=lw)
    # Deichsel
    d.line(sc(8, 39, 1, 46), fill=CYAN, width=lw)

    # Aufsteigende Funkboegen (Signal), die sauber vom Dach aufsteigen
    ox, oy = 57, 20
    for r, col, wdt in ((8, MINT, 2.4), (14, CYAN, 2.3), (20, (67, 214, 234, 120), 2.1)):
        bbox = sc(ox - r, oy - r, ox + r, oy + r)
        d.arc(bbox, start=212, end=328, fill=col, width=round(wdt * S))
    # Knoten-Punkt (Blase) auf der Dachlinie
    d.ellipse(sc(ox - 2.6, oy - 2.6, ox + 2.6, oy + 2.6), fill=MINT)

    return img.resize((W, H), Image.LANCZOS)


def emit(img):
    px = img.load()
    colors = bytearray()
    alphas = bytearray()
    for y in range(H):
        for x in range(W):
            r, g, b, a = px[x, y]
            rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            colors += bytes((rgb565 & 0xFF, rgb565 >> 8))
            alphas.append(a)
    data = colors + alphas
    lines = ['#include "NativeLogo.h"', '', '#include <Arduino.h>', '', 'namespace {',
             f'alignas(4) const uint8_t logo_signal_map[] PROGMEM = {{']
    line = '  '
    for i, byte in enumerate(data):
        line += f'0x{byte:02X}, '
        if (i + 1) % 16 == 0:
            lines.append(line.rstrip()); line = '  '
    if line.strip():
        lines.append(line.rstrip())
    lines += ['};', '}  // namespace', '',
              f'const lv_image_dsc_t logo_signal = {{{{LV_IMAGE_HEADER_MAGIC, LV_COLOR_FORMAT_RGB565A8, 0, {W}, {H}, {W * 2}, 0}}, {len(data)}, logo_signal_map, nullptr, nullptr}};', '']
    (PROJ / 'src/NativeLogo.cpp').write_text('\n'.join(lines), encoding='utf-8')
    (PROJ / 'include/NativeLogo.h').write_text(
        '#pragma once\n\n#include <lvgl.h>\n\nextern const lv_image_dsc_t logo_signal;\n', encoding='utf-8')
    print(f'emittiert: NativeLogo.cpp/.h ({W}x{H}, {len(data)} Bytes)')


if __name__ == "__main__":
    logo = draw_logo()
    logo.save(PROJ / 'tools/logo/preview.png')
    # 4x-Vorschau fuer bessere Sicht
    logo.resize((W * 4, H * 4), Image.NEAREST).save(PROJ / 'tools/logo/preview-4x.png')
    print('Vorschau: tools/logo/preview.png (+ preview-4x.png)')
    if '--emit' in sys.argv:
        emit(logo)
