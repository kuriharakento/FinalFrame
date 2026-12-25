"""サイバー側の敵モデル（雑魚・突進型・射撃型・ボス）を作る。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/make_enemy_models.py -- [確認画像のフォルダ]

- application/Resources/models/enemy/<名前>/<名前>.obj を書き出す
- 今の立方体と同じ ±1 の枠に収める。大きさと色はゲーム側がそのまま決める
- Blender の中では Z が上、正面は -Y。寸法は実際の大きさ（m）で書いて、最後に枠へ縮める
- 明るさはパレットで付ける。ゲーム側の色が掛かるので、白っぽいところが光って見える
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "application", "Resources", "models", "enemy")
PREVIEW = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else None

# 暗い装甲・中間の装甲・光る部分
PALETTE = [(0.16, 0.16, 0.20), (0.45, 0.45, 0.52), (1.0, 1.0, 1.0)]
DARK, ARMOR, GLOW = range(3)
# ボスだけは色も持つ。暗い紫・紫の装甲・光・牙と角の白・口の奥の鈍い光。ゲーム側の色は薄く掛かるだけ
BOSS_PALETTE = [(0.10, 0.06, 0.17), (0.33, 0.17, 0.52), (1.0, 1.0, 1.0), (0.86, 0.80, 0.92), (0.24, 0.20, 0.26)]
PALE, EMBER = 3, 4
CELL = 16


def box(parts, center, size, color, rotate=(0, 0, 0), taper=1.0):
    """箱を1つ足す。taper は上の面の縮み。"""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        k = taper if v.co.z > 0 else 1.0
        v.co = Vector((v.co.x * size[0] * k, v.co.y * size[1] * k, v.co.z * size[2]))
    matrix = Matrix.Translation(center)
    for angle, axis in zip(rotate, "XYZ"):
        matrix = matrix @ Matrix.Rotation(math.radians(angle), 4, axis)
    bm.transform(matrix)
    parts.append((bm, color))


def spike(parts, start, end, radius, color, sides=4):
    """根元から先端へ細くなる角。"""
    start, end = Vector(start), Vector(end)
    axis = end - start
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=radius, radius2=0.0, depth=axis.length)
    matrix = Matrix.Translation((start + end) / 2) @ Vector((0, 0, 1)).rotation_difference(axis).to_matrix().to_4x4()
    bm.transform(matrix)
    parts.append((bm, color))


def bend(parts, start, pivot=(0, 0, 0), angle=0.0, offset=(0, 0, 0), axis="X"):
    """start 番目より後の部品をまとめて、pivot 中心に回してずらす。X の正が前倒し。"""
    pivot = Vector(pivot)
    matrix = Matrix.Translation(pivot + Vector(offset)) @ Matrix.Rotation(math.radians(angle), 4, axis) @ Matrix.Translation(-pivot)
    for bm, _ in parts[start:]:
        bm.transform(matrix)


# 胴の前倒し、胴のずれ、刃の腕の振り、左腕の振り、左右の脚の振り
SOLDIER_POSES = {
    None: (0, (0, 0, 0), 0, 0, (0, 0)),
    "windup": (-18, (0, 0.30, -0.08), -150, -35, (-24, 22)),
    "strike": (30, (0, -0.48, -0.10), -32, 40, (36, -42)),
    "recover": (38, (0, -0.30, -0.16), 12, 14, (26, -26)),
}


def noise_soldier(pose=None):
    """ずれた板を積んだ、壊れた映像のような兵士。右腕が刃。"""
    lean, shift_body, blade_swing, arm_swing, legs = SOLDIER_POSES[pose]
    p = []
    for side, swing in zip((-1, 1), legs):
        start = len(p)
        box(p, (side * 0.19, 0, -0.62), (0.18, 0.24, 0.56), DARK, taper=1.25)
        box(p, (side * 0.20, -0.06, -0.84), (0.24, 0.38, 0.12), ARMOR)
        # 脚は腰を支点に前後へ開く。胴のずれに半分だけ付いていく
        bend(p, start, (0, 0, -0.34), -swing, (0, shift_body[1] * 0.5, shift_body[2] * 0.3))
    torso = len(p)
    for side in (-1, 1):
        box(p, (side * 0.45, 0.02, 0.36), (0.22, 0.30, 0.20), ARMOR, rotate=(0, side * 18, 0))
    # 胴。段ごとに左右へずらして、ノイズに見せる
    for i, (shift, width) in enumerate(((0.00, 0.40), (0.08, 0.50), (-0.06, 0.60), (0.04, 0.66))):
        z = -0.24 + i * 0.17
        box(p, (shift, 0, z), (width, 0.34, 0.13), DARK if i % 2 == 0 else ARMOR)
        box(p, (shift, 0, z + 0.085), (width * 0.55, 0.28, 0.035), GLOW)
    box(p, (0.02, -0.02, 0.62), (0.34, 0.32, 0.28), DARK, taper=0.82)
    box(p, (0.02, -0.19, 0.64), (0.28, 0.04, 0.06), GLOW)
    spike(p, (0.14, 0.04, 0.72), (0.26, 0.14, 0.90), 0.06, ARMOR)
    # 左腕と、右の刃
    start = len(p)
    box(p, (-0.47, -0.02, 0.06), (0.13, 0.16, 0.44), DARK, taper=1.3)
    box(p, (-0.49, -0.04, -0.24), (0.17, 0.20, 0.17), ARMOR)
    bend(p, start, (-0.47, 0, 0.30), arm_swing)
    start = len(p)
    box(p, (0.47, -0.04, 0.08), (0.14, 0.18, 0.36), DARK)
    spike(p, (0.50, -0.06, -0.06), (0.54, -0.58, -0.46), 0.11, GLOW)
    bend(p, start, (0.47, 0, 0.30), blade_swing)
    bend(p, torso, (0, 0, -0.34), lean, shift_body)
    return p, (0.6, 0.9, 0.6)


# 胴の前倒し、胴のずれ、胴の傾き、前脚の振り、後脚の振り（正で足先が後ろ）
RUSHER_POSES = {
    None: (0, (0, 0, 0), 0, 0, 0),
    "windup": (16, (0, 0.30, -0.20), 0, -42, 38),
    "strike": (4, (0, -0.16, 0.02), 0, 62, 66),
    "recover": (24, (0, -0.22, -0.18), 10, -56, 26),
}


def rush_enemy(pose=None):
    """前のめりの四つ脚。頭が楔で、背中の噴射口が光る。"""
    lean, shift_body, tilt, front, rear = RUSHER_POSES[pose]
    p = []
    box(p, (0, 0.06, -0.06), (0.62, 0.86, 0.42), DARK, rotate=(10, 0, 0))
    box(p, (0, 0.12, 0.18), (0.44, 0.66, 0.14), ARMOR, rotate=(10, 0, 0))
    spike(p, (0, -0.28, -0.08), (0, -0.70, -0.26), 0.38, ARMOR)
    for side in (-1, 1):
        box(p, (side * 0.15, -0.38, 0.06), (0.14, 0.06, 0.07), GLOW)
        spike(p, (side * 0.20, -0.30, 0.10), (side * 0.52, -0.66, 0.40), 0.09, GLOW)
        spike(p, (side * 0.30, 0.14, 0.14), (side * 0.66, 0.60, 0.52), 0.12, ARMOR)
        box(p, (side * 0.22, 0.50, 0.04), (0.22, 0.14, 0.22), ARMOR)
        box(p, (side * 0.22, 0.585, 0.04), (0.14, 0.03, 0.14), GLOW)
    box(p, (0, 0.06, 0.28), (0.07, 0.60, 0.04), GLOW, rotate=(10, 0, 0))
    bend(p, 0, (0, 0.20, -0.10), tilt, axis="Y")
    bend(p, 0, (0, 0.30, -0.20), lean, shift_body)
    for side in (-1, 1):
        for y, swing in ((-0.24, front), (0.36, rear)):
            start = len(p)
            box(p, (side * 0.42, y, -0.36), (0.20, 0.20, 0.34), ARMOR, rotate=(0, -side * 30, 0))
            spike(p, (side * 0.50, y, -0.44), (side * 0.56, y - 0.12, -0.80), 0.10, DARK)
            bend(p, start, (side * 0.36, y, -0.24), swing, (0, shift_body[1] * 0.5, 0))
    return p, (0.7, 0.8, 0.7)


def quad_loop(parts, center, half, bar, depth, color):
    """中が抜けた四角い枠。"""
    x, y, z = center
    for side in (-1, 1):
        box(parts, (x + side * (half[0] - bar / 2), y, z), (bar, depth, half[1] * 2), color)
        box(parts, (x, y, z + side * (half[1] - bar / 2)), (half[0] * 2 - bar * 2, depth, bar), color)


# 胴の前倒し、胴のずれ、砲身の前後、羽の開き
SHOOTER_POSES = {
    None: (0, (0, 0, 0), 0.0, 0),
    "windup": (-6, (0, 0.10, 0.04), 0.10, 34),
    "strike": (-16, (0, 0.24, 0.02), 0.26, 52),
    "recover": (26, (0, -0.04, -0.12), 0.06, -14),
}


def noise_shooter(pose=None):
    """脚のない浮いた砲台。縦長の胴の真ん中に大きな目と砲身、左右に開く羽。"""
    lean, shift_body, recoil, spread = SHOOTER_POSES[pose]
    p = []
    box(p, (0, 0.04, 0.06), (0.36, 0.40, 0.56), DARK, taper=0.7)
    box(p, (0, 0.06, 0.40), (0.30, 0.34, 0.10), ARMOR, taper=0.6)
    spike(p, (0, 0.10, 0.42), (0, 0.26, 0.88), 0.09, ARMOR)
    # 下は細く尖らせて、浮いているのが分かるようにする
    spike(p, (0, 0.04, -0.20), (0, 0.04, -0.86), 0.20, ARMOR)
    box(p, (0, 0.04, -0.24), (0.42, 0.42, 0.05), GLOW)
    # 目と砲身
    start = len(p)
    box(p, (0, -0.24, 0.10), (0.26, 0.16, 0.26), ARMOR, rotate=(0, 45, 0))
    box(p, (0, -0.42, 0.10), (0.13, 0.34, 0.13), DARK, rotate=(0, 45, 0))
    box(p, (0, -0.60, 0.10), (0.17, 0.05, 0.17), GLOW, rotate=(0, 45, 0))
    bend(p, start, offset=(0, recoil, 0))
    for side in (-1, 1):
        start = len(p)
        box(p, (side * 0.34, 0.06, 0.16), (0.08, 0.30, 0.44), ARMOR, rotate=(0, side * 12, 0))
        box(p, (side * 0.39, 0.06, 0.16), (0.03, 0.20, 0.30), GLOW, rotate=(0, side * 12, 0))
        spike(p, (side * 0.36, 0.08, 0.36), (side * 0.52, 0.22, 0.74), 0.08, DARK)
        bend(p, start, (side * 0.24, 0.10, -0.06), side * spread, axis="Y")
    bend(p, 0, (0, 0.04, -0.20), lean, shift_body)
    return p, (0.6, 0.8, 0.6)


def noise_bolt():
    """射撃型の弾。前後に尖った結晶。"""
    p = []
    spike(p, (0, 0, 0), (0, -1.0, 0), 0.5, GLOW)
    spike(p, (0, 0, 0), (0, 1.0, 0), 0.5, ARMOR)
    return p, (1.0, 1.0, 1.0)


# 技ごとの構え。腕の前後の振り（正で後ろ）、腕の外への開き、上あごの開き、下あごの開き
BOSS_POSES = {
    None: (0, 0, 0, 0),
    # 突進: 腕を後ろへ引いて、角を前へ出す
    "rush": (82, 14, 0, 0),
    # 叩きつけ: 両腕を真上へ振り上げる
    "slam": (-172, 10, 0, 0),
    # 連撃: 両腕を横へ大きく広げて、爪を見せる
    "combo": (-12, 104, 0, 0),
    # 波: 口を大きく開けて、腕は後ろで踏ん張る
    "wave": (48, 34, 34, 40),
    # 打ち終わり: 両腕を前へ叩きつける
    "strike": (-66, -12, 0, 0),
    # 崩れた: 腕を投げ出して、下あごが落ちる
    "down": (-58, 62, 10, 34),
    # 手をついて起きる: 腕を体の下へ突っ張る
    "brace": (-78, 16, 4, 6),
    # 第2形態の素立ち: 腕を開いて、口が半開きになる
    "prowl": (-20, 42, 12, 16),
}
# 腕の付け根と、あごの支点
SHOULDER = (1.06, 0.10, 0.58)
UPPER_JAW = (0, 0.30, 0.95)
LOWER_JAW = (0, 0.30, -0.50)


def pose_arm(parts, start, side, swing, spread):
    """片腕を肩から振る。"""
    pivot = (side * SHOULDER[0], SHOULDER[1], SHOULDER[2])
    bend(parts, start, pivot, swing)
    bend(parts, start, pivot, -side * spread, axis="Y")


def boss(pose=None):
    """コマ喰い。胴が丸ごと口になっている、角と大きな腕の獣。口の中は boss_maw が光る。"""
    swing, spread, upper, lower = BOSS_POSES[pose]
    p = []
    # 浮いた下半身。背骨の節から、欠けたデータの粒がこぼれる
    spike(p, (0, 0.10, -0.55), (0, 0.20, -1.76), 0.40, DARK, sides=6)
    for i, width in enumerate((0.74, 0.54, 0.36)):
        box(p, (0, 0.12 + i * 0.03, -0.72 - i * 0.30), (width, 0.40 - i * 0.07, 0.13), ARMOR, rotate=(-10, 0, 0), taper=0.8)
    for side in (-1, 1):
        for i in range(3):
            box(p, (side * (0.46 + i * 0.05), 0.16 + i * 0.05, -0.74 - i * 0.29), (0.15 - i * 0.03,) * 3, PALE)
            box(p, (side * (0.62 + i * 0.03), 0.20 + i * 0.05, -0.86 - i * 0.29), (0.07,) * 3, PALE)
    # 胴。背中側だけに厚みを置いて、前を口として開ける
    box(p, (0, 0.30, 0.22), (1.00, 0.46, 1.16), DARK, taper=1.30)
    for side in (-1, 1):
        box(p, (side * 0.60, 0.02, 0.18), (0.20, 0.66, 0.92), DARK, rotate=(0, side * 8, 0), taper=1.1)
    # 背中。とどめの画では後ろを向くこともあるので、背骨の板と棘を並べる
    for i, (z, width) in enumerate(((0.72, 0.62), (0.40, 0.54), (0.08, 0.46), (-0.22, 0.38))):
        for side in (-1, 1):
            box(p, (side * width * 0.52, 0.56, z), (width, 0.10, 0.24), ARMOR, rotate=(0, side * 16, side * 10), taper=0.8)
        spike(p, (0, 0.52, z + 0.04), (0, 0.98 - i * 0.06, z + 0.30), 0.12, PALE)
    # 上あご。前へ張り出したひさし
    start = len(p)
    box(p, (0, -0.16, 0.84), (1.34, 0.90, 0.30), ARMOR, rotate=(14, 0, 0), taper=0.78)
    box(p, (0, -0.50, 0.80), (0.86, 0.30, 0.12), PALE, rotate=(14, 0, 0), taper=0.8)
    for i in range(6):
        x = (i - 2.5) * 0.19
        spike(p, (x, -0.54, 0.68), (x * 0.94, -0.60, 0.26 - 0.10 * (i in (0, 5))), 0.085, PALE)
    bend(p, start, UPPER_JAW, -upper)
    # 下あご
    start = len(p)
    box(p, (0, -0.24, -0.42), (1.02, 0.80, 0.24), ARMOR, rotate=(-16, 0, 0), taper=1.18)
    # 牙。上下で噛み合わない並びにする
    for i in range(5):
        x = (i - 2.0) * 0.20
        spike(p, (x, -0.52, -0.24), (x * 0.96, -0.62, 0.14 + 0.08 * (i in (0, 4))), 0.080, PALE)
    bend(p, start, LOWER_JAW, lower)
    # 頭の代わりの角。大きく外へ開いてから上を向く
    for side in (-1, 1):
        spike(p, (side * 0.30, 0.02, 0.92), (side * 0.92, 0.06, 1.34), 0.24, ARMOR, sides=5)
        spike(p, (side * 0.74, 0.05, 1.18), (side * 1.02, -0.06, 1.80), 0.15, PALE, sides=5)
        spike(p, (side * 0.16, 0.06, 0.94), (side * 0.26, 0.20, 1.44), 0.12, ARMOR)
        # 肩と腕。手は地面近くまで下ろす
        box(p, (side * 1.02, 0.10, 0.62), (0.54, 0.62, 0.40), ARMOR, rotate=(0, side * 26, 0), taper=0.7)
        spike(p, (side * 1.10, 0.18, 0.74), (side * 1.34, 0.34, 1.22), 0.15, DARK)
        start = len(p)
        box(p, (side * 1.08, 0.02, 0.12), (0.25, 0.30, 0.62), DARK, taper=1.2)
        box(p, (side * 1.12, -0.12, -0.50), (0.42, 0.48, 0.60), ARMOR, rotate=(-10, 0, 0), taper=0.72)
        for k in (-1, 0, 1):
            spike(p, (side * 1.12 + k * 0.14, -0.22, -0.74), (side * 1.10 + k * 0.17, -0.60, -1.24), 0.085, PALE)
        pose_arm(p, start, side, swing, spread)
    return p, (1.4, 1.8, 1.4)


def boss_maw(pose=None):
    """コマ喰いの光る部分。口の奥・6つの目・腕と背骨の継ぎ目。"""
    swing, spread, upper, _ = BOSS_POSES[pose]
    p = []
    box(p, (0, 0.05, 0.20), (0.96, 0.06, 0.86), EMBER, taper=1.12)
    # のどの奥の核
    box(p, (0, 0.0, 0.20), (0.14, 0.05, 0.14), GLOW, rotate=(0, 45, 0))
    for i in range(4):
        box(p, (0, 0.60, 0.58 - i * 0.31), (0.36 - i * 0.05, 0.05, 0.05), GLOW)
    # 目は上あごに付いていく
    start = len(p)
    for side in (-1, 1):
        for i, (x, z, w) in enumerate(((0.16, 0.90, 0.15), (0.37, 0.95, 0.12), (0.54, 1.00, 0.08))):
            box(p, (side * x, -0.585 + i * 0.03, z), (w, 0.05, 0.055), GLOW, rotate=(14, -side * 14, 0))
    bend(p, start, UPPER_JAW, -upper)
    for side in (-1, 1):
        start = len(p)
        box(p, (side * 1.10, -0.18, -0.14), (0.27, 0.22, 0.05), GLOW)
        pose_arm(p, start, side, swing, spread)
        box(p, (side * 1.02, -0.225, 0.60), (0.34, 0.04, 0.06), GLOW, rotate=(0, side * 26, 0))
    return p, (1.4, 1.8, 1.4)


# 欠けた板の並び。# が残っている所
FRAGMENTS = {
    "a": ("..##.", ".###.", "#####", ".###.", ".#..."),
    "b": ("#....", "##.#.", ".###.", "..###", "...#."),
}


def boss_fragment(shape):
    """背中に浮く、欠けたデータのかけら。四角い粒が抜け落ちた板。±1 の枠に収める。"""
    p = []
    for row, line in enumerate(FRAGMENTS[shape]):
        for column, cell in enumerate(line):
            if cell == "#":
                # 端ほど薄く、位置もずらして、崩れている途中に見せる
                edge = max(abs(row - 2), abs(column - 2))
                depth = 0.52 - edge * 0.17
                shift = 0.10 * ((row * 3 + column * 5) % 3 - 1)
                box(p, ((column - 2) * 0.39, shift, (2 - row) * 0.39), (0.37, depth, 0.37), PALE if edge < 2 else ARMOR)
    return p, (1.0, 1.0, 1.0)


def write(name, parts, half, colors=PALETTE, palette="../palette.png"):
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    pos, nrm, faces = {}, {}, []
    index = lambda table, key: table.setdefault(key, len(table) + 1)
    for bm, color in parts:
        # 立方体と同じ枠へ縮める
        bm.transform(Matrix.Diagonal((1 / half[0], 1 / half[2], 1 / half[1], 1)))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.normal_update()
        for f in bm.faces:
            n = f.normal
            ni = index(nrm, "%.4f %.4f %.4f" % (n.x, n.z, -n.y))
            face = ["%d/%d/%d" % (index(pos, "%.5f %.5f %.5f" % (v.co.x, v.co.z, -v.co.y)), color + 1, ni) for v in f.verts]
            faces.append("f " + " ".join(face))
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/blender/make_enemy_models.py\nmtllib %s.mtl\no %s\n" % (name, name))
        f.writelines("v %s\n" % k for k in pos)
        f.writelines("vn %s\n" % k for k in nrm)
        f.writelines("vt %.4f 0.5\n" % ((i + 0.5) / len(colors)) for i in range(len(colors)))
        f.write("usemtl enemy\n" + "\n".join(faces) + "\n")
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl enemy\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd %s\n" % palette)
    print("MODEL", name, "faces", len(faces))


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)


def save_palette(path, colors):
    image = bpy.data.images.new("palette", CELL * len(colors), CELL)
    image.pixels = [v for _ in range(CELL) for color in colors for _ in range(CELL) for v in (*color, 1.0)]
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()


save_palette(os.path.join(OUT, "palette.png"), PALETTE)
for name, build in (("noise_soldier", noise_soldier), ("rush_enemy", rush_enemy), ("noise_shooter", noise_shooter), ("noise_bolt", noise_bolt)):
    write(name, *build())
for name, build in (("boss", boss), ("boss_maw", boss_maw)):
    write(name, *build(), BOSS_PALETTE, "../boss/palette.png")
for name, build in (("boss", boss), ("boss_maw", boss_maw)):
    for pose in ("rush", "slam", "combo", "wave", "strike", "down", "brace", "prowl"):
        write(name + "_" + pose, *build(pose), BOSS_PALETTE, "../boss/palette.png")
for shape in FRAGMENTS:
    write("boss_fragment_" + shape, *boss_fragment(shape), BOSS_PALETTE, "../boss/palette.png")
save_palette(os.path.join(OUT, "boss", "palette.png"), BOSS_PALETTE)
# ポーズ違い。ゲーム側が状態で差し替える（EnemyModel.h）
for name, build in (("noise_soldier", noise_soldier), ("rush_enemy", rush_enemy), ("noise_shooter", noise_shooter)):
    for pose in ("windup", "strike", "recover"):
        write(name + "_" + pose, *build(pose))

if PREVIEW:
    # ゲームと同じ大きさと色で並べて描く
    os.makedirs(PREVIEW, exist_ok=True)
    scene = bpy.context.scene
    for x, (build, color) in zip((-4.2, -2.4, -0.6, 2.2), ((noise_shooter, (0.35, 0.85, 0.2)), (noise_soldier, (0.7, 0.15, 0.85)), (rush_enemy, (0.8, 0.1, 0.15)), (boss, (0.55, 0.1, 0.9)))):
        parts, half = build()
        for bm, shade in parts:
            bm.transform(Matrix.Translation((x, 0, half[1])))
            mesh = bpy.data.meshes.new("m")
            bm.to_mesh(mesh)
            obj = bpy.data.objects.new("m", mesh)
            obj.color = (*(BOSS_PALETTE[shade] if build is boss else [c * PALETTE[shade][i] for i, c in enumerate(color)]), 1)
            scene.collection.objects.link(obj)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.location = (-5.2, -12.5, 4.6)
    camera.rotation_euler = (Vector((-0.7, 0, 1.5)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "OBJECT"
    scene.render.resolution_x, scene.render.resolution_y = 1100, 600
    scene.render.filepath = os.path.join(PREVIEW, "enemies.png")
    bpy.ops.render.render(write_still=True)

    # ポーズ確認用。横（正面は左）から、素立ち・構え・踏み込み・硬直の順に並べる
    for obj in [o for o in scene.collection.objects if o.type == "MESH"]:
        bpy.data.objects.remove(obj)
    for row, build in enumerate((noise_soldier, rush_enemy, noise_shooter)):
        for column, pose in enumerate((None, "windup", "strike", "recover")):
            parts, half = build(pose)
            for bm, shade in parts:
                bm.transform(Matrix.Translation((0, column * 2.8, half[1] - row * 2.6)))
                mesh = bpy.data.meshes.new("m")
                bm.to_mesh(mesh)
                obj = bpy.data.objects.new("m", mesh)
                obj.color = (*[0.8 * PALETTE[shade][i] for i in range(3)], 1)
                scene.collection.objects.link(obj)
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 14.0
    camera.location = (-20.0, 4.2, -1.7)
    camera.rotation_euler = (Vector((0, 4.2, -1.7)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y = 1400, 860
    scene.render.filepath = os.path.join(PREVIEW, "poses.png")
    bpy.ops.render.render(write_still=True)
