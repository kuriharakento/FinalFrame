"""空間のゆがみ（裂け目）のモデルを書き出す。Blender は要らない。
python tools/blender/make_rift_models.py
裂け目そのものはシェーダー（Rift.PS.hlsl）で描くので、ここは敵の出る予告に使う面だけ。
"""
import math
import os
import random

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "application", "Resources", "models", "rift")
SEED = 11
# 外周の角の数と、内側の輪の角の数・大きさ
OUTER = 22
INNER = 9
INNER_RADIUS = 0.45
CRACK_WIDTH = 0.006
EDGE_WIDTH = 0.035

rng = random.Random(SEED)


def outline():
    """縦に長い裂け目。上下は細くとがって、左右の縁は不ぞろいに欠けている。x も y も -1〜1。"""
    side = OUTER // 2
    points = []
    for sign in (1, -1):
        for i in range(side):
            # 右は下から上、左は上から下
            t = (i + (rng.uniform(-0.3, 0.3) if i else 0.0)) / side
            y = sign * (t * 2.0 - 1.0)
            width = (1.0 - abs(y) ** 1.7) * (rng.uniform(0.85, 1.0) if i % 2 else rng.uniform(0.6, 0.9))
            points.append((sign * width + 0.10 * math.sin(y * 4.0), y))
    return points


def shards(outer):
    """外周 → 内側の輪 → 中心の順に割った破片（三角か四角）。"""
    inner = []
    for i in range(INNER):
        a = math.tau * (i + rng.uniform(-0.25, 0.25)) / INNER
        r = INNER_RADIUS * rng.uniform(0.75, 1.2)
        inner.append((math.cos(a) * r, math.sin(a) * r))
    center = (rng.uniform(-0.1, 0.1), rng.uniform(-0.1, 0.1))
    angle = lambda p: math.atan2(p[1], p[0]) % math.tau
    owner = [min(range(INNER), key=lambda k: abs((angle(inner[k]) - angle(p) + math.pi) % math.tau - math.pi)) for p in outer]
    polygons = []
    for i in range(OUTER):
        j = (i + 1) % OUTER
        a, b = inner[owner[i]], inner[owner[j]]
        polygons.append([outer[i], outer[j], a] if owner[i] == owner[j] else [outer[i], outer[j], b, a])
    for i in range(INNER):
        polygons.append([center, inner[i], inner[(i + 1) % INNER]])
    return polygons


def strip(a, b, width):
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = math.hypot(dx, dy) or 1.0
    nx, ny = -dy / length * width * 0.5, dx / length * width * 0.5
    return [(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)]


def write(name, polygons, texture):
    """polygons は [(x, y, z, u, v), ...] の並び。裏からも見えるように、逆向きの面も入れる。"""
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/blender/make_rift_models.py\nmtllib %s.mtl\no %s\n" % (name, name))
        for polygon in polygons:
            for x, y, z, u, v in polygon:
                f.write("v %.5f %.5f %.5f\nvt %.5f %.5f\n" % (x, y, z, u, v))
        f.write("vn 0 0 -1\nusemtl rift\n")
        base = 1
        for polygon in polygons:
            for k in range(1, len(polygon) - 1):
                face = (base, base + k, base + k + 1)
                for order in (face, tuple(reversed(face))):
                    f.write("f %s\n" % " ".join("%d/%d/1" % (i, i) for i in order))
            base += len(polygon)
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl rift\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd %s\n" % texture)


WHITE = "../../../textures/white1x1.png"
flat = lambda polygon: [(x, y, 0.0, 0.5, 0.5) for x, y in polygon]

rim = outline()
pieces = shards(rim)
write("rift_fill", [flat([(0.0, 0.0), rim[i], rim[(i + 1) % OUTER]]) for i in range(OUTER)], WHITE)
write("rift_edge", [flat([rim[i], rim[(i + 1) % OUTER]] + [(x * (1 + EDGE_WIDTH), y * (1 + EDGE_WIDTH)) for x, y in (rim[(i + 1) % OUTER], rim[i])]) for i in range(OUTER)], WHITE)
write("rift_crack", [flat(strip(p[i], p[(i + 1) % len(p)], CRACK_WIDTH)) for p in pieces for i in range(len(p))], WHITE)
