r"""The Cluster Missile's icon (nuke-fx\icons\cluster_missile.png, 61 x 39, the unit icon cell's
size): the game's Cruise Missile picture in olive drab with its red tip greyed, the casing open
behind the nose, and a fan of bomblets falling from it onto a row of small blasts.

    python make_cluster_icon.py <game folder>
"""
import os
import random
import sys

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "icons", "cluster_missile.png")
CELL = (5, 10)          # the Cruise Missile's cell of TEX_UNITS_0 (art\iface_units_01.tga)
STEP, SIZE = (62, 40), (61, 39)
SCALE = 8               # drawn large, then reduced


def main():
    game = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files (x86)\Steam\steamapps\common\Rise of Nations"
    page = Image.open(os.path.join(game, "art", "iface_units_01.tga")).convert("RGBA")
    x0, y0 = CELL[0] * STEP[0], CELL[1] * STEP[1]
    src = page.crop((x0, y0, x0 + SIZE[0], y0 + SIZE[1]))
    W, H = SIZE[0] * SCALE, SIZE[1] * SCALE
    big = src.resize((W, H), Image.BICUBIC)

    # olive drab body, the red tip grey: tint by brightness
    px = big.load()
    for y in range(H):
        for x in range(W):
            r, g, b, a = px[x, y]
            red = r - max(g, b) > 45
            lum = (r * 30 + g * 59 + b * 11) // 100
            if red:
                v = int(lum * 0.6) + 60
                px[x, y] = (v, v, v + 4, a)
            elif lum > 120 and abs(r - g) < 45 and abs(g - b) < 45:   # the white body
                px[x, y] = (int(lum * 0.50), int(lum * 0.52), int(lum * 0.42), a)
    big = ImageEnhance.Contrast(big).enhance(1.1)

    d = ImageDraw.Draw(big)
    rnd = random.Random(11)
    # blasts on the ground (bottom edge), drawn first so bomblets fall into them
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for i in range(4):
        cx = int(W * (0.10 + 0.22 * i + rnd.uniform(-0.03, 0.03)))
        cy = int(H * rnd.uniform(0.86, 0.97))
        rr = int(SCALE * rnd.uniform(3.0, 4.6))
        gd.ellipse((cx - rr * 1.6, cy - rr, cx + rr * 1.6, cy + rr), fill=(255, 120, 20, 170))
        gd.ellipse((cx - rr * 0.8, cy - rr * 0.6, cx + rr * 0.8, cy + rr * 0.5), fill=(255, 225, 120, 230))
    glow = glow.filter(ImageFilter.GaussianBlur(SCALE * 1.2))
    big = Image.alpha_composite(big, glow)
    d = ImageDraw.Draw(big)

    # the bomblets: from behind the nose (lower right part of the missile) fanning down and left
    ox, oy = int(W * 0.70), int(H * 0.62)
    for i in range(9):
        t = rnd.uniform(0.15, 1.0)
        ang_x = rnd.uniform(-0.62, 0.22)
        bx = int(ox + ang_x * W * t)
        by = int(oy + (H * 0.30) * t + rnd.uniform(-4, 4) * SCALE * 0.3)
        r = int(SCALE * rnd.uniform(1.5, 1.9))
        d.ellipse((bx - r, by - r, bx + r, by + r), fill=(22, 22, 18, 255), outline=(225, 215, 180, 255),
                  width=max(1, SCALE // 3))
        # a short streak above each one
        d.line((bx - int(ang_x * SCALE * 2), by - SCALE * 3, bx, by - r), fill=(210, 200, 170, 120), width=SCALE // 3)
    # the open casing: a dark gap with two bent-back flaps
    d.polygon([(ox - SCALE * 3, oy - SCALE * 2), (ox + SCALE * 2, oy - SCALE * 1), (ox - SCALE * 1, oy + SCALE * 3)],
              fill=(30, 28, 24, 255))
    small = big.resize(SIZE, Image.LANCZOS)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    small.save(OUT)
    big.save(os.path.join(HERE, "..", "icons", "cluster_missile_big.png"))
    print(OUT)


if __name__ == "__main__":
    main()
