"""クリア演出で世界に戻ってくる物（草花・木の花・花びら）のモデルを作るスクリプト。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/awaken_models.py

- application/Resources/models/awaken/ に書き出す。遺跡と森の両方で使う
- 部品と書き出しは stage1_models.py の物を使う。パレットだけ花の色に差し替える
"""
import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stage1_models as s  # noqa: E402

s.OUT = os.path.join(s.ROOT, "application", "Resources", "models", "awaken")

# パレットの列。値はリニアの色
WHITE, LEAF, STEM, PINK, CORE, BLUE, GRASS, YELLOW = range(8)
s.PALETTE = [
    (1.00, 0.96, 0.90), (0.16, 0.42, 0.10), (0.20, 0.36, 0.10), (1.00, 0.22, 0.46),
    (1.00, 0.62, 0.10), (0.18, 0.36, 1.00), (0.22, 0.55, 0.08), (1.00, 0.68, 0.08),
]
UP = Vector((0.0, 0.0, 1.0))


def sheet(b, pts, color, shades):
    """薄い三角形。裏からも見えるように両面にする。法線は上に向けて、地面と同じ明るさにする。"""
    b.tris.append((pts, UP, color, shades))
    b.tris.append((pts[::-1], UP, color, shades[::-1]))


def blade(b, x, y, height, color):
    a = b.rng.uniform(0, math.tau)
    side = Vector((math.cos(a), math.sin(a), 0)) * b.rng.uniform(0.03, 0.05)
    lean = Vector((math.cos(a + 1.3), math.sin(a + 1.3), 0)) * height * b.rng.uniform(0.1, 0.45)
    base = Vector((x, y, -0.02))
    sheet(b, [base - side, base + side, base + lean + UP * height], color, [0.45, 0.45, 1.0])


def flower(b, x, y, height, size, color):
    rng = b.rng
    top = Vector((x + rng.uniform(-0.06, 0.06), y + rng.uniform(-0.06, 0.06), height))
    stem = Vector((0.014, 0.0, 0.0))
    sheet(b, [Vector((x, y, -0.02)) - stem, Vector((x, y, -0.02)) + stem, top], STEM, [0.5, 0.5, 0.9])
    # 少しだけ横を向けて、低いカメラからも花の形が見えるようにする
    tilt = Matrix.Rotation(rng.uniform(0, math.tau), 3, "Z") @ Matrix.Rotation(rng.uniform(0.3, 0.8), 3, "X")
    petals = 5
    for i in range(petals):
        a = math.tau * i / petals
        out = tilt @ Vector((math.cos(a), math.sin(a), 0.25)) * size
        wide = tilt @ Vector((-math.sin(a), math.cos(a), 0.0)) * size * 0.42
        mid = top + out * 0.62
        sheet(b, [top, mid - wide, mid + wide], color, [0.7, 0.95, 0.95])
        sheet(b, [mid - wide, top + out, mid + wide], color, [0.95, 1.0, 0.95])
    core = tilt @ Vector((0, 0, size * 0.16))
    ring = [top + core + tilt @ Vector((math.cos(math.tau * i / 4), math.sin(math.tau * i / 4), 0)) * size * 0.22 for i in range(4)]
    sheet(b, [ring[0], ring[1], ring[2]], CORE, [1.0] * 3)
    sheet(b, [ring[0], ring[2], ring[3]], CORE, [1.0] * 3)


def build_patch(name, seed, colors):
    """草花のひとかたまり。半径 1m、高さ約 0.5m。"""
    b = s.Builder(name, seed)
    rng = b.rng
    for _ in range(64):
        a, r = rng.uniform(0, math.tau), math.sqrt(rng.random())
        blade(b, math.cos(a) * r, math.sin(a) * r, rng.uniform(0.16, 0.42), GRASS if rng.random() < 0.7 else LEAF)
    for i in range(11):
        a, r = i * 2.4 + rng.uniform(-0.3, 0.3), 0.2 + 0.75 * math.sqrt((i + 0.5) / 11)
        flower(b, math.cos(a) * r, math.sin(a) * r, rng.uniform(0.22, 0.48), rng.uniform(0.075, 0.12), colors[i % len(colors)])
    b.export()


def build_blossom():
    """枯れ木にかぶせる満開の花。stage/tree の枝先（高さ 2.5〜5.5m）に合わせる。"""
    b = s.Builder("blossom", 431)
    rng = b.rng
    blobs = [(0.3, 0.2, 4.9, 1.25), (1.5, 0.3, 4.0, 1.1), (-1.1, 1.0, 4.1, 1.15), (0.1, -1.4, 3.9, 1.1), (-1.0, -0.7, 4.6, 1.0), (0.9, 1.4, 4.5, 0.95), (1.9, -0.9, 3.3, 0.75)]
    for x, y, z, r in blobs:
        bm = s.boulder(rng, (r, r, r * 0.72), 2, 3, 0.22)
        b.add(bm, lambda c, n: WHITE if rng.random() < 0.3 else PINK, 1.0, Matrix.Translation((x, y, z)), lambda p, z=z, r=r: 0.62 + 0.38 * min(1.0, max(0.0, (p.z - z + r * 0.7) / (r * 1.4))))
    b.export()


def build_petal():
    """風に舞う花びら。長さ 1。"""
    b = s.Builder("petal", 457)
    sheet(b, [Vector((-0.5, 0, 0)), Vector((0.1, -0.32, 0.08)), Vector((0.1, 0.32, 0.08))], WHITE, [0.85, 1.0, 1.0])
    sheet(b, [Vector((0.1, -0.32, 0.08)), Vector((0.5, 0, 0)), Vector((0.1, 0.32, 0.08))], WHITE, [1.0, 1.0, 1.0])
    b.export()


if __name__ == "__main__":
    os.makedirs(s.OUT, exist_ok=True)
    s.write_palette()
    build_patch("flower_a", 401, (WHITE, PINK, YELLOW))
    build_patch("flower_b", 419, (BLUE, WHITE, YELLOW))
    build_blossom()
    build_petal()
