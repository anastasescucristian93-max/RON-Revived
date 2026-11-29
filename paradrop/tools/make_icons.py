r"""The Radar Truck's and the Drone Swarm's icons, rendered from their built models.

    python make_icons.py <game folder> <mod_override folder>

Reads art\radartruck.bh3 and art\drone.bh3 (+ drone.tga) from the mod_override folder and the
game's Truck.tga, and writes icons\radar_truck.png and icons\drone_swarm.png (4 x the game's
61 x 39 icon cell): the unit close up against a sky with clouds, like the game's own icons.
Player-colour texels are drawn red, as the game's icons show them.
"""
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "romania", "tools"))
sys.path.insert(0, os.path.join(HERE, "..", "..", "roman-units", "tools"))
from bh3_render import render  # noqa: E402
from build_bh3 import node_fields, parse  # noqa: E402
from build_tank_bh3 import nodes_of, world  # noqa: E402

W, H = 61 * 4, 39 * 4
KEY = (255, 0, 255)  # the render's background, cut away (the renderer does not antialias)
TEAM_RED = (190, 30, 30)


def load_world(path):
    """A BH3 model's vertices in model coordinates (each node's run through its frame), UVs, faces."""
    t = parse(open(path, "rb").read())
    m = {k["type"]: k for k in t["kids"][0]["kids"]}
    n = int.from_bytes(m[2]["data"][:4], "little")
    pos = np.frombuffer(m[2]["data"], "<f4", n * 4, 4).reshape(-1, 4)[:, :3].astype(float)
    uv = np.frombuffer(m[4]["data"], "<f4", n * 2, 4).reshape(-1, 2).astype(float)
    ni = int.from_bytes(m[5]["data"][:4], "little")
    f = np.frombuffer(m[5]["data"], "<u2", ni, 4).reshape(-1, 3).astype(int)
    nodes = nodes_of(t["kids"][1])
    frames = world(nodes)
    out = pos.copy()
    for ch, _ in nodes:
        vs, vc, *_ = node_fields(ch["kids"][0]["data"])
        if vc:
            R, tt = frames[id(ch)]
            out[vs:vs + vc] = pos[vs:vs + vc] @ R.T + tt
    return {"v": out, "uv": uv, "f": f}


def team_red(tex):
    a = np.asarray(tex.convert("RGBA")).copy()
    team = a[..., 3] < 255
    a[team, :3] = TEAM_RED
    return Image.fromarray(a[..., :3], "RGB")


def cutout(img):
    """The rendered unit as RGBA, cropped to what it covers."""
    a = np.asarray(img.convert("RGB"))
    alpha = np.where((np.abs(a.astype(int) - KEY).sum(-1) < 30), 0, 255).astype(np.uint8)
    rgba = Image.fromarray(np.dstack([a, alpha]), "RGBA")
    return rgba.crop(rgba.getbbox())


def sky(seed, ground=False):
    rng = np.random.default_rng(seed)
    y = np.linspace(0, 1, H)[:, None]
    top, bottom = np.array([96, 140, 200.0]), np.array([196, 214, 232.0])
    img = (top + (bottom - top) * y[..., None]) * np.ones((H, W, 1))
    clouds = np.zeros((H, W))
    for _ in range(9):
        cx, cy, r = rng.uniform(0, W), rng.uniform(0, H * 0.7), rng.uniform(12, 30)
        yy, xx = np.mgrid[0:H, 0:W]
        clouds += np.exp(-(((xx - cx) / (r * 1.8)) ** 2 + ((yy - cy) / r) ** 2))
    clouds = np.clip(clouds, 0, 1)[..., None] * 0.75
    img = img * (1 - clouds) + 245 * clouds
    if ground:
        g = np.linspace(0, 1, H)[:, None, None]
        land = np.array([86, 104, 60.0]) * (1 - 0.3 * rng.random((H, W, 1)))
        mix = np.clip((g - 0.62) * 6, 0, 1)
        img = img * (1 - mix) + land * mix
    out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(2))
    return out.convert("RGBA")


def place(canvas, unit, height, cx, bottom):
    s = height / unit.height
    u = unit.resize((max(1, round(unit.width * s)), max(1, round(unit.height * s))), Image.LANCZOS)
    canvas.alpha_composite(u, (round(cx - u.width / 2), round(bottom - u.height)))


def radar_icon(game, out):
    mesh = load_world(os.path.join(out, "art", "radartruck.bh3"))
    tex = team_red(Image.open(os.path.join(game, "art", "Truck.tga"))).resize((1024, 1024))
    unit = cutout(render(mesh, tex, 35, 12, 700, KEY))
    canvas = sky(3, ground=True)
    place(canvas, unit, H * 1.18, W * 0.50, H * 1.24)  # low enough that the dish shows
    return canvas


def drone_icon(out):
    mesh = load_world(os.path.join(out, "art", "drone.bh3"))
    tex = team_red(Image.open(os.path.join(out, "art", "drone.tga"))).resize((512, 512), Image.NEAREST)
    canvas = sky(5)
    for az, el, h, cx, bottom in ((60, 40, H * 0.30, W * 0.18, H * 0.40), (20, 35, H * 0.38, W * 0.82, H * 0.48),
                                  (45, 30, H * 0.48, W * 0.30, H * 0.98), (30, 28, H * 0.72, W * 0.66, H * 1.0)):
        place(canvas, cutout(render(mesh, tex, az, el, 500, KEY)), h, cx, bottom)
    return canvas


def main(game, out):
    icons = os.path.join(HERE, "..", "icons")
    os.makedirs(icons, exist_ok=True)
    for name, img in (("radar_truck.png", radar_icon(game, out)), ("drone_swarm.png", drone_icon(out))):
        path = os.path.join(icons, name)
        img.convert("RGB").save(path)
        print(path)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
