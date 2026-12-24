#!/usr/bin/env python3
"""Draw the rev-counter face for Screen6 of t89_ui_1060_2 as an LVGL image.

    python tools/make_dial.py                  # regenerate images/dial_face.c
    python tools/make_dial.py --preview x.png  # picture only

Concept: machined black instrument. Everything that never moves is in here -
bezel, ticks, numerals, hub, the recess behind the digital readout - lit from
above. The needle, readout, gear and shift bars are drawn on top at run time.

The readout recess has to stay darker than needle_raster.c's keying threshold
(red below 0x20), because the needle passes behind the digits there; checked at
the end.
"""
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

SIZE, SS = 588, 3
C = SIZE / 2
FONT = "C:/Users/Adrian/Documents/assets/Exo2-ExtraBoldItalic.ttf"
OUT = "src/t89_ui_1060_2/images/dial_face.c"

# Must match ui_Screen6.c and ui.h.
ROT, SWEEP, RPM_MAX, AMBER, RED = 39, 270, 14000, 10000, 12000
HUB_R = 36
READOUT = (0, 106, 270, 66)     # centre x, y from the pivot, width, height

INK, C_AMBER, C_RED = "E8EBF2", "FFB020", "FF2A2A"


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], float) / 255


def lerp(a, b, t):
    return a + (b - a) * np.clip(t, 0, 1)[..., None]


ax = (np.arange(SIZE * SS) + 0.5) / SS - C
X, Y = np.meshgrid(ax, ax)
R = np.hypot(X, Y)
TH = np.degrees(np.arctan2(Y, X)) % 360         # clockwise from 3 o'clock
UP = -Y / np.maximum(R, 1e-6)                   # 1 at the top of a ring, -1 at the bottom
img = np.zeros(X.shape + (3,))


def paint(cov, color):
    global img
    img = img + (color - img) * np.clip(cov, 0, 1)[..., None]


def disc(r, soft=0.6):
    return np.clip((r - R) / soft + 0.5, 0, 1)


def ring(r0, r1):
    return disc(r1) * (1 - disc(r0))


def angle(rpm):
    return ROT + SWEEP * rpm / RPM_MAX


def sector(rpm0, rpm1):
    rel = (TH - ROT) % 360
    return ((rel >= SWEEP * rpm0 / RPM_MAX) & (rel <= SWEEP * rpm1 / RPM_MAX)).astype(float)


def bar(rpm, r0, r1, width, dy=0.0):
    a = np.radians(angle(rpm))
    t = X * np.cos(a) + (Y - dy) * np.sin(a)
    p = np.abs(-X * np.sin(a) + (Y - dy) * np.cos(a))
    d = np.maximum(p - width / 2, np.maximum(r0 - t, t - r1))
    return np.clip(0.5 - d / 0.6, 0, 1)


def rounded(cx, cy, w, h, rad):
    """Distance outside a rounded rectangle, negative inside."""
    qx, qy = np.abs(X - cx) - w / 2 + rad, np.abs(Y - cy) - h / 2 + rad
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - rad


def text(s, cx, cy, px, color, alpha=1.0):
    font = ImageFont.truetype(FONT, px * SS)
    m = Image.new("L", (SIZE * SS, SIZE * SS))
    # Centred on the ink, not the font's line box, so numerals sit true.
    x0, y0, x1, y1 = font.getbbox(s)
    ImageDraw.Draw(m).text(((C + cx) * SS - (x0 + x1) / 2, (C + cy) * SS - (y0 + y1) / 2), s, 255, font)
    paint(np.asarray(m, float) / 255 * alpha, rgb(color))


