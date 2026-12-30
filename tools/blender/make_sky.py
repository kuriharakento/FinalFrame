"""遺跡の空（壊れた空 / 欠けを埋めた空 / 直した空）を描いて、ミップ付き BC7 のキューブマップ DDS にする。

blender --background --factory-startup --python tools/blender/make_sky.py
見比べ用の絵だけ出すとき: ... make_sky.py -- --preview <フォルダ>

面ごとではなく「向き」に対して色を決めるので、面のつなぎ目や真上・真下の歪みが出ない。
3枚は同じ雲の配置で、色と欠けだけが違う。
欠けを埋めた空は、壊れた空から欠けを除いた物。直った空へ混ぜる前に挟んで、欠けの縁が透けて残らないようにする。
"""
import math
import os
import random
import struct
import sys
import zlib

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "application", "Resources", "textures", "sky")
SIZE = 1024
SEED = 23
# ゲームの太陽（stage1.json の sunAzimuthDeg / sunElevationDeg）。合わせて直す
SUN_AZIMUTH = 245.0
SUN_ELEVATION = 25.0


def rgb(r, g, b):
    return np.array([r, g, b], np.float32) / 255.0


# 色。高さ（仰角の度）ごとの地の色と、雲の影・光・ふち
BROKEN = {
    "gradient": [(-90, rgb(14, 18, 30)), (-58, rgb(14, 18, 30)), (-4, rgb(30, 40, 62)), (1, rgb(58, 74, 104)), (8, rgb(46, 62, 96)),
                 (24, rgb(24, 36, 68)), (52, rgb(13, 21, 46)), (72, rgb(8, 13, 32)), (90, rgb(8, 13, 32))],
    "shadow": rgb(19, 27, 49),
    "mid": rgb(42, 57, 88),
    "lit": rgb(91, 112, 150),
    "rim": rgb(158, 172, 204),
    "glow": rgb(78, 108, 138),
    "glow_power": 0.45,
    "sun_core": 0.0,
}
RESTORED = {
    "gradient": [(-90, rgb(70, 92, 142)), (-58, rgb(70, 92, 142)), (-22, rgb(104, 128, 180)), (-9, rgb(166, 158, 192)), (-2, rgb(244, 192, 174)), (1, rgb(252, 204, 184)), (8, rgb(246, 190, 186)),
                 (13, rgb(176, 192, 222)), (27, rgb(114, 164, 218)), (52, rgb(78, 128, 196)), (72, rgb(56, 100, 172)), (90, rgb(56, 100, 172))],
    "shadow": rgb(124, 146, 182),
    "mid": rgb(210, 180, 182),
    "lit": rgb(255, 222, 196),
    "rim": rgb(255, 247, 236),
    "glow": rgb(255, 188, 150),
    "glow_power": 0.75,
    "sun_core": 0.85,
}
VOID_DEEP = rgb(3, 4, 11)
VOID_LINE = rgb(30, 52, 88)
VOID_DOT = rgb(150, 220, 255)
# 紫はバグの色。欠けた所の縁にだけ使う
BUG_EDGE = rgb(146, 74, 232)

