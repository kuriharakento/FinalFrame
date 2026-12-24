"""ステージ1のモデルを作るスクリプト。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/stage1_models.py

- application/Resources/models/stage/<名前>/<名前>.obj と、共有のパレット stage/palette.png を書き出す
- 乱数の種はモデルごとに固定。同じ Blender なら何度実行しても同じ形になる
- Blender の中では Z が上、1 = 1m、原点は足元。書き出しで Y が上に直す（cube.obj と同じ向き）
- 色はパレット（横 = 素材、縦 = 明るさ）を UV で引く。ゲーム側の色はそこに掛け算される
"""
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# 出力先。末尾に「-- <フォルダ>」を付けると変えられる（再現の確認用）
OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else os.path.join(ROOT, "application", "Resources", "models", "stage")

# パレットの列。値はリニアの色。石は白に近くして、ゲーム側の色で決める
STONE, MOSS, WOOD, METAL, GLOW, DIRT, GRASS, FLAME = range(8)
PALETTE = [
    (1.00, 0.98, 0.94), (0.42, 0.58, 0.28), (0.80, 0.60, 0.44), (0.34, 0.31, 0.32),
    (1.00, 1.00, 1.00), (0.70, 0.56, 0.42), (0.52, 0.66, 0.38), (1.00, 0.80, 0.55),
]
COLUMN_PIXELS = 16
ROWS = 64
MIN_SHADE = 0.15  # 一番下の行の明るさ

# 広場の半径（ゲームの StageField の plazaRadius_ と同じ。45m の闘技場の外接円 + 余白）
PLAZA_RADIUS = 32.32
SECTORS = 16
SECTOR_ANGLE = math.tau / SECTORS


class Builder:
    """面を集めて OBJ にする。面ごとに素材、頂点ごとに明るさを持つ。"""

    def __init__(self, name, seed):
        self.name = name
        self.rng = random.Random(seed)
        self.tris = []  # ((位置 x3), 法線, 素材, (明るさ x3))

    def add(self, bm, color=STONE, shade=1.0, matrix=None, ao=None):
        """bmesh を足して解放する。color は番号か、(中心, 法線) から番号を返す関数。"""
        if matrix is not None:
            bm.transform(matrix)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if bm.calc_volume(signed=True) < 0.0:
            # 小さい部品で、自動の向き直しが全部内向きにそろうことがある
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.normal_update()
        for f in bm.faces:
            if f.calc_area() < 1e-7:
                continue
            c = f.calc_center_median()
            col = color(c, f.normal) if callable(color) else color
            pts = [v.co.copy() for v in f.verts]
            s = [min(1.0, max(MIN_SHADE, shade * (ao(p) if ao else 1.0))) for p in pts]
            self.tris.append((pts, f.normal.copy(), col, s))
        bm.free()

    def export(self):
        folder = os.path.join(OUT, self.name)
        os.makedirs(folder, exist_ok=True)
        pos, nrm, tex = {}, {}, {}
        faces = []

        def index(table, key):
            return table.setdefault(key, len(table) + 1)

        for pts, n, col, shades in self.tris:
            face = []
            ni = index(nrm, "%.4f %.4f %.4f" % (n.x, n.z, -n.y))
            for p, s in zip(pts, shades):
                vi = index(pos, "%.5f %.5f %.5f" % (p.x, p.z, -p.y))
                u = (col + 0.5) / len(PALETTE)
                v = (0.5 + (s - MIN_SHADE) / (1.0 - MIN_SHADE) * (ROWS - 1)) / ROWS
                ti = index(tex, "%.5f %.5f" % (u, v))
                face.append("%d/%d/%d" % (vi, ti, ni))
            faces.append("f " + " ".join(face))
        with open(os.path.join(folder, self.name + ".obj"), "w", newline="\n") as f:
            f.write("# tools/blender/stage1_models.py\nmtllib %s.mtl\no %s\n" % (self.name, self.name))
            for prefix, table in (("v", pos), ("vn", nrm), ("vt", tex)):
                for key in table:
                    f.write("%s %s\n" % (prefix, key))
            f.write("usemtl stage\n" + "\n".join(faces) + "\n")
        with open(os.path.join(folder, self.name + ".mtl"), "w", newline="\n") as f:
            f.write("newmtl stage\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../palette.png\n")
        print("MODEL %-14s tris=%5d" % (self.name, len(self.tris)))


# ---- 形の部品 ----------------------------------------------------------------