def draw():
    dark, mid, bright = rgb("15181E"), rgb("6A7384"), rgb("E3E8F2")

    # Bezel: outer bevel faces the light at the top, inner bevel at the bottom.
    streak = 0.06 * np.cos(np.radians(TH * 6 + 40)) + 0.04 * np.cos(np.radians(TH * 11))
    for r0, r1, s in ((287, 293.5, UP), (281, 287, -UP)):
        t = 0.5 + 0.5 * s + streak
        paint(ring(r0, r1), np.where(t[..., None] < 0.5, lerp(dark, mid, t * 2), lerp(mid, bright, t * 2 - 1)))
    paint(ring(277.5, 281), rgb("020304"))

    # Chapter ring, matte; then the centre, a step down and turned on a lathe.
    paint(disc(278), lerp(rgb("171B23"), rgb("0A0C10"), (Y + 278) / 556))
    paint(disc(191), lerp(rgb("12151B"), rgb("07090C"), (Y + 191) / 382))
    sheen = np.cos(np.radians(2 * (TH - 250))) ** 3 * np.clip((R - 30) / 60, 0, 1)
    groove = 0.5 + 0.5 * np.sin(R * 2 * np.pi / 2.6)
    paint(disc(189), np.clip(img + (0.020 * sheen + 0.010 * groove)[..., None] * rgb("DDE6FF"), 0, 1))
    paint(ring(189.6, 191.2), lerp(rgb("05070A"), rgb("363D4A"), 0.5 - 0.5 * UP))

    # Zone band and the wash behind the redline numerals.
    fade = np.clip((R - 232) / 46, 0, 1)
    paint(ring(232, 277.5) * sector(RED, RPM_MAX) * (0.42 - 0.27 * fade), rgb(C_RED))
    paint(ring(227, 230) * sector(0, AMBER), rgb("3C4452"))
    paint(ring(226, 231) * sector(AMBER, RED), rgb(C_AMBER))
    paint(ring(224, 233) * sector(RED, RPM_MAX), rgb(C_RED))

    for rpm in range(0, RPM_MAX + 1, 500):
        color = rgb(C_RED if rpm >= RED else C_AMBER if rpm >= AMBER else INK)
        r0, w = (195, 6.5) if rpm % 2000 == 0 else (204, 4) if rpm % 1000 == 0 else (212, 2.4)
        paint(bar(rpm, r0, 224, w + 1.5, 1.2) * 0.7, rgb("000000"))
        paint(bar(rpm, r0, 224, w), color if rpm % 1000 == 0 or rpm >= AMBER else color * 0.62)

    for rpm in range(0, RPM_MAX + 1, 2000):
        a = np.radians(angle(rpm))
        text(str(rpm // 1000), 254 * np.cos(a), 254 * np.sin(a), 37,
             "FFFFFF" if rpm >= RED else C_AMBER if rpm >= AMBER else INK)

    # Readout recess: shaded under its top edge, light caught on its bottom one.
    x, y, w, h = READOUT
    d = rounded(x, y, w, h, 9)
    paint(np.clip(0.5 - (d - 1.6) / 0.6, 0, 1), lerp(rgb("020304"), rgb("3A4250"), (Y - y + h / 2) / h))
    paint(np.clip(0.5 - d / 0.6, 0, 1), lerp(rgb("010203"), rgb("080A0E"), (Y - y + h / 2) / h))
    text("RPM", 0, 153, 17, "8A93A5")
    text("GEAR", 162, -96, 17, "8A93A5")

    # Hub: shadow, bevelled rim, dished cap, socket screw.
    sh = np.hypot(X, Y - 5)
    paint(np.clip((HUB_R + 12 - sh) / 14, 0, 1) ** 1.5 * 0.75, rgb("000000"))
    t = 0.5 + 0.5 * UP + streak
    paint(disc(HUB_R), np.where(t[..., None] < 0.5, lerp(rgb("2A2F38"), mid, t * 2), lerp(mid, bright, t * 2 - 1)))
    paint(disc(30.5), rgb("0A0C10"))
    paint(disc(29.5), lerp(rgb("4C5462"), rgb("14171D"), (Y + 29) / 58))
    paint(disc(29.5) * np.clip((-Y - 4) / 40, 0, 1) * 0.35, bright)
    t = 0.5 - 0.5 * UP
    paint(disc(12), lerp(rgb("0A0C10"), rgb("7C8698"), t))
    paint(disc(10.5), lerp(rgb("5A6372"), rgb("2A2F38"), (Y + 10) / 20))
    hexd = np.max([np.abs(X * np.cos(k) + Y * np.sin(k)) for k in np.radians([0, 60, 120])], axis=0)
    paint(np.clip(0.5 - (hexd - 5) / 0.6, 0, 1), rgb("050608"))

    small = img.reshape(SIZE, SS, SIZE, SS, 3).mean((1, 3))
    # RGB565 bands visibly in gradients this dark: spread the rounding as noise.
    # Pure black stays black, so the corners match the screen behind.
    n = np.random.default_rng(89).random((SIZE, SIZE, 1)) - 0.5
    q = np.array([31, 63, 31])
    c565 = np.where(small > 0, np.round(small * q + n), 0).clip(0, q).astype(np.uint16)
    x0, y0 = int(C + x - w / 2) + 4, int(C + y - h / 2) + 4
    assert c565[y0:y0 + h - 8, x0:x0 + w - 8, 0].max() <= 3, "readout recess too light to key on"
    return c565


def main():
    c = draw()
    if len(sys.argv) == 3 and sys.argv[1] == "--preview":
        Image.fromarray((c * 255 // np.array([31, 63, 31])).astype(np.uint8)).save(sys.argv[2])
        return
    data = ((c[..., 0] << 11) | (c[..., 1] << 5) | c[..., 2]).astype("<u2").tobytes()
    with open(OUT, "w", newline="\n") as f:
        f.write('/* GENERATED by tools/make_dial.py - do not hand-edit. */\n\n#include "lvgl.h"\n\n'
                "static const LV_ATTRIBUTE_MEM_ALIGN uint8_t dial_face_data[] __attribute__((aligned(4))) = {\n")
        for i in range(0, len(data), 48):
            f.write(",".join(map(str, data[i:i + 48])) + ",\n")
        f.write("};\n\nconst lv_image_dsc_t dial_face = {\n"
                f"    .header.w = {SIZE},\n    .header.h = {SIZE},\n    .header.stride = {SIZE * 2},\n"
                "    .data_size = sizeof(dial_face_data),\n    .header.cf = LV_COLOR_FORMAT_RGB565,\n"
                "    .header.magic = LV_IMAGE_HEADER_MAGIC,\n    .data = dial_face_data\n};\n")
    print(f"dial_face: {SIZE}x{SIZE}, {len(data) // 1024} KB")


if __name__ == "__main__":
    main()
