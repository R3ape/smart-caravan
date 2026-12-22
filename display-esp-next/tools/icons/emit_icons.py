from PIL import Image
from pathlib import Path
names=['water','battery','sun','plug','flame','door','thermo','home','level','bolt','chevron','cloud','wifi','chart','devices','cpu','bluetooth','display','refresh','settings']
proj=Path(__file__).resolve().parents[2]
hdr=['#pragma once','','#include <lvgl.h>','']
for n in names: hdr.append(f'extern const lv_image_dsc_t icon_{n};')
hdr.append('')
(proj/'include/NativeIcons.h').write_text('\n'.join(hdr), encoding='utf-8')

cpp=['#include "NativeIcons.h"','','#include <Arduino.h>','','namespace {']
descs=[]
for n in names:
    im=Image.open(f'/tmp/claude-501/icons/{n}.png').convert('RGBA')
    w,h=im.size; px=im.load()
    colors=bytearray(); alphas=bytearray()
    for y in range(h):
        for x in range(w):
            r,g,b,a=px[x,y]
            rgb565=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
            colors+=bytes((rgb565&0xFF, rgb565>>8))
            alphas.append(a)
    data=colors+alphas
    cpp.append(f'alignas(4) const uint8_t {n}_map[] PROGMEM = {{')
    line='  '
    for i,byte in enumerate(data):
        line+=f'0x{byte:02X}, '
        if (i+1)%16==0: cpp.append(line.rstrip()); line='  '
    if line.strip(): cpp.append(line.rstrip())
    cpp.append('};')
    descs.append((n,w,h,len(data)))
cpp.append('}  // namespace')
cpp.append('')
for n,w,h,sz in descs:
    cpp.append(f'const lv_image_dsc_t icon_{n} = {{{{LV_IMAGE_HEADER_MAGIC, LV_COLOR_FORMAT_RGB565A8, 0, {w}, {h}, {w * 2}, 0}}, {sz}, {n}_map, nullptr, nullptr}};')
cpp.append('')
(proj/'src/NativeIcons.cpp').write_text('\n'.join(cpp), encoding='utf-8')
print('geschrieben: NativeIcons.h/.cpp,', len(names), 'Icons, je', descs[0][3], 'Bytes')
