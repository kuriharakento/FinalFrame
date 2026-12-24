"""森のステージのモデルを作るスクリプト。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/forest_models.py

- 遺跡（stage1_models.py）と同じ名前で application/Resources/models/forest/ に書き出す。ゲーム側はフォルダを差し替えるだけ
- 石畳・岩・燭台・地面は遺跡と同じ形。柱・門・木・水晶・浮島を、木・きのこ・林に差し替える
"""
import math
import os
import sys

import bmesh
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stage1_models as s  # noqa: E402

s.OUT = os.path.join(s.ROOT, "application", "Resources", "models", "forest")


def leaves(b, center, radius, height, shade):
    """段になった葉の塊（針葉樹の1段）。"""
    bm = s.lathe([(radius * 0.55, 0.0), (radius, height * 0.12), (radius * 0.55, height * 0.55), (0.05, height)], 9, b.rng, 0.12)
    m = Matrix.Translation(center) @ Matrix.Rotation(b.rng.uniform(0, math.tau), 4, "Z")
    b.add(bm, s.GRASS if b.rng.random() < 0.6 else s.MOSS, shade, m, lambda p: 0.55 + 0.45 * min(1.0, max(0.0, (p.z - center[2]) / height)))


def trunk(b, base, height, radius, lean=(0.0, 0.0)):
    x, y, z = base
    pts = [Vector((x + lean[0] * t * t, y + lean[1] * t * t, z + height * t)) for t in (0.0, 0.08, 0.35, 0.65, 1.0)]
    radii = [radius * 1.7, radius * 1.1, radius * 0.92, radius * 0.75, radius * 0.45]
    b.add(s.tube(pts, radii, 8, b.rng), s.WOOD, 0.85, None, s.ground_ao(2.5, 0.5))
    for i in range(5):
        a = math.tau * i / 5 + b.rng.uniform(-0.3, 0.3)
        o = Vector((math.cos(a), math.sin(a), 0)) * radius
        root = [Vector((x, y, z + radius * 1.3)) + o * 0.6, Vector((x, y, z + 0.15)) + o * 2.0, Vector((x, y, z - 0.05)) + o * 3.4]
        b.add(s.tube(root, [radius * 0.5, radius * 0.3, 0.05], 5, b.rng), s.WOOD, 0.7)
    return pts[-1]


def conifer(b, base, height, radius, tiers):
    top = trunk(b, base, height * 0.7, radius * 0.17)
    for i in range(tiers):
        t = i / tiers
        leaves(b, (top.x, top.y, base[2] + height * (0.3 + 0.55 * t)), radius * (1.0 - 0.6 * t), height * 0.28, 0.7 + 0.3 * t)


def build_pillar():
    """大木。高さ 8.5m の基準に合わせる（葉はその上まで）。"""
    b = s.Builder("pillar", 211)
    top = trunk(b, (0, 0, 0), 8.0, 0.55)
    for i, (dz, r) in enumerate(((-2.2, 2.9), (-0.7, 2.6), (0.8, 2.0), (2.1, 1.3))):
        leaves(b, (top.x, top.y, top.z + dz), r, 2.2, 0.68 + 0.1 * i)
    b.export()


def build_pillar_broken():
    """切り株と倒木。"""
    b = s.Builder("pillar_broken", 223)
    jag = lambda a: math.cos(a - 0.7) * 0.35 + b.rng.uniform(-0.2, 0.2)
    b.add(s.lathe([(1.05, 0), (0.7, 0.3), (0.62, 1.2), (0.66, 1.7)], 10, b.rng, 0.05, jag), s.mossy(0.6, 1.3, base=s.WOOD), 0.85, None, s.ground_ao(1.6, 0.55))
    log = [Vector((0.9, -1.4, 0.45)), Vector((2.2, -0.6, 0.4)), Vector((3.4, 0.4, 0.3))]
    b.add(s.tube(log, [0.48, 0.42, 0.3], 8, b.rng), s.mossy(0.7, 1.1, 3, s.WOOD), 0.9, None, s.ground_ao(0.8, 0.5))
    b.export()


def build_arch():
    """2本の木が上で組み合わさる門。開口の幅 8m。"""
    b = s.Builder("arch", 237)
    for side in (-1, 1):
        trunk(b, (side * 5.0, 0, 0), 7.0, 0.6, (-side * 1.0, 0.0))
        limb = [Vector((side * 4.1, 0, 6.6)), Vector((side * 2.6, 0, 8.8)), Vector((side * 0.9, 0.3 * side, 9.8)), Vector((-side * 0.6, 0.3 * side, 10.0))]
        b.add(s.tube(limb, [0.34, 0.26, 0.18, 0.09], 7, b.rng), s.WOOD, 0.85)
        for p, r in ((limb[1], 1.8), (limb[2], 1.5), (Vector((side * 4.9, 0, 6.8)), 2.1)):
            leaves(b, (p.x, p.y, p.z), r, 1.7, 0.85)
    b.export()


def build_tree():
    b = s.Builder("tree", 264)
    conifer(b, (0, 0, -0.1), 6.2, 1.8, 4)
    b.export()


def build_crystal():
    """光るきのこの群れ。高さ約 1.6m。"""
    b = s.Builder("crystal", 271)
    rng = b.rng
    specs = [(0.0, 0.0, 1.5, 0.55)] + [(math.tau * i / 5 + 0.4, 0.65, rng.uniform(0.45, 0.95), rng.uniform(0.2, 0.34)) for i in range(5)]
    for a, dist, h, r in specs:
        x, y = math.cos(a) * dist, math.sin(a) * dist
        b.add(s.lathe([(r * 0.28, -0.1), (r * 0.2, h * 0.75)], 7, rng, 0.05), s.GLOW, 0.45, Matrix.Translation((x, y, 0)))
        b.add(s.lathe([(r, 0.0), (r * 0.82, r * 0.35), (r * 0.3, r * 0.62)], 9, rng, 0.06), s.GLOW, 0.95, Matrix.Translation((x, y, h * 0.7)))
    b.export()


def build_island():
    """遠景の林をのせた浮島。上面の半径は約 1。"""
    b = s.Builder("island", 327)
    rng = b.rng
    bm = s.lathe([(0.15, -1.15), (0.34, -0.85), (0.6, -0.55), (1.0, -0.08), (0.94, 0.02)], 12, rng, 0.13)
    b.add(bm, lambda c, n: s.GRASS if n.z > 0.5 else s.STONE, 0.95)
    for x, y, h in ((0.0, 0.1, 1.1), (0.45, -0.2, 0.75), (-0.4, -0.25, 0.85), (-0.3, 0.45, 0.6), (0.4, 0.4, 0.55)):
        for t in range(3):
            leaves(b, (x, y, h * 0.22 * t), h * (0.36 - 0.08 * t), h * 0.45, 0.75 + 0.1 * t)
    b.export()


if __name__ == "__main__":
    os.makedirs(s.OUT, exist_ok=True)
    s.write_palette()
    build_pillar()
    build_pillar_broken()
    build_arch()
    s.build_rocks()
    build_tree()
    build_crystal()
    s.build_torch()
    s.build_flame()
    s.build_floor()
    s.build_ground()
    build_island()
