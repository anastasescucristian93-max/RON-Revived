r"""The map pictures of the game setup (the user, 2026-11-28): a square picture of the chosen
Map Style in the rules panel, right of the major rules, drawn by the plugin (setup_layout.c).

The game has no picture of a map style bigger than its 50 x 18 combo icons, and its maps are made
at random when the game starts, so these are drawn here: a stylised top-down map per style
(land, water, rivers, desert, forest, mountains as the style's description has them), shaded by a
height field lit from the upper right, as the game's light falls.

    art\revived\map_styles.tga   CELL x CELL pictures, COLS per row, in the rules.xml order of
                                  "mapstyles" (0 Random ... 22 British Isles), then 23 for any
                                  other choice (a custom map or scenario file)
    tex_lines()                  the IFACETEX "rr_map_<i>" lines for setupwin.xml's SETUPWIN block

    python build_map_styles.py <out mod_override>
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ATLAS = "art\\revived\\map_styles.tga"
CELL = 200          # picture size; the setup shows it at about 150 layout units
PAD = 4             # gap between cells, so filtering never picks up a neighbour
COLS = 5
SIZE = 1024
STYLES = ["Random", "Random Land Map", "Random Sea Map", "Secret Random", "Secret Random Land",
          "Secret Random Sea", "Old World", "Great Sahara", "Amazon Rainforest", "Himalayas",
          "Southwest Mesa", "African Watering Hole", "Mediterranean", "Australian Outback",
          "Great Lakes", "Warring States", "New World", "Colonial Powers", "East Indies",
          "East Meets West", "Atlantic Sea Power", "Nile Delta", "British Isles", "Other"]

N = CELL
Y, X = np.mgrid[0:N, 0:N].astype(np.float32) / (N - 1)   # 0..1, y down

DEEP = (30, 62, 112)
SHALLOW = (58, 112, 158)
SAND = (214, 192, 136)
GRASS = (104, 144, 64)
MEADOW = (132, 160, 76)
FOREST = (54, 98, 44)
JUNGLE = (30, 84, 38)
DESERT = (218, 182, 112)
DUNE = (232, 202, 132)
DRY = (176, 146, 84)
OUTBACK = (192, 112, 60)
SAVANNA = (186, 166, 88)
ROCK = (128, 118, 104)
SNOW = (238, 240, 246)
MESA = (172, 88, 50)
CANYON = (120, 58, 36)


def noise(seed, octaves=5, base=4, persistence=0.5):
    """fbm value noise, 0..1"""
    rng = np.random.default_rng(seed)
    out = np.zeros((N, N), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        g = base * 2 ** o
        grid = rng.random((g + 1, g + 1)).astype(np.float32)
        img = Image.fromarray(grid).resize((N, N), Image.BICUBIC)
        out += amp * np.asarray(img, np.float32)
        total += amp
        amp *= persistence
    out /= total
    return (out - out.min()) / (out.max() - out.min() + 1e-6)


def blob(cx, cy, rx, ry, angle=0.0):
    """1 at the centre of an ellipse, 0 at its edge and outside (smooth)"""
    c, s = math.cos(angle), math.sin(angle)
    dx, dy = X - cx, Y - cy
    u = (dx * c + dy * s) / rx
    v = (-dx * s + dy * c) / ry
    return np.clip(1 - np.sqrt(u * u + v * v), 0, 1)


def path_dist(points):
    """distance (0..1 units) from each pixel to a polyline"""
    d = np.full((N, N), 9.0, np.float32)
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        vx, vy = x1 - x0, y1 - y0
        L2 = vx * vx + vy * vy + 1e-9
        t = np.clip(((X - x0) * vx + (Y - y0) * vy) / L2, 0, 1)
        px, py = x0 + t * vx, y0 + t * vy
        d = np.minimum(d, np.sqrt((X - px) ** 2 + (Y - py) ** 2))
    return d


def wobble(points, seed, amount=0.03, steps=6):
    """a polyline with its segments split and jittered, so rivers meander"""
    rng = np.random.default_rng(seed)
    out = []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        for i in range(steps):
            t = i / steps
            out.append((x0 + (x1 - x0) * t + rng.normal(0, amount), y0 + (y1 - y0) * t + rng.normal(0, amount)))
    out.append(points[-1])
    return out


def lerp(a, b, t):
    t = t[..., None]
    return np.asarray(a, np.float32) * (1 - t) + np.asarray(b, np.float32) * t


def paint(land, height, biome, water_tint=None):
    """land: 0..1 (>0.5 land); height: 0..1 relief; biome: RGB float array for the land"""
    shore = np.clip((land - 0.5) / 0.03, 0, 1)
    depth = np.clip((0.5 - land) / 0.25, 0, 1)
    water = lerp(SHALLOW, DEEP, depth)
    if water_tint is not None:
        water = water * 0.7 + np.asarray(water_tint, np.float32) * 0.3
    beach = np.clip(1 - (land - 0.5) / 0.035, 0, 1) * (land > 0.5)
    ground = biome * (1 - beach[..., None] * 0.6) + np.asarray(SAND, np.float32) * beach[..., None] * 0.6
    img = water * (1 - shore[..., None]) + ground * shore[..., None]
    # relief: light from the upper right (right-facing slopes lit)
    h = height * (land > 0.5) * 6.0
    gy, gx = np.gradient(h)
    light = np.clip(1.0 + (gx * -0.7 + gy * 0.7) * 4.0, 0.55, 1.35)
    img = img * light[..., None]
    # a little grain, so large areas do not look flat
    grain = (noise(991, octaves=2, base=64) - 0.5) * 14
    img = img + grain[..., None]
    return np.clip(img, 0, 255).astype(np.uint8)


def mix(*pairs):
    """biome from (weight array, colour) pairs, normalised"""
    total = sum(w for w, _ in pairs) + 1e-6
    out = np.zeros((N, N, 3), np.float32)
    for w, c in pairs:
        out += (w / total)[..., None] * np.asarray(c, np.float32)
    return out


def green_biome(seed, forest=0.55):
    n = noise(seed + 1, base=5)
    f = np.clip((n - forest) / 0.08, 0, 1)
    m = noise(seed + 2, base=3)
    return lerp(GRASS, MEADOW, m) * (1 - f[..., None]) + np.asarray(FOREST, np.float32) * f[..., None]


def mountains(seed, land, amount=0.72):
    n = noise(seed + 3, base=6)
    return np.clip((n - amount) / 0.12, 0, 1) * (land > 0.55)


def with_mountains(biome, mt, snow=True):
    rock = np.asarray(ROCK, np.float32)
    out = biome * (1 - mt[..., None]) + rock * mt[..., None]
    if snow:
        s = np.clip((mt - 0.6) / 0.3, 0, 1)
        out = out * (1 - s[..., None]) + np.asarray(SNOW, np.float32) * s[..., None]
    return out


# ---- the styles -----------------------------------------------------------------------------

def continent(seed, cx=0.5, cy=0.5, r=0.42, rough=0.22):
    return blob(cx, cy, r, r) + (noise(seed, base=4) - 0.5) * rough * 2 + 0.25


def old_world(s):
    land = np.maximum(blob(0.62, 0.38, 0.42, 0.26, 0.1), blob(0.40, 0.72, 0.18, 0.26)) + (noise(s, base=4) - 0.5) * 0.5 + 0.38
    land -= blob(0.48, 0.52, 0.18, 0.05) * 0.5   # an inland sea between them
    mt = mountains(s, land)
    biome = green_biome(s)
    desert = np.clip((Y - 0.55) / 0.1, 0, 1) * np.clip(1 - np.abs(X - 0.42) / 0.2, 0, 1)
    biome = biome * (1 - desert[..., None]) + np.asarray(DESERT, np.float32) * desert[..., None]
    return paint(land, noise(s + 9) + mt, with_mountains(biome, mt))


def great_sahara(s):
    land = np.full((N, N), 1.0, np.float32)
    land -= blob(0.5, -0.05, 0.9, 0.16) * 0.9            # a coast along the top
    dunes = 0.5 + 0.5 * np.sin((X * 7 + Y * 3 + noise(s, base=3) * 3) * math.pi * 2)
    biome = lerp(DESERT, DUNE, dunes * 0.3 + noise(s + 1) * 0.7)
    for cx, cy in ((0.3, 0.6), (0.7, 0.45), (0.55, 0.8)):
        oasis = blob(cx, cy, 0.05, 0.04)
        land -= np.clip(oasis * 3, 0, 1) * 0.6
        g = np.clip((blob(cx, cy, 0.1, 0.08) - 0.3) * 4, 0, 1)
        biome = biome * (1 - g[..., None]) + np.asarray(GRASS, np.float32) * g[..., None]
    return paint(np.clip(land, 0, 1), dunes * 0.12 + noise(s + 2) * 0.4, biome)


def amazon(s):
    land = np.full((N, N), 1.0, np.float32)
    river = path_dist(wobble([(-0.05, 0.45), (0.3, 0.55), (0.6, 0.4), (1.05, 0.55)], s, 0.035))
    trib = path_dist(wobble([(0.3, 1.05), (0.42, 0.75), (0.45, 0.5)], s + 1, 0.03))
    trib2 = path_dist(wobble([(0.75, -0.05), (0.7, 0.2), (0.72, 0.45)], s + 2, 0.03))
    w = np.minimum(river, np.minimum(trib + 0.008, trib2 + 0.008))
    land = np.where(w < 0.022, 0.42, 0.9).astype(np.float32)
    n = noise(s + 3, base=10)
    biome = lerp(JUNGLE, FOREST, n * 0.7)
    return paint(land, noise(s + 4, base=8) * 0.6, biome, water_tint=(96, 110, 70))


def himalayas(s):
    land = np.full((N, N), 1.0, np.float32)
    ridge = np.clip(1 - np.abs(Y - 0.45 - (noise(s, base=3) - 0.5) * 0.3) / 0.3, 0, 1)
    mt = np.clip(ridge * 1.2 * (0.5 + noise(s + 1, base=7)) - 0.25, 0, 1)
    biome = green_biome(s, 0.5)
    biome = with_mountains(biome, mt)
    river = path_dist(wobble([(-0.05, 0.85), (0.4, 0.8), (1.05, 0.9)], s + 2, 0.02))
    land = np.where(river < 0.014, 0.42, land).astype(np.float32)
    return paint(land, mt * 1.6 + noise(s + 3) * 0.3, biome)


def southwest_mesa(s):
    land = np.full((N, N), 1.0, np.float32)
    n = noise(s, base=4)
    plateau = (n > 0.55).astype(np.float32)
    plateau = np.asarray(Image.fromarray((plateau * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5)),
                         np.float32) / 255
    canyon = path_dist(wobble([(0.1, -0.05), (0.35, 0.4), (0.3, 0.7), (0.6, 1.05)], s + 1, 0.03))
    biome = lerp(DRY, MESA, plateau)
    c = np.clip(1 - canyon / 0.04, 0, 1)
    biome = biome * (1 - c[..., None]) + np.asarray(CANYON, np.float32) * c[..., None]
    land = np.where(canyon < 0.01, 0.42, land).astype(np.float32)
    return paint(land, plateau * 1.4 + noise(s + 2) * 0.2, biome)


def watering_hole(s):
    land = 1.0 - blob(0.5, 0.5, 0.17, 0.13) * 1.6 + (noise(s, base=6) - 0.5) * 0.25
    land = np.clip(land, 0, 1)
    biome = lerp(SAVANNA, DRY, noise(s + 1) * 0.8)
    g = np.clip((blob(0.5, 0.5, 0.3, 0.26) - 0.2) * 2, 0, 1)
    biome = biome * (1 - g[..., None]) + np.asarray(GRASS, np.float32) * g[..., None]
    trees = np.clip((noise(s + 2, base=16) - 0.72) / 0.05, 0, 1)
    biome = biome * (1 - trees[..., None] * 0.7) + np.asarray(FOREST, np.float32) * trees[..., None] * 0.7
    return paint(land, noise(s + 3) * 0.4, biome)


def mediterranean(s):
    land = 1.0 - blob(0.5, 0.52, 0.42, 0.24, 0.05) * 1.4 + (noise(s, base=5) - 0.5) * 0.45
    land += blob(0.42, 0.52, 0.06, 0.04) * 1.2 + blob(0.62, 0.48, 0.05, 0.03) * 1.2  # islands
    mt = mountains(s, land, 0.75)
    biome = lerp(MEADOW, DRY, np.clip(Y * 1.2 - 0.2, 0, 1))
    return paint(np.clip(land, 0, 1), noise(s + 1) + mt, with_mountains(biome, mt, snow=False))


def outback(s):
    land = blob(0.5, 0.5, 0.55, 0.5) * 1.6 + (noise(s, base=4) - 0.5) * 0.5
    biome = lerp(OUTBACK, DRY, noise(s + 1) * 0.7)
    coast = np.clip((0.95 - land) / 0.3, 0, 1)
    biome = biome * (1 - coast[..., None]) + np.asarray(GRASS, np.float32) * coast[..., None] * 0.6 + \
        np.asarray(OUTBACK, np.float32) * coast[..., None] * 0.4
    rock = blob(0.55, 0.5, 0.05, 0.03)
    biome = biome * (1 - np.clip(rock * 3, 0, 1)[..., None]) + np.asarray(MESA, np.float32) * np.clip(rock * 3, 0, 1)[..., None]
    return paint(np.clip(land, 0, 1), noise(s + 2) * 0.5 + rock * 2, biome)


def great_lakes(s):
    land = np.full((N, N), 1.0, np.float32)
    for cx, cy, rx, ry, a in ((0.3, 0.3, 0.16, 0.06, 0.3), (0.55, 0.42, 0.06, 0.16, 0.1),
                             (0.72, 0.62, 0.14, 0.05, -0.2), (0.4, 0.7, 0.12, 0.05, 0.1)):
        land -= np.clip(blob(cx, cy, rx, ry, a) * 3, 0, 1) * 0.6
    land += (noise(s, base=8) - 0.5) * 0.15
    biome = green_biome(s, 0.45)
    return paint(np.clip(land, 0, 1), noise(s + 1) * 0.5, biome)


def warring_states(s):
    land = np.full((N, N), 1.0, np.float32)
    r1 = path_dist(wobble([(-0.05, 0.3), (0.5, 0.35), (1.05, 0.28)], s, 0.03))
    r2 = path_dist(wobble([(-0.05, 0.72), (0.5, 0.65), (1.05, 0.75)], s + 1, 0.03))
    r3 = path_dist(wobble([(0.5, 0.35), (0.48, 0.65)], s + 2, 0.02))
    w = np.minimum(np.minimum(r1, r2), r3)
    land = np.where(w < 0.016, 0.42, land).astype(np.float32)
    mt = mountains(s, land, 0.75)
    biome = green_biome(s, 0.6)
    return paint(land, noise(s + 3) * 0.5 + mt, with_mountains(biome, mt))


def new_world(s):
    land = np.maximum(blob(0.38, 0.28, 0.3, 0.22, 0.4), blob(0.62, 0.74, 0.2, 0.24, 0.3)) * 1.6
    land += blob(0.5, 0.5, 0.04, 0.06) * 1.2 + (noise(s, base=4) - 0.5) * 0.5 + 0.1
    mt = np.clip(1 - np.abs(X - 0.22 - Y * 0.35) / 0.06, 0, 1) * np.clip((noise(s + 1, base=6) - 0.35) / 0.2, 0, 1) * 0.8 * (land > 0.6)
    biome = green_biome(s, 0.5)
    jungle = np.clip((Y - 0.55) * 3, 0, 1)
    biome = biome * (1 - jungle[..., None]) + np.asarray(JUNGLE, np.float32) * jungle[..., None]
    return paint(np.clip(land, 0, 1), noise(s + 2) * 0.4 + mt, with_mountains(biome, mt))


def colonial_powers(s):
    land = blob(0.68, 0.5, 0.34, 0.5) * 1.8 + (noise(s, base=4) - 0.5) * 0.5
    for cx, cy, r in ((0.18, 0.2, 0.07), (0.15, 0.55, 0.06), (0.25, 0.82, 0.07), (0.35, 0.4, 0.04)):
        land += blob(cx, cy, r, r * 0.8) * 1.6
    biome = green_biome(s, 0.5)
    return paint(np.clip(land, 0, 1), noise(s + 1) * 0.6, biome)


def east_indies(s):
    land = np.zeros((N, N), np.float32)
    rng = np.random.default_rng(s)
    for _ in range(14):
        cx, cy = rng.uniform(0.1, 0.9, 2)
        land += blob(cx, cy, rng.uniform(0.05, 0.13), rng.uniform(0.03, 0.07), rng.uniform(0, 3)) * 1.6
    land += (noise(s, base=6) - 0.5) * 0.35
    biome = lerp(JUNGLE, GRASS, noise(s + 1) * 0.6)
    return paint(np.clip(land, 0, 1), noise(s + 2) * 0.6, biome)


def east_meets_west(s):
    strait = np.abs(X - 0.5 - (noise(s, base=3) - 0.5) * 0.25)
    land = np.clip(strait / 0.07, 0, 1) * 0.9 + (noise(s + 1, base=6) - 0.5) * 0.2
    left = np.asarray(green_biome(s, 0.55))
    right = lerp(DRY, SAVANNA, noise(s + 2))
    t = np.clip((X - 0.5) * 20, 0, 1)
    biome = left * (1 - t[..., None]) + right * t[..., None]
    return paint(np.clip(land, 0, 1), noise(s + 3) * 0.5, biome)


def atlantic(s):
    land = np.clip((np.abs(X - 0.5) - 0.24 + (noise(s, base=4) - 0.5) * 0.22) / 0.1, 0, 1) * 0.9
    land += blob(0.5, 0.35, 0.04, 0.03) * 1.5
    biome = green_biome(s, 0.5)
    return paint(np.clip(land, 0, 1), noise(s + 1) * 0.5, biome)


def nile_delta(s):
    land = np.full((N, N), 1.0, np.float32)
    land -= np.clip((0.16 - Y) / 0.06, 0, 1) * 0.8                    # the sea at the top
    main = path_dist(wobble([(0.5, 1.05), (0.52, 0.6), (0.5, 0.35)], s, 0.015))
    arms = np.minimum(path_dist(wobble([(0.5, 0.35), (0.34, 0.12)], s + 1, 0.012)),
                      path_dist(wobble([(0.5, 0.35), (0.66, 0.12)], s + 2, 0.012)))
    w = np.minimum(main, arms)
    land = np.where(w < 0.012, 0.42, land).astype(np.float32)
    green = np.clip(1 - w / 0.07, 0, 1)
    delta = blob(0.5, 0.2, 0.2, 0.14)
    green = np.clip(green + np.clip(delta * 2, 0, 1), 0, 1)
    biome = lerp(DESERT, DUNE, noise(s + 3) * 0.6)
    biome = biome * (1 - green[..., None]) + np.asarray(GRASS, np.float32) * green[..., None]
    return paint(np.clip(land, 0, 1), noise(s + 4) * 0.3, biome)


def british_isles(s):
    land = blob(0.58, 0.5, 0.17, 0.4, 0.15) * 1.7 + blob(0.28, 0.55, 0.12, 0.15) * 1.7
    land += (noise(s, base=6) - 0.5) * 0.45
    mt = mountains(s, land, 0.7) * np.clip(1 - Y * 1.6, 0, 1)
    biome = green_biome(s, 0.6)
    return paint(np.clip(land, 0, 1), noise(s + 1) * 0.5 + mt, with_mountains(biome, mt, snow=False))


def mosaic(s, kind):
    """the random styles: a map made of every kind of land, under a question mark"""
    if kind == "sea":
        return east_indies(s)
    if kind == "land":
        return great_lakes(s) if s % 2 else warring_states(s)
    return old_world(s)


def question(img, text, fog=False):
    im = Image.fromarray(img).convert("RGBA")
    if fog:
        f = noise(77, base=3)
        veil = np.clip(0.55 + f * 0.35, 0, 1)
        a = np.asarray(im, np.float32)
        a[..., :3] = a[..., :3] * (1 - veil[..., None]) + np.asarray((14, 16, 22), np.float32) * veil[..., None]
        im = Image.fromarray(a.astype(np.uint8))
    else:
        im = Image.blend(im, Image.new("RGBA", im.size, (20, 22, 28, 255)), 0.35)
    font = ImageFont.truetype(os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts", "georgiab.ttf"),
                              int(N * (0.62 if len(text) == 1 else 0.36)))
    d = ImageDraw.Draw(im)
    box = d.textbbox((0, 0), text, font=font)
    x = (N - (box[2] - box[0])) / 2 - box[0]
    y = (N - (box[3] - box[1])) / 2 - box[1]
    shadow = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).text((x - 3, y + 4), text, font=font, fill=(0, 0, 0, 200))
    im.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(4)))
    d.text((x, y), text, font=font, fill=(236, 230, 214, 255), stroke_width=2, stroke_fill=(40, 34, 26, 255))
    return np.asarray(im.convert("RGB"))


def other_map(s):
    """a custom map or scenario file: an old chart"""
    paper = lerp((200, 178, 130), (168, 142, 96), noise(s, base=3))
    land = continent(s, r=0.36)
    edge = np.abs(land - 0.5) < 0.02
    img = paper.copy()
    img[land > 0.5] *= 0.9
    img[edge] = (90, 66, 40)
    grid = ((np.mod(X * 6, 1) < 0.012) | (np.mod(Y * 6, 1) < 0.012))
    img[grid] = img[grid] * 0.8
    return question(np.clip(img, 0, 255).astype(np.uint8), "?")


BUILDERS = [lambda s: question(mosaic(s, "any"), "?"), lambda s: question(mosaic(s, "land"), "?"),
            lambda s: question(mosaic(s, "sea"), "?"), lambda s: question(mosaic(s, "any"), "???", True),
            lambda s: question(mosaic(s, "land"), "???", True), lambda s: question(mosaic(s, "sea"), "???", True),
            old_world, great_sahara, amazon, himalayas, southwest_mesa, watering_hole, mediterranean, outback,
            great_lakes, warring_states, new_world, colonial_powers, east_indies, east_meets_west, atlantic,
            nile_delta, british_isles, other_map]


def cell_xy(i):
    return PAD + (i % COLS) * (CELL + PAD), PAD + (i // COLS) * (CELL + PAD)


def tex_lines():
    lines = ['<IFACETEXLOAD id="TEX_REVIVED_MAPS" file=".\\%s" pixformat="PF_32"/>' % ATLAS]
    for i in range(len(STYLES)):
        x, y = cell_xy(i)
        lines.append(f'<IFACETEX name="rr_map_{i}" texture="TEX_REVIVED_MAPS" left="{x}" top="{y}" '
                     f'width="{CELL}" height="{CELL}"/>')
    return lines


def build():
    atlas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    for i, make in enumerate(BUILDERS):
        pic = Image.fromarray(make(100 + i * 7)).convert("RGBA")
        x, y = cell_xy(i)
        # the cell's edge pixels repeated into the gap, so the filtering at the border stays inside
        atlas.paste(pic.resize((CELL + 2, CELL + 2)), (x - 1, y - 1))
        atlas.paste(pic, (x, y))
    return atlas


def main(out, write_tga):
    atlas = build()
    path = os.path.join(out, ATLAS)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    write_tga(atlas, path)
    atlas.save(os.path.join(HERE, "..", "preview_map_styles.png"))
    print(path)


if __name__ == "__main__":
    from build_menu_theme import write_tga
    main(sys.argv[1], write_tga)
