r"""The Kamikaze Drone's model: a small FPV quadcopter with a warhead strapped under it, built from
simple shapes on the skeleton of the game's helicopter (chopper.bh3, so its flying animations
work), and its 128 x 128 texture (one 32 x 32 cell per material).

    python drone_model.py <game folder> <mod_override folder> [preview.png]

Writes art\drone.bh3, art\drone.tga and art\drone_propspin.bha (the four propellers spinning). Every vertex hangs on the helicopter's "center" node;
the other nodes keep their places and get none. Coordinates: game units, z up, the nose
towards -y (as the helicopter's).
"""
import copy
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "romania", "tools"))
from build_bh3 import leaf, node_data, node_fields, parse, write  # noqa: E402
from build_tank_bh3 import name_of, nodes_of, world  # noqa: E402

TEMPLATE = "chopper.bh3"
BODY_NODE = "center"
TEX = 128   # low resolution, like the game's own unit textures
CELL = 32   # one cell per material, 4 x 4 cells
# material -> its cell (column, row). Alpha under 255 = player colour.
CELLS = {
    "body": (0, 0), "team": (1, 0), "carbon": (2, 0), "black": (3, 0),
    "motor": (0, 1), "rotor": (1, 1), "olive": (2, 1), "tape": (3, 1),
    "lens": (0, 2),
}


def _noise(rng, amp):
    return rng.normal(0, amp, (CELL, CELL))


