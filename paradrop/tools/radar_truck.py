r"""The Radar Truck's model: the game's Supply Truck (supplytruck.bh3, its wheels, nodes and
animations) without its cargo, with a radar built from simple shapes on the cargo bed: an
equipment shelter with a player-colour band, a mast and a dish.

    python radar_truck.py <game folder> <mod_override folder> [preview.png]

Writes art\radartruck.bh3. The texture stays the game's Truck.tga: the new parts take their
colours from its grey metal panels and its player-colour band (alpha under 255).

Coordinates are the model's (game units, z up, the truck's front towards -y). A node's
vertices are stored in that node's own frame (romania\ENGINE_NOTES.md, "Tank models"); the
new parts hang on the cargo bed's node, so they move with it when the truck dies.
"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "romania", "tools"))
from build_bh3 import leaf, node_data, node_fields, parse, write  # noqa: E402
from build_tank_bh3 import name_of, nodes_of, world  # noqa: E402

TEMPLATE = "supplytruck.bh3"
BED = "Dummy17"  # the cargo bed (y -6.7 .. 56.9, floor about z 21)
CARGO = {"Dummy27", "Dummy29", "Dummy31", "Dummy34", "Dummy36", "Dummy40", "Dummy42"}  # crates, sacks, drum

# texture regions of Truck.tga (256 x 256, texels, v from the top): u0, u1, v0, v1
PANEL = (118, 200, 152, 188)  # riveted grey metal
LIGHT = (210, 228, 172, 196)  # plain light grey
TEAM = (4, 70, 186, 193)      # the player-colour band (alpha 67-98)
FLOOR = 21.0


def box(lo, hi, region):
    """A closed box, 4 vertices per face (flat normals), faces wound counter-clockwise outside."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    u0, u1, v0, v1 = (c / 256.0 for c in region)
    faces = [  # corner order counter-clockwise seen from outside
        ([x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]),  # top
        ([x0, y1, z0], [x1, y1, z0], [x1, y0, z0], [x0, y0, z0]),  # bottom
        ([x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1]),  # front (-y)
        ([x1, y1, z0], [x0, y1, z0], [x0, y1, z1], [x1, y1, z1]),  # back (+y)
        ([x0, y1, z0], [x0, y0, z0], [x0, y0, z1], [x0, y1, z1]),  # left (-x)
        ([x1, y0, z0], [x1, y1, z0], [x1, y1, z1], [x1, y0, z1]),  # right (+x)
    ]
    return quads(faces, [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])


def quads(faces, corner_uv):
    v, uv, n, f = [], [], [], []
    for q in faces:
        q = np.array(q, float)
        nn = np.cross(q[1] - q[0], q[2] - q[0])
        nn /= np.linalg.norm(nn)
        k = len(v)
        v += list(q)
        uv += corner_uv
        n += [nn] * 4
        f += [[k, k + 1, k + 2], [k, k + 2, k + 3]]
    return np.array(v), np.array(uv), np.array(n), np.array(f)


def dish(centre, radius, depth, tilt_deg, segs=14):
    """A shallow bowl opening towards the truck's front (-y) and up by tilt; both sides drawn."""
    t = np.radians(tilt_deg)
    # bowl axis: towards -y, tilted up
    axis = np.array([0.0, -np.cos(t), np.sin(t)])
    side = np.array([1.0, 0.0, 0.0])
    up = np.cross(axis, side)
    rings = [(0.0, 0.0), (0.5, depth * 0.25), (1.0, depth)]  # (radius share, how far forward)
    pts = []
    for share, fwd in rings:
        for k in range(segs if share else 1):
            a = 2 * np.pi * k / segs
            pts.append(centre + axis * fwd + (side * np.cos(a) + up * np.sin(a)) * radius * share)
    pts = np.array(pts)
    tris = []
    for k in range(segs):  # centre fan
        tris.append([0, 1 + (k + 1) % segs, 1 + k])
    for r in range(1, len(rings) - 1):
        a0, b0 = 1 + (r - 1) * segs, 1 + r * segs
        for k in range(segs):
            k1 = (k + 1) % segs
            tris += [[a0 + k, a0 + k1, b0 + k1], [a0 + k, b0 + k1, b0 + k]]
    tris = np.array(tris)
    u0, u1, v0, v1 = (c / 256.0 for c in LIGHT)
    d = pts - centre
    uv = np.c_[u0 + (u1 - u0) * (0.5 + 0.5 * (d @ side) / radius), v0 + (v1 - v0) * (0.5 + 0.5 * (d @ up) / radius)]
    out = []
    for flip in (0, 1):  # the inside (facing forward) and the back
        f = tris[:, ::-1] if flip else tris
        fn = np.cross(pts[f[:, 1]] - pts[f[:, 0]], pts[f[:, 2]] - pts[f[:, 0]])
        n = np.zeros_like(pts)
        for tri, nn in zip(f, fn):
            n[tri] += nn
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        out.append((pts.copy(), uv.copy(), n, f))
    return out


