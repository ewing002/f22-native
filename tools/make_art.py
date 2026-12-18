"""The port's own pictures, all drawn by this script (nothing is taken from the game's artwork):
  make_art.py --pictures <folder>      <folder>/data/launcher_scene.bmp (background) and launcher_logo.bmp (logo, on black)
  make_art.py --ico <file.ico>         the exe's icon (16 ... 256 pixels)
  make_art.py --android <res folder>   mipmap-*/ic_launcher.png and ic_launcher_foreground.png (adaptive icon)
Needs Pillow and numpy (pip install pillow numpy)."""
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ORANGE = (240, 150, 40)


def jet_outline():
    """a stylised twin-tail fighter seen from above, nose up, units about +-110; returns the polygon"""
    right = [(0, -112), (5, -88), (9, -58), (14, -34), (21, -12), (74, 42), (78, 66), (44, 72), (30, 68),
             (48, 94), (44, 108), (27, 94), (15, 102), (11, 112)]
    left = [(-x, y) for x, y in reversed(right)]
    return right + left


def font(size, italic=True):
    for n in ("segoeuiz.ttf", "seguisbi.ttf", "arialbi.ttf", "DejaVuSans-BoldOblique.ttf"):
        for d in ("C:/Windows/Fonts/", "/usr/share/fonts/truetype/dejavu/", ""):
            try:
                return ImageFont.truetype(d + n, size)
            except OSError:
                pass
    return ImageFont.load_default()


def jet(size, angle=0.0, light=1.0):
    """the jet as an RGBA picture (size x size), shaded: lit from the upper left"""
    s = 4
    n = size * s
    mask = Image.new("L", (n, n), 0)
    k = n / 270.0
    pts = [(n / 2 + x * k, n / 2 + y * k) for x, y in jet_outline()]
    ImageDraw.Draw(mask).polygon(pts, fill=255)
    # shading: a horizontal gradient across the body, brighter on the left, plus a lighter spine
    t = np.linspace(0, 1, n)[None, :, None]
    v = 70 + 90 * (1 - t) ** 1.2 * light
    arr = np.broadcast_to(v * np.array([0.92, 0.97, 1.08]), (n, n, 3))
    shade = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB")
    d = ImageDraw.Draw(shade)
    d.polygon([(n / 2 + x * k, n / 2 + y * k) for x, y in [(0, -108), (4, -60), (7, 30), (0, 100), (-7, 30), (-4, -60)]], fill=(150, 160, 175))
    d.ellipse([n / 2 - 7 * k, n / 2 - 70 * k, n / 2 + 7 * k, n / 2 - 22 * k], fill=(40, 70, 100))              # canopy
    d.line([(n / 2, n / 2 - 108 * k), (n / 2, n / 2 + 100 * k)], fill=(40, 48, 60), width=max(1, int(k)))      # centre line
    for sx in (-1, 1):                                                                                          # engines' glow
        cx = n / 2 + sx * 14 * k
        d.ellipse([cx - 5 * k, n / 2 + 100 * k, cx + 5 * k, n / 2 + 113 * k], fill=ORANGE)
    img = shade.convert("RGBA")
    img.putalpha(mask)
    edge = ImageChops.subtract(mask, mask.filter(ImageFilter.MinFilter(2 * s + 1)))             # a thin dark edge
    dark = Image.new("RGBA", (n, n), (15, 20, 30, 255))
    dark.putalpha(edge)
    img = Image.alpha_composite(img, dark)
    if angle:
        img = img.rotate(angle, resample=Image.BICUBIC)
    return img.resize((size, size), Image.LANCZOS)


def cloud_layer(w, h, seed, n, colour, alpha, ymin, ymax, scale):
    rnd = random.Random(seed)
    lay = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(lay)
    for _ in range(n):
        cx, cy = rnd.uniform(0, w), rnd.uniform(ymin, ymax) * h
        for _ in range(rnd.randint(5, 9)):
            rx, ry = rnd.uniform(0.05, 0.12) * w * scale, rnd.uniform(0.012, 0.03) * h * scale
            x, y = cx + rnd.uniform(-0.1, 0.1) * w * scale, cy + rnd.uniform(-0.02, 0.02) * h
            d.ellipse([x - rx, y - ry, x + rx, y + ry], fill=int(255 * alpha))
    lay = lay.filter(ImageFilter.GaussianBlur(h / 60))
    out = Image.new("RGBA", (w, h), colour + (0,))
    out.putalpha(lay)
    return out


