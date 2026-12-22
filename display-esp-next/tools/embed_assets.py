Import("env")

from pathlib import Path
import struct


project = Path(env.subst("$PROJECT_DIR"))
source = project / "assets" / "caravan-370.bmp"
header = project / "include" / "NativeAssets.h"
implementation = project / "src" / "NativeAssets.cpp"

bmp = source.read_bytes()
if bmp[:2] != b"BM":
    raise RuntimeError(f"Not a valid BMP asset: {source}")
pixel_offset = struct.unpack_from("<I", bmp, 10)[0]
width = struct.unpack_from("<i", bmp, 18)[0]
signed_height = struct.unpack_from("<i", bmp, 22)[0]
bits_per_pixel = struct.unpack_from("<H", bmp, 28)[0]
if width <= 0 or signed_height == 0 or bits_per_pixel != 32:
    raise RuntimeError("Native asset must be a 32-bit BGRA BMP")
height = abs(signed_height)
row_stride = width * 4
colors = bytearray()
alphas = bytearray()
for output_y in range(height):
    source_y = output_y if signed_height < 0 else height - 1 - output_y
    row = pixel_offset + source_y * row_stride
    for x in range(width):
        blue, green, red, alpha = bmp[row + x * 4:row + x * 4 + 4]
        rgb565 = ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)
        colors.extend((rgb565 & 0xFF, rgb565 >> 8))
        alphas.append(alpha)

# LVGL 9 RGB565A8: zuerst die komplette RGB565-Ebene, danach die Alpha-Ebene.
data = colors + alphas

header.write_text(
    "#pragma once\n\n"
    "#include <lvgl.h>\n\n"
    "extern const lv_image_dsc_t CARAVAN_NATIVE_ASSET;\n",
    encoding="utf-8",
)

rows = []
for offset in range(0, len(data), 16):
    rows.append("  " + ", ".join(f"0x{byte:02X}" for byte in data[offset:offset + 16]) + ",")

implementation.write_text(
    "#include \"NativeAssets.h\"\n\n"
    "#include <Arduino.h>\n\n"
    "namespace {\n"
    "alignas(4) const uint8_t caravanPng[] PROGMEM = {\n"
    + "\n".join(rows)
    + "\n};\n}\n\n"
    "const lv_image_dsc_t CARAVAN_NATIVE_ASSET = {\n"
    f"  {{LV_IMAGE_HEADER_MAGIC, LV_COLOR_FORMAT_RGB565A8, 0, {width}, {height}, {width * 2}, 0}},\n"
    f"  {len(data)},\n"
    "  caravanPng,\n"
    "  nullptr,\n"
    "  nullptr\n"
    "};\n",
    encoding="utf-8",
)

print(f"Embedded native caravan asset: {width}x{height}, {len(data)} RGB565A8 bytes")