def radar_parts():
    parts = [
        box((-15, 2, FLOOR), (15, 30, 43), PANEL),             # equipment shelter
        box((-15.4, 1.6, 38.5), (15.4, 30.4, 41.5), TEAM),     # player-colour band round it
        box((-1.8, 40, FLOOR), (1.8, 43.6, 62), PANEL),        # mast
        box((-1.2, 34.5, 64.5), (1.2, 41.8, 66.5), PANEL),     # feed arm
    ]
    parts += dish(np.array([0.0, 42.5, 65.5]), 14.0, 6.0, 25.0)
    return parts


def build(game, out, preview=None):
    art = os.path.join(game, "art")
    t = parse(open(os.path.join(art, TEMPLATE), "rb").read())
    mesh, tree = t["kids"][0], t["kids"][1]
    m = {k["type"]: k for k in mesh["kids"]}
    n = int.from_bytes(m[2]["data"][:4], "little")
    pos = np.frombuffer(m[2]["data"], "<f4", n * 4, 4).reshape(-1, 4)[:, :3].astype(float)
    nor = np.frombuffer(m[3]["data"], "<f4", n * 3, 4).reshape(-1, 3).astype(float)
    uvs = np.frombuffer(m[4]["data"], "<f4", n * 2, 4).reshape(-1, 2).astype(float)
    ni = int.from_bytes(m[5]["data"][:4], "little")
    idx = np.frombuffer(m[5]["data"], "<u2", ni, 4).reshape(-1, 3).astype(int)

    nodes = nodes_of(tree)
    frames = world(nodes)
    added = radar_parts()

    new_pos, new_nor, new_uv, new_f = [], [], [], []
    remap = -np.ones(n, int)
    counter = 0
    world_pos = []  # for the preview
    for ch, _ in nodes:
        name = name_of(ch)
        vs, vc, nm, q, p = node_fields(ch["kids"][0]["data"])
        start = counter
        if name not in CARGO and vc:
            remap[vs:vs + vc] = np.arange(counter, counter + vc)
            new_pos.append(pos[vs:vs + vc])
            new_nor.append(nor[vs:vs + vc])
            new_uv.append(uvs[vs:vs + vc])
            R, tt = frames[id(ch)]
            world_pos.append(pos[vs:vs + vc] @ R.T + tt)
            counter += vc
        if name == BED:
            R, tt = frames[id(ch)]
            for v, uv, nn, f in added:
                new_pos.append((v - tt) @ R)   # into the node's frame: R^T (v - t)
                new_nor.append(nn @ R)
                new_uv.append(uv)
                world_pos.append(v)
                # stored like the game's own indices: wound against the normals
                new_f.append(f[:, [0, 2, 1]] + counter)
                counter += len(v)
        ch["kids"][0]["data"] = node_data(start, counter - start, nm, q, p)
    keep = (remap[idx] >= 0).all(1)
    faces = np.r_[remap[idx[keep]], np.concatenate(new_f)]
    v = np.concatenate(new_pos)
    nn = np.concatenate(new_nor)
    uv = np.concatenate(new_uv)
    k = len(v)
    mesh["kids"] = [
        leaf(2, struct.pack("<I", k) + np.c_[v, np.ones(k)].astype("<f4").tobytes()),
        leaf(3, struct.pack("<I", k) + nn.astype("<f4").tobytes() + b"\xCD" * (4 * k)),
        leaf(4, struct.pack("<I", k) + uv.astype("<f4").tobytes()),
        leaf(5, struct.pack("<I", faces.size) + faces.astype("<u2").tobytes()),
    ]
    os.makedirs(os.path.join(out, "art"), exist_ok=True)
    path = os.path.join(out, "art", "radartruck.bh3")
    with open(path, "wb") as fh:
        fh.write(write(t))
    print("%s: %d vertices, %d triangles (template %d / %d)" % (path, k, len(faces), n, len(idx)))
    if preview:
        sys.path.insert(0, os.path.join(HERE, "..", "..", "roman-units", "tools"))
        from bh3_render import render
        from PIL import Image
        tex = Image.open(os.path.join(art, "Truck.tga")).convert("RGB").resize((1024, 1024))
        wp = np.concatenate(world_pos)
        sheet = Image.new("RGB", (4 * 400, 400), "white")
        for i, (az, el) in enumerate([(35, 30), (90, 5), (0, 5), (215, 30)]):
            sheet.paste(render({"v": wp, "uv": uv, "f": faces[:, [0, 2, 1]]}, tex, az, el, 400), (i * 400, 0))
        sheet.save(preview)
    return path


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    build(*sys.argv[1:])