def ground_ao(height, floor=0.55):
    """足元ほど暗くする。接地して見えるようにする焼き込み。"""
    return lambda p: floor + (1.0 - floor) * min(1.0, max(0.0, p.z / height))


def mossy(amount, scale=0.8, seed=0.0, base=STONE):
    """上を向いた面にだけ、まだらに苔を付ける。"""
    def pick(c, n):
        v = noise.noise(Vector((c.x * scale + seed, c.y * scale, c.z * scale)))
        return MOSS if n.z > 0.55 and v > 1.0 - amount * 1.6 else base
    return pick


def block(rng, size, bevel=0.08, jitter=0.03, chips=1):
    """面取りして角を欠いた石のブロック。原点は中心。"""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    sx, sy, sz = size
    for v in bm.verts:
        v.co = Vector((v.co.x * sx + rng.uniform(-jitter, jitter), v.co.y * sy + rng.uniform(-jitter, jitter),
                       v.co.z * sz + rng.uniform(-jitter, jitter) * 0.5))
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1, affect="EDGES", profile=0.5)
    small = min(size)
    for _ in range(chips):
        # 角を斜めの平面で切り落とす
        corner = Vector((rng.choice((-1, 1)) * sx / 2, rng.choice((-1, 1)) * sy / 2, rng.choice((-1, 1)) * sz / 2))
        n = Vector((math.copysign(rng.uniform(0.5, 1.0), corner.x), math.copysign(rng.uniform(0.5, 1.0), corner.y),
                    math.copysign(rng.uniform(0.5, 1.0), corner.z))).normalized()
        cut(bm, corner - n * small * rng.uniform(0.18, 0.36), n)
    return bm


def cut(bm, point, normal):
    """平面の外側を切り落とす。残りを凸包で張り直すので、切り口に穴が残らない（凸な形にだけ使う）。"""
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=point, plane_no=normal, clear_outer=True)
    rebuild_hull(bm)


def rebuild_hull(bm):
    """頂点を包む凸包に作り直す。"""
    # 並びを座標で決める。そのままだと、同じ種でも実行ごとに三角形の分け方が変わることがある
    points = sorted((v.co.copy() for v in bm.verts), key=lambda p: (round(p.x, 4), round(p.y, 4), round(p.z, 4)))
    bm.clear()
    for p in points:
        bm.verts.new(p)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    res = bmesh.ops.convex_hull(bm, input=bm.verts)
    inside = [g for g in res["geom_interior"] + res["geom_unused"] if isinstance(g, bmesh.types.BMVert)]
    if inside:
        bmesh.ops.delete(bm, geom=list(dict.fromkeys(inside)), context="VERTS")
    # 同じ平面の三角形をまとめて、余計な辺を消す
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1.0), verts=bm.verts, edges=bm.edges)


def lathe(rings, sides, rng=None, jitter=0.0, top=None):
    """(半径, 高さ) の列を回した立体。top は最上段の高さを角度ごとに変える関数。"""
    bm = bmesh.new()
    loops = []
    for i, (r, z) in enumerate(rings):
        loop = []
        for k in range(sides):
            a = math.tau * (k + 0.5) / sides
            rr = r * (1.0 + (rng.uniform(-jitter, jitter) if rng else 0.0))
            zz = z + (top(a) if top and i == len(rings) - 1 else 0.0)
            loop.append(bm.verts.new((math.cos(a) * rr, math.sin(a) * rr, zz)))
        loops.append(loop)
    for a, b in zip(loops, loops[1:]):
        for k in range(sides):
            n = (k + 1) % sides
            bm.faces.new((a[k], a[n], b[n], b[k]))
    bm.faces.new(loops[0][::-1])
    # 上のふたは中心から張る（ギザギザでも裏返らない）
    center = sum((v.co for v in loops[-1]), Vector()) / sides
    if top:
        center.z -= 0.12
    c = bm.verts.new(center)
    for k in range(sides):
        bm.faces.new((loops[-1][k], loops[-1][(k + 1) % sides], c))
    return bm


def boulder(rng, scale, subdivisions=2, cuts=7, roughness=0.18):
    """球をノイズでゆがめて、平面で何度か削った岩。原点は中心。"""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=1.0)
    offset = Vector((rng.uniform(0, 50), rng.uniform(0, 50), rng.uniform(0, 50)))
    for v in bm.verts:
        v.co *= 1.0 + noise.noise(v.co * 1.3 + offset) * roughness * 2.0
    for _ in range(cuts):
        n = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.4, 1))).normalized()
        cut(bm, n * rng.uniform(0.66, 0.9), n)
    bmesh.ops.scale(bm, vec=Vector(scale), verts=bm.verts)
    return bm


