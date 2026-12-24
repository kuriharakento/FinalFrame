"""演出で使う光のテクスチャを作る。使い方（リポジトリ直下で）: python tools/make_effect_textures.py

白1色で、形は透明度と明るさで表す。色はパーティクル側が掛ける（加算合成の前提）。
"""
import math
import os
import struct
import zlib

OUT = os.path.join(os.path.dirname(__file__), "..", "application", "Resources", "textures", "effects")
SIZE = 256


def write(name, shade):
    rows = bytearray()
    for j in range(SIZE):
        rows.append(0)
        for i in range(SIZE):
            x = (i + 0.5) / SIZE * 2 - 1
            y = (j + 0.5) / SIZE * 2 - 1
            v = int(max(0.0, min(1.0, shade(x, y))) * 255)
            rows += bytes((v, v, v, v))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
    with open(os.path.join(OUT, name), "wb") as f:
        f.write(png)
    print(name)


def edge(r):
    return max(0.0, 1.0 - r)


def glow(x, y):
    """中心が強く、なめらかに消える光。"""
    r = math.hypot(x, y)
    return edge(r) ** 2.2 + 0.6 * edge(r * 3.0) ** 2


def flare(x, y):
    """横に長く、縦と斜めに短い筋を持つ閃光。"""
    r = math.hypot(x, y)
    across = math.exp(-abs(y) * 60) * edge(abs(x)) ** 1.5
    down = math.exp(-abs(x) * 60) * edge(abs(y) * 1.6) ** 1.5
    u, v = (x + y) * 0.7071, (x - y) * 0.7071
    diagonal = 0.5 * (math.exp(-abs(u) * 70) * edge(abs(v) * 2.2) + math.exp(-abs(v) * 70) * edge(abs(u) * 2.2))
    return across + down + diagonal + edge(r * 4.0) ** 2


def hex_distance(x, y):
    """正六角形の「半径」。1 で外周。"""
    x, y = abs(x), abs(y)
    return max(x * 0.866 + y * 0.5, y) / 0.866


def shield(x, y):
    """ハチの巣模様の六角の盾。縁がいちばん明るい。"""
    d = hex_distance(x, y)
    if d > 1.0:
        return 0.0
    rim = math.exp(-((d - 0.95) / 0.025) ** 2) + 0.7 * math.exp(-((d - 0.8) / 0.012) ** 2)
    # 細かい六角の網目: いちばん近い中心からの距離で線を引く
    step = 0.2
    row = step * 1.5 / math.sqrt(3) * 1.0
    best = 9.0
    for gy in (math.floor(y / row), math.floor(y / row) + 1):
        shift = step * 0.5 if gy % 2 else 0.0
        for gx in (math.floor((x - shift) / step), math.floor((x - shift) / step) + 1):
            px, py = x - (gx * step + shift), y - gy * row
            best = min(best, hex_distance(py, px) / (step * 0.577))
    mesh = math.exp(-((best - 1.0) / 0.09) ** 2)
    return rim + mesh * (0.12 + 0.55 * d ** 3) + 0.08 * d ** 2


def shock(x, y):
    """外側が鋭く、内側へ尾を引く衝撃の輪。"""
    r = math.hypot(x, y)
    if r > 0.98:
        return 0.0
    front = math.exp(-((r - 0.9) / 0.03) ** 2)
    wake = 0.45 * max(0.0, (r - 0.4) / 0.5) ** 3 if r < 0.9 else 0.0
    spokes = 0.6 + 0.4 * math.sin(math.atan2(y, x) * 37) * math.sin(math.atan2(y, x) * 13)
    return front + wake * spokes


for name, shade in (("fx_glow.png", glow), ("fx_flare.png", flare), ("fx_shield.png", shield), ("fx_shock.png", shock)):
    write(name, shade)
