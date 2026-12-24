#!/usr/bin/env python3
"""Draw the rev-counter needles for t89_ui_1060_2 and write them as LVGL images.

    python tools/make_needles.py                  # regenerate the .c files
    python tools/make_needles.py --preview x.png  # contact sheet only

Each needle is described in dial units (pixels): r runs along it from the pivot,
p across it. Shapes are sampled at SS x SS per pixel. Every needle comes in three
colours, one per RPM zone. Shading is symmetrical or facet-like and the dark halo
is even all round, because the picture turns and a baked-in light would turn too.

needle_fb.c hides whatever falls within the hub, so pictures start just inside it.
"""
import os
import sys

import numpy as np

SS = 6
OUT = "src/t89_ui_1060_2/images"
ZONES = {
    #          hot core  light     body      dark      glow
    "silver": ("FFFFFF", "F4F6FC", "C3CAD8", "737C90", "8FB8FF"),
    "amber":  ("FFF6DC", "FFD070", "FFAE20", "9A5C00", "FF9A00"),
    "red":    ("FFE6E0", "FF5A48", "FF2E28", "8E0C10", "FF1818"),
}


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], float) / 255


def step(edge, v, soft=0.5):
    """1 where v < edge, with a soft-pixel ramp."""
    return np.clip((edge - v) / soft + 0.5, 0, 1)


def lerp(a, b, t):
    t = np.clip(t, 0, 1)
    return a + (b - a) * t


class Layer:
    """Premultiplied float canvas over a grid of (r, p)."""

    def __init__(self, r0, r1, half):
        self.r0, self.half = r0, half
        self.w, self.h = r1 - r0 + 1, 2 * half + 1
        x = (np.arange(self.w * SS) + 0.5) / SS - 0.5 + r0
        y = (np.arange(self.h * SS) + 0.5) / SS - 0.5 - half
        self.r, self.p = np.meshgrid(x, y)
        self.px = np.zeros(self.r.shape + (4,))

    def paint(self, cov, color):
        color = np.broadcast_to(color, self.r.shape + (3,))
        src = np.dstack([color * cov[..., None], cov])
        self.px = src + self.px * (1 - cov[..., None])

    def cut(self, cov):
        self.px *= (1 - cov)[..., None]

    def image(self):
        a = self.px.reshape(self.h, SS, self.w, SS, 4).mean((1, 3))
        al = a[..., 3:]
        c = np.where(al > 0, a[..., :3] / np.maximum(al, 1e-6), 0)
        out = np.round(np.dstack([c, al]) * 255).clip(0, 255).astype(np.uint8)
        out[out[..., 3] < 3] = 0        # invisible, and trimming it saves drawing
        # The sampler takes the outermost pixels to be empty.
        out[0] = out[-1] = 0
        out[:, 0] = out[:, -1] = 0
        return out


def profile(r, pts):
    """Half width at r, from (r, half width) points; negative outside them."""
    return np.interp(r, [a for a, _ in pts], [b for _, b in pts], left=-9, right=-9)


def halo(L, d, reach, alpha, color):
    """Even glow or shadow falling off over `reach` from distance-to-edge d."""
    L.paint(np.clip(1 - d / reach, 0, 1) ** 2 * alpha, color)


def edge_distance(L, w, r_end):
    """Approximate distance outside a tapered shape ending at r_end."""
    past = np.maximum(L.r - r_end, 0)
    return np.hypot(np.maximum(np.abs(L.p) - np.maximum(w, 0), 0), past)


def lance(z):
    """RPM 1: black glass, backlit. White-hot core, dark collar, weighted tail."""
    core, light, body, dark, glow = map(rgb, ZONES[z])
    L = Layer(-70, 192, 17)
    ap = np.abs(L.p)
    blade = [(28, 5.4), (150, 2.6), (182, 1.2)]
    w = np.interp(L.r, [a for a, _ in blade], [b for _, b in blade])
    d = edge_distance(L, w, 182)
    lit = np.clip((L.r - 58) / 14, 0, 1)            # the glow starts at the collar
    halo(L, d, 10, 0.55, glow)
    L.px *= lit[..., None]
    inside = step(0, ap - w) * step(183, L.r) * step(-28, -L.r)
    t = (ap / np.maximum(w, 0.1))[..., None]
    L.paint(inside, np.where(t < 0.45, lerp(core, light, t / 0.45), lerp(light, body, (t - 0.45) / 0.55)))
    # Collar: satin black sleeve with a thin lit rim at its end.
    cw = np.interp(L.r, [28, 60, 66], [8.0, 6.6, 5.6])
    sleeve = step(0, ap - cw) * step(66, L.r) * step(-28, -L.r)
    L.paint(sleeve, lerp(rgb("4A5160"), rgb("14171D"), (ap / cw)[..., None]))
    L.paint(step(0, ap - cw) * step(1.0, np.abs(L.r - 65)), body)
    # Tail: paddle counterweight, same satin black, edged so it reads on the dial.
    tw = profile(-L.r, [(28, 5.0), (40, 5.5), (54, 10.0)])
    back = np.where(-L.r <= 54, ap - tw, np.hypot(np.minimum(L.r + 54, 0), ap) - 10.0)
    tail = step(0, back) * step(-28, L.r)
    L.paint(tail, rgb("7C8598"))
    L.paint(step(-1.5, back) * step(-28, L.r), lerp(rgb("4A5160"), rgb("14171D"), (ap / 9)[..., None]))
    L.paint(step(3.2, np.hypot(L.r + 54, L.p)), body)
    return L