# ---- モデル ------------------------------------------------------------------

def shaft(b, z, drums, sides=10, radius=0.68):
    """円柱を、少しずつずれた輪切りの石で積む。上端の高さを返す。"""
    rng = b.rng
    for i, h in enumerate(drums):
        r0 = radius * (1.0 - 0.025 * i)
        r1 = radius * (1.0 - 0.025 * (i + 1))
        e = 0.06
        bm = lathe([(r0 - e, 0), (r0, e), ((r0 + r1) / 2, h / 2), (r1, h - e), (r1 - e, h)], sides, rng, 0.022)
        if rng.random() < 0.7:
            a = rng.uniform(0, math.tau)
            n = Vector((math.cos(a), math.sin(a), rng.choice((-0.8, 0.8)))).normalized()
            cut(bm, Vector((math.cos(a) * r0, math.sin(a) * r0, h if n.z > 0 else 0)) - n * 0.2, n)
        m = Matrix.Translation((rng.uniform(-0.035, 0.035), rng.uniform(-0.035, 0.035), z)) @ Matrix.Rotation(rng.uniform(0, 1), 4, "Z")
        b.add(bm, mossy(0.3, seed=i * 3.1), rng.uniform(0.80, 1.0), m, ground_ao(2.4, 0.62))
        z += h
    return z


def plinth(b):
    b.add(block(b.rng, (2.1, 2.1, 0.45), 0.07, 0.03, 3), mossy(0.62), 0.86, Matrix.Translation((0, 0, 0.2)), ground_ao(0.6, 0.6))
    b.add(block(b.rng, (1.75, 1.75, 0.35), 0.08, 0.02, 2), mossy(0.45, seed=4), 0.94, Matrix.Translation((0, 0, 0.58)))
    b.add(lathe([(0.84, 0), (0.88, 0.08), (0.88, 0.16), (0.72, 0.28)], 10, b.rng, 0.01), STONE, 0.9, Matrix.Translation((0, 0, 0.74)))
    return 1.0


def build_pillar():
    """石柱。高さ 8.5m、幅 1.6m（柱の太さ）を基準にする。"""
    b = Builder("pillar", 11)
    z = shaft(b, plinth(b), (1.45, 1.2, 1.5, 1.15, 1.2))
    b.add(lathe([(0.62, 0), (0.74, 0.12), (0.72, 0.2), (0.98, 0.5)], 10, b.rng, 0.012), STONE, 0.96, Matrix.Translation((0, 0, z)))
    b.add(block(b.rng, (2.0, 2.0, 0.5), 0.08, 0.03, 4), mossy(0.7, seed=8), 1.0, Matrix.Translation((0, 0, z + 0.74)))
    b.export()


def build_pillar_broken():
    """折れた石柱。足元に、落ちた輪切りと瓦礫。"""
    b = Builder("pillar_broken", 23)
    rng = b.rng
    z = shaft(b, plinth(b), (1.4,))
    jag = [rng.uniform(-0.5, 0.25) for _ in range(10)]
    slope = 0.45
    top = lambda a: math.cos(a - 0.7) * slope + jag[int(a / math.tau * 10) % 10]
    b.add(lathe([(0.61, 0), (0.66, 0.06), (0.65, 0.5), (0.63, 1.1)], 10, rng, 0.02, top), mossy(0.75, 1.5), 0.95, Matrix.Translation((0, 0, z)))
    # 転がった輪切り
    fallen = lathe([(0.56, 0), (0.63, 0.06), (0.63, 1.3), (0.56, 1.4)], 10, rng, 0.03)
    cut(fallen, Vector((0.2, 0, 1.1)), Vector((0.5, 0.2, 0.8)).normalized())
    m = Matrix.Translation((1.75, -0.9, 0.55)) @ Matrix.Rotation(0.5, 4, "Z") @ Matrix.Rotation(math.pi / 2, 4, "X")
    b.add(fallen, mossy(0.6, 1.2, 5), 0.9, m, ground_ao(0.9, 0.5))
    for x, y, s in ((-1.6, 0.5, 0.42), (1.35, 0.85, 0.34), (0.3, -1.7, 0.3), (-1.2, -1.35, 0.24)):
        m = Matrix.Translation((x, y, s * 0.32)) @ Matrix.Rotation(rng.uniform(0, 3), 4, "Z") @ Matrix.Rotation(rng.uniform(-0.3, 0.3), 4, "X")
        b.add(block(rng, (s * 1.7, s * 1.2, s), s * 0.14, s * 0.12, 2), mossy(0.5, 1.5, x), rng.uniform(0.78, 0.95), m, ground_ao(0.5, 0.55))
    b.export()