def scene(w=1280, h=800):
    top, mid, low = (np.array(c, float) for c in ((10, 24, 56), (52, 92, 150), (236, 150, 84)))   # dusk: blue above, warm at the horizon
    t = np.linspace(0, 1, h)[:, None]
    sky = np.where(t < 0.55, top + (mid - top) * np.minimum(1, t / 0.55), mid + (low - mid) * (np.maximum(t - 0.55, 0) / 0.45) ** 1.5)
    img = Image.fromarray(np.clip(np.broadcast_to(sky[:, None, :], (h, w, 3)), 0, 255).astype(np.uint8), "RGB")
    glow = Image.new("RGB", (w, h), (0, 0, 0))                           # the setting sun on the right
    gd = ImageDraw.Draw(glow)
    for r, v in ((420, 14), (300, 22), (200, 36), (120, 70), (60, 160)):
        gd.ellipse([w * 0.78 - r, h * 0.70 - r, w * 0.78 + r, h * 0.70 + r], fill=(v, int(v * 0.62), int(v * 0.25)))
    img = ImageChops.add(img, glow.filter(ImageFilter.GaussianBlur(40)))
    img = img.convert("RGBA")
    img = Image.alpha_composite(img, cloud_layer(w, h, 3, 7, (255, 200, 150), 0.30, 0.40, 0.80, 1.0))
    img = Image.alpha_composite(img, cloud_layer(w, h, 8, 6, (110, 130, 175), 0.45, 0.10, 0.50, 1.2))
    # the ridges: three layers, farther ones lighter and bluer
    rnd = random.Random(11)
    for i, (base, amp, col) in enumerate(((0.80, 0.07, (60, 70, 110)), (0.86, 0.08, (34, 44, 74)), (0.93, 0.07, (14, 20, 36)))):
        ph = [rnd.uniform(0, 6.28) for _ in range(3)]
        pts = [(0, h)]
        for x in range(0, w + 8, 8):
            t = x / w * 6.28
            y = h * (base - amp * (0.5 * math.sin(t * 1.3 + ph[0]) + 0.3 * math.sin(t * 2.9 + ph[1]) + 0.2 * math.sin(t * 6.1 + ph[2])))
            pts.append((x, y))
        pts.append((w, h))
        lay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(lay).polygon(pts, fill=col + (255,))
        img = Image.alpha_composite(img, lay)
    # the jet, banking, with a soft shadow of light and two thin contrails
    size = int(h * 0.80)
    j = jet(size, angle=-24)
    ox, oy = int(w * 0.50), int(h * 0.04)
    trail = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    td = ImageDraw.Draw(trail)
    for sx in (-1, 1):
        a = math.radians(-24)
        x0 = ox + size / 2 + (sx * 14 * size / 270) * math.cos(a) - 105 * size / 270 * math.sin(a) * -1
        y0 = oy + size / 2 + 110 * size / 270 * math.cos(a)
        td.line([(x0, y0), (x0 + 420, y0 + 190)], fill=(255, 235, 215, 120), width=6)
    img = Image.alpha_composite(img, trail.filter(ImageFilter.GaussianBlur(5)))
    img.alpha_composite(j, (ox, oy))
    # the bottom left is darker (the launcher's status text stands there)
    fy, fx = np.mgrid[0:h, 0:w]
    fx, fy = fx / w, fy / h
    vig = Image.fromarray((255 * np.minimum(1, 0.55 * np.maximum(0, (fy - 0.45) / 0.55) * np.maximum(0, 1 - fx * 1.3) + 0.12)).astype(np.uint8), "L")
    dark = Image.new("RGBA", (w, h), (4, 8, 16, 0))
    dark.putalpha(vig)
    return Image.alpha_composite(img, dark).convert("RGB")