# 雲の大きな塊: (方位, 底の高さ, 天辺の高さ, 横の半分の幅, 濃さ)。度
MASSES = [
    (8, 2.0, 31.0, 31.0, 1.0),
    (-68, 3.0, 21.0, 24.0, 0.95),
    (-128, 1.5, 14.0, 22.0, 0.9),
    (96, 2.5, 25.0, 25.0, 1.0),
    (178, 2.0, 19.0, 27.0, 0.95),
    (240, 1.0, 11.0, 30.0, 0.85),
    (52, 1.0, 9.0, 27.0, 0.8),
    (-34, 0.5, 7.0, 26.0, 0.7),
    (140, 0.5, 8.0, 30.0, 0.7),
    (-160, 0.5, 6.0, 24.0, 0.7),
    (300, 0.5, 6.5, 26.0, 0.7),
    # 地平線より下の雲の海。浮いた土地を見下ろした時（クリア演出）に映る。上から順に手前
    (25, -5.0, 1.0, 34.0, 0.75), (115, -6.0, 0.5, 32.0, 0.75), (205, -5.5, 1.0, 34.0, 0.75), (295, -6.0, 0.5, 32.0, 0.75),
    (-20, -12.0, -3.0, 36.0, 0.9), (70, -13.0, -4.0, 34.0, 0.9), (160, -12.0, -3.0, 36.0, 0.9), (250, -13.0, -4.0, 34.0, 0.9),
    (20, -23.0, -10.0, 40.0, 0.95), (110, -24.0, -11.0, 38.0, 0.95), (200, -23.0, -10.0, 40.0, 0.95), (290, -24.0, -11.0, 38.0, 0.95),
    (65, -38.0, -21.0, 46.0, 0.9), (155, -39.0, -22.0, 46.0, 0.9), (245, -38.0, -21.0, 46.0, 0.9), (335, -39.0, -22.0, 46.0, 0.9),
]
# 薄くたなびく雲: (方位, 高さ, 横の半分の幅, 厚み, 濃さ)
STREAKS = [
    (-30, 13.0, 34.0, 2.2, 0.75), (60, 17.0, 27.0, 1.8, 0.7), (140, 9.0, 33.0, 1.6, 0.65),
    (215, 21.0, 30.0, 2.4, 0.65), (-100, 27.0, 36.0, 2.6, 0.55), (20, 37.0, 40.0, 3.2, 0.45),
    (130, 44.0, 36.0, 3.6, 0.4), (-60, 57.0, 44.0, 4.0, 0.32), (200, 63.0, 40.0, 5.0, 0.28),
    (290, 33.0, 30.0, 2.8, 0.5),
]
# 欠けた所: (方位, 高さ, 1マスの大きさ, 横のマス, 縦のマス)
HOLES = [
    (19, 16.0, 2.5, 6, 4),
    (-58, 13.0, 2.1, 5, 4),
    (108, 18.0, 2.3, 5, 5),
    (193, 13.0, 2.0, 5, 3),
    (-12, 40.0, 2.6, 4, 3),
    (262, 17.0, 1.8, 4, 3),
    (-32, -9.0, 2.4, 5, 3),
    (48, -13.0, 2.8, 5, 3),
]


def direction(azimuth, elevation):
    a, e = math.radians(azimuth), math.radians(elevation)
    return np.array([math.sin(a) * math.cos(e), math.sin(e), math.cos(a) * math.cos(e)], np.float32)


def frame(azimuth, elevation):
    """向きと、そこでの右と上。"""
    c = direction(azimuth, elevation)
    a = math.radians(azimuth)
    right = np.array([math.cos(a), 0.0, -math.sin(a)], np.float32)
    up = np.cross(c, right).astype(np.float32)
    return c, right, up


SUN = direction(SUN_AZIMUTH, SUN_ELEVATION)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    return a + (b - a) * t[..., None]


def lattice(ix, iy, iz, seed):
    h = (ix * 374761393 + iy * 668265263 + iz * 1442695041 + seed * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1103515245) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF).astype(np.float32) / 65535.0


def value_noise(p, seed):
    i = np.floor(p).astype(np.int64)
    f = (p - i).astype(np.float32)
    f = f * f * (3.0 - 2.0 * f)
    x, y, z = i[..., 0], i[..., 1], i[..., 2]
    result = 0.0
    for dx in (0, 1):
        wx = f[..., 0] if dx else 1.0 - f[..., 0]
        for dy in (0, 1):
            wy = f[..., 1] if dy else 1.0 - f[..., 1]
            for dz in (0, 1):
                wz = f[..., 2] if dz else 1.0 - f[..., 2]
                result = result + lattice(x + dx, y + dy, z + dz, seed) * wx * wy * wz
    return result


def fbm(p, seed, octaves):
    total, amplitude, weight = 0.0, 1.0, 0.0
    for o in range(octaves):
        total = total + (value_noise(p * (2.0 ** o), seed + o) - 0.5) * amplitude
        weight += amplitude
        amplitude *= 0.55
    return total / weight * 2.0