def build_arch():
    """門のアーチ。開口の幅 8m、全体の高さは約 13m。"""
    b = Builder("arch", 37)
    rng = b.rng
    spring = 7.2      # アーチが始まる高さ
    inner, outer = 4.0, 5.75
    for side in (-1, 1):
        x = side * 4.95
        b.add(block(rng, (3.3, 3.2, 0.9), 0.12, 0.05, 3), mossy(0.7, 0.6, side), 0.84, Matrix.Translation((x, 0, 0.42)), ground_ao(1.2, 0.55))
        z, i = 0.86, 0
        while z < spring - 0.75:
            h = rng.uniform(0.95, 1.3)
            h = min(h, spring - 0.6 - z)
            wide = 2.15 if i % 2 else 2.4
            m = Matrix.Translation((x + rng.uniform(-0.05, 0.05), rng.uniform(-0.05, 0.05), z + h / 2)) @ Matrix.Rotation(rng.uniform(-0.03, 0.03), 4, "Z")
            b.add(block(rng, (wide, wide * 0.95, h), 0.09, 0.03, 1 + i % 2), mossy(0.35, 0.7, z), rng.uniform(0.80, 1.0), m, ground_ao(3.0, 0.62))
            z += h
            i += 1
        b.add(block(rng, (2.9, 2.8, spring - z), 0.1, 0.03, 2), mossy(0.6, 0.7, side * 3), 0.97, Matrix.Translation((x, 0, (z + spring) / 2)))
    # 迫石（くさび形の石）を半円に並べる
    count = 11
    for i in range(count):
        a0 = math.pi * i / count + 0.012
        a1 = math.pi * (i + 1) / count - 0.012
        key = i == count // 2
        ro = outer + (0.55 if key else rng.uniform(-0.08, 0.12))
        ri = inner - (0.25 if key else 0.0)
        depth = 1.25 if key else 1.0 + rng.uniform(-0.05, 0.05)
        bm = bmesh.new()
        ring = []
        for y in (-depth, depth):
            for r, a in ((ri, a0), (ro, a0), (ro, a1), (ri, a1)):
                ring.append(bm.verts.new((math.cos(a) * r, y, math.sin(a) * r)))
        for q in ((0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
            bm.faces.new([ring[k] for k in q])
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=0.09, segments=1, affect="EDGES", profile=0.5)
        if i in (2, 8):
            a = (a0 + a1) / 2
            n = Vector((math.cos(a), 0.7 if i == 2 else -0.7, math.sin(a))).normalized()
            cut(bm, Vector((math.cos(a) * ro, math.copysign(depth, n.y), math.sin(a) * ro)) - n * 0.45, n)
        else:
            rebuild_hull(bm)
        b.add(bm, mossy(0.65, 0.6, 9), 1.0 if key else rng.uniform(0.82, 0.97), Matrix.Translation((0, 0, spring)))
    b.export()


def build_rocks():
    """岩 3 種。だいたい幅 2m。底は地面に埋める。"""
    for name, seed, scale, lift, cuts in (("rock_a", 41, (1.1, 0.9, 0.8), 0.42, 8), ("rock_b", 47, (0.8, 0.75, 1.5), 0.85, 9), ("rock_c", 53, (1.4, 1.0, 0.5), 0.26, 7)):
        b = Builder(name, seed)
        b.add(boulder(b.rng, scale, 2, cuts), mossy(0.72, 1.1, seed), 0.95, Matrix.Translation((0, 0, lift)), ground_ao(0.9, 0.5))
        for i in range(2):
            a = b.rng.uniform(0, math.tau)
            s = b.rng.uniform(0.28, 0.42)
            m = Matrix.Translation((math.cos(a) * scale[0] * 1.05, math.sin(a) * scale[1] * 1.15, s * 0.35))
            b.add(boulder(b.rng, (s, s * 0.85, s * 0.75), 1, 4), mossy(0.5, 2.0, i), 0.9, m, ground_ao(0.5, 0.55))
        b.export()


def tube(points, radii, sides, rng):
    """点の列に沿った、先細りの枝。"""
    bm = bmesh.new()
    loops = []
    for i, p in enumerate(points):
        d = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        side = d.cross(Vector((0.31, 0.95, 0.1))).normalized()
        up = d.cross(side)
        loop = []
        for k in range(sides):
            a = math.tau * k / sides
            r = radii[i] * rng.uniform(0.86, 1.14)
            loop.append(bm.verts.new(p + side * math.cos(a) * r + up * math.sin(a) * r))
        loops.append(loop)
    for a, c in zip(loops, loops[1:]):
        for k in range(sides):
            n = (k + 1) % sides
            bm.faces.new((a[k], a[n], c[n], c[k]))
    bm.faces.new(loops[0][::-1])
    bm.faces.new(loops[-1])
    return bm


def build_tree():
    """枯れ木。高さ約 5.5m。"""
    b = Builder("tree", 64)
    rng = b.rng

    def branch(start, direction, length, radius, depth):
        steps = 4 if depth == 0 else 3
        pts, radii = [start], [radius * (1.5 if depth == 0 else 1.0)]
        p, d = start.copy(), direction.normalized()
        for i in range(steps):
            d = (d + Vector((rng.uniform(-0.32, 0.32), rng.uniform(-0.32, 0.32), rng.uniform(-0.05, 0.2)))).normalized()
            p = p + d * (length / steps)
            pts.append(p.copy())
            radii.append(max(0.018, radius * (1.0 - 0.72 * (i + 1) / steps)))
        b.add(tube(pts, radii, (7, 5, 4, 3)[depth], rng), WOOD, rng.uniform(0.75, 1.0), None, ground_ao(2.0, 0.5))
        if depth >= 3:
            return
        for i in range((5, 3, 2)[depth]):
            at = rng.randint(2 if depth == 0 else 1, steps)
            a = i * 2.4 + rng.uniform(-0.4, 0.4)
            out = Vector((math.cos(a), math.sin(a), rng.uniform(0.25, 0.75)))
            branch(pts[at], out + d * 0.5, length * rng.uniform(0.45, 0.62), radii[at] * 0.72, depth + 1)

    branch(Vector((0, 0, -0.1)), Vector((0.12, 0.05, 1)), 3.6, 0.27, 0)
    # 根
    for i in range(5):
        a = math.tau * i / 5 + rng.uniform(-0.3, 0.3)
        o = Vector((math.cos(a), math.sin(a), 0))
        pts = [o * 0.12 + Vector((0, 0, 0.5)), o * 0.42 + Vector((0, 0, 0.16)), o * rng.uniform(0.85, 1.2) + Vector((0, 0, -0.06))]
        b.add(tube(pts, [0.17, 0.12, 0.03], 5, rng), WOOD, 0.8, None, ground_ao(0.8, 0.5))
    b.export()


def build_crystal():
    """魔法の水晶の群れ。高さ約 2.2m。ライト無しで描くので、面ごとの明るさを焼き込む。"""
    b = Builder("crystal", 71)
    rng = b.rng
    light = Vector((-0.5, -0.35, 0.79))
    specs = [(0.0, 0.0, 2.2, 0.36)] + [(math.tau * i / 6 + 0.3, 0.42, rng.uniform(0.8, 1.5), rng.uniform(0.17, 0.26)) for i in range(6)]
    for a, dist, h, r in specs:
        bm = lathe([(r * 0.8, -0.2), (r, h * 0.35), (r * 0.92, h * 0.76)], 6, rng, 0.05)
        # 平らなふたの中心を引き上げて、とがらせる
        tip = max(bm.verts, key=lambda v: (len(v.link_edges) == 6, v.co.z))
        tip.co = Vector((r * 0.15, 0, h))
        lean = 0.0 if dist == 0 else rng.uniform(0.3, 0.55)
        m = Matrix.Translation((math.cos(a) * dist, math.sin(a) * dist, 0)) @ Matrix.Rotation(a, 4, "Z") @ Matrix.Rotation(lean, 4, "Y")
        bm.transform(m)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.normal_update()
        for f in bm.faces:
            facet = 0.42 + 0.5 * max(0.0, f.normal.dot(light)) + rng.uniform(-0.06, 0.08)
            pts = [v.co.copy() for v in f.verts]
            b.tris.append((pts, f.normal.copy(), GLOW, [min(1.0, max(0.2, facet * (0.6 + 0.4 * min(1.0, max(0.0, p.z / h))))) for p in pts]))
        bm.free()
    b.export()


def build_torch():
    """石の台の上に鉄の皿を載せた燭台。皿の上端は 1.9m。炎は別モデル。"""
    b = Builder("torch", 83)
    rng = b.rng
    b.add(block(rng, (0.95, 0.95, 0.3), 0.06, 0.02, 2), mossy(0.5, 2.0), 0.85, Matrix.Translation((0, 0, 0.13)), ground_ao(0.4, 0.6))
    b.add(lathe([(0.3, 0), (0.32, 0.06), (0.2, 0.2), (0.17, 0.85), (0.24, 1.05), (0.24, 1.12)], 8, rng, 0.02), STONE, 0.95, Matrix.Translation((0, 0, 0.27)), ground_ao(1.0, 0.65))
    b.add(lathe([(0.18, 0), (0.34, 0.12), (0.52, 0.42), (0.56, 0.44), (0.56, 0.5), (0.46, 0.5), (0.3, 0.3)], 8, rng, 0.01), METAL, 1.0, Matrix.Translation((0, 0, 1.38)))
    for i in range(4):
        # 皿を支える爪
        a = math.tau * (i + 0.5) / 4
        o = Vector((math.cos(a), math.sin(a), 0))
        pts = [o * 0.2 + Vector((0, 0, 1.2)), o * 0.5 + Vector((0, 0, 1.45)), o * 0.62 + Vector((0, 0, 1.82)), o * 0.52 + Vector((0, 0, 2.05))]
        b.add(tube(pts, [0.05, 0.05, 0.045, 0.012], 4, rng), METAL, 0.9)
    b.export()


def build_flame():
    """炎。原点は皿の上。ライト無しで描く。根元ほど明るい。"""
    b = Builder("flame", 89)
    rng = b.rng
    for x, y, h, r in ((0, 0, 1.0, 0.27), (0.17, 0.08, 0.62, 0.16), (-0.13, 0.13, 0.7, 0.17), (0.02, -0.18, 0.55, 0.15)):
        bend = rng.uniform(-0.1, 0.1)
        bm = lathe([(r * 0.55, 0), (r, h * 0.22), (r * 0.72, h * 0.5), (r * 0.3, h * 0.8), (0.012, h)], 6, rng, 0.08)
        for v in bm.verts:
            v.co.x += bend * (v.co.z / h) ** 2
        b.add(bm, FLAME, 1.0, Matrix.Translation((x, y, 0)), lambda p, h=h: 1.0 - 0.6 * max(0.0, p.z / h))
    b.export()


def build_floor():
    """石畳。広場を 16 等分した扇形を 2 種類。目地まで含めて 1 つのモデル。

    石の上面は y = 0.01 までに収める。攻撃範囲の赤い塗りは y = 0.03 なので、これより上げると埋まって見えなくなる。
    """
    course = 1.5          # 1 周の石の幅
    gap = 0.024           # 目地の半分
    groove = -0.07        # 目地の深さ
    count = int(PLAZA_RADIUS // course)
    width = PLAZA_RADIUS / count
    # 2 種類で継ぎ目がずれないよう、並べ方は同じ乱数で先に決める
    layout_rng = random.Random(97)
    layout = []
    for ring in range(count):
        mid = width * (ring + 0.5)
        n = max(1, round(mid * SECTOR_ANGLE / 1.9))
        cuts = [(i + (layout_rng.uniform(-0.14, 0.14) if i else 0.0)) / n for i in range(n)]
        layout.append((ring, layout_rng.random(), cuts + [1.0]))
    for name, seed in (("floor_a", 101), ("floor_b", 103)):
        b = Builder(name, seed)
        rng = b.rng
        # 目地の面
        bm = bmesh.new()
        c = bm.verts.new((0, 0, groove))
        arc = [bm.verts.new((math.cos(SECTOR_ANGLE * i / 4) * PLAZA_RADIUS * 1.003, math.sin(SECTOR_ANGLE * i / 4) * PLAZA_RADIUS * 1.003, groove)) for i in range(5)]
        for i in range(4):
            bm.faces.new((c, arc[i], arc[i + 1]))
        add_up(b, bm, DIRT, 0.55)
        for ring, offset, cuts in layout:
            r0, r1 = width * ring, width * (ring + 1)
            for i in range(len(cuts) - 1):
                a0 = SECTOR_ANGLE * (cuts[i] + offset)
                a1 = SECTOR_ANGLE * (cuts[i + 1] + offset)
                stone_slab(b, rng, r0, r1, a0, a1, gap, groove, ring, count)
        # 縁石。広場の外側を一段高く囲う
        for i in range(5):
            a0, a1 = SECTOR_ANGLE * i / 5, SECTOR_ANGLE * (i + 1) / 5
            a = (a0 + a1) / 2
            m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((PLAZA_RADIUS + 0.42, 0, 0.1 + rng.uniform(-0.03, 0.03))) @ Matrix.Rotation(rng.uniform(-0.03, 0.03), 4, "Y")
            b.add(block(rng, (0.78, (PLAZA_RADIUS + 0.4) * (a1 - a0) - 0.06, 0.62), 0.07, 0.025, 1), mossy(0.55, 0.9, seed), rng.uniform(0.8, 1.0), m, ground_ao(0.3, 0.7))
        b.export()


def add_up(b, bm, color, shade):
    """上向きの一枚板として足す（閉じていない面は自動の向き直しが当てにならない）。"""
    bm.normal_update()
    for f in bm.faces:
        if f.normal.z < 0:
            f.normal_flip()
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    for f in bm.faces:
        pts = [v.co.copy() for v in f.verts]
        s = [shade(p) if callable(shade) else shade for p in pts]
        col = color(f.calc_center_median(), f.normal) if callable(color) else color
        b.tris.append((pts, f.normal.copy(), col, s))
    bm.free()


def stone_slab(b, rng, r0, r1, a0, a1, gap, groove, ring, count):
    """石畳の 1 枚。扇形の輪郭を少しゆがめ、縁を面取りして目地へ落とす。底は見えないので作らない。"""
    steps = 1 if ring < 1 else 2
    mid = (r0 + r1) / 2
    ga = gap / max(mid, 0.6)
    outline = []
    lo, hi = (r0 + gap if ring else 0.12), r1 - gap
    for i in range(steps + 1):
        a = a0 + ga + (a1 - a0 - 2 * ga) * i / steps
        outline.append((hi, a))
    for i in range(steps, -1, -1):
        a = a0 + ga + (a1 - a0 - 2 * ga) * i / steps
        outline.append((lo, a))
    pts = []
    for r, a in outline:
        rr = r + rng.uniform(-0.035, 0.0) if r == hi else r + rng.uniform(0.0, 0.035)
        pts.append(Vector((math.cos(a) * rr, math.sin(a) * rr, 0)))
    # たまに角を欠く
    if rng.random() < 0.3:
        k = rng.choice((0, steps, steps + 1, 2 * steps + 1))
        n = len(pts)
        p, q, s = pts[k], pts[k - 1], pts[(k + 1) % n]
        c = rng.uniform(0.16, 0.34)
        pts[k:k + 1] = [p.lerp(q, min(0.4, c / max(0.01, (p - q).length))), p.lerp(s, min(0.4, c / max(0.01, (p - s).length)))]
    center = sum(pts, Vector()) / len(pts)
    top = rng.uniform(-0.012, 0.008)
    tilt = Vector((rng.uniform(-0.004, 0.004), rng.uniform(-0.004, 0.004), 0))
    bm = bmesh.new()
    low = [bm.verts.new((p.x, p.y, groove)) for p in pts]
    edge = [bm.verts.new((p.x, p.y, top - 0.028)) for p in pts]
    inner = []
    for p in pts:
        d = center - p
        q = p + d * min(0.4, 0.075 / max(d.length, 0.01))
        inner.append(bm.verts.new((q.x, q.y, min(0.01, top + tilt.dot(q - center)))))
    n = len(pts)
    for lower, upper in ((low, edge), (edge, inner)):
        for k in range(n):
            j = (k + 1) % n
            bm.faces.new((lower[k], lower[j], upper[j], upper[k]))
    bm.faces.new(inner)
    shade = 0.80 + rng.uniform(-0.13, 0.13) + (0.05 if ring % 4 == 3 else 0.0)
    moss = rng.random() < 0.05 + 0.10 * (ring / count)
    side = shade * 0.72
    # 輪郭の向きは反時計回り。外向きの法線になっている
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    for f in bm.faces:
        flip = f.normal.z < 0
        if flip:
            f.normal_flip()
        pts3 = [v.co.copy() for v in f.verts]
        flat = f.normal.z > 0.97
        col = MOSS if moss and not flat else STONE
        b.tris.append((pts3, f.normal.copy(), col, [min(1.0, shade if p.z > top - 0.02 else side * 0.8) for p in pts3]))
    bm.free()


def build_ground():
    """広場の外の地面。ふちが崩れた浮島の形。半径は広場の約 1.8 倍。"""
    b = Builder("ground", 113)
    rng = b.rng
    around = 56
    rings = [(PLAZA_RADIUS - 1.0, 0.0), (PLAZA_RADIUS + 1.2, 0.0), (36.5, 0.15), (41.0, 0.35), (46.5, 0.45), (52.0, 0.45), (57.5, 0.4)]

    def height(r, a, amount):
        n = noise.noise(Vector((math.cos(a) * r * 0.09 + 7, math.sin(a) * r * 0.09, 3.0)))
        return -0.06 + amount * (0.35 + n * 1.1)

    bm = bmesh.new()
    loops = []
    for i, (r, amount) in enumerate(rings):
        loop = []
        for k in range(around):
            a = math.tau * (k + (0.5 if i % 2 else 0.0)) / around
            rr = r + (rng.uniform(-0.8, 0.8) if 2 <= i < len(rings) - 1 else 0.0)
            if i == len(rings) - 1:
                rr += noise.noise(Vector((math.cos(a) * 3, math.sin(a) * 3, 9))) * 5.0 + rng.uniform(-0.9, 0.9)
            loop.append(bm.verts.new((math.cos(a) * rr, math.sin(a) * rr, height(rr, a, amount))))
        loops.append(loop)
    # 崖。下へ行くほどすぼめる
    for drop, shrink in ((-3.0, 0.97), (-9.0, 0.84)):
        loop = []
        for k in range(around):
            v = loops[len(rings) - 1][k].co
            loop.append(bm.verts.new((v.x * shrink * rng.uniform(0.97, 1.02), v.y * shrink * rng.uniform(0.97, 1.02), drop + rng.uniform(-1.0, 1.0))))
        loops.append(loop)
    for a, c in zip(loops, loops[1:]):
        for k in range(around):
            n = (k + 1) % around
            bm.faces.new((a[k], c[k], c[n], a[n]))
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    for f in bm.faces:
        c = f.calc_center_median()
        grass = noise.noise(Vector((c.x * 0.13, c.y * 0.13, 1.0)))
        cliff = f.normal.z < 0.5
        col = STONE if cliff else (GRASS if grass > -0.12 else DIRT)
        pts = [v.co.copy() for v in f.verts]
        s = rng.uniform(0.66, 0.9)
        b.tris.append((pts, f.normal.copy(), col, [max(MIN_SHADE, s * (0.75 if cliff else 1.0) * (0.7 if p.length < PLAZA_RADIUS + 1.5 else 1.0)) for p in pts]))
    bm.free()
    b.export()


def build_island():
    """遠景の浮島。上面の半径は約 1、原点は上面。ゲーム側で大きくする。"""
    b = Builder("island", 127)
    rng = b.rng
    sides = 12
    rings = [(0.15, -1.15), (0.34, -0.85), (0.55, -0.6), (0.82, -0.3), (1.0, -0.08), (0.94, 0.02)]
    bm = lathe(rings, sides, rng, 0.13)
    for v in bm.verts:
        v.co.z += rng.uniform(-0.05, 0.05) * (1.0 if v.co.z < -0.05 else 0.4)
    b.add(bm, lambda c, n: GRASS if n.z > 0.5 else STONE, 0.95, None, lambda p: 0.55 + 0.45 * min(1.0, max(0.0, 1.0 + p.z)))
    b.add(boulder(rng, (0.2, 0.17, 0.24), 1, 3), STONE, 0.9, Matrix.Translation((0.25, 0.2, 0.1)))
    b.add(boulder(rng, (0.12, 0.13, 0.3), 1, 3), STONE, 0.85, Matrix.Translation((-0.3, 0.05, 0.14)))
    b.export()


def write_palette():
    """パレット画像。横 = 素材、縦 = 明るさ（上ほど明るい）。"""
    width = COLUMN_PIXELS * len(PALETTE)
    image = bpy.data.images.new("palette", width, ROWS, alpha=False)
    image.colorspace_settings.name = "sRGB"

    def srgb(c):
        return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055

    pixels = []
    for y in range(ROWS):
        shade = MIN_SHADE + (1.0 - MIN_SHADE) * y / (ROWS - 1)
        for x in range(width):
            r, g, bl = PALETTE[x // COLUMN_PIXELS]
            pixels += [srgb(r * shade), srgb(g * shade), srgb(bl * shade), 1.0]
    image.pixels = pixels
    image.filepath_raw = os.path.join(OUT, "palette.png")
    image.file_format = "PNG"
    image.save()


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    write_palette()
    build_pillar()
    build_pillar_broken()
    build_arch()
    build_rocks()
    build_tree()
    build_crystal()
    build_torch()
    build_flame()
    build_floor()
    build_ground()
    build_island()