def logo(w=800, h=262):
    """the port's own name, F-22 NATIVE, on black (black is see-through in the launchers)"""
    s = 2
    img = Image.new("RGB", (w * s, h * s), (0, 0, 0))
    big, small = font(150 * s), font(46 * s)
    d = ImageDraw.Draw(img)
    bb = d.textbbox((0, 0), "F-22", font=big)                       # place everything by the real size of the letters
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    nat = "N A T I V E"
    nb = d.textbbox((0, 0), nat, font=small)
    gap = 14 * s
    total = th + gap + 5 * s + gap + (nb[3] - nb[1])
    y0 = (h * s - total) / 2
    x0 = (w * s - tw) / 2 - bb[0]
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).text((x0, y0 - bb[1]), "F-22", font=big, fill=255)
    t = (np.arange(img.size[1])[:, None] - y0) / th
    v = 238 - 125 * np.minimum(1, np.abs(t - 0.45) * 1.7)
    metal = Image.fromarray(np.clip(np.broadcast_to(v[:, :, None] * np.array([1, 1.02, 1.12]), (img.size[1], img.size[0], 3)), 0, 255).astype(np.uint8), "RGB")
    img.paste(metal, (0, 0), mask)
    ly = y0 + th + gap
    d.rectangle([x0 + bb[0], ly, x0 + bb[0] + tw, ly + 5 * s], fill=ORANGE)
    d.text(((w * s - (nb[2] - nb[0])) / 2 - nb[0], ly + 5 * s + gap - nb[1]), nat, font=small, fill=ORANGE)
    return img.resize((w, h), Image.LANCZOS)


def write_bmp(img, path):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    img.convert("RGB").save(path, "BMP")


def icon(size, adaptive=False):
    s = size
    if adaptive:                                    # only the jet, on a transparent layer, inside the safe area (66%)
        out = Image.new("RGBA", (s, s), (0, 0, 0, 0))
        j = jet(int(s * 0.62), angle=-30)
        out.alpha_composite(j, ((s - j.width) // 2, (s - j.height) // 2))
        return out
    fy, fx = np.mgrid[0:s, 0:s]
    r = np.minimum(1, np.hypot(fx - s * 0.7, fy - s * 0.8) / s * 1.2)[:, :, None]
    c0, c1 = np.array([236, 150, 84.]), np.array([14, 26, 46.])                    # warm glow in the corner, dark blue elsewhere
    bg = Image.fromarray(np.clip(c0 + (c1 - c0) * r, 0, 255).astype(np.uint8), "RGB")
    base = bg.convert("RGBA")
    j = jet(int(s * 0.80), angle=-30)
    base.alpha_composite(j, ((s - j.width) // 2, (s - j.height) // 2))
    return base


def rounded(img, r):
    m = Image.new("L", img.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius=int(img.width * r), fill=255)
    out = img.copy()
    out.putalpha(m)
    return out


def main():
    a = sys.argv[1:]
    if len(a) != 2 or a[0] not in ("--pictures", "--ico", "--android"):
        sys.exit(__doc__)
    if a[0] == "--pictures":
        write_bmp(scene(), os.path.join(a[1], "data", "launcher_scene.bmp"))
        write_bmp(logo(), os.path.join(a[1], "data", "launcher_logo.bmp"))
    elif a[0] == "--ico":
        big = icon(1024)
        big = rounded(big, 0.18)
        big.save(a[1], sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (24, 24), (16, 16)])
    else:
        for name, n in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
            d = os.path.join(a[1], "mipmap-" + name)
            os.makedirs(d, exist_ok=True)
            rounded(icon(n * 4), 0.22).resize((n, n), Image.LANCZOS).save(os.path.join(d, "ic_launcher.png"))
            icon(n * 4 * 108 // 48, True).resize((n * 108 // 48, n * 108 // 48), Image.LANCZOS).save(os.path.join(d, "ic_launcher_foreground.png"))


main()
