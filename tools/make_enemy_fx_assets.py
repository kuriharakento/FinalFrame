"""敵の攻撃エフェクトのテクスチャと面のモデルを作る。使い方（リポジトリ直下で）: python tools/make_enemy_fx_assets.py

3D の描画は透明度が半分以下の所を捨てるので、形はくっきり抜いて、濃淡は明るさで付ける。色はゲーム側が掛ける。
"""
import math
import os
import random
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXTURES = os.path.join(ROOT, "application", "Resources", "textures", "effects")
MODELS = os.path.join(ROOT, "application", "Resources", "models", "enemy_fx")
SIZE = 256
# 斬撃の弧の半分の角度（度）と、内側の半径（外側が 1）
ARC_HALF_DEG = 80.0
ARC_INNER = 0.4
ARC_SEGMENTS = 40
WALL_SEGMENTS = 48
# 筒を一周する間に、模様を繰り返す数
WALL_REPEAT = 6
FIN_SEGMENTS = 20
# 波の刃の、前への張り出し
FIN_BULGE = 0.55


def hash01(a, b=0):
    value = math.sin(a * 12.9898 + b * 78.233) * 43758.5453
    return value - math.floor(value)


# ------------------------------------------------------------ テクスチャ
def write_png(name, size, pixels):
    """pixels は (明るさ, 透明度) を行順に並べたもの。どちらも 0〜1。"""
    rows = bytearray()
    for j in range(size):
        rows.append(0)
        for i in range(size):
            light, alpha = pixels[j * size + i]
            v = int(max(0.0, min(1.0, light)) * 255)
            rows += bytes((v, v, v, int(max(0.0, min(1.0, alpha)) * 255)))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
    with open(os.path.join(TEXTURES, name), "wb") as f:
        f.write(png)
    print(name)


def shade(name, function):
    """u は左から右、v は下から上。"""
    write_png(name, SIZE, [function((i + 0.5) / SIZE, 1.0 - (j + 0.5) / SIZE) for j in range(SIZE) for i in range(SIZE)])


def slash_width(along):
    """弧の太さ。尾は細く、先の手前がいちばん太く、先は尖る。"""
    return along ** 0.8 * min(1.0, (1.0 - along) / 0.12) ** 0.6


def slash(u, v):
    # 左半分が斬撃（左が尾、右が先）。右半分は空けておいて、横にずらすと走って見える
    along = u * 2.0
    if along >= 1.0:
        return 0.0, 0.0
    row = int(v * 22)
    column = int(along * 40)
    depth = (1.0 - v) / max(slash_width(along), 1e-4)
    # 内側ほど尾が短く、四角くちぎれる
    torn = along < (1.0 - v) * 0.75 + hash01(row) * 0.3 - 0.1
    hole = depth > 0.35 and hash01(row, column) < 0.16
    if depth > 1.0 or torn or hole:
        return 0.0, 0.0
    light = 1.0 if depth < 0.16 else 0.62 - 0.4 * depth
    return light * (0.45 + 0.55 * along), 0.62 + 0.38 * (1.0 - depth)


def slash_core(u, v):
    along = u * 2.0
    if along >= 1.0 or along < 0.12:
        return 0.0, 0.0
    return (1.0, 1.0) if (1.0 - v) < 0.1 * slash_width(along) else (0.0, 0.0)


def streak(u, v):
    """尾を引く光。上が先頭。縦の帯ごとに長さが違う。"""
    lane = int(u * 20)
    edge = abs(u * 2.0 - 1.0)
    length = (1.0 - edge ** 2 * 0.7) * (0.35 + 0.65 * hash01(lane, 3))
    if v < 1.0 - length or (hash01(lane, 7) < 0.25) or hash01(lane, int(v * 26)) < 0.12:
        return 0.0, 0.0
    head = max(0.0, 1.0 - (1.0 - v) / length)
    return 0.2 + 0.8 * head * (0.5 + 0.5 * hash01(lane, 11)), 0.55 + 0.45 * head


def wall(u, v):
    """下から立つ、四角い棘の列。左右でつながる。"""
    column = int(u * 24)
    height = 0.25 + 0.75 * hash01(column, 5) ** 1.5
    if v > height or (v > 0.2 and hash01(column, int(v * 18) + 50) < 0.2):
        return 0.0, 0.0
    top = v > height - 0.07
    return 1.0 if top or v < 0.06 else 0.55 * (1.0 - v) + 0.1, 0.95 if top else 0.6 + 0.2 * (1.0 - v)


