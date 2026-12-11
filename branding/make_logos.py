# VI's logos, drawn here (VI Launcher's: "VI" over "AIO", the VI-AIO logo) (no picture taken from anywhere): a neon palm tree with "VI-SP" or "VI-MP"
# in neon letters. VI-MP's has a second, cyan neon and an "ONLINE" sign, so solo and online are told
# apart at a glance. Writes, into branding/out/:
#   vi-sp.png, vi-mp.png, vi-launcher.png (1024 px), vi-sp.ico, vi-mp.ico, vi-launcher.ico
#   (16..256 px), social-vi-sp.png, social-vi-mp.png and social-vi-aio.png (1280 x 640, GitHub's social preview).
# Needs Pillow and the Anton font (SIL Open Font License; only rendered into the pictures).
# Usage: python make_logos.py [path to Anton-Regular.ttf]
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
FONT = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/truetype/google-fonts/ofl/anton/Anton-Regular.ttf"

PINK = (255, 60, 170)
HOT = (255, 190, 230)
CYAN = (40, 220, 255)
ICE = (200, 250, 255)
NIGHT_TOP = (18, 10, 40)
NIGHT_BOTTOM = (48, 16, 70)


def background(w, h, glow_at=None, glow=(120, 30, 120)):
    img = Image.new("RGB", (w, h))
    px = img.load()
    cx, cy = glow_at or (w / 2, h / 2)
    r = max(w, h) * 0.6
    for y in range(h):
        t = y / max(1, h - 1)
        base = [NIGHT_TOP[i] + (NIGHT_BOTTOM[i] - NIGHT_TOP[i]) * t for i in range(3)]
        for x in range(w):
            d = math.hypot(x - cx, y - cy) / r
            k = max(0.0, 1.0 - d) ** 2 * 0.55
            px[x, y] = tuple(int(base[i] + glow[i] * k) for i in range(3))
    return img


def bezier(p0, p1, p2, n=40):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]) for t in (i / n for i in range(n + 1))]