def normalize(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def build_clouds():
    """雲をふくらみ（puff）の集まりとして並べる。奥（上）から手前（下）の順に塗る。"""
    rng = random.Random(SEED)
    clouds = []
    for azimuth, base, top, width, density in MASSES:
        puffs = []
        height = top - base
        stretch = 3.2 if height < 12.0 else (2.0 if base < 0.0 else 1.0)
        # 天辺は真ん中からずらして、左右が同じ形にならないようにする
        peak = rng.uniform(-0.35, 0.35)
        rows = 4
        for row in range(rows):
            level = row / (rows - 1)
            span = width * (1.0 - 0.68 * level)
            count = max(2, round((7 - 1.6 * row) / (1.0 if stretch == 1.0 else 1.5)))
            for k in range(count):
                t = (k + rng.uniform(0.2, 0.8)) / count * 2.0 - 1.0
                x = t * span + peak * width * level
                radius = height * (0.34 - 0.09 * level) * rng.uniform(0.72, 1.28) * (1.0 - 0.28 * t * t)
                y = base + radius * 0.45 + level * (height - radius * 1.3) * rng.uniform(0.82, 1.08)
                puffs.append((azimuth + x, y, radius, stretch))
                # 輪郭のこぶ
                for _ in range(3 if stretch == 1.0 else 1):
                    angle = rng.uniform(0.1, math.pi - 0.1)
                    puffs.append((azimuth + x + math.cos(angle) * radius * stretch * 0.8, y + math.sin(angle) * radius * 0.75,
                                  radius * rng.uniform(0.3, 0.52), stretch))
        puffs.sort(key=lambda p: -(p[1] - p[2] * 0.3))
        clouds.append({"base": base, "height": height, "density": density, "puffs": puffs})
    return clouds


CLOUDS = build_clouds()


def paint_streaks(color, d, el, palette, warped):
    for index, (azimuth, elevation, width, thickness, density) in enumerate(STREAKS):
        c, right, up = frame(azimuth, elevation)
        near = (d @ c) > math.cos(math.radians(width * 1.5))
        if not near.any():
            continue
        v = warped[near]
        x = np.degrees(np.arctan2(v @ right, v @ c)) / width
        y = np.degrees(np.arcsin(np.clip(v @ up, -1.0, 1.0))) / thickness
        ripple = fbm(v * np.array([9.0, 34.0, 9.0], np.float32), 40 + index, 4)
        y = y + ripple * 1.3 + x * x * 0.8
        alpha = smooth(1.0, 0.05, np.abs(x)) * np.exp(-y * y * 1.4) * density
        alpha *= smooth(-0.55, 0.35, fbm(v * np.array([5.0, 22.0, 5.0], np.float32), 70 + index, 4))
        tone = mix(palette["mid"], palette["lit"], smooth(-1.0, 0.6, y * 0.7 + ripple))
        tone = mix(tone, palette["rim"], smooth(0.5, 1.0, v @ SUN) * 0.5)
        color[near] = mix(color[near], tone, np.clip(alpha, 0.0, 1.0))
    return color


def paint_masses(color, d, el, palette, warped, haze):
    stroke = fbm(warped * np.array([26.0, 70.0, 26.0], np.float32), 11, 3)
    soft = fbm(warped * 7.0, 17, 4)
    for cloud in CLOUDS:
        body = np.zeros_like(color)
        cover = np.zeros(d.shape[:-1], np.float32)
        for azimuth, elevation, radius, stretch in cloud["puffs"]:
            c, right, up = frame(azimuth, elevation)
            r = math.radians(radius)
            near = (warped @ c) > math.cos(min(r * stretch * 1.25, 1.4))
            if not near.any():
                continue
            v = warped[near]
            qx = (v @ right) / (r * stretch)
            qy = (v @ up) / r
            distance = np.sqrt(qx * qx + qy * qy)
            alpha = smooth(1.06, 0.86, distance)
            # 太陽の向きを、このふくらみの面に写す。少し上からにして、底を暗くする
            sx, sy = float(SUN @ right), float(SUN @ up) + 0.75
            length = max(math.hypot(sx, sy), 1e-3)
            toward = (qx * sx + qy * sy) / length
            tone = mix(palette["shadow"], palette["mid"], smooth(-0.95, 0.05, toward + soft[near] * 0.5))
            tone = mix(tone, palette["lit"], smooth(0.05, 0.85, toward + soft[near] * 0.45))
            rim = smooth(0.55, 0.92, distance) * smooth(0.45, 0.95, toward)
            tone = mix(tone, palette["rim"], rim * (0.35 + 0.65 * float(smooth(-0.3, 0.9, SUN @ c))))
            body[near] = mix(body[near], tone, np.where(cover[near] > 0.02, alpha * 0.9, 1.0))
            cover[near] = cover[near] + alpha * (1.0 - cover[near])
        inside = cover > 0.001
        if not inside.any():
            continue
        level = (el[inside] - cloud["base"]) / cloud["height"]
        shaded = body[inside]
        # 底へ向かって影に沈め、筆の跡を少しだけ乗せる
        shaded = mix(shaded, palette["shadow"], smooth(0.5, 0.0, level + soft[inside] * 0.25) * 0.72)
        shaded = shaded * (1.0 + stroke[inside][..., None] * 0.07)
        shaded = mix(shaded, haze[inside], smooth(14.0, 0.0, el[inside]) * (0.55 - 0.4 * smooth(-1.0, -9.0, el[inside])))
        alpha = cover[inside] * cloud["density"]
        alpha *= smooth(-1.6, 2.4, el[inside] - cloud["base"] + soft[inside] * 3.0)
        color[inside] = mix(color[inside], shaded, alpha)
    return color


def paint_sky(d, palette):
    """雲まで含めた空。d は向き（正規化済み）。"""
    el = np.degrees(np.arcsin(np.clip(d[..., 1], -1.0, 1.0))).astype(np.float32)
    stops = palette["gradient"]
    xs = [s[0] for s in stops]
    color = np.stack([np.interp(el, xs, [s[1][i] for s in stops]) for i in range(3)], axis=-1).astype(np.float32)

    warp = np.stack([fbm(d * 13.0, 101 + i, 3) for i in range(3)], axis=-1) * 0.030
    warp += np.stack([fbm(d * 46.0, 201 + i, 2) for i in range(3)], axis=-1) * 0.010
    # 地平線の近くは形を崩さない
    warped = normalize(d + warp.astype(np.float32) * (0.35 + 0.65 * smooth(1.0, 10.0, np.abs(el)))[..., None]).astype(np.float32)

    toward = d @ SUN
    # 太陽の側の地平が、大きく明るむ
    azimuth_sun = direction(SUN_AZIMUTH, 4.0)
    glow = np.clip(d @ azimuth_sun, 0.0, 1.0) ** 3 * np.exp(-((el - 6.0) / 17.0) ** 2)
    color = mix(color, palette["glow"], glow * palette["glow_power"])
    color = mix(color, palette["glow"], np.clip(toward, 0.0, 1.0) ** 24 * 0.55)
    if palette["sun_core"] > 0.0:
        color = mix(color, palette["rim"], np.clip(toward, 0.0, 1.0) ** 700 * palette["sun_core"])
    haze = color.copy()

    color = paint_streaks(color, d, el, palette, warped)
    color = paint_masses(color, d, el, palette, warped, haze)
    # 空の地にもむらを付けて、のっぺりさせない
    wash = fbm(warped * np.array([3.0, 8.0, 3.0], np.float32), 31, 4)
    color = color * (1.0 + (wash * 0.09 * smooth(0.0, 12.0, el))[..., None])
    return color


def hole_cells():
    """欠けた所ごとの、抜けたマス（半分の細かさ）と浮いたマス。"""
    rng = random.Random(SEED + 1)
    holes = []
    for azimuth, elevation, size, nx, ny in HOLES:
        coarse = set()
        for i in range(nx):
            for j in range(ny):
                u = (i + 0.5) / nx * 2.0 - 1.0
                v = (j + 0.5) / ny * 2.0 - 1.0
                if u * u + v * v * 0.9 < rng.uniform(0.35, 1.05):
                    coarse.add((i - nx // 2, j - ny // 2))
        cells = {(2 * i + a, 2 * j + b) for i, j in coarse for a in (0, 1) for b in (0, 1)}
        # 縁を半マスずつ欠けさせたり足したりして、形を不ぞろいにする
        around = ((1, 0), (-1, 0), (0, 1), (0, -1))
        border = sorted(c for c in cells if any((c[0] + dx, c[1] + dy) not in cells for dx, dy in around))
        for x, y in border:
            roll = rng.random()
            if roll < 0.2:
                cells.discard((x, y))
            elif roll < 0.5:
                dx, dy = around[rng.randrange(4)]
                cells.add((x + dx, y + dy))
        floats = []
        for _ in range(nx * 3):
            x = rng.uniform(-nx * 1.9, nx * 1.9)
            y = rng.uniform(-ny * 1.3, ny * 2.2)
            floats.append((x, y, rng.uniform(0.18, 0.75) * rng.uniform(0.4, 1.0), rng.random()))
        # 途中で止まって横に伸びた帯: (段, 向き, 長さ)
        rows = sorted({c[1] for c in cells})
        smears = [(row, rng.choice((-1, 1)), rng.uniform(3.0, 8.0)) for row in rng.sample(rows, min(5, len(rows)))]
        holes.append({"frame": frame(azimuth, elevation), "size": math.radians(size) * 0.62, "cells": cells,
                      "floats": floats, "smears": smears})
    return holes


CELLS = hole_cells()


def break_sky(color, d, palette, pixel):
    """壊れた空だけ。雲の途中を四角く抜いて、奥の虚空を見せる。pixel は1画素の角度（ラジアン）。"""
    for index, hole in enumerate(CELLS):
        c, right, up = hole["frame"]
        size = hole["size"]
        near = (d @ c) > math.cos(min(size * 20.0, 1.4))
        if not near.any():
            continue
        v = d[near]
        depth = v @ c
        x = (v @ right) / depth / size
        y = (v @ up) / depth / size
        ix = np.floor(x).astype(np.int64)
        iy = np.floor(y).astype(np.int64)
        fx, fy = x - ix, y - iy

        def is_cell(px, py):
            result = np.zeros(px.shape, bool)
            for cx, cy in hole["cells"]:
                result |= (px == cx) & (py == cy)
            return result

        def at(qx, qy):
            return normalize(c + right * (qx * size)[:, None] + up * (qy * size)[:, None]).astype(np.float32)

        out = color[near]
        inside = is_cell(ix, iy)

        # 周りの雲は、途中で止まって段になる（マスの色を1つにそろえる）
        ring = np.zeros_like(inside)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (2, 0), (-2, 0), (0, -2)):
            ring |= is_cell(ix + dx, iy + dy)
        ring &= ~inside & (lattice(ix, iy, ix * 0, 300 + index) < 0.45)
        if ring.any():
            out[ring] = paint_sky(at(np.floor(x[ring]) + 0.5, np.floor(y[ring]) + 0.5), palette)

        # 端の色が横へ引き伸ばされたまま止まっている帯
        for row, side, length in hole["smears"]:
            xs = [cx for cx, cy in hole["cells"] if cy == row]
            start = (max(xs) + 1) if side > 0 else min(xs)
            reach = (x - start) * side
            band = (iy == row) & (reach >= 0.0) & (reach < length) & (fy > 0.18)
            if band.any():
                drag = paint_sky(at(np.full(int(band.sum()), start + 0.4 * side, np.float32), y[band]), palette)
                out[band] = mix(out[band], np.clip(drag * 1.3, 0.0, 1.0), smooth(length, length * 0.5, reach[band]))

        # 虚空。下の奥ほど深い
        if inside.any():
            vx, vy = x[inside] * 0.5, y[inside] * 0.5
            void = np.tile(VOID_DEEP, (vx.size, 1))
            void = mix(void, VOID_LINE * 0.6, np.clip(0.45 - vy * 0.2, 0.0, 1.0) * 0.55)
            # 奥の格子は少し小さく、ずれて見える
            for scale, strength in ((1.6, 0.34), (3.7, 0.14)):
                grid_x = np.abs((vx * scale + 0.3) % 1.0 - 0.5)
                grid_y = np.abs((vy * scale + 0.6) % 1.0 - 0.5)
                line = smooth(0.46, 0.5, np.maximum(grid_x, grid_y))
                void = mix(void, VOID_LINE, line * strength)
            gx = np.floor(vx * 7.0).astype(np.int64)
            gy = np.floor(vy * 7.0).astype(np.int64)
            dots = (lattice(gx, gy, gx * 0, 500 + index) > 0.985).astype(np.float32)
            void = mix(void, VOID_DOT, dots * 0.7)

            # 抜けた穴の厚み。上と左の内側に、雲の切り口が見える
            wall = ~is_cell(np.floor(x[inside] - 0.45).astype(np.int64), np.floor(y[inside] + 0.6).astype(np.int64))
            if wall.any():
                section = paint_sky(at(np.floor(x[inside][wall]) + 0.5, np.floor(y[inside][wall]) + 1.5), palette)
                void[wall] = np.clip(section * (0.62 + 0.22 * fy[inside][wall])[:, None], 0.0, 1.0)
            out[inside] = void

        # 縁。場所によって強さを変えて、ところどころだけ光らせる
        width = np.maximum(pixel / size * 1.5, 0.05)
        edge = np.full(x.shape, 9.0, np.float32)
        for dx, dy, distance in ((-1, 0, fx), (1, 0, 1.0 - fx), (0, -1, fy), (0, 1, 1.0 - fy)):
            border = inside != is_cell(ix + dx, iy + dy)
            edge = np.where(border, np.minimum(edge, distance), edge)
        power = smooth(0.28, 0.75, value_noise(np.stack([x * 0.45, y * 0.45, x * 0.0], axis=-1), 600 + index))
        line = smooth(width * 1.4, width * 0.4, edge)
        out = mix(out, BUG_EDGE, line * (0.18 + 0.82 * power))
        out = mix(out, rgb(226, 210, 255), smooth(width * 0.8, 0.0, edge) * smooth(0.75, 1.0, power))
        bloom = np.exp(-edge / (width * 6.0)) * np.where(edge < 1.0, 1.0, 0.0) * power
        out = out + BUG_EDGE * (bloom * 0.16)[..., None]

        # 外れて浮いたマス
        soft = pixel / size
        for fx0, fy0, half, kind in hole["floats"]:
            reach = np.maximum(np.abs(x - fx0), np.abs(y - fy0))
            box = smooth(half + soft, half - soft, reach)
            if not (box > 0.0).any():
                continue
            if kind < 0.3:
                tone = VOID_DEEP
            elif kind < 0.9:
                tone = palette["mid"] if kind < 0.6 else palette["lit"]
            else:
                tone = BUG_EDGE * 0.8
            # 上の辺と左の辺を明るくして、厚みのある粒にする
            lit = np.where((y - fy0 > half * 0.55) | (fx0 - x > half * 0.55), 1.3, 1.0)
            out = mix(out, np.clip(tone * lit[..., None], 0.0, 1.0).astype(np.float32), box * 0.95)
        color[near] = out
    return color


def render(d, broken, pixel, holes=None):
    palette = BROKEN if broken else RESTORED
    color = paint_sky(d, palette)
    if broken if holes is None else holes:
        color = break_sky(color, d, palette, pixel)
    return np.clip(color, 0.0, 1.0)


def face_directions(face, size):
    """D3D のキューブマップの並び（+X -X +Y -Y +Z -Z）。"""
    t = (np.arange(size, dtype=np.float32) + 0.5) / size * 2.0 - 1.0
    u, v = np.meshgrid(t, t)
    one = np.ones_like(u)
    axes = [(one, -v, -u), (-one, -v, u), (u, one, v), (u, -one, -v), (u, -v, one), (-u, -v, -one)][face]
    return normalize(np.stack(axes, axis=-1)).astype(np.float32)


def to_bytes(color, seed):
    # 暗いグラデーションに縞が出ないように、1段ぶんの乱れを足してから丸める
    noise = np.random.default_rng(seed).random(color.shape[:2]) - 0.5
    noise += np.random.default_rng(seed + 1).random(color.shape[:2]) - 0.5
    return np.clip(np.floor(color * 255.0 + 0.5 + noise[..., None] * 0.9), 0, 255).astype(np.uint8)


def write_png(path, image):
    h, w, _ = image.shape
    raw = b"".join(b"\x00" + image[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def encode_bc7(image):
    """BC7 のモード6（1つの色の線を16段）。なめらかな絵にはこれで足りる。アルファは常に 255。"""
    h, w, _ = image.shape
    if h < 4 or w < 4:
        image = np.pad(image, ((0, 4 - h if h < 4 else 0), (0, 4 - w if w < 4 else 0), (0, 0)), mode="edge")
        h, w, _ = image.shape
    blocks = image.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.float32)
    mean = blocks.mean(axis=1, keepdims=True)
    centered = blocks - mean
    covariance = np.einsum("nij,nik->njk", centered, centered)
    axis = np.ones((len(blocks), 3), np.float32)
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", covariance, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-6)
    t = np.einsum("nij,nj->ni", centered, axis)
    ends = np.stack([mean[:, 0] + axis * t.min(axis=1, keepdims=True), mean[:, 0] + axis * t.max(axis=1, keepdims=True)], axis=1)
    # P ビットは 1 に固定（アルファを 255 にするため）。色は (7bit << 1) | 1
    quantized = np.clip(np.round((ends - 1.0) / 2.0), 0, 127).astype(np.int64)
    e0, e1 = quantized[:, 0] * 2 + 1, quantized[:, 1] * 2 + 1
    weights = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], np.int64)
    palette = ((64 - weights)[None, :, None] * e0[:, None, :] + weights[None, :, None] * e1[:, None, :] + 32) >> 6
    error = ((blocks[:, :, None, :] - palette[:, None, :, :].astype(np.float32)) ** 2).sum(axis=3)
    index = error.argmin(axis=2)
    # 最初の画素の番号は上の1ビットを持てないので、必要なら端を入れ替える
    swap = index[:, 0] >= 8
    index[swap] = 15 - index[swap]
    quantized[swap] = quantized[swap][:, ::-1]

    low = np.zeros(len(blocks), np.uint64)
    high = np.zeros(len(blocks), np.uint64)
    position = 0

    def put(value, bits):
        nonlocal position, low, high
        value = value.astype(np.uint64)
        if position < 64:
            low |= value << np.uint64(position)
            if position + bits > 64:
                high |= value >> np.uint64(64 - position)
        else:
            high |= value << np.uint64(position - 64)
        position += bits

    one = np.ones(len(blocks), np.uint64)
    put(one << np.uint64(6), 7)
    for channel in range(3):
        put(quantized[:, 0, channel], 7)
        put(quantized[:, 1, channel], 7)
    put(one * np.uint64(127), 7)
    put(one * np.uint64(127), 7)
    put(one, 1)
    put(one, 1)
    put(index[:, 0], 3)
    for i in range(1, 16):
        put(index[:, i], 4)
    return np.stack([low, high], axis=1).astype("<u8").tobytes()


def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def write_dds(path, faces):
    mips = int(math.log2(SIZE)) + 1
    header = b"DDS " + struct.pack("<7I44x", 124, 0x000A1007, SIZE, SIZE, SIZE * SIZE, 0, mips)
    header += struct.pack("<2I4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0)
    header += struct.pack("<5I", 0x401008, 0xFE00, 0, 0, 0)
    # BC7_UNORM_SRGB, 2D, キューブ
    header += struct.pack("<5I", 99, 3, 4, 1, 0)
    with open(path, "wb") as f:
        f.write(header)
        for index, face in enumerate(faces):
            linear = to_linear(face)
            for level in range(mips):
                image = face if level == 0 else to_srgb(linear).astype(np.float32)
                f.write(encode_bc7(to_bytes(image, index * 100 + level * 2)))
                if level + 1 < mips:
                    n = linear.shape[0] // 2
                    linear = linear.reshape(n, 2, n, 2, 3).mean(axis=(1, 3))


def view(broken, yaw, pitch, width=640, height=360, fov=50.0):
    """ゲームのカメラと同じ画角で見た絵。pitch は上が正。"""
    half = math.tan(math.radians(fov) / 2.0)
    x = ((np.arange(width, dtype=np.float32) + 0.5) / width * 2.0 - 1.0) * half * width / height
    y = (1.0 - (np.arange(height, dtype=np.float32) + 0.5) / height * 2.0) * half
    x, y = np.meshgrid(x, y)
    c, right, up = frame(yaw, pitch)
    d = normalize(c + right * x[..., None] + up * y[..., None]).astype(np.float32)
    return to_bytes(render(d, broken, 2.0 * half / height), 7)


def preview(folder):
    os.makedirs(folder, exist_ok=True)
    gap = np.zeros((6, 640, 3), np.uint8)
    for name, pitch in (("level", 0.0), ("up", 22.0), ("down", -18.0)):
        columns = []
        for broken in (True, False):
            rows = []
            for yaw in (0, -70, 105, 215):
                rows += [view(broken, yaw, pitch), gap]
            columns.append(np.concatenate(rows, axis=0))
        side = np.zeros((columns[0].shape[0], 8, 3), np.uint8)
        write_png(os.path.join(folder, name + ".png"), np.concatenate([columns[0], side, columns[1]], axis=1))


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if "--preview" in args:
        preview(args[args.index("--preview") + 1])
        return
    os.makedirs(OUT, exist_ok=True)
    for name, broken, holes in (("ruins_broken", True, True), ("ruins_filled", True, False), ("ruins_restored", False, False)):
        faces = [render(face_directions(i, SIZE), broken, 2.0 / SIZE, holes) for i in range(6)]
        write_dds(os.path.join(OUT, name + ".dds"), faces)
        print(name, os.path.getsize(os.path.join(OUT, name + ".dds")))


main()
