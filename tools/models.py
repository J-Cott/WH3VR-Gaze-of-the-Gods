"""Build src/meshes.h: the Quest 3 controllers and a skeletal hand.

Only needed to change the models. The normal build uses the finished header.
  python tools/models.py <folder with left.glb and right.glb>
Controllers: @webxr-input-profiles/assets, meta-quest-touch-plus, MIT licence.
The hand is sculpted here from distance fields. It copies no existing model.
Needs numpy, pillow, scikit-image and fast-simplification.
"""
import io, json, math, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
rng = np.random.default_rng(7)


# ---------------------------------------------------------------- controllers
def controller(path, side):
    d = path.read_bytes()
    n, = struct.unpack_from("<I", d, 12)
    j = json.loads(d[20:20 + n])
    blob = d[28 + n:]

    def acc(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]
        t = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[a["componentType"]]
        w = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(blob, t, a["count"] * w, o).reshape(-1, w)

    def local(node):
        m = np.eye(4)
        if "matrix" in node:
            return np.array(node["matrix"]).reshape(4, 4).T
        x, y, z, w = node.get("rotation", [0, 0, 0, 1])
        r = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                      [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                      [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
        m[:3, :3] = r * np.array(node.get("scale", [1, 1, 1]))
        m[:3, 3] = node.get("translation", [0, 0, 0])
        return m

    nodes = j["nodes"]; name = {x.get("name"): i for i, x in enumerate(nodes)}
    parent = {c: i for i, x in enumerate(nodes) for c in x.get("children", [])}

    def world(i, override={}):
        m = override.get(i, local(nodes[i]))
        while i in parent:
            i = parent[i]
            m = override.get(i, local(nodes[i])) @ m
        return m

    image = j["images"][0]; v = j["bufferViews"][image["bufferView"]]
    tex = np.asarray(Image.open(io.BytesIO(blob[v.get("byteOffset", 0):][:v["byteLength"]])).convert("L"))
    h, w = tex.shape
    a, b = ("x_button", "y_button") if side == "left" else ("a_button", "b_button")
    order = ["controller_mesh", a, b, "squeeze", "trigger", "thumbstick"]
    pressed = [None, a + "_pressed", b + "_pressed", "xr_standard_squeeze_pressed", "xr_standard_trigger_pressed", None]
    verts, tris, moves, spans = [], [], [], []
    for part, (node, move) in enumerate(zip(order, pressed)):
        i = name[node]
        m = world(i)
        first = len(tris)
        prim = j["meshes"][nodes[i]["mesh"]]["primitives"][0]
        p = acc(prim["attributes"]["POSITION"]); nn = acc(prim["attributes"]["NORMAL"]); uv = acc(prim["attributes"]["TEXCOORD_0"])
        t = acc(prim["indices"]).reshape(-1, 3).astype(int)
        p = p @ m[:3, :3].T + m[:3, 3]
        nn = nn @ np.linalg.inv(m[:3, :3]); nn /= np.linalg.norm(nn, axis=1, keepdims=True)
        c = uv[t].mean(1)
        shade = tex[np.clip((c[:, 1] * h).astype(int), 0, h - 1), np.clip((c[:, 0] * w).astype(int), 0, w - 1)] > 128
        if part in (1, 2): shade[:] = False
        seen = {}
        for tri, white in zip(t, shade):
            out = []
            for k in tri:
                key = (int(k), bool(white))
                if key not in seen:
                    seen[key] = len(verts)
                    verts.append((*p[k], *nn[k], *uv[k], part, 226 if white else 35))
                out.append(seen[key])
            tris.append(out)
        spans.append((first * 3, (len(tris) - first) * 3))
        if move:
            lo, hi, val = name[move + "_min"], name[move + "_max"], name[move + "_value"]
            r = world(i, {val: local(nodes[hi])}) @ np.linalg.inv(world(i, {val: local(nodes[lo])}))
            moves.append(r[:3])
        else:
            moves.append(np.eye(4)[:3])
    stick = []
    i = name["thumbstick"]
    for axis in "xy":
        s = f"xr_standard_thumbstick_{axis}axis_pressed"
        hi = name.get(s + "_max", name.get(s + "_min")); sign = 1 if s + "_max" in name else -1
        val = name[s + "_value"]
        r = world(i, {val: local(nodes[hi])}) @ np.linalg.inv(world(i))
        stick.append(r[:3] if sign > 0 else np.linalg.inv(r)[:3])
    s = "xr_standard_thumbstick_pressed"
    r = world(i, {name[s + "_value"]: local(nodes[name[s + "_max"]])}) @ np.linalg.inv(world(i, {name[s + "_value"]: local(nodes[name[s + "_min"]])}))
    stick.append(r[:3])
    # Letters on the buttons. The right system button stays blank.
    x0, x1, y0, y1 = .30, .585, .905, .965
    mark = Image.fromarray(tex[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]).resize((288, 64), Image.LANCZOS)
    mark = np.clip((np.asarray(mark).astype(float) - 60) * 2.2, 0, 255).astype(np.uint8).copy()
    if side == "right": mark[:, :90] = 0
    v = np.array(verts, float)
    v[:, 6] = (v[:, 6] - x0) / (x1 - x0); v[:, 7] = (v[:, 7] - y0) / (y1 - y0)
    return v, np.array(tris), np.array(moves + stick), mark, spans


# ------------------------------------------------------------------- the hand
def lattice(p):
    q = np.sin(p @ np.array([127.1, 311.7, 74.7])) * 43758.5453
    return q - np.floor(q)


def noise(p):
    i = np.floor(p); f = p - i; f = f * f * (3 - 2 * f)
    c = {}
    for k in range(8):
        o = np.array([k & 1, k >> 1 & 1, k >> 2 & 1], float); c[k] = lattice(i + o)
    mix = lambda a, b, t: a + (b - a) * t
    x = [mix(c[k], c[k + 1], f[..., 0]) for k in (0, 2, 4, 6)]
    y = [mix(x[0], x[1], f[..., 1]), mix(x[2], x[3], f[..., 1])]
    return mix(y[0], y[1], f[..., 2]) * 2 - 1


def fbm(p, octaves=3):
    return sum(noise(p * 2 ** k + 17 * k) / 2 ** k for k in range(octaves)) / 1.75


def smin(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def bone(p, a, b, waist, head, foot, flat=1.0, side=(0, 1, 0), lobes=0.0):
    """A long bone from a to b with a slim shaft and swollen ends."""
    a, b, side = (np.array(x, float) for x in (a, b, side))
    axis = b - a; length = np.linalg.norm(axis); axis /= length
    side = side - axis * side.dot(axis); side /= np.linalg.norm(side)
    up = np.cross(axis, side)
    q = p - a
    t = q @ axis; s = q @ side; u = (q @ up) * flat
    k = np.clip(t / length, 0, 1)
    r = waist + (foot - waist) * np.exp(-(k / .17) ** 2) + (head - waist) * np.exp(-((1 - k) / .15) ** 2)
    d = np.sqrt((t - np.clip(t, 0, length)) ** 2 + s * s + u * u) - r
    ball = lambda c, rr: np.sqrt(((p - c) ** 2).sum(-1)) - rr
    if lobes:
        for m in (-1, 1): d = smin(d, ball(b + side * m * lobes, head * .82), head * .35)
    else:
        d = smin(d, ball(b, head * 1.02), head * .4)
    return smin(d, ball(a, foot * 1.0), foot * .4)


def cord(p, pts, r, k=1.2):
    d = 1e9
    for a, b in zip(pts[:-1], pts[1:]):
        a, b = np.array(a, float), np.array(b, float); ab = b - a
        t = np.clip(((p - a) @ ab) / ab.dot(ab), 0, 1)
        d = smin(d, np.sqrt(((p - a - t[..., None] * ab) ** 2).sum(-1)) - r, k)
    return d


# The same joints as TrackedScene::model. Millimetres: x towards the back of
# the hand, y towards the thumb side, z towards the wrist.
KNUCKLE = [np.array([26 - (i - 1.5) ** 2, 27 - 18 * i, -10 + 3 * i], float) for i in range(4)]
ROOT_OF = [np.array([19, -16 + .34 * (27 - 18 * i) + 14, 40], float) for i in range(4)]
THUMB = [np.array(x, float) for x in ([12, 4 + 12, 41], [-10, 30, 26])]


def palm(p):
    warp = np.stack([fbm(p * .06 + o) for o in (0, 31, 67)], -1) * 1.1
    p = p + warp
    hard = np.full(p.shape[:-1], 1e9)
    for i in range(4):
        hard = np.minimum(hard, bone(p, ROOT_OF[i], KNUCKLE[i], 3.6, 7.0 - .5 * (i == 3), 5.4, 1.05, (0, 1, 0), 2.6))
    hard = np.minimum(hard, bone(p, THUMB[0], THUMB[1], 4.2, 6.6, 6.2, 1.0, (0, 0, 1), 2.2))
    # Eight wrist bones, crowded together.
    for c, r in (((18, 13, 45), 6.4), ((19, 3, 45), 6.6), ((19, -7, 46), 6.2), ((17, -16, 46), 5.6),
                 ((15, 12, 55), 7.0), ((17, 1, 55), 7.0), ((17, -10, 55), 6.4), ((13, -18, 54), 4.6)):
        q = (p - np.array(c, float)) * np.array([1.05, .95, 1.1])
        hard = np.minimum(hard, np.sqrt((q ** 2).sum(-1)) - r)
    radius = bone(p, (14, -2, 118), (16, 7, 64), 6.6, 11.4, 7.2, 1.25, (0, 1, 0), 3.2)
    ulna = bone(p, (12, -20, 118), (14, -16, 65), 5.0, 7.0, 5.6, 1.1, (0, 1, 0))
    hard = np.minimum(hard, np.minimum(radius, ulna))
    # Dried sinew: tendons over the back, webs between the bones, a torn sleeve.
    dry = np.full(p.shape[:-1], 1e9)
    for i in range(4):
        k = KNUCKLE[i]
        dry = np.minimum(dry, cord(p, [(24, -2 - 3 * i, 78), (25, .4 * k[1] + 1, 46), k + [5.5, 0, 6], k + [6.2, 0, -5]], 1.25))
        dry = np.minimum(dry, cord(p, [(9, 2 - 4 * i, 74), (8, .5 * k[1], 40), k + [-6.5, 0, 4]], 1.5))
    for i in range(3):
        a, b = KNUCKLE[i], KNUCKLE[i + 1]; ra, rb = ROOT_OF[i], ROOT_OF[i + 1]
        for t, sag in ((.12, 1.2), (.34, 2.4), (.62, 3.0), (.86, 1.6)):
            m0 = ra + (a - ra) * t; m1 = rb + (b - rb) * min(1, t + .1 * math.sin(7 * i + 9 * t))
            mid = (m0 + m1) / 2 - np.array([sag, 0, -sag])
            dry = np.minimum(dry, cord(p, [m0, mid, m1], 1.0 + .5 * (t < .2), 2.0))
    web = cord(p, [THUMB[1] + [2, -2, 6], (8, 24, 20), KNUCKLE[0] + [-7, 0, 16]], 1.7, 3.0)
    dry = np.minimum(dry, np.minimum(web, cord(p, [(4, 19, 36), (6, 20, 24), KNUCKLE[0] + [-7, -2, 26]], 1.5, 3.0)))
    wrist = np.sqrt(((p[..., 0] - 15) * 1.25) ** 2 + ((p[..., 1] + 3) * .78) ** 2) - (14.6 + 1.6 * fbm(p * .16))
    sleeve = np.maximum(np.abs(wrist) - .9, np.abs(p[..., 2] - 57) - 6.5 - 3.5 * fbm(p * np.array([.11, .11, .02])))
    dry = np.minimum(dry, sleeve)
    d = smin(hard, dry, 2.6)
    pits = np.clip(fbm(p * .42) - .30, 0, 1) * 2.4
    cracks = np.clip(.09 - np.abs(fbm(p * np.array([.20, .20, .07]) + 9)), 0, 1) * 6
    d = d + np.minimum(pits, 1.1) + np.minimum(cracks, .55) + .28 * fbm(p * .85)
    # An open, ragged end instead of a cut.
    end = p[..., 2] - 116 - 5 * fbm(p * .25)
    return np.maximum(d, end), hard, dry


def phalanx(kind):
    """Unit bones along -z. Length 1000, drawn at radius units of the length."""
    L, waist, head, foot, lobes = ((36, 3.7, 5.6, 6.2, 2.4), (24, 3.3, 5.0, 5.7, 2.1), (20, 2.5, 2.3, 5.0, 0))[kind]

    def f(p):
        q = p + np.stack([fbm(p * .13 + o + 50 * kind) for o in (3, 41, 77)], -1) * .7
        d = bone(q, (0, 0, -1.2), (0, 0, -L + 3.0), waist, head, foot, 1.0, (0, 1, 0), lobes)
        hard = d
        if kind == 2:  # Flattened, slightly clawed tip.
            tip = np.sqrt((q[..., 0] * 1.6 - .9) ** 2 + (q[..., 1] * .98) ** 2 + ((q[..., 2] + L - 3.6) * .72) ** 2) - 3.9
            claw = cord(q, [(1.0, 0, -L + 3), (-.6, 0, -L - 2.2)], 1.5, 1.0)
            d = hard = smin(smin(d, tip, 2.0), claw, 1.6)
        ligament = cord(q, [(-5.2, 0, 3), (-4.2, 0, -L * .5), (-4.8, 0, -L + 2)], .85, 1.5)
        strap = np.minimum(cord(q, [(0, 5.4, 3.5), (0, 4.6, -7)], .8), cord(q, [(0, -5.4, 3.5), (0, -4.6, -7)], .8))
        d = smin(d, np.minimum(ligament, strap), 1.7)
        pits = np.clip(fbm(q * .55 + 5) - .30, 0, 1) * 2.0
        cracks = np.clip(.08 - np.abs(fbm(q * np.array([.32, .32, .11]) + 3)), 0, 1) * 5
        return d + np.minimum(pits, .8) + np.minimum(cracks, .4) + .2 * fbm(q * 1.1), hard, np.minimum(ligament, strap)
    return f, L


def mesh(fn, lo, hi, step, faces):
    from skimage.measure import marching_cubes
    import fast_simplification
    lo, hi = np.array(lo, float), np.array(hi, float)
    n = np.ceil((hi - lo) / step).astype(int) + 1
    g = np.stack(np.meshgrid(*(lo[k] + step * np.arange(n[k]) for k in range(3)), indexing="ij"), -1)
    d = np.concatenate([fn(part)[0] for part in np.array_split(g, 12)])
    v, t, _, _ = marching_cubes(d, 0, spacing=(step,) * 3)
    v = (v + lo).astype(np.float32)
    # Keep the main body. Drop loose crumbs.
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components
    e = np.concatenate([t[:, :2], t[:, 1:]])
    _, tag = connected_components(sp.coo_matrix((np.ones(len(e)), e.T), (len(v),) * 2))
    big = np.bincount(tag).argmax(); t = t[tag[t[:, 0]] == big]
    v, t = fast_simplification.simplify(v, t.astype(np.int32), target_reduction=max(0, 1 - faces / len(t)))
    v = v.astype(float)
    eps = .35
    grad = np.stack([fn(v + e)[0] - fn(v - e)[0] for e in np.eye(3) * eps], -1)
    grad /= np.linalg.norm(grad, axis=1, keepdims=True) + 1e-9
    # Marching cubes winding is not used. Occlusion from the distance field.
    occ = np.ones(len(v))
    for reach in (1.2, 2.6, 5, 9):
        occ -= np.clip((reach - fn(v + grad * reach)[0]) / reach, 0, 1) * .27
    _, hard, dry = fn(v)
    stain = np.clip((hard - dry) * .28 + .35 + .5 * fbm(v * .12 + 3), 0, 1)     # dried tissue and earth
    return v, grad, np.clip(occ, .06, 1), stain, t


def hand():
    verts, tris, sizes = [], [], []
    v, n, occ, stain, t = mesh(palm, (-22, -38, -26), (42, 44, 124), .85, 5200)
    parts = [(v, n, occ, stain, t)]
    for kind, faces in ((0, 620), (1, 560), (2, 480)):
        f, L = phalanx(kind); sizes.append(L)
        parts.append(mesh(f, (-10, -10, -L - 6), (10, 10, 9), .5, faces))
    ranges = []
    for part, (v, n, occ, stain, t) in enumerate(parts):
        base = len(verts); ranges.append((len(tris) * 3, len(t) * 3))
        verts += [(*(a * .001), *b, o, s, part, 0) for a, b, o, s in zip(v, n, occ, stain)]
        tris += (t + base).tolist()
        print("hand part", part, len(v), "vertices", len(t), "triangles")
    return np.array(verts, float), np.array(tris), ranges, sizes


# ------------------------------------------------------------------- the file
def words(raw):
    raw += b"\0" * (-len(raw) % 4)
    a = np.frombuffer(raw, "<u4")
    # Short lines: Visual C++ limits how long one source line may be.
    rows = ("\n" + ",".join("0x%x" % x for x in a[i:i + 24]) for i in range(0, len(a), 24))
    return ",".join(rows), len(a)


def pack(v, special):
    out = bytearray()
    for x in v:
        p = np.round(np.array(x[:3]) / .25 * 32767).astype(int)
        n = np.round(np.array(x[3:6]) * 127).astype(int)
        out += struct.pack("<3hH", *p, int(x[8])) + struct.pack("<3bB", *n, 0)
        if special:   # letters: texture position. Hand: occlusion and stain.
            out += struct.pack("<2h", *(int(np.clip(round(c * 8192), -32767, 32767)) for c in x[6:8]))
        else:
            out += struct.pack("<2h", int(x[6] * 8192), int(x[7] * 8192))
        out[-5] = int(x[9])
    return bytes(out)


def emit(folder):
    folder = Path(folder)
    text = ["#pragma once", "// Generated by tools/models.py. Controllers from @webxr-input-profiles/assets",
            "// (meta-quest-touch-plus), MIT licence, see THIRD-PARTY.txt. The hand is original.", "#include <cstdint>", "namespace bvr {",
            "// Vertex: int16 x y z in 1/4 m, uint16 part, int8 normal, uint8 shade,",
            "// int16 u v in 1/8192 (letters, or occlusion and stain for the hand)."]
    f = lambda x: "%.6gf" % x if ("." in "%.6g" % x or "e" in "%.6g" % x) else "%.6g.f" % x
    for side in ("left", "right"):
        v, t, moves, mark, spans = controller(folder / f"{side}.glb", side)
        print(side, len(v), "vertices", len(t), "triangles", v[:, :3].min(0), v[:, :3].max(0))
        for name, raw in (("Vertices", pack(v, True)), ("Indices", t.astype("<u2").tobytes()), ("Marks", mark.tobytes())):
            data, n = words(raw); text.append(f"inline constexpr uint32_t {side}{name}[{n}]={{{data}}};")
        text.append(f"inline constexpr int {side}Ranges[6][2]={{" + ",".join("{%d,%d}" % x for x in spans) + "};")
        text.append(f"inline constexpr float {side}Moves[{len(moves)}][12]={{" + ",".join("{" + ",".join(f(x) for x in m.ravel()) + "}" for m in moves) + "};")
    text.append("inline constexpr int markWidth=288,markHeight=64;")
    v, t, ranges, sizes = hand()
    for name, raw in (("Vertices", pack(v, False)), ("Indices", t.astype("<u2").tobytes())):
        data, n = words(raw); text.append(f"inline constexpr uint32_t hand{name}[{n}]={{{data}}};")
    text.append("inline constexpr int handRanges[4][2]={" + ",".join("{%d,%d}" % r for r in ranges) + "};")
    text.append("inline constexpr float phalanxLength[3]={" + ",".join(f(s * .001) for s in sizes) + "};")
    text.append("}")
    (ROOT / "src" / "meshes.h").write_text("\n".join(text) + "\n", newline="\n")
    return v, t


if __name__ == "__main__":
    emit(sys.argv[1])
