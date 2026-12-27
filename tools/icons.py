#!/usr/bin/env python3
"""Draws the desktop's icons and writes them to apps/desktop/aode/desktop/icons_data.c. Run it by hand after changing a drawing;
the build does not need it. Needs Pillow and numpy.
Usage: python tools/icons.py [preview.png]
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE, K = 48, 8                         # drawn K times larger, then made small: smooth edges
N = SIZE * K
Y, X = np.mgrid[0:N, 0:N] / K           # in the icon's own pixels

def mask(draw):
    m = Image.new("L", (N, N), 0)
    draw(ImageDraw.Draw(m))
    return m
def poly(*points): return mask(lambda d: d.polygon([(x * K, y * K) for x, y in points], fill=255))
def rounded(x0, y0, x1, y1, r): return mask(lambda d: d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], r * K, fill=255))
def ellipse(x, y, rx, ry): return mask(lambda d: d.ellipse([(x - rx) * K, (y - ry) * K, (x + rx) * K, (y + ry) * K], fill=255))
def line(points, w): return mask(lambda d: (d.line([(x * K, y * K) for x, y in points], fill=255, width=int(w * K), joint="curve"),
                                           [d.ellipse([(x - w / 2) * K, (y - w / 2) * K, (x + w / 2) * K, (y + w / 2) * K], fill=255) for x, y in (points[0], points[-1])]))
def cut(a, b): return ImageChops.subtract(a, b)
def both(a, b): return ImageChops.multiply(a, b)
def soft(m, r): return m.filter(ImageFilter.GaussianBlur(r * K))
def moved(m, dx, dy): return ImageChops.offset(m, int(dx * K), int(dy * K))

def rgb(h): return np.array([h >> 16 & 255, h >> 8 & 255, h & 255], float)
def mix(t, *stops):
    """Colors along t (0..1), evenly spaced."""
    t = np.clip(t, 0, 1)[..., None] * (len(stops) - 1)
    out = np.zeros(t.shape[:2] + (3,))
    for i in range(len(stops) - 1):
        f = np.clip(t - i, 0, 1)
        out = np.where(t >= i, rgb(stops[i]) * (1 - f) + rgb(stops[i + 1]) * f, out)
    return out

class Icon:
    def __init__(self): self.image = Image.new("RGBA", (N, N), 0)
    def paint(self, m, color, alpha=1.0):
        """color: 0xRRGGBB, or an array of colors for every point."""
        if isinstance(color, int): color = np.broadcast_to(rgb(color), (N, N, 3))
        layer = Image.fromarray(np.clip(color, 0, 255).astype("uint8"), "RGB").convert("RGBA")
        layer.putalpha(m.point(lambda v: int(v * alpha)))
        self.image = Image.alpha_composite(self.image, layer)
    def shadow(self, m, dx=0.8, dy=1.4, blur=1.3, alpha=0.45): self.paint(soft(moved(m, dx, dy), blur), 0, alpha)
    def bevel(self, m, light=0.6, dark=0.35, w=0.7):
        """Light from the upper left on the edges of m."""
        self.paint(both(m, soft(cut(m, moved(m, w, w)), 0.2)), 0xFFFFFF, light)
        self.paint(both(m, soft(cut(m, moved(m, -w, -w)), 0.2)), 0, dark)

def files():
    i = Icon()
    back = poly((3, 12), (4.5, 9.5), (17, 9.5), (20, 13), (43, 13), (44.5, 14.5), (44.5, 40), (3, 40))
    i.shadow(back)
    i.paint(back, mix((Y - 9) / 30, 0xE0A030, 0xB87818))
    i.bevel(back)
    for k, (x, y, turn) in enumerate(((8, 11.5, -0.5), (11, 14, 0.7))):       # papers
        sheet = poly((x, y), (x + 29, y + turn), (x + 29, 38), (x, 38))
        i.shadow(sheet, 0.3, 0.6, 0.6, 0.35)
        i.paint(sheet, mix((X + Y - 20) / 50, 0xFFFFFF, 0xDCE4EE))
        for row in range(3): i.paint(line([(x + 3, y + 3 + 2.4 * row), (x + 24 - 5 * (row == 2), y + 3 + 2.4 * row + turn)], 0.7), 0x8AA0B8, 0.8)
    front = poly((1.5, 20.5), (46.5, 20.5), (44.5, 41.5), (3.5, 41.5))
    i.shadow(front, 0, -0.8, 0.9, 0.35)
    i.paint(front, mix((Y - 20) / 21, 0xFFE28A, 0xF8C44C, 0xE09A28))
    i.paint(both(front, poly((0, 20), (48, 20), (48, 24), (0, 33))), 0xFFFFFF, 0.18)
    i.bevel(front, 0.8, 0.4)
    return i

def notepad():
    i = Icon()
    for k in range(3, 0, -1):                                                 # the sheets below
        p = rounded(7 + k * .5, 7 + k * .8, 37 + k * .5, 43 + k * .5, 1)
        if k == 3: i.shadow(p, 1, 1.2, 1.4, .5)
        i.paint(p, 0xC8CCD4 if k % 2 else 0xECEEF2)
    page = rounded(7, 7, 37, 43, 1)
    i.paint(page, mix((X + Y - 14) / 66, 0xFFFFFF, 0xFFFDF0, 0xECE8D4))
    for y in range(17, 42, 4): i.paint(line([(9, y), (35, y)], .5), 0x7FA8D8, .9)
    i.paint(line([(12.5, 13), (12.5, 42.5)], .5), 0xE06060, .9)
    words = [(14.5, 29), (14.5, 33), (14.5, 25)]
    for k, (a, b) in enumerate(words):
        i.paint(line([(a + t * (b - a), 15.9 + 4 * k + .55 * math.sin(t * 46 + k) * (1 - .6 * math.sin(t * 9 + k) ** 2)) for t in np.linspace(0, 1, 90)], .75), 0x283878, .9)
    band = both(page, rounded(7, 5, 37, 12.5, 1))
    i.paint(band, mix((Y - 7) / 6, 0x4E86D0, 0x2858A0))
    i.bevel(band, .5, .4)
    for x in np.arange(10, 36, 4.25):                                         # wire
        i.paint(ellipse(x, 9.6, 1, 1), 0x102040)
        ring = line([(x, 9.4), (x - .5, 6.4), (x + .3, 4.4), (x + 1.1, 6.2)], 1.1)
        i.shadow(ring, .4, .5, .3, .5)
        i.paint(ring, mix((X - x + 1.2) / 2.4, 0xFFFFFF, 0xA8B0BC, 0x606874))
    a, d, n = np.array([22.5, 40.5]), np.array([.62, -.785]), np.array([.785, .62])      # pencil: tip, direction, across
    def quad(f, t, wf, wt): return poly(*[tuple(a + d * p + n * w) for p, w in ((f, -wf), (t, -wt), (t, wt), (f, wf))])
    across = ((X - a[0]) * n[0] + (Y - a[1]) * n[1] + 2.7) / 5.4
    whole = quad(0, 32, .1, 2.7)
    i.shadow(ImageChops.lighter(quad(0, 6, .1, 2.7), quad(6, 32, 2.7, 2.7)), 1.6, 1.8, 1, .4)
    i.paint(quad(0, 6, .1, 2.7), mix(across, 0xF8DCB0, 0xD8A870))
    i.paint(quad(0, 2, .1, .95), 0x282828)
    i.paint(quad(5.6, 26, 2.6, 2.7), mix(across, 0xFFE070, 0xFFC820, 0xF0A810, 0xB87808))
    i.paint(quad(5.6, 26, .5, .5), 0xFFFFFF, .35)
    i.paint(quad(26, 29, 2.8, 2.8), mix(across, 0xF0F0F0, 0xB0B4BC, 0x70747C))
    i.paint(quad(29, 32.5, 2.7, 2.4), mix(across, 0xFFB0B8, 0xE86878, 0xB04050))
    return i

def paint():
    i = Icon()
    body = ImageChops.lighter(ellipse(22, 26, 20, 16.5), ellipse(30, 30, 13, 12))
    body = cut(body, ellipse(33.5, 36.5, 4.6, 3.6))
    body = cut(body, ellipse(43, 40, 5, 6))
    body = soft(body, .8).point(lambda v: 0 if v < 118 else 255 if v > 138 else int((v - 118) * 12.75))
    i.shadow(body, 1, 2, 1.5, .5)
    i.paint(moved(body, .2, 1), 0x7A4818)
    grain = 9 * np.sin(Y * 1.9 + 2.2 * np.sin(X * .16) + X * .12) + 5 * np.sin(Y * 4.3 + X * .3)
    i.paint(body, mix((X * .5 + Y - 14) / 44, 0xF0C890, 0xD8A05C, 0xB87838) + grain[..., None])
    i.bevel(body, .7, .35, .6)
    for x, y, r, c, dark in ((9.5, 23, 3.7, 0xE83030, 0x901010), (15.5, 15.8, 3.5, 0xF8A018, 0xB05800), (24.5, 13.8, 3.5, 0xF8E030, 0xB89800),
                             (33, 17, 3.4, 0x30C048, 0x087020), (10.8, 32.5, 3.7, 0x8838D0, 0x481078), (19.5, 37, 3.6, 0x2870F0, 0x0C3090)):
        blob = ImageChops.lighter(ellipse(x, y, r, r * .82), ellipse(x + r * .5, y + r * .35, r * .62, r * .5))
        i.shadow(blob, .4, .7, .5, .5)
        i.paint(blob, mix(np.hypot(X - x + r * .4, Y - y + r * .4) / (r * 1.7), c, c, dark))
        i.paint(soft(ellipse(x - r * .3, y - r * .32, r * .34, r * .2), .15), 0xFFFFFF, .9)
    a, d, n = np.array([20.5, 30]), np.array([.72, -.694]), np.array([.694, .72])       # brush
    def quad(f, t, wf, wt): return poly(*[tuple(a + d * p + n * w) for p, w in ((f, -wf), (t, -wt), (t, wt), (f, wf))])
    across = ((X - a[0]) * n[0] + (Y - a[1]) * n[1] + 1.9) / 3.8
    hair = ImageChops.lighter(quad(0, 4, .2, 2.1), quad(4, 8.5, 2.1, 1.7))
    parts = [quad(8.5, 13.5, 1.7, 1.8), quad(13.5, 35, 1.8, .8)]
    i.shadow(ImageChops.lighter(hair, ImageChops.lighter(*parts)), 1.5, 2, .9, .45)
    i.paint(hair, mix(across, 0x80A8FF, 0x2868E0, 0x103890))
    i.paint(quad(6, 8.5, 1.95, 1.7), mix(across, 0xA07850, 0x5A3818))
    i.paint(parts[0], mix(across, 0xFFFFFF, 0xC0C4CC, 0x686C74))
    i.paint(parts[1], mix(across, 0xF07048, 0xC02818, 0x701008))
    return i

def snake():
    i = Icon()
    t = np.linspace(0, 1, 260)                                                # a body in two bends, seen from above
    px = 24 + 14.5 * np.sin(t * 2.62 * math.pi + .35) * (1 - .12 * t)
    py = 43.5 - 34 * t
    width = 1 + 6.6 * np.sin(np.clip(t * 1.22 + .02, 0, 1) * math.pi / 2) ** .75
    body = mask(lambda d: [d.ellipse([(x - w / 2) * K, (y - w / 2) * K, (x + w / 2) * K, (y + w / 2) * K], fill=255) for x, y, w in zip(px, py, width)])
    hx, hy = px[-1], py[-1]
    dx, dy = px[-1] - px[-6], py[-1] - py[-6]
    L = math.hypot(dx, dy); dx, dy = dx / L, dy / L
    def at(f, s): return hx + dx * f - dy * s, hy + dy * f + dx * s
    head = soft(poly(at(-4, -3.4), at(0, -4.9), at(4, -3.9), at(7.5, -2), at(8.4, 0), at(7.5, 2), at(4, 3.9), at(0, 4.9), at(-4, 3.4)), .7).point(lambda v: 0 if v < 115 else 255 if v > 140 else int((v - 115) * 10.2))
    tongue = ImageChops.lighter(line([at(7, 0), at(10.6, .3)], .8), ImageChops.lighter(line([at(10.6, .3), at(12.6, 1.6)], .6), line([at(10.6, .3), at(12.8, -.8)], .6)))
    i.shadow(ImageChops.lighter(body, head), 1.3, 2, 1.3, .5)
    i.paint(tongue, 0xE02030)
    best = np.full((N, N), 1e9); side = np.zeros((N, N)); along = np.zeros((N, N))
    for k in range(0, 260, 2):                                                # how far from the middle of the body
        q = np.hypot(X - px[k], Y - py[k]) / (width[k] / 2)
        near = q < best
        best = np.where(near, q, best); along = np.where(near, t[k], along)
        side = np.where(near, ((X - px[k]) * .6 + (Y - py[k]) * .8) / (width[k] / 2), side)
    shade = mix(side * .5 + .5, 0xC8F070, 0x68C030, 0x2C8018, 0x0C4008)
    scales = 13 * np.sin((X + Y) * 2.6) * np.sin((X - Y) * 2.6)
    diamonds = np.clip(1.3 * np.cos(along * 2 * math.pi * 13) + .55 - best * 1.7, 0, 1)[..., None]
    i.paint(body, (shade + scales[..., None]) * (1 - .62 * diamonds) + rgb(0x203808) * .62 * diamonds)
    i.paint(both(body, soft(Image.fromarray((np.clip(1 - np.abs(side + .5) * 3.2, 0, 1) * 255).astype("uint8")), .3)), 0xFFFFFF, .38)
    hs = ((X - hx) * .6 + (Y - hy) * .8) / 5
    i.shadow(head, .4, .8, .6, .4)
    i.paint(head, mix(hs * .5 + .5, 0xD0F478, 0x70C834, 0x349020, 0x105010) + scales[..., None] * .7)
    i.bevel(head, .5, .3, .5)
    for s in (-2.7, 2.7):
        ex, ey = at(3, s)
        i.paint(ellipse(ex, ey, 1.55, 1.55), 0x183008)
        i.paint(ellipse(ex, ey, 1.2, 1.2), 0xFFD820)
        i.paint(ellipse(ex, ey, .45, 1.05), 0x101010)
        i.paint(ellipse(ex - .45, ey - .5, .35, .35), 0xFFFFFF)
        i.paint(ellipse(*at(7, s * .35), .3, .3), 0x103008)
    return i

def settings():
    i = Icon()
    def gear(x, y, r, teeth, hole, turn, stops):
        pts = []
        for k in range(teeth):
            for f, q in ((-.30, r * .80), (-.19, r), (.19, r), (.30, r * .80)):
                a = (k + f) * 2 * math.pi / teeth + turn
                pts.append((x + q * math.cos(a), y + q * math.sin(a)))
        m = cut(ImageChops.lighter(poly(*pts), ellipse(x, y, r * .81, r * .81)), ellipse(x, y, hole, hole))
        i.shadow(m, 1, 1.8, 1.3, .5)
        i.paint(moved(m, .3, .9), 0x30343C)
        angle = np.arctan2(Y - y, X - x)
        i.paint(m, mix(.5 + .3 * np.sin(2 * angle + .9) - ((X - x) + (Y - y)) / (r * 7), *stops))                 # turned metal
        i.bevel(m, .85, .45, .6)
        groove = cut(ellipse(x, y, r * .66, r * .66), ellipse(x, y, r * .60, r * .60))
        i.paint(both(m, groove), 0x202830, .45)
        i.paint(both(m, moved(groove, .35, .35)), 0xFFFFFF, .5)
        collar = cut(ellipse(x, y, hole + r * .14, hole + r * .14), ellipse(x, y, hole, hole))
        i.paint(collar, mix((X - x + Y - y) / (3 * hole) + .5, 0x505860, 0xF0F4F8))
    steel, brass = (0x59636F, 0x9AA6B2, 0xF4F8FC, 0xB4BEC8), (0x80500C, 0xC88C28, 0xFFE8A0, 0xD8A038)
    gear(33.5, 32.5, 12, 9, 3.2, .16, brass)
    gear(18, 18.5, 16.5, 10, 5, 0, steel)
    return i

LAND = [                                                                      # longitude and latitude, roughly
    [(-17, 15), (-16, 22), (-9, 31), (-5, 35.5), (10, 37), (11, 33), (20, 31), (32, 31), (35, 27), (39, 18), (43, 11.5), (51, 11.5), (46, 3), (40, -4), (40, -15), (35, -22), (31, -30),
     (20, -34.5), (17, -30), (12, -17), (13, -7), (9, 1), (9, 4.5), (4, 6), (-8, 4.5), (-13, 9)],
    [(-9, 37), (-9, 43), (-1.5, 43.5), (-4, 48), (2, 51), (8, 54), (8, 57), (11, 56), (14, 54), (21, 55), (22, 59), (29, 60), (22, 61), (25, 65), (18, 62), (17, 57), (12, 56), (5, 59), (6, 62),
     (14, 68), (25, 71), (40, 67), (60, 69), (80, 73), (110, 76), (140, 73), (140, 50), (122, 39), (121, 30), (108, 20), (105, 10), (98, 16), (90, 22), (80, 12), (77, 8), (72, 20), (62, 25),
     (57, 26), (59, 22), (45, 13), (35, 28), (35, 36), (27, 37), (23, 37), (19, 41), (13, 45), (18, 40), (15, 38), (9, 44), (3, 43), (-1, 37)],
    [(-5, 50), (1, 51), (0, 53), (-2, 57), (-5, 58.5), (-5, 55), (-3, 53)], [(-10, 52), (-6, 52), (-6, 55), (-9, 54)], [(-23, 64), (-14, 64.5), (-15, 66.5), (-22, 66)],
    [(44, -25), (47, -25), (50, -15), (44, -17)], [(-45, 60), (-22, 70), (-18, 80), (-60, 82), (-55, 70)], [(-35, -6), (-39, -15), (-48, -27), (-58, -38), (-70, -30), (-80, -5), (-77, 8), (-60, 9), (-50, 1)],
    [(-55, 48), (-65, 45), (-75, 38), (-81, 27), (-95, 29), (-100, 50), (-80, 62), (-62, 58)],
]

def browser():
    i = Icon()
    cx, cy, r, lon0, lat0 = 24, 23, 20, math.radians(8), math.radians(24)
    ball = ellipse(cx, cy, r, r)
    i.shadow(ball, 1.2, 2.2, 1.6, .5)
    u, v = (X - cx) / r, (cy - Y) / r
    z = np.sqrt(np.clip(1 - u * u - v * v, 0, 1))
    lat = np.degrees(np.arcsin(np.clip(z * math.sin(lat0) + v * math.cos(lat0), -1, 1)))
    lon = np.degrees(lon0 + np.arctan2(u, z * math.cos(lat0) - v * math.sin(lat0)))
    flat = Image.new("L", (3600, 1800), 0)                                    # a flat map, bent onto the ball
    for p in LAND: ImageDraw.Draw(flat).polygon([((x + 180) * 10, (90 - y) * 10) for x, y in p], fill=255)
    flat = np.asarray(flat.filter(ImageFilter.GaussianBlur(5)), float) / 255
    row = np.clip((90 - lat) * 10, 0, 1799).astype(int)
    land = flat[row, ((lon + 180) * 10).astype(int) % 3600][..., None]
    ground = mix((lat + 35) / 105, 0x4C8C30, 0x2E7A28, 0xD0B060, 0xB8A058, 0x4C9038, 0x3C7C34, 0xE8F0F0)
    sea = mix(1 - z, 0x2E86E0, 0x1C60C0, 0x0C3080)
    clouds = np.clip(np.sin(np.radians(lon * 3.1 + 25 * np.sin(np.radians(lat * 4)))) * np.sin(np.radians(lat * 6.3 + 14 * np.sin(np.radians(lon * 2.7)))) * 2.4 - 1.35, 0, 1)[..., None] * .75
    ice = np.clip((np.abs(lat) - 74) / 5, 0, 1)[..., None]
    color = sea * (1 - land) + ground * land
    color = color * (1 - ice) + 250 * ice
    color = color * (1 - clouds) + 255 * clouds
    light = np.clip(.30 + .95 * (-.5 * u + .55 * v + .67 * z), .22, 1.15)[..., None]
    i.paint(ball, color * light)
    rim = np.clip((np.hypot(u, v) - .80) / .2, 0, 1) ** 2 * np.clip(.65 - .5 * u + .5 * v, 0, 1)
    i.paint(both(ball, Image.fromarray((rim * 255).astype("uint8"))), 0xA8DCFF, .75)
    i.paint(both(ball, soft(ellipse(16.5, 13.5, 6, 4), 2.2)), 0xFFFFFF, .5)
    return i

def calculator():
    i = Icon()
    body = rounded(8, 3, 40, 45, 4)
    i.shadow(body, 1, 2, 1.5, .5)
    i.paint(body, mix((X * .4 + Y - 6) / 46, 0x7C8698, 0x4A5264, 0x2C3240))
    i.bevel(body, .6, .4)
    glass = rounded(12, 7.5, 36, 16.5, 1.5)
    i.paint(glass, mix((Y - 7) / 10, 0xB8D4A8, 0xDCEEC8))
    i.bevel(glass, .1, .5)
    for a, b in (((25.5, 10), (25.5, 14)), ((32.5, 10), (32.5, 14)), ((29, 9.8), (29, 9.8)), ((29, 14.2), (29, 14.2))): i.paint(line([a, b], 1.4), 0x28381C)
    for r in range(4):
        for c in range(4):
            x, y = 12 + c * 6.2, 20 + r * 6
            key = rounded(x, y, x + 5.2, y + 4.8, 1.1)
            i.shadow(key, .3, .6, .4, .5)
            i.paint(key, mix((Y - y) / 5, *((0xFFC060, 0xE88818) if c == 3 else (0xFFFFFF, 0xC8D0DC))))
    return i

def tasks():
    i = Icon()
    body = rounded(3, 6, 45, 42, 4)
    i.shadow(body, .8, 1.8, 1.4, .5)
    i.paint(body, mix((Y - 6) / 36, 0xF4F7FC, 0xB8C2D2))
    i.bevel(body, .8, .35)
    glass = rounded(6.5, 9.5, 41.5, 38.5, 2)
    i.paint(glass, mix((Y - 9) / 30, 0x0C2A30, 0x0A1820))
    for v in range(12, 42, 5): i.paint(both(glass, line([(v, 9), (v, 39)], .35)), 0x40A090, .35)
    for v in range(14, 39, 5): i.paint(both(glass, line([(6, v), (42, v)], .35)), 0x40A090, .35)
    wave = [(6.5, 31), (12, 29), (16, 31), (20, 16), (24, 34), (28, 22), (32, 27), (36, 19), (41.5, 23)]
    i.paint(both(glass, poly(*wave, (41.5, 40), (6.5, 40))), 0x30D890, .28)
    i.paint(both(glass, soft(line(wave, 2.6), .8)), 0x40F0A0, .6)
    i.paint(both(glass, line(wave, 1.5)), 0x8CFFC8)
    i.paint(both(glass, poly((6, 9), (30, 9), (16, 39), (6, 39))), 0xFFFFFF, .07)
    return i

def clock():
    i = Icon()
    case = ellipse(24, 23.5, 20.5, 20.5)
    i.shadow(case, 1, 2, 1.5, .5)
    i.paint(case, mix((X + Y - 14) / 68, 0xF8FAFD, 0xA8B2C2, 0x5A6476))
    i.bevel(case, .7, .4)
    dial = ellipse(24, 23.5, 17, 17)
    i.paint(dial, mix((X + Y - 20) / 56, 0xFFFFFF, 0xE2E8F2))
    i.paint(cut(dial, soft(moved(dial, .8, 1.2), .8)), 0, .35)
    for k in range(12):
        a = k * math.pi / 6
        far, near = 15, 12 if k % 3 == 0 else 13.4
        i.paint(line([(24 + near * math.sin(a), 23.5 - near * math.cos(a)), (24 + far * math.sin(a), 23.5 - far * math.cos(a))], 1.7 if k % 3 == 0 else .9), 0x303848)
    hands = ImageChops.lighter(line([(24, 23.5), (17.2, 17.8)], 2.5), line([(24, 23.5), (32.8, 15)], 1.8))
    i.shadow(hands, .6, .9, .5, .4)
    i.paint(hands, 0x20283A)
    i.paint(line([(21.8, 19), (28.5, 35)], .8), 0xE83030)
    i.paint(ellipse(24, 23.5, 1.9, 1.9), 0xE83030)
    return i

def mines():
    i = Icon()
    spikes = mask(lambda d: None)
    for k in range(8):
        a = k * math.pi / 4 + .2
        spikes = ImageChops.lighter(spikes, line([(24, 25), (24 + 19 * math.sin(a), 25 - 19 * math.cos(a))], 3.6))
    ball = ellipse(24, 25, 14, 14)
    i.shadow(ImageChops.lighter(ball, spikes), 1, 2, 1.5, .5)
    i.paint(spikes, mix((X + Y - 14) / 60, 0x8890A0, 0x30343E))
    i.paint(ball, mix(np.hypot(X - 18.5, Y - 18.5) / 26, 0x8A93A8, 0x3E4454, 0x14161E))
    i.paint(soft(ellipse(18.5, 19, 3.6, 2.6), .7), 0xFFFFFF, .75)
    i.paint(ellipse(28.5, 29.5, 2.6, 2.6), 0x701010)
    i.paint(ellipse(28.3, 29.3, 2, 2), 0xFF4838)
    return i

def blocks():
    i = Icon()
    for x, y, c, dark in ((4, 31, 0xF0C838, 0xA07C08), (17.5, 31, 0xF0C838, 0xA07C08), (31, 31, 0xF07048, 0x98300C), (31, 17.5, 0xF07048, 0x98300C), (4, 17.5, 0x58C858, 0x187018), (17.5, 4, 0x58A0F8, 0x1848A0)):
        b = rounded(x, y, x + 13, y + 13, 2)
        i.shadow(b, .8, 1.4, 1, .45)
        i.paint(b, mix((X - x + Y - y) / 26, c, c, dark))
        i.bevel(b, .75, .4, .9)
        i.paint(both(b, soft(ellipse(x + 4, y + 3.6, 3, 1.6), .7)), 0xFFFFFF, .5)
    return i

def todo():
    i = Icon()
    board = rounded(7, 6, 41, 45, 3.5)
    i.shadow(board, .8, 1.6, 1.4, .5)
    i.paint(board, mix((Y - 6) / 39, 0xD09050, 0x8C5424))
    i.bevel(board, .6, .4)
    i.paint(rounded(10.5, 10, 37.5, 42, 1), mix((Y - 10) / 32, 0xFFFFFF, 0xE4E9F2))
    i.paint(rounded(17, 3, 31, 11, 2.5), mix((Y - 3) / 8, 0xE0E5EE, 0x808A9C))
    for y in (18, 26.5, 35):
        i.paint(line([(24, y), (34, y)], 2), 0x8A96AC)
        i.paint(cut(rounded(13, y - 3, 19, y + 3, 1), rounded(14, y - 2, 18, y + 2, .5)), 0x8A96AC)
    for y in (18, 26.5): i.paint(line([(13.5, y - .5), (16, y + 2.4), (20.5, y - 4)], 2.2), 0x1EA050)
    return i

def planner():
    i = Icon()
    page = rounded(5, 7, 43, 44, 4)
    i.shadow(page, .8, 1.6, 1.4, .5)
    i.paint(page, mix((Y - 7) / 37, 0xFFFFFF, 0xD8DFEB))
    i.paint(both(page, rounded(5, 0, 43, 17, 0)), mix((Y - 7) / 10, 0xF06058, 0xB82028))
    i.bevel(page, .5, .3)
    for x in (14, 34): i.paint(line([(x, 4.5), (x, 10.5)], 3), 0x505A6E)
    for k in range(12):
        x, y = 10 + k % 4 * 7.6, 21 + k // 4 * 7.4
        i.paint(rounded(x, y, x + 5.4, y + 5, 1), 0x2F6FE0 if k == 6 else 0xA4AFC4)
    return i

def sheet():
    i = Icon()
    page = rounded(5, 6, 43, 43, 3.5)
    i.shadow(page, .8, 1.6, 1.4, .5)
    i.paint(page, mix((Y - 6) / 37, 0xFFFFFF, 0xDCE3EE))
    i.paint(both(page, ImageChops.lighter(rounded(5, 0, 43, 14, 0), rounded(0, 6, 14, 43, 0))), mix((X + Y - 11) / 70, 0x4CC070, 0x147038))
    for k in (22, 30, 37): i.paint(both(page, line([(5, k), (43, k)], .9)), 0x8A96AC)
    for k in (23.5, 33.5): i.paint(both(page, line([(k, 6), (k, 43)], .9)), 0x8A96AC)
    i.paint(both(page, rounded(24, 22.5, 33, 29.5, 0)), 0x2F6FE0, .85)
    i.bevel(page, .5, .3)
    return i

def weather():
    i = Icon()
    for k in range(12):
        a = k * math.pi / 6
        i.paint(line([(19 + 15 * math.cos(a), 18 + 15 * math.sin(a)), (19 + 18 * math.cos(a), 18 + 18 * math.sin(a))], 2.4), 0xFFC020)
    ball = ellipse(19, 18, 11.5, 11.5)
    i.paint(ball, mix((X + Y - 14) / 46, 0xFFF0A0, 0xFFC020, 0xF08C10))
    cloud = ImageChops.lighter(ImageChops.lighter(ellipse(18, 35, 8.5, 8), ellipse(28, 30, 10.5, 10.5)), ImageChops.lighter(ellipse(38, 35, 7.5, 7.5), rounded(18, 33, 38, 43, 0)))
    i.shadow(cloud, .6, 1.4, 1.2, .45)
    i.paint(cloud, mix((Y - 20) / 23, 0xFFFFFF, 0xF4F7FC, 0xB4C4DC))
    i.bevel(cloud, .5, .2)
    return i

def terminal():
    i = Icon()
    body = rounded(3, 7, 45, 41, 4)
    i.shadow(body, .8, 1.6, 1.4, .5)
    i.paint(body, mix((Y - 7) / 34, 0x4A5168, 0x262B3A))
    i.paint(rounded(5, 14, 43, 39, 2.5), mix((Y - 14) / 25, 0x10131C, 0x1A1F2E))
    for x, color in ((8.5, 0xFF6058), (13, 0xFFC030), (17.5, 0x30C848)): i.paint(ellipse(x, 10.6, 1.5, 1.5), color)
    i.paint(line([(11, 20), (17.5, 26), (11, 32)], 3), 0x7EE787)
    i.paint(line([(21, 33), (31, 33)], 3), 0xE6E9F0)
    i.bevel(body, .4, .3)
    return i

def program():
    i = Icon()
    body = rounded(5, 7, 43, 41, 3)
    i.shadow(body, .8, 1.6, 1.4, .5)
    i.paint(body, mix((Y - 7) / 34, 0xFFFFFF, 0xD8DEEA))
    i.paint(both(body, rounded(5, 0, 43, 15, 0)), mix((Y - 7) / 8, 0x6AA0FF, 0x2C62D8))
    for y in (21, 27, 33): i.paint(line([(11, y), (37 if y < 33 else 28, y)], 2.4), 0x9AA8C0)
    return i

# The bar's signs: light, one color, thick lines that stay sharp when small
LIGHT, DIM, WARN = 0xE6E9F0, 0x8A90A2, 0xFF7B72

def search():
    i = Icon()
    i.paint(cut(ellipse(20, 20, 14, 14), ellipse(20, 20, 9.6, 9.6)), LIGHT)
    i.paint(line([(30.5, 30.5), (41, 41)], 5), LIGHT)
    return i

def network(color):
    i = Icon()                                                                # a screen and its cable
    i.paint(cut(rounded(3, 7, 41, 34, 3), rounded(7.5, 11.5, 36.5, 29.5, 0)), color)
    i.paint(rounded(19.5, 34, 24.5, 40, 0), color)
    i.paint(rounded(11, 38.5, 33, 43, 0), color)
    return i

def net_on():
    i = network(LIGHT)
    i.paint(ellipse(38, 36, 10, 10), 0x1A1D28)
    i.paint(ellipse(38, 36, 7.5, 7.5), 0x4CD070)
    return i

def cross(i):
    i.paint(ellipse(37, 36, 11, 11), 0x1A1D28)
    for a, b in (((31, 30), (43, 42)), ((43, 30), (31, 42))): i.paint(line([a, b], 4.6), WARN)
    return i

def net_off(): return cross(network(DIM))

def sound_off():
    i = Icon()
    i.paint(poly((3, 17), (12, 17), (24, 6), (24, 42), (12, 31), (3, 31)), DIM)
    return cross(i)

def battery():
    i = Icon()                                                                # there is one; how full is not known
    i.paint(cut(rounded(1, 12, 41, 37, 4), rounded(5.2, 16.2, 36.8, 32.8, 1)), LIGHT)
    i.paint(rounded(41.5, 19, 46.5, 30, 1.5), LIGHT)
    for x in (13, 21, 29): i.paint(ellipse(x, 24.5, 2.6, 2.6), LIGHT)
    return i

def mains():
    i = Icon()                                                                # a plug
    for x in (15, 29): i.paint(rounded(x, 3, x + 5, 16, 1.5), LIGHT)
    i.paint(rounded(9, 14, 40, 20, 2), LIGHT)
    i.paint(both(ellipse(24.5, 19, 13, 14), rounded(0, 19, 48, 48, 0)), LIGHT)
    i.paint(rounded(22, 30, 27, 46, 1), LIGHT)
    return i

def main():
    out = ['/* The desktop\'s icons. Made by tools/icons.py: change the drawings there. */', '#include "icons.h"', ""]
    apps, signs = (files, notepad, paint, snake, settings, browser, calculator, tasks, clock, mines, blocks, todo, planner, sheet, weather), (search, net_on, net_off, sound_off, battery, mains)
    wanted = [(d, 48) for d in apps] + [(d, 24) for d in apps + (terminal, program)] + [(d, 20) for d in signs]
    table, board, place = [], Image.new("RGBA", (15 * 202, 620), (26, 29, 40, 255)), [0, 0]
    for draw, size in wanted:
        name, tag = draw.__name__, "%s_%d" % (draw.__name__, size)
        small = draw().image.convert("RGBa").resize((size, size), Image.LANCZOS).convert("RGBA")
        few = small.quantize(255 if size == 48 else 63, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
        colors = np.array(few.getpalette("RGBA")).reshape(-1, 4)
        colors[colors[:, 3] < 8] = 0                                          # or a faint square is seen around it
        cells = np.asarray(few)
        shown = Image.fromarray(colors[cells].astype("uint8"), "RGBA")
        wide = size * 4 + 10
        if place[0] + wide > board.width: place = [0, place[1] + (200 if place[1] == 0 else 110)]
        board.alpha_composite(shown.resize((size * 4, size * 4), Image.NEAREST), tuple(place))
        place[0] += wide
        out += ["static const uint32_t %s_colors[] = {          /* AARRGGBB */" % tag]
        values = ["0x%02X%02X%02X%02X" % (a, r, g, b) for r, g, b, a in colors]
        out += ["    " + ", ".join(values[j:j + 12]) + "," for j in range(0, len(values), 12)] + ["};", "static const uint8_t %s_pixels[%d * %d] = {" % (tag, size, size)]
        out += ["    " + ",".join(map(str, row)) + "," for row in cells] + ["};", ""]
        table.append('    { "%s", %d, %s_colors, %s_pixels },' % (name, size, tag, tag))
    out += ["const icon_t icons[] = {"] + table + ["};", "const int icon_count = sizeof icons / sizeof icons[0];", ""]
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    open(os.path.join(root, "apps", "desktop", "aode", "desktop", "icons_data.c"), "w", newline="\n").write("\n".join(out))
    if len(sys.argv) > 1: board.convert("RGB").save(sys.argv[1])

if __name__ == "__main__":
    main()