def cell_image(name, rng):
    """One 32 x 32 material, RGBA float."""
    y, x = np.mgrid[0:CELL, 0:CELL]
    c = np.zeros((CELL, CELL, 4))
    c[..., 3] = 255
    def fill(rgb, amp=0.0):
        n = _noise(rng, amp) if amp else 0
        for k in range(3):
            c[..., k] = rgb[k] + n
    if name == "body":  # dark grey plastic: panel seams, four screws
        fill((72, 74, 78), 5)
        seam = (x == 3) | (x == CELL - 4) | (y == 3) | (y == CELL - 4) | (y == CELL // 2)
        c[seam, :3] *= 0.55
        for sx, sy in ((6, 6), (CELL - 7, 6), (6, CELL - 7), (CELL - 7, CELL - 7)):
            c[(x - sx) ** 2 + (y - sy) ** 2 <= 2, :3] = (150, 150, 155)
    elif name == "team":  # player colour, a little uneven, with a dark border
        fill((150, 150, 150), 10)
        c[..., 3] = 70
        edge = (x < 2) | (x > CELL - 3) | (y < 2) | (y > CELL - 3)
        c[edge, :3] = (40, 40, 42)
        c[edge, 3] = 255
    elif name == "carbon":  # carbon fibre weave
        weave = ((x // 2 + y // 2) % 2) * 14
        fill((26, 27, 30), 3)
        c[..., :3] += weave[..., None]
    elif name == "black":
        fill((30, 30, 33), 4)
    elif name == "motor":  # dark bell with a copper winding band
        fill((58, 60, 64), 5)
        band = (y > CELL * 0.45) & (y < CELL * 0.75)
        c[band, :3] = np.stack([150 + _noise(rng, 12)[band], 90 + _noise(rng, 8)[band], 45 + _noise(rng, 5)[band]], -1)
        c[(y > CELL * 0.45) & (y < CELL * 0.75) & (x % 4 == 0), :3] *= 0.7
    elif name == "rotor":  # light grey blades, darker tips
        fill((150, 152, 156), 4)
        tip = (x < 5) | (x > CELL - 6)
        c[tip, :3] = (60, 62, 66)
    elif name == "olive":  # the warhead: olive paint, a yellow band, worn
        fill((92, 98, 60), 7)
        band = (x >= 7) & (x < 10)  # just behind the nose cone (the first ~5 texels)
        c[band, :3] = (190, 160, 40)
        for t0 in (17, 24):  # black tape holding it under the drone
            tape = (x >= t0) & (x < t0 + 3)
            c[tape, :3] = np.stack([40 + _noise(rng, 6)[tape]] * 3, -1)
        wear = rng.random((CELL, CELL)) < 0.04
        c[wear, :3] = (120, 120, 110)
    elif name == "tape":  # black tape: wrinkled
        fill((38, 38, 40), 6)
        c[(x + y // 3) % 7 == 0, :3] += 18
    elif name == "lens":
        fill((30, 60, 100), 6)
        c[(x - 12) ** 2 + (y - 12) ** 2 < 20, :3] = (170, 200, 230)
    return np.clip(c, 0, 255)


def texture():
    rng = np.random.default_rng(7)
    a = np.zeros((TEX, TEX, 4))
    a[...] = (60, 60, 60, 255)
    for name, (cx, cy) in CELLS.items():
        a[cy * CELL:(cy + 1) * CELL, cx * CELL:(cx + 1) * CELL] = cell_image(name, rng)
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def part(v, f, colour):
    """Flat-shaded part: every triangle gets its own three vertices (outward counter-clockwise).
    UVs: each face projected along its main axis, the part's extent filling its material's cell."""
    v = np.asarray(v, float)
    f = np.asarray(f, int)
    pv = v[f].reshape(-1, 3)
    fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-9)
    n = np.repeat(fn, 3, axis=0)
    lo, hi = v.min(0), v.max(0)
    span = np.maximum(hi - lo, 1e-6)
    rel = (pv - lo) / span
    cx, cy = CELLS[colour]
    inset = 1.0 / TEX
    uv = np.zeros((len(pv), 2))
    for t in range(len(f)):
        axis = int(np.argmax(np.abs(fn[t])))
        a, b = {0: (1, 2), 1: (0, 2), 2: (0, 1)}[axis]
        if colour == "olive" and axis == 2:
            a, b = 1, 0  # the warhead's bands run round it, seen from above too
        r = rel[3 * t:3 * t + 3]
        uu, vv = r[:, a], (1 - r[:, b]) if b == 2 else r[:, b]
        uv[3 * t:3 * t + 3, 0] = (cx * CELL) / TEX + inset + uu * (CELL / TEX - 2 * inset)
        uv[3 * t:3 * t + 3, 1] = (cy * CELL) / TEX + inset + vv * (CELL / TEX - 2 * inset)
    return pv, uv, n, np.arange(len(pv)).reshape(-1, 3)


def obox(centre, ax, ay, az, colour):
    """A box with half-axes ax, ay, az (vectors) around centre."""
    c, ax, ay, az = (np.asarray(t, float) for t in (centre, ax, ay, az))
    v = [c + sx * ax + sy * ay + sz * az for sz in (-1, 1) for sy in (-1, 1) for sx in (-1, 1)]
    # corners: index = (sz>0)*4 + (sy>0)*2 + (sx>0)
    quads = [(4, 5, 7, 6), (0, 2, 3, 1), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
    f = []
    for a, b, cc, d in quads:
        f += [[a, b, cc], [a, cc, d]]
    f = np.array(f)
    # make every face point away from the centre (the half-axes may form a left-handed frame)
    vv = np.array(v)
    for i, (a, b, cc) in enumerate(f):
        nrm = np.cross(vv[b] - vv[a], vv[cc] - vv[a])
        if nrm @ ((vv[a] + vv[b] + vv[cc]) / 3 - c) < 0:
            f[i] = [a, cc, b]
    return part(vv, f, colour)


def box(lo, hi, colour):
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    h = (hi - lo) / 2
    return obox(lo + h, (h[0], 0, 0), (0, h[1], 0), (0, 0, h[2]), colour)


def prism(p0, p1, radius, colour, segs=8, tip=None):
    """A closed prism (a cylinder with few sides) from p0 to p1; tip makes the p0 end a cone."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    axis = (p1 - p0) / np.linalg.norm(p1 - p0)
    s = np.cross(axis, [0, 0, 1.0])
    if np.linalg.norm(s) < 1e-6:
        s = np.cross(axis, [1.0, 0, 0])
    s /= np.linalg.norm(s)
    u = np.cross(axis, s)
    ring = [s * np.cos(2 * np.pi * k / segs) + u * np.sin(2 * np.pi * k / segs) for k in range(segs)]
    v = [p0 + r * radius for r in ring] + [p1 + r * radius for r in ring]
    c0 = len(v)
    v.append(p0 - axis * (tip or 0))
    v.append(p1)
    f = []
    for k in range(segs):
        k1 = (k + 1) % segs
        f += [[k, k1, segs + k1], [k, segs + k1, segs + k]]
        f.append([c0, k1, k])
        f.append([c0 + 1, segs + k, segs + k1])
    v = np.array(v)
    f = np.array(f)
    centre = (p0 + p1) / 2
    for i, (a, b, cc) in enumerate(f):
        nrm = np.cross(v[b] - v[a], v[cc] - v[a])
        if nrm @ ((v[a] + v[b] + v[cc]) / 3 - centre) < 0:
            f[i] = [a, cc, b]
    return part(v, f, colour)


def disc(centre, radius, colour, segs=12):
    """A flat disc seen from both sides."""
    c = np.asarray(centre, float)
    v = [c] + [c + radius * np.array([np.cos(2 * np.pi * k / segs), np.sin(2 * np.pi * k / segs), 0])
               for k in range(segs)]
    up = [[0, 1 + k, 1 + (k + 1) % segs] for k in range(segs)]
    down = [[0, 1 + (k + 1) % segs, 1 + k] for k in range(segs)]
    return part(v, up + down, colour)


ARM = 15.0   # hub distance from the centre along x and y
Z0 = 12.0    # bottom of the body


ROTOR_NODES = ["ammo node 0", "ammo node 1", "ammo node 2", "ammo node 3"]
SPIN_TRACK = 3  # the main rotor's track among the center track's children (0 = its own keys)
ANIM_SLOT = "MediumTank Idle5"  # an animation nothing names (no data file, scenario or the exe)


def drone_parts():
    """{node name: [parts]}: the body on "center", each propeller on its own rotor node (the
    helicopter's ammo nodes), so the spin animation turns it about its hub."""
    body = [
        box((-5, -8, Z0), (5, 8, Z0 + 6), "body"),                 # body
        box((-4, -5, Z0 + 6), (4, 5, Z0 + 7.5), "team"),           # player-colour top plate
        box((-1.6, -10.5, Z0 + 2), (1.6, -8, Z0 + 5), "black"),    # camera
        box((-1, -10.8, Z0 + 3), (1, -10.5, Z0 + 4.5), "lens"),
        prism((0, -15, Z0 - 3), (0, 6, Z0 - 3), 3.0, "olive", tip=4),  # the warhead under the body
        box((-2.5, -2, Z0 - 1), (2.5, 2, Z0), "tape"),             # its strap
    ]
    groups, hubs = {BODY_NODE: body}, {}
    k = 0
    for sx in (-1, 1):
        for sy in (-1, 1):
            hub = np.array([sx * ARM, sy * ARM, Z0 + 4.5])
            mid = hub / 2 + np.array([0, 0, Z0 + 4.5]) / 2
            d = np.array([sx * ARM, sy * ARM, 0]) / 2
            side = np.array([-sy, sx, 0]) / np.sqrt(2) * 1.3
            body.append(obox(mid, d, side, (0, 0, 1.0), "carbon"))            # arm
            body.append(box(hub + (-2, -2, -1), hub + (2, 2, 4), "motor"))     # motor
            blades = []
            for ang in (sx * sy * 0.5, sx * sy * 0.5 + np.pi / 2):            # two-blade propeller, crossed
                d2 = np.array([np.cos(ang), np.sin(ang), 0]) * 8.0
                s2 = np.array([-np.sin(ang), np.cos(ang), 0]) * 0.9
                blades.append(obox(hub + (0, 0, 4.6), d2, s2, (0, 0, 0.3), "rotor"))
            groups[ROTOR_NODES[k]] = blades
            hubs[ROTOR_NODES[k]] = hub + (0, 0, 4.6)
            k += 1
    return groups, hubs


def spin_animation(game):
    """helicopter_propspin.bha with the main rotor's spin on all four rotor nodes (ammo nodes 0-3)."""
    root = parse(open(os.path.join(game, "art", "helicopter_propspin.bha"), "rb").read())
    center = root["kids"][0]["kids"][1]  # root track -> [its keys, center track]
    tracks = center["kids"]  # [center's keys, ammo 0, ammo 1, ammo 2 (+ dummy), ammo 3 (+ dummy), ...]
    spin = tracks[SPIN_TRACK]
    for i in (1, 2):  # no child nodes: the keys only
        tracks[i] = {"type": 8, "kids": [copy.deepcopy(spin["kids"][0])]}
    tracks[4] = copy.deepcopy(spin)  # with its dummy child, as ammo node 3 has one
    return write(root)


def build(game, out, preview=None):
    art = os.path.join(game, "art")
    t = parse(open(os.path.join(art, TEMPLATE), "rb").read())
    mesh, tree = t["kids"][0], t["kids"][1]
    nodes = nodes_of(tree)
    groups, hubs = drone_parts()
    by_name = {name_of(ch): ch for ch, _ in nodes}
    parent_of = {id(ch): parent for ch, parent in nodes}
    rotor_q = node_fields(by_name["ammo node 2"]["kids"][0]["data"])[3]
    for name, hub in hubs.items():  # every rotor node at its hub, turned like the main rotor
        ch = by_name[name]
        Rp, tp = world(nodes)[id(parent_of[id(ch)])]
        vs, vc, nm, q, _ = node_fields(ch["kids"][0]["data"])
        ch["kids"][0]["data"] = node_data(vs, vc, nm, list(rotor_q), list(Rp.T @ (hub - tp)))
    frames = world(nodes)

    lv, ln, uvs, faces, wvs = [], [], [], [], []
    k = 0
    for ch, _ in nodes:
        vs, vc, nm, q, p = node_fields(ch["kids"][0]["data"])
        start = k
        R, tt = frames[id(ch)]
        for v, uv, n, f in groups.get(name_of(ch), []):
            lv.append((v - tt) @ R)
            ln.append(n @ R)
            uvs.append(uv)
            wvs.append(v)
            faces.append(f + k)
            k += len(v)
        ch["kids"][0]["data"] = node_data(start, k - start, nm, q, p)
    lv, ln, uv, wv = np.concatenate(lv), np.concatenate(ln), np.concatenate(uvs), np.concatenate(wvs)
    faces = np.concatenate(faces)
    mesh["kids"] = [
        leaf(2, struct.pack("<I", k) + np.c_[lv, np.ones(k)].astype("<f4").tobytes()),
        leaf(3, struct.pack("<I", k) + ln.astype("<f4").tobytes() + b"\xCD" * (4 * k)),
        leaf(4, struct.pack("<I", k) + uv.astype("<f4").tobytes()),
        leaf(5, struct.pack("<I", faces.size) + faces[:, [0, 2, 1]].astype("<u2").tobytes()),
    ]
    os.makedirs(os.path.join(out, "art"), exist_ok=True)
    path = os.path.join(out, "art", "drone.bh3")
    with open(path, "wb") as fh:
        fh.write(write(t))
    with open(os.path.join(out, "art", "drone_propspin.bha"), "wb") as fh:
        fh.write(spin_animation(game))
    tex = texture()
    tex.save(os.path.join(out, "art", "drone.tga"))
    print("%s: %d vertices, %d triangles, %s .. %s" % (path, k, len(faces), wv.min(0).round(1), wv.max(0).round(1)))
    if preview:
        sys.path.insert(0, os.path.join(HERE, "..", "..", "roman-units", "tools"))
        from bh3_render import render
        big = tex.convert("RGB").resize((512, 512), Image.NEAREST)
        a = np.asarray(tex)[..., 3]
        # show the player colour as red, as the game would for player 1
        big_a = np.asarray(big).copy()
        mask = np.asarray(Image.fromarray(a).resize((512, 512), Image.NEAREST)) < 255
        big_a[mask] = (200, 40, 40)
        big = Image.fromarray(big_a)
        # the preview from the stored (node-local) data, to check the node frames too
        check = np.concatenate([lv[s:s + n] @ frames[id(ch)][0].T + frames[id(ch)][1]
                                for ch, _ in nodes
                                for s, n in [node_fields(ch["kids"][0]["data"])[:2]] if n])
        sheet = Image.new("RGB", (4 * 400, 400), "white")
        for i, (az, el) in enumerate([(35, 30), (90, 5), (0, 5), (215, 60)]):
            sheet.paste(render({"v": check, "uv": uv, "f": faces}, big, az, el, 400), (i * 400, 0))
        sheet.save(preview)
    return path


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    build(*sys.argv[1:])
