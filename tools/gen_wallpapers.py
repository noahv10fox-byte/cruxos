#!/usr/bin/env python3
import os, math
W, H = 160, 90
names = ["01-min-dark", "02-min-prompt", "03-min-signal", "04-min-grid", "05-min-arc",
         "06-min-dots", "07-min-mono", "08-min-sky", "09-min-line", "10-min-orbit",
         "11-min-quiet", "12-min-wave", "13-min-pixel", "14-min-slate", "15-min-star",
         "16-min-star2"]

def clamp(v): return max(0, min(255, int(v)))
def lerp(a, b, t): return a + (b - a) * t

def pix(i, x, y):
    fx = x / (W - 1); fy = y / (H - 1)
    # distinct base hue per wallpaper
    base_h = i * 23 % 360
    # simple HSV-ish to RGB
    import colorsys
    r, g, b = colorsys.hsv_to_rgb(base_h / 360.0, 0.35 + 0.15 * (i % 3), 0.12 + 0.55 * fy)
    r, g, b = r * 255, g * 255, b * 255
    # pattern variations
    if i == 0:      # dark
        r, g, b = 10 + 18 * fy, 14 + 10 * fy, 22 + 18 * fy
    elif i == 1:    # prompt (default): teal glow
        r, g, b = 8 + 10 * fy, 18 + 24 * fy, 28 + 30 * fy
        dx, dy = fx - 0.55, fy - 0.45
        glow = max(0.0, 1.0 - math.sqrt(dx*dx+dy*dy) * 1.8)
        r += glow * 10; g += glow * 35; b += glow * 55
        # prompt glyph
        px0, py0 = int(W*0.28), int(H*0.52)
        pts = set()
        for k in range(7):
            pts.add((px0+k, py0-5+k//2)); pts.add((px0+k, py0+5-k//2))
        for k in range(8): pts.add((px0+12+k, py0+7))
        for k in range(6):
            pts.add((px0+24, py0+1+k)); pts.add((px0+30, py0+1+k))
        for k in range(7):
            pts.add((px0+24+k, py0+1)); pts.add((px0+24+k, py0+6))
        if (x, y) in pts:
            r, g, b = 120, 230, 180
    elif i == 2:    # signal lines
        r, g, b = 18 - 10*fy, 12 + 8*fy, 20 + 10*fy
        if y % 12 == 0 and W*0.2 < x < W*0.8:
            r, g, b = 80, 200, 140
    elif i == 3:    # grid
        r, g, b = 14 + 6*fy, 16 + 6*fy, 20 + 8*fy
        if x % 16 == 0 or y % 16 == 0:
            r, g, b = r+10, g+12, b+16
    elif i == 4:    # arc
        r, g, b = 20 - 10*fy, 16 + 4*fy, 28 + 12*fy
        dx, dy = fx - 0.5, fy - 0.75
        d = math.sqrt(dx*dx+dy*dy)
        if abs(d-0.45) < 0.01: r, g, b = 120, 180, 255
        if abs(d-0.30) < 0.008: r, g, b = 80, 140, 220
    elif i == 5:    # dots (light)
        r, g, b = 245 - 15*fy, 244 - 12*fy, 240 - 15*fy
        if x % 14 == 7 and y % 14 == 7:
            r, g, b = 120, 130, 150
    elif i == 6:    # mono
        v = 18 + 22*fy; r, g, b = v, v, v
    elif i == 7:    # sky
        r, g, b = 40 + 80*fy*0.7, 90 + 80*fy*0.8, 150 + 70*fy
    elif i == 8:    # line
        r, g, b = 12 + 6*fy, 14 + 6*fy, 18 + 8*fy
        if y == int(H*0.65): r, g, b = 120, 200, 255
    elif i == 9:    # orbit
        r, g, b = 6 + 10*fy, 10 + 8*fy, 24 + 18*fy
        dx, dy = fx - 0.5, fy - 0.55
        d = math.sqrt(dx*dx+dy*dy)
        if abs(d-0.28) < 0.008: r, g, b = 140, 170, 220
        if abs(d-0.18) < 0.007: r, g, b = 90, 120, 180
        if d < 0.03: r, g, b = 200, 220, 255
    elif i == 10:   # quiet (light)
        r, g, b = 235 - 15*fy, 238 - 10*fy, 242 - 6*fy
    elif i == 11:   # wave
        r, g, b = 10 + 10*fy, 30 + 30*fy, 60 + 40*fy
        wy = 0.55 + 0.06*math.sin(fx*math.pi*4) + 0.03*math.sin(fx*math.pi*9)
        d = abs(fy - wy)
        if d < 0.012: r, g, b = 140, 220, 255
    elif i == 12:   # pixel
        r, g, b = 16 - 6*fy, 20 + 8*fy, 18 + 6*fy
        bx, by = (x // 8) % 2, (y // 8) % 2
        if bx == by: r, g, b = r+8, g+10, b+8
    elif i == 13:   # slate
        r, g, b = 40 + 20*fy, 48 + 20*fy, 58 + 20*fy
    elif i == 14:   # star
        r, g, b = 5 + 7*fy, 8 + 8*fy, 20 + 16*fy
        h = (x*73856093 ^ y*19349663) & 0xffffffff
        if (h % 997) < 2:
            br = 180 + (h % 60); r, g, b = br, br, 255
    else:           # star2
        r, g, b = 8 + 10*fy, 10 + 10*fy, 30 + 25*fy
        h = (x*73856093 ^ y*19349663 ^ 83492791) & 0xffffffff
        if (h % 997) < 2:
            br = 180 + (h % 60); r, g, b = br, br, 255
        if (h % 4099) < 2:
            r, g, b = 255, 220, 160
    # vignette
    dx, dy = fx - 0.5, fy - 0.5
    vig = 1.0 - math.sqrt(dx*dx+dy*dy) * 0.35
    r, g, b = r*vig, g*vig, b*vig
    return clamp(r), clamp(g), clamp(b)

os.makedirs("kernel/assets", exist_ok=True)
out = "kernel/assets/wallpapers_pack.h"
with open(out, "w") as o:
    o.write("#ifndef WALLPAPERS_PACK_H\n#define WALLPAPERS_PACK_H\n#include <stdint.h>\n")
    o.write("#define WP_COUNT %d\n#define WP_W %d\n#define WP_H %d\n" % (len(names), W, H))
    for i, name in enumerate(names):
        o.write("static const uint16_t wp_%02d[WP_W*WP_H] = {" % (i + 1))
        buf = []
        for y in range(H):
            for x in range(W):
                r, g, b = pix(i, x, y)
                rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
                buf.append(str(rgb565))
                if len(buf) == 64:
                    o.write(",".join(buf) + ","); buf = []
        if buf:
            o.write(",".join(buf))
        o.write("};\n")
    o.write("static const uint16_t *const wp_data[WP_COUNT] = {")
    o.write(",".join("wp_%02d" % (i + 1) for i in range(len(names))))
    o.write("};\nstatic const char *const wp_names[WP_COUNT] = {")
    o.write(",".join('"%s"' % n for n in names))
    o.write("};\n#endif\n")
print("ok", os.path.getsize(out))
