#!/usr/bin/env python3
"""Erzeugt einen LVGL-4bpp-Fallback-Font mit den deutschen Umlauten/ß in mehreren
Groessen aus Montserrat-Medium.ttf. Wird als fallback der Built-in-Montserrat-Fonts
gehaengt, damit native Labels echte Umlaute statt "ae/oe/ue" zeigen.

Kein lv_font_conv noetig (nicht installiert) -> Pillow rastert die Glyphen, das
Skript emittiert das LVGL-FMT_TXT_PLAIN-Struct (Layout aus lv_font_montserrat_*.c
uebernommen)."""
from PIL import Image, ImageDraw, ImageFont

TTF = ".pio/libdeps/waveshare_7/lvgl/scripts/built_in_font/Montserrat-Medium.ttf"
# Reihenfolge = aufsteigende Codepoints (Pflicht fuer SPARSE_TINY-cmap):
# Ä C4, Ö D6, Ü DC, ß DF, ä E4, ö F6, ü FC
CHARS = [0xC4, 0xD6, 0xDC, 0xDF, 0xE4, 0xF6, 0xFC]
RANGE_START = 0xC4
RANGE_LEN = 0xFC - 0xC4 + 1
# Groesse -> (line_height, base_line) exakt wie die Built-in-Montserrat-Fonts.
SIZES = {14: (16, 3), 16: (18, 3), 18: (21, 4), 20: (22, 4), 24: (27, 5)}


def render_glyph(font, cp):
    ch = chr(cp)
    size = font.size
    margin_x = size
    baseline = size * 2
    img = Image.new("L", (size * 3, size * 3), 0)
    d = ImageDraw.Draw(img)
    d.text((margin_x, baseline), ch, font=font, fill=255, anchor="ls")
    bbox = img.getbbox()
    if bbox is None:
        return dict(adv=round(font.getlength(ch) * 16), bw=0, bh=0, ox=0, oy=0, bits=[])
    l, t, r, b = bbox
    crop = img.crop((l, t, r, b))
    px = list(crop.getdata())  # 0..255, row-major
    bits = [p >> 4 for p in px]  # 4bpp
    return dict(adv=round(font.getlength(ch) * 16), bw=r - l, bh=b - t,
                ox=l - margin_x, oy=baseline - b, bits=bits)


def pack4(nibbles):
    out = bytearray()
    cur = 0
    have = 0
    for n in nibbles:
        if have == 0:
            cur = (n & 0xF) << 4
            have = 1
        else:
            cur |= (n & 0xF)
            out.append(cur)
            have = 0
    if have:
        out.append(cur)
    return bytes(out)


def emit_size(size, lh, bl):
    font = ImageFont.truetype(TTF, size)
    glyphs = [render_glyph(font, cp) for cp in CHARS]
    bitmap = bytearray()
    dscs = []
    for g in glyphs:
        idx = len(bitmap)
        bitmap += pack4(g["bits"])
        dscs.append((idx, g["adv"], g["bw"], g["bh"], g["ox"], g["oy"]))
    s = []
    # Bitmap
    s.append(f"static const uint8_t umlaut_bitmap_{size}[] = {{")
    row = "    " + ", ".join(f"0x{b:02x}" for b in bitmap)
    s.append(row if bitmap else "    0x00")
    s.append("};\n")
    # glyph_dsc (id 0 reserviert)
    s.append(f"static const lv_font_fmt_txt_glyph_dsc_t umlaut_glyph_{size}[] = {{")
    s.append("    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},")
    for (idx, adv, bw, bh, ox, oy) in dscs:
        s.append(f"    {{.bitmap_index = {idx}, .adv_w = {adv}, .box_w = {bw}, .box_h = {bh}, .ofs_x = {ox}, .ofs_y = {oy}}},")
    s.append("};\n")
    # cmap (SPARSE_TINY): unicode_list = codepoint - range_start
    ulist = ", ".join(f"0x{cp - RANGE_START:x}" for cp in CHARS)
    s.append(f"static const uint16_t umlaut_unicode_{size}[] = {{{ulist}}};")
    s.append(f"static const lv_font_fmt_txt_cmap_t umlaut_cmaps_{size}[] = {{")
    s.append(f"    {{.range_start = {RANGE_START}, .range_length = {RANGE_LEN}, .glyph_id_start = 1,")
    s.append(f"     .unicode_list = umlaut_unicode_{size}, .glyph_id_ofs_list = NULL, .list_length = {len(CHARS)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}}")
    s.append("};\n")
    s.append(f"static const lv_font_fmt_txt_dsc_t umlaut_dsc_{size} = {{")
    s.append(f"    .glyph_bitmap = umlaut_bitmap_{size}, .glyph_dsc = umlaut_glyph_{size}, .cmaps = umlaut_cmaps_{size},")
    s.append("    .kern_dsc = NULL, .kern_scale = 0, .cmap_num = 1, .bpp = 4, .kern_classes = 0, .bitmap_format = 0,")
    s.append("    .stride = 0")
    s.append("};")
    s.append(f"const lv_font_t umlaut_font_{size} = {{")
    s.append("    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,")
    s.append(f"    .line_height = {lh}, .base_line = {bl}, .subpx = LV_FONT_SUBPX_NONE, .kerning = LV_FONT_KERNING_NORMAL, .static_bitmap = 1,")
    s.append("    .underline_position = -1, .underline_thickness = 1,")
    s.append(f"    .dsc = &umlaut_dsc_{size}")
    s.append("};\n")
    return "\n".join(s)


def main():
    out = ['#include "lvgl.h"\n']
    for size, (lh, bl) in SIZES.items():
        out.append(emit_size(size, lh, bl))
    with open("src/NativeUmlautFont.c", "w") as f:
        f.write("\n".join(out))
    with open("include/NativeUmlautFont.h", "w") as f:
        f.write("#pragma once\n#include \"lvgl.h\"\n\n")
        for size in SIZES:
            f.write(f"extern const lv_font_t umlaut_font_{size};\n")
    print("generated src/NativeUmlautFont.c + include/NativeUmlautFont.h for sizes", list(SIZES))


if __name__ == "__main__":
    main()