def frond(crown, angle, length, droop, width):
    """A palm leaf outline: a smooth top edge, a jagged (cut) lower edge, as one closed line."""
    ax, ay = crown
    ca, sa = math.cos(angle), math.sin(angle)
    tip = (ax + ca * length, ay + sa * length + droop)
    ctrl = (ax + ca * length * 0.55, ay + sa * length * 0.55 - length * 0.28)
    top = bezier(crown, ctrl, tip)
    # The lower edge follows the top edge, pushed down, with notches.
    lower = []
    n = len(top)
    for i in range(n - 1, -1, -1):
        x, y = top[i]
        t = i / (n - 1)
        off = width * math.sin(math.pi * min(1.0, t * 1.1)) * (0.55 if (i // 4) % 2 else 1.0)
        lower.append((x, y + off))
    return top + lower + [top[0]]


def palm(draw, base, height, width_px, colour):
    """Trunk (two curved lines with rings) and seven fronds, as neon strokes."""
    bx, by = base
    crown = (bx + height * 0.10, by - height)
    lean = (bx + height * 0.16, by - height * 0.5)
    left = bezier((bx - height * 0.035, by), (lean[0] - height * 0.03, lean[1]), (crown[0] - height * 0.018, crown[1] + height * 0.02))
    right = bezier((bx + height * 0.035, by), (lean[0] + height * 0.03, lean[1]), (crown[0] + height * 0.018, crown[1] + height * 0.02))
    draw.line(left, fill=colour, width=width_px, joint="curve")
    draw.line(right, fill=colour, width=width_px, joint="curve")
    draw.line([left[0], right[0]], fill=colour, width=width_px)
    for i in range(4, len(left) - 3, 5):
        draw.line([left[i], right[i]], fill=colour, width=max(1, width_px * 2 // 3))
    L = height * 0.62
    for angle, droop, length in ((-2.75, 0.10, 0.9), (-2.2, -0.10, 0.85), (-1.62, -0.25, 0.55), (-1.05, -0.12, 0.85),
                                 (-0.42, 0.10, 0.92), (2.9, 0.42, 0.7), (0.25, 0.40, 0.72)):
        draw.line(frond(crown, angle, L * length, L * droop, L * 0.16), fill=colour, width=width_px, joint="curve")


def neon(size, paint, colour, core):
    """A neon sign: the strokes in white-hot core, inner glow and wide glow of `colour`."""
    w, h = size
    mask = Image.new("L", size, 0)
    paint(ImageDraw.Draw(mask))
    glow_wide = mask.filter(ImageFilter.GaussianBlur(max(w, h) / 40))
    glow_near = mask.filter(ImageFilter.GaussianBlur(max(w, h) / 160))
    layer = Image.new("RGB", size, (0, 0, 0))
    for m, c, gain in ((glow_wide, colour, 2.2), (glow_near, colour, 1.6), (mask, core, 1.0)):
        boosted = m.point(lambda v, g=gain: min(255, int(v * g)))
        layer = ImageChops.add(layer, ImageChops.multiply(Image.new("RGB", size, c), Image.merge("RGB", (boosted,) * 3)))
    return layer


def logo(kind, size=1024):
    """kind: 'sp', 'mp' or 'launcher'."""
    img = background(size, size, (size * 0.5, size * 0.42))
    stroke = max(2, size // 110)
    tree_h = size * (0.56 if kind == "launcher" else 0.40)
    base = (size * (0.30 if kind == "launcher" else 0.47), size * (0.88 if kind == "launcher" else 0.66))
    img = ImageChops.add(img, neon((size, size), lambda d: palm(d, base, tree_h, stroke, 255), PINK, HOT))
    font_px = int(size * (0.42 if kind == "launcher" else 0.2))
    font = ImageFont.truetype(FONT, font_px)
    text = {"sp": "VI-SP", "mp": "VI-MP", "launcher": "VI"}[kind]
    tw = font.getbbox(text)[2]
    ty = size * (0.36 if kind == "launcher" else 0.70)
    tx = (size - tw) / 2 if kind != "launcher" else size * 0.61

    def letters(d):
        d.text((tx, ty), text, font=font, fill=0, stroke_width=stroke, stroke_fill=255)

    colour, core = (CYAN, ICE) if kind == "mp" else (PINK, HOT)
    img = ImageChops.add(img, neon((size, size), letters, colour, core))
    if kind == "mp":
        # Online: radio waves from the crown, in cyan.
        cx, cy = base[0] + tree_h * 0.10, base[1] - tree_h

        def waves(d):
            for k in range(1, 4):
                r = size * 0.045 * k + size * 0.20
                d.arc([cx - r, cy - r, cx + r, cy + r], 300, 345, fill=255, width=stroke)
                d.arc([cx - r, cy - r, cx + r, cy + r], 195, 240, fill=255, width=stroke)

        img = ImageChops.add(img, neon((size, size), waves, CYAN, ICE))
    return img


def aio_icon(size=1024):
    """VI Launcher's icon: "VI" in pink over "AIO" in cyan, big, a neon palm behind (the VI-AIO logo)."""
    img = background(size, size, (size * 0.5, size * 0.5))
    stroke = max(2, size // 110)
    faint = neon((size, size), lambda d: palm(d, (size * 0.24, size * 0.98), size * 0.62, stroke, 255), PINK, HOT)
    img = ImageChops.add(img, faint.point(lambda v: v * 45 // 100))
    # The two lines fill the square: "VI" over the top half, "AIO" under it (glyph boxes, not the font's line).
    for text, top, px, colour, core in (("VI", 0.06, 0.40, PINK, HOT), ("AIO", 0.52, 0.34, CYAN, ICE)):
        font = ImageFont.truetype(FONT, int(size * px))
        box = font.getbbox(text)
        x = (size - (box[2] - box[0])) / 2 - box[0]
        y = size * top - box[1]

        def letters(d, text=text, font=font, x=x, y=y):
            d.text((x, y), text, font=font, fill=0, stroke_width=stroke * 2, stroke_fill=255)

        img = ImageChops.add(img, neon((size, size), letters, colour, core))
    return img


def social(kind):
    w, h = 1280, 640
    img = background(w, h, (w * 0.3, h * 0.5))
    stroke = 6
    base = (w * 0.24, h * 0.94)
    img = ImageChops.add(img, neon((w, h), lambda d: palm(d, base, h * 0.6, stroke, 255), PINK, HOT))
    big = ImageFont.truetype(FONT, 170)
    small = ImageFont.truetype(FONT, 46)
    title = {"sp": "VI-SP", "mp": "VI-MP", "aio": "VI-AIO"}[kind]
    line = {"sp": "SOLO  •  ON PC", "mp": "ONLINE  •  COMMUNITY SERVERS", "aio": "SOLO + ONLINE  •  ALL IN ONE"}[kind]
    colour, core = (CYAN, ICE) if kind == "mp" else (PINK, HOT)
    img = ImageChops.add(img, neon((w, h), lambda d: d.text((w * 0.48, h * 0.18), title, font=big, fill=0, stroke_width=6, stroke_fill=255), colour, core))
    d = ImageDraw.Draw(img)
    d.text((w * 0.485, h * 0.62), line, font=small, fill=(250, 220, 245))
    return img


def main():
    os.makedirs(OUT, exist_ok=True)
    sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    for kind, name in (("sp", "vi-sp"), ("mp", "vi-mp"), ("launcher", "vi-launcher")):
        img = aio_icon() if kind == "launcher" else logo(kind)
        img.save(os.path.join(OUT, name + ".png"))
        img.save(os.path.join(OUT, name + ".ico"), sizes=sizes)
    for kind in ("sp", "mp", "aio"):
        social(kind).save(os.path.join(OUT, "social-vi-" + kind + ".png"))


if __name__ == "__main__":
    main()