def crack():
    """中心から外へ走るひび。枝分かれして、先ほど細い。端が半径 1。"""
    size = SIZE * 2
    pixels = [(0.0, 0.0)] * (size * size)
    rng = random.Random(20)

    def plot(x, y, half, light):
        for j in range(int(y - half), int(y + half) + 1):
            for i in range(int(x - half), int(x + half) + 1):
                if 0 <= i < size and 0 <= j < size and pixels[j * size + i][0] < light:
                    pixels[j * size + i] = (light, 1.0)

    def grow(x, y, angle, radius, width, depth):
        # 短い直線を、角度を折りながらつなぐ
        while radius < 0.97 and width > 0.7:
            step = rng.uniform(0.09, 0.2)
            angle += rng.choice((-1, 1)) * rng.uniform(0.3, 0.75)
            # 外を向くように引き戻す
            outward = math.atan2(y, x) if radius > 0.03 else angle
            angle += math.sin(outward - angle) * 0.7
            nx, ny = x + math.cos(angle) * step, y + math.sin(angle) * step
            count = int(step * size)
            for k in range(count):
                t = k / count
                px, py = x + (nx - x) * t, y + (ny - y) * t
                r = math.hypot(px, py)
                if r < 0.985:
                    plot((px * 0.5 + 0.5) * size, (py * 0.5 + 0.5) * size, width, 1.0 - 0.7 * r)
            x, y, radius = nx, ny, math.hypot(nx, ny)
            width *= 0.82
            if depth < 2 and rng.random() < 0.38:
                grow(x, y, angle + rng.choice((-1, 1)) * rng.uniform(0.5, 1.0), radius, width * 0.7, depth + 1)

    for i in range(9):
        grow(0.0, 0.0, math.tau * (i + rng.uniform(-0.25, 0.25)) / 9, 0.0, 6.0, 0)
    write_png("fx_enemy_crack.png", size, pixels)


# ------------------------------------------------------------ モデル
def write_obj(name, vertices, uvs, faces, texture):
    """faces は頂点番号（0 始まり）の三角形。uv は頂点と同じ番号。"""
    folder = os.path.join(MODELS, name)
    os.makedirs(folder, exist_ok=True)
    # 裏からも見えるように、向きを逆にした面も入れる
    faces = faces + [tuple(reversed(f)) for f in faces]
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/make_enemy_fx_assets.py\nmtllib %s.mtl\no %s\n" % (name, name))
        f.writelines("v %.5f %.5f %.5f\n" % v for v in vertices)
        f.writelines("vt %.5f %.5f\n" % v for v in uvs)
        f.write("vn 0 1 0\nusemtl fx\n")
        f.writelines("f %s\n" % " ".join("%d/%d/1" % (i + 1, i + 1) for i in face) for face in faces)
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl fx\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../../../textures/%s\n" % texture)


def strip(name, columns, texture):
    """2点ずつ（uv つき）の列を、帯につなぐ。"""
    vertices, uvs, faces = [], [], []
    for (a, uv_a), (b, uv_b) in columns:
        vertices += [a, b]
        uvs += [uv_a, uv_b]
    for i in range(len(columns) - 1):
        k = i * 2
        faces += [(k, k + 1, k + 3), (k, k + 3, k + 2)]
    write_obj(name, vertices, uvs, faces, texture)


def arc_columns():
    columns = []
    for i in range(ARC_SEGMENTS + 1):
        u = i / ARC_SEGMENTS
        angle = math.radians((u * 2.0 - 1.0) * ARC_HALF_DEG)
        x, z = math.sin(angle), math.cos(angle)
        columns.append((((x * ARC_INNER, 0.0, z * ARC_INNER), (u, 0.0)), ((x, 0.0, z), (u, 1.0))))
    return columns


def wall_columns():
    columns = []
    for i in range(WALL_SEGMENTS + 1):
        u = i / WALL_SEGMENTS
        x, z = math.cos(u * math.tau), math.sin(u * math.tau)
        columns.append((((x, 0.0, z), (u * WALL_REPEAT, 0.0)), ((x, 1.0, z), (u * WALL_REPEAT, 1.0))))
    return columns


def fin_columns():
    columns = []
    for i in range(FIN_SEGMENTS + 1):
        u = i / FIN_SEGMENTS
        x = u * 2.0 - 1.0
        z = FIN_BULGE * (1.0 - x * x)
        # 両端は低く、上は前へかぶさる
        height = 1.0 - 0.75 * abs(x) ** 2.5
        columns.append((((x, 0.0, z), (u, 0.0)), ((x * 0.94, height, z - 0.25 * height), (u, 1.0))))
    return columns


def quad(name, texture):
    corners = [(-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0)]
    write_obj(name, [(x, 0.0, z) for x, z in corners], [(x * 0.5 + 0.5, z * 0.5 + 0.5) for x, z in corners], [(0, 1, 2), (0, 2, 3)], texture)


def box(name, texture):
    vertices = [(x, y, z) for x in (-1.0, 1.0) for y in (-1.0, 1.0) for z in (-1.0, 1.0)]
    sides = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    faces = [triangle for a, b, c, d in sides for triangle in ((a, b, c), (a, c, d))]
    write_obj(name, vertices, [(0.5, 0.5)] * len(vertices), faces, texture)


shade("fx_enemy_slash.png", slash)
shade("fx_enemy_slash_core.png", slash_core)
shade("fx_enemy_streak.png", streak)
shade("fx_enemy_wall.png", wall)
crack()
strip("fx_arc", arc_columns(), "effects/fx_enemy_slash.png")
strip("fx_arc_core", arc_columns(), "effects/fx_enemy_slash_core.png")
strip("fx_wall", wall_columns(), "effects/fx_enemy_wall.png")
strip("fx_fin", fin_columns(), "effects/fx_enemy_wall.png")
quad("fx_streak", "effects/fx_enemy_streak.png")
quad("fx_crack", "effects/fx_enemy_crack.png")
box("fx_box", "white1x1.png")