def dagger(z):
    """RPM 3: machined from solid. Two facets meeting at a ridge, slotted."""
    core, light, body, dark, _ = map(rgb, ZONES[z])
    L = Layer(66, 328, 21)
    ap = np.abs(L.p)
    w = np.interp(L.r, [66, 104, 318], [9.5, 14.0, 1.0])
    d = edge_distance(L, w, 318)
    halo(L, d, 6, 0.75, rgb("000000"))
    inside = step(0, ap - w) * step(319, L.r)
    along = np.clip((L.r - 70) / 250, 0, 1)[..., None]
    upper = lerp(light, core, along * 0.3)                 # facet that catches the light
    lower = lerp(dark, body, along * 0.7)
    L.paint(inside, np.where(L.p[..., None] < 0, upper, lower))
    # Bevel: a brighter line just inside each edge, and the ridge itself.
    L.paint(inside * step(1.1, np.abs(w - ap - 0.8)) * 0.55, np.where(L.p[..., None] < 0, core, body))
    L.paint(inside * step(0.7, ap), core)
    # Slot through to the dial, following the taper, with a shadowed inner lip.
    sw = (np.interp(L.r, [66, 104, 318], [9.5, 14.0, 1.0])) * 0.42
    sa, sb = 100, 212
    s = np.maximum(ap - sw, np.maximum(sa + sw - L.r, L.r - sb + sw))
    L.paint(step(1.3, s) * inside, dark * 0.35)
    L.cut(step(0, s))
    return L


def skeleton(z):
    """RPM 5: open-worked. Two rails, a ring, and a luminous tip."""
    core, light, body, dark, glow = map(rgb, ZONES[z])
    L = Layer(66, 328, 23)
    ap = np.abs(L.p)
    ring_r, ring_c = 10.0, 226.0
    rail = np.interp(L.r, [66, ring_c - ring_r], [16.0, 5.0])
    dr = np.where(L.r < ring_c - 9, np.abs(ap - rail) - 2.1, 99)
    dc = np.abs(np.hypot(L.r - ring_c, L.p) - ring_r) - 2.1
    tw = np.interp(L.r, [ring_c + ring_r, 252, 318], [2.6, 6.2, 1.0])
    dt = np.where(L.r > ring_c + ring_r - 1, edge_distance(L, tw, 318), 99)
    frame = np.minimum(dr, dc)
    halo(L, np.maximum(frame, 0), 4, 0.7, rgb("000000"))
    halo(L, dt, 11, 0.55, glow)
    # Rails and ring are round bar: bright along the middle, dark at the sides.
    L.paint(step(0, frame), lerp(light, dark, ((frame + 2.1) / 2.1)[..., None] ** 1.5))
    # Tip: metal border around a glowing inlay.
    tip = step(0, np.where(dt < 99, ap - tw, 99)) * step(319, L.r)
    L.paint(tip, lerp(body, dark, 0.35))
    t = (ap / np.maximum(tw - 1.4, 0.3))[..., None]
    L.paint(tip * step(0, ap - tw + 1.4), lerp(core, light, t ** 2))
    # Hub-side cross brace.
    L.paint(step(1.6, np.abs(L.r - 112)) * step(0, ap - rail), lerp(light, dark, (np.abs(L.r - 112) / 1.6)[..., None]))
    return L


NEEDLES = {"needle_lance": lance, "needle_dagger": dagger, "needle_skeleton": skeleton}

HDR = """/* GENERATED by tools/make_needles.py - do not hand-edit. */

#include "lvgl.h"

"""


def write_c(name, make):
    parts = [HDR]
    for z in ZONES:
        L = make(z)
        im = L.image()
        h, w = im.shape[:2]
        sym = f"{name}_{z}"
        data = im[..., [2, 1, 0, 3]].tobytes()
        parts.append(f"static const uint8_t {sym}_data[] = {{\n")
        parts += ["    " + ",".join(f"0x{b:02x}" for b in data[i:i + 32]) + ",\n" for i in range(0, len(data), 32)]
        parts.append(f"}};\n\n/* pivot at ({-L.r0}, {L.half}) */\nconst lv_image_dsc_t {sym} = {{\n"
                     f"    .header.w = {w},\n    .header.h = {h},\n    .data_size = sizeof({sym}_data),\n"
                     f"    .header.cf = LV_COLOR_FORMAT_ARGB8888,\n    .header.magic = LV_IMAGE_HEADER_MAGIC,\n"
                     f"    .data = {sym}_data\n}};\n\n")
    with open(os.path.join(OUT, name + ".c"), "w", newline="\n") as f:
        f.write("".join(parts).rstrip("\n") + "\n")
    print(f"{name}: {w}x{h}, pivot ({-L.r0}, {L.half})")


def preview(path):
    from PIL import Image
    sheet = Image.new("RGB", (3 * 290 * 3, 3 * 3 * 60), (0x0C, 0x0F, 0x15))
    for i, make in enumerate(NEEDLES.values()):
        for j, z in enumerate(ZONES):
            im = Image.fromarray(make(z).image())
            im = im.resize((im.width * 3, im.height * 3), Image.LANCZOS)
            sheet.paste(im, (j * 870 + 20, i * 180 + 90 - im.height // 2), im)
    sheet.save(path)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--preview":
        preview(sys.argv[2])
    else:
        for n, m in NEEDLES.items():
            write_c(n, m)
