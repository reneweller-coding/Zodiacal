"""Draws Zodiacal's pictures in code: the panel's backdrop (Plugin/Resources/backdrop.jpg) and the icon
(Deploy/zodiacal.png, Deploy/zodiacal.ico).

The backdrop is the sky an hour before dawn: stars, a dark horizon, and the zodiacal light -- a faint cone leaning up
from where the sun will rise, sunlight scattered by the dust of the solar system. The icon is the logo of the panel
(Theme.cpp's drawLogo): the cone made of grains above a horizon line, in a rounded square.

    python Deploy/make_art.py
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))


def backdrop(w=1920, h=1080):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    # the sky: deep blue-black, a little lighter towards the horizon
    t = y / h
    sky = np.zeros((h, w, 3), np.float32)
    sky[..., 0] = 6 + 10 * t ** 2
    sky[..., 1] = 8 + 13 * t ** 2
    sky[..., 2] = 16 + 26 * t ** 2
    # the zodiacal light: a cone from a point below the horizon, leaning right, Gaussian across, fading up
    ox, oy = 0.62 * w, 1.08 * h
    ang = math.radians(-62)          # its axis, from the horizontal
    ax, ay = math.cos(ang), math.sin(ang)
    dx, dy = x - ox, y - oy
    along = dx * ax + dy * ay
    across = -dx * ay + dy * ax
    width = 0.10 * w + 0.32 * np.maximum(along, 0)
    cone = np.exp(-(across / np.maximum(width, 1)) ** 2 * 2.2) * np.exp(-np.maximum(along, 0) / (0.75 * h))
    cone *= (along > 0)
    light = np.array([62, 46, 24], np.float32)
    sky += cone[..., None] * light
    # stars
    rnd = random.Random(1611)
    img = Image.fromarray(np.clip(sky, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(img)
    for _ in range(2600):
        sx, sy = rnd.random() * w, rnd.random() ** 1.3 * h * 0.85
        b = rnd.random() ** 3
        c = int(70 + 185 * b)
        r = 0.6 + 1.4 * b
        tint = rnd.choice([(c, c, c), (c, int(c * 0.93), int(c * 0.82)), (int(c * 0.85), int(c * 0.9), c)])
        d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=tint)
    # dust in the cone: faint grains
    for _ in range(9000):
        a = rnd.random() ** 1.5 * 0.9 * h
        s = rnd.gauss(0, 0.10 * w + 0.32 * a) * 0.55
        px = ox + ax * a - ay * s
        py = oy + ay * a + ax * s
        if 0 <= px < w and 0 <= py < h:
            v = int(60 + 90 * rnd.random() * math.exp(-a / (0.8 * h)))
            d.point((px, py), fill=(v, int(v * 0.85), int(v * 0.6)))
    img = img.filter(ImageFilter.GaussianBlur(0.6))
    # the horizon: low hills in silhouette
    d = ImageDraw.Draw(img)
    pts = [(0, h)]
    for i in range(0, w + 40, 40):
        hy = 0.9 * h - 22 * math.sin(i / 310.0) - 14 * math.sin(i / 97.0 + 1.3) - 30 * math.exp(-((i - 0.3 * w) / 260) ** 2)
        pts.append((i, hy))
    pts.append((w, h))
    d.polygon(pts, fill=(4, 5, 9))
    return img


def logo(size):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rad = size * 0.2
    d.rounded_rectangle([0, 0, size - 1, size - 1], radius=rad, fill=(10, 13, 22, 255))
    rnd = random.Random(2026)
    horizon = 0.8 * size
    count = 140 if size >= 64 else 60
    for _ in range(count):
        hgt = rnd.random() ** 1.6
        spread = (0.32 - 0.24 * hgt) * (rnd.random() * 2 - 1)
        x = (0.40 + 0.26 * hgt + spread) * size
        y = horizon - 0.66 * hgt * size
        s = max(1.0, (0.04 - 0.022 * hgt) * size * (0.6 + 0.8 * rnd.random()))
        warm = (242, 194, 122)
        cold = (185, 198, 255)
        c = tuple(int(warm[k] + (cold[k] - warm[k]) * hgt) for k in range(3))
        d.ellipse([x - s / 2, y - s / 2, x + s / 2, y + s / 2], fill=c + (int(255 * (0.9 - 0.5 * hgt)),))
    lw = max(1, int(0.035 * size))
    d.line([(0.1 * size, horizon), (0.9 * size, horizon)], fill=(242, 194, 122, 210), width=lw)
    return img


def main():
    res = os.path.join(ROOT, "Plugin", "Resources")
    os.makedirs(res, exist_ok=True)
    backdrop().save(os.path.join(res, "backdrop.jpg"), quality=88)
    big = logo(512)
    big.save(os.path.join(HERE, "zodiacal.png"))
    sizes = [16, 24, 32, 48, 64, 128, 256]
    imgs = [logo(s) for s in sizes]
    imgs[-1].save(os.path.join(HERE, "zodiacal.ico"), sizes=[(s, s) for s in sizes], append_images=imgs[:-1])
    print("backdrop, png and ico written")


if __name__ == "__main__":
    main()
