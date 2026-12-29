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


# 色を面ごとに持つ部品の印。面の material_index をそのまま色にする
PER_FACE = -1
# 断面の角を落とす割合
CHAMFER = 0.42


def closed(parts, rings, color):
    """輪をつないで閉じた立体にする。点が1つだけの輪は尖った先。"""
    bm = bmesh.new()
    loops = [[bm.verts.new(p) for p in ring] for ring in rings]
    for a, b in zip(loops, loops[1:]):
        count = max(len(a), len(b))
        for i in range(count):
            corners = [a[i % len(a)], a[(i + 1) % len(a)], b[(i + 1) % len(b)], b[i % len(b)]]
            bm.faces.new(list(dict.fromkeys(corners)))
    for loop in (loops[0], loops[-1]):
        if len(loop) > 2:
            bm.faces.new(loop)
    bm.normal_update()
    parts.append((bm, color))


def loft(parts, stations, color, axis="Z"):
    """角を落とした八角の断面を、軸に沿って積む。くびれや斜めの面はこれで作る。

    stations は (軸の位置, 横の半幅, もう一方の半幅, 横のずれ, もう一方のずれ)。
    axis が Z なら断面は XY、Y なら XZ。
    """
    rings = []
    for at, hu, hv, du, dv in stations:
        cu, cv = hu * (1 - CHAMFER), hv * (1 - CHAMFER)
        ring = ((-cu, -hv), (cu, -hv), (hu, -cv), (hu, cv), (cu, hv), (-cu, hv), (-hu, cv), (-hu, -cv))
        rings.append([(du + u, dv + v, at) if axis == "Z" else (du + u, at, dv + v) for u, v in ring])
    closed(parts, rings, color)


def horn(parts, points, radii, color, sides=5):
    """折れ線に沿って細くなる角。半径 0 の端は尖る。"""
    points = [Vector(p) for p in points]
    turn = Vector((0, 0, 1)).rotation_difference(points[-1] - points[0])
    rings = []
    for point, radius in zip(points, radii):
        if radius <= 0:
            rings.append([point])
            continue
        angles = [math.tau * i / sides for i in range(sides)]
        rings.append([point + turn @ Vector((math.cos(a) * radius, math.sin(a) * radius, 0)) for a in angles])
    closed(parts, rings, color)


def plate(parts, outline, thickness, face, edge, matrix=None, inset=0.62):
    """YZ 平面の形を厚みのある板にする。縁は斜めに落として、別の色にできる。"""
    middle = Vector((0, sum(y for y, _ in outline) / len(outline), sum(z for _, z in outline) / len(outline)))
    rim = [Vector((0, y, z)) for y, z in outline]
    sides = [[Vector((side * thickness / 2, 0, 0)) + middle + (v - middle) * inset for v in rim] for side in (-1, 1)]
    bm = bmesh.new()
    loops = [[bm.verts.new(v) for v in ring] for ring in (sides[0], rim, sides[1])]
    for a, b in zip(loops, loops[1:]):
        for i in range(len(rim)):
            j = (i + 1) % len(rim)
            bm.faces.new((a[i], a[j], b[j], b[i])).material_index = edge
    for loop in (loops[0], loops[2]):
        bm.faces.new(loop).material_index = face
    if matrix:
        bm.transform(matrix)
    bm.normal_update()
    parts.append((bm, PER_FACE))


def unite(parts):
    """部品を1つの立体にまとめる。重なりの中の面を消して、輪郭線が部品ごとに出ないようにする。"""
    materials = [bpy.data.materials.new("c%d" % i) for i in range(len(PALETTE))]
    objects = []
    for bm, color in parts:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if color != PER_FACE:
            for f in bm.faces:
                f.material_index = color
        mesh = bpy.data.meshes.new("part")
        for material in materials:
            mesh.materials.append(material)
        bm.to_mesh(mesh)
        obj = bpy.data.objects.new("part", mesh)
        bpy.context.scene.collection.objects.link(obj)
        objects.append(obj)
    others = bpy.data.collections.new("others")
    for obj in objects[1:]:
        others.objects.link(obj)
    modifier = objects[0].modifiers.new("union", "BOOLEAN")
    modifier.operation = "UNION"
    modifier.solver = "EXACT"
    modifier.operand_type = "COLLECTION"
    modifier.collection = others
    modifier.use_self = True
    result = bmesh.new()
    result.from_object(objects[0], bpy.context.evaluated_depsgraph_get())
    for obj in objects:
        bpy.data.objects.remove(obj)
    bpy.data.collections.remove(others)
    for material in materials:
        bpy.data.materials.remove(material)
    return result


def bend(parts, start, pivot=(0, 0, 0), angle=0.0, offset=(0, 0, 0), axis="X"):
    """start 番目より後の部品をまとめて、pivot 中心に回してずらす。X の正が前倒し。"""
    pivot = Vector(pivot)
    matrix = Matrix.Translation(pivot + Vector(offset)) @ Matrix.Rotation(math.radians(angle), 4, axis) @ Matrix.Translation(-pivot)
    for bm, _ in parts[start:]:
        bm.transform(matrix)


# 胴の前倒し、胴のずれ、刃の腕の振り、左腕の振り、左右の脚の振り
SOLDIER_POSES = {
    None: (0, (0, 0, 0), 0, 0, (0, 0)),
    # 腰を落として踏ん張り、上半身をひねって大鉈を後ろ上へ引く
    "windup": (12, (0, 0.05, -0.10), 122, -52, (46, -24)),
    "strike": (16, (0, -0.44, -0.12), -32, 40, (36, -42)),
    "recover": (22, (0, -0.26, -0.18), -46, 14, (26, -26)),
}
# 構えだけの追加分。膝の曲げ（左右）、胴のひねり、手首の返し、足の開き
WINDUP_KNEES = (48, 26)
WINDUP_TWIST = 38
WINDUP_WRIST = 68
# 先を外へ倒して、正面からは斜めに見せる
WINDUP_TILT = 34
WINDUP_STANCE = 0.09
# ひねった分だけ顔を戻して、相手から目を離さないようにする割合
WINDUP_HEAD_BACK = 0.8
KNEE_Z = -0.55

# 大鉈の断面。(握りからの距離, 峰の側の幅, 刃の側の幅)
BLADE = ((0.20, 0.050, 0.060), (0.34, 0.040, 0.085), (0.70, 0.050, 0.115), (0.90, 0.065, 0.095))
BLADE_TIP = (1.12, -0.085)
BLADE_HALF_THICK = 0.048


def blade(parts, hand, matrix):
    """片刃の大鉈。峰は暗く、刃の側だけを光らせて、先を尖らせる。"""
    along = Vector((0, -0.76, -0.65)).normalized()
    # 振り下ろす時に先を行く側が刃
    across = Vector((0, along.z, -along.y))
    at = lambda s, w, x=0.0: hand + along * s + across * w + Vector((x, 0, 0))
    bm = bmesh.new()
    loops = []
    for s, back, edge in BLADE:
        t, lip = BLADE_HALF_THICK, edge * 0.15
        ring = (at(s, -back), at(s, -back * 0.3, t), at(s, lip, t * 0.8), at(s, edge), at(s, lip, -t * 0.8), at(s, -back * 0.3, -t))
        loops.append([bm.verts.new(v) for v in ring])
    tip = bm.verts.new(at(*BLADE_TIP))
    # 峰・面・刃・刃・面・峰
    shades = (ARMOR, DARK, GLOW, GLOW, DARK, ARMOR)
    for a, b in zip(loops, loops[1:]):
        for i in range(6):
            bm.faces.new((a[i], a[(i + 1) % 6], b[(i + 1) % 6], b[i])).material_index = shades[i]
    for i in range(6):
        bm.faces.new((loops[-1][i], loops[-1][(i + 1) % 6], tip)).material_index = shades[i]
    bm.faces.new(loops[0]).material_index = DARK
    bm.transform(matrix)
    bm.normal_update()
    parts.append((bm, PER_FACE))
    # 握りと鍔
    horn(parts, [matrix @ at(-0.08, 0), matrix @ at(0.24, 0)], (0.038, 0.038), DARK, sides=6)
    horn(parts, [matrix @ at(0.20, -0.10), matrix @ at(0.20, 0.11)], (0.042, 0.042), ARMOR, sides=4)


def noise_soldier(pose=None):
    """逆三角の胴と、身の丈ほどの大鉈を持つ兵士。右腕が刃。"""
    lean, shift_body, blade_swing, arm_swing, legs = SOLDIER_POSES[pose]
    ready = pose == "windup"
    knees = WINDUP_KNEES if ready else (0, 0)
    p = []
    for side, swing, knee in zip((-1, 1), legs, knees):
        start = len(p)
        x = side * 0.20
        # 太ももから膝でくびれて、すねから足首へ広がる
        loft(p, ((-0.60, 0.065, 0.08, x, 0.0), (-0.44, 0.10, 0.12, x * 0.95, 0.02), (-0.30, 0.12, 0.13, x * 0.8, 0.02)), DARK)
        shin = len(p)
        loft(p, ((-0.84, 0.13, 0.15, x * 1.15, -0.02), (-0.70, 0.11, 0.12, x * 1.08, -0.01), (-0.54, 0.075, 0.085, x, -0.02)), ARMOR)
        # くさび形の足。つま先が前へ出る
        plate(p, ((-0.34, -0.90), (-0.30, -0.84), (-0.02, -0.74), (0.16, -0.80), (0.18, -0.90)), 0.26, ARMOR, DARK,
              Matrix.Translation((x * 1.15, 0, 0)), inset=0.80)
        bend(p, shin, (x, 0, KNEE_Z), knee)
        # 脚は腰を支点に前後へ開く。胴のずれに半分だけ付いていく。構えは膝で沈むので上下はそのまま
        stance = (side * WINDUP_STANCE, 0, 0) if ready else (0, 0, shift_body[2] * 0.3)
        bend(p, start, (0, 0, -0.34), -swing, (stance[0], shift_body[1] * 0.5, stance[2]))
    torso = len(p)
    # 腰は細く、胸は大きく張る
    loft(p, ((-0.40, 0.17, 0.12, 0, 0.02), (-0.28, 0.23, 0.15, 0, 0.02), (-0.14, 0.13, 0.11, 0, 0.03)), ARMOR)
    loft(p, ((-0.18, 0.12, 0.11, 0, 0.03), (0.14, 0.34, 0.21, 0, -0.01), (0.34, 0.40, 0.19, 0, 0.02), (0.44, 0.22, 0.13, 0, 0.04)), DARK)
    loft(p, ((0.02, 0.05, 0.04, 0, -0.17), (0.22, 0.12, 0.06, 0, -0.19), (0.30, 0.07, 0.04, 0, -0.18)), GLOW)
    # 背中。カメラの手前に来ても形が読めるように、肩甲の装甲と背骨の光を足す
    for side in (-1, 1):
        plate_at = side * 0.19
        loft(p, ((0.04, 0.05, 0.03, plate_at * 0.8, 0.17), (0.22, 0.12, 0.05, plate_at, 0.20), (0.38, 0.09, 0.04, plate_at * 1.2, 0.21)), ARMOR)
        horn(p, ((side * 0.08, 0.235, 0.34), (side * 0.30, 0.245, 0.40), (side * 0.43, 0.19, 0.46)), (0.030, 0.026, 0.012), GLOW, sides=4)
    horn(p, ((0, 0.175, -0.12), (0, 0.225, 0.14), (0, 0.235, 0.36)), (0.022, 0.045, 0.030), GLOW, sides=4)
    loft(p, ((-0.36, 0.14, 0.04, 0, 0.15), (-0.28, 0.20, 0.05, 0, 0.155), (-0.22, 0.12, 0.04, 0, 0.14)), ARMOR)
    # 頭。前が低い兜と、後ろへ流れるとさか
    head = len(p)
    loft(p, ((0.40, 0.08, 0.09, 0, 0.0), (0.52, 0.17, 0.18, 0, -0.04), (0.66, 0.15, 0.17, 0, -0.02), (0.74, 0.07, 0.09, 0, 0.02)), DARK)
    loft(p, ((0.555, 0.14, 0.06, 0, -0.175), (0.60, 0.18, 0.07, 0, -0.185), (0.625, 0.13, 0.05, 0, -0.17)), GLOW)
    plate(p, ((-0.14, 0.70), (0.02, 0.88), (0.42, 0.90), (0.18, 0.74), (0.12, 0.62)), 0.07, ARMOR, ARMOR)
    if ready:
        bend(p, head, angle=-WINDUP_TWIST * WINDUP_HEAD_BACK, axis="Z")
    # 左肩だけ大きく張り出す。右は刃の邪魔にならない小ぶり
    loft(p, ((0.20, 0.09, 0.15, -0.46, 0.02), (0.36, 0.20, 0.23, -0.50, 0.02), (0.50, 0.15, 0.17, -0.54, 0.03), (0.66, 0.02, 0.03, -0.68, 0.04)), ARMOR)
    loft(p, ((0.22, 0.08, 0.11, 0.44, 0.02), (0.34, 0.14, 0.17, 0.46, 0.02), (0.46, 0.06, 0.09, 0.48, 0.02)), ARMOR)
    # 左腕。前腕が太い
    start = len(p)
    loft(p, ((-0.02, 0.055, 0.065, -0.52, -0.01), (0.16, 0.085, 0.095, -0.50, 0.0), (0.28, 0.07, 0.08, -0.46, 0.01)), DARK)
    loft(p, ((-0.34, 0.08, 0.10, -0.54, -0.07), (-0.24, 0.125, 0.15, -0.54, -0.06), (0.02, 0.06, 0.07, -0.52, -0.01)), ARMOR)
    bend(p, start, (-0.47, 0, 0.30), arm_swing)
    # 右腕と大鉈。刃は少し外へ開いて、正面からも幅が見えるようにする
    start = len(p)
    loft(p, ((0.0, 0.06, 0.07, 0.50, -0.03), (0.16, 0.09, 0.10, 0.48, 0.0), (0.30, 0.07, 0.08, 0.45, 0.01)), DARK)
    loft(p, ((-0.22, 0.08, 0.09, 0.53, -0.08), (-0.08, 0.11, 0.12, 0.52, -0.06), (0.04, 0.06, 0.07, 0.50, -0.03)), ARMOR)
    hand = Vector((0.55, -0.09, -0.18))
    # 少し外へ開いて、正面からも幅が見えるようにする
    turn = Matrix.Translation(hand) @ Matrix.Rotation(math.radians(30), 4, "Z") @ Matrix.Rotation(math.radians(14), 4, "Y") @ Matrix.Translation(-hand)
    if ready:
        turn = Matrix.Translation(hand) @ Matrix.Rotation(math.radians(WINDUP_TILT), 4, "Y") @ Matrix.Rotation(math.radians(WINDUP_WRIST), 4, "X") @ Matrix.Translation(-hand) @ turn
    blade(p, hand, turn)
    bend(p, start, (0.47, 0, 0.30), blade_swing)
    if ready:
        bend(p, torso, angle=WINDUP_TWIST, axis="Z")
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
    """肩が盛り上がり、頭を下げた四つ脚。前へ突き出た2本の大角。"""
    lean, shift_body, tilt, front, rear = RUSHER_POSES[pose]
    p = []
    # 肩は高く大きく、尻は低く細い。横から見て前のめりのくさびになる
    loft(p, ((-0.40, 0.22, 0.20, 0, -0.04), (-0.18, 0.40, 0.36, 0, 0.08), (0.06, 0.30, 0.28, 0, 0.06),
             (0.26, 0.15, 0.14, 0, -0.04), (0.44, 0.24, 0.18, 0, -0.08), (0.62, 0.10, 0.08, 0, -0.08)), ARMOR, axis="Y")
    plate(p, ((-0.34, 0.30), (-0.12, 0.62), (0.16, 0.74), (0.10, 0.46), (0.34, 0.40), (0.14, 0.20)), 0.12, ARMOR, GLOW)
    # 背中の稜線。後ろや遠くから見ても輪郭と向きが読めるように光らせる
    for side in (-1, 1):
        horn(p, ((side * 0.10, -0.26, 0.40), (side * 0.31, -0.10, 0.42), (side * 0.27, 0.12, 0.34), (side * 0.13, 0.36, 0.14)),
             (0.022, 0.048, 0.040, 0.016), GLOW, sides=4)
    # 頭は低く下げる。額から鼻先へ1枚の斜面
    loft(p, ((-0.76, 0.07, 0.05, 0, -0.30), (-0.62, 0.17, 0.12, 0, -0.22), (-0.42, 0.25, 0.19, 0, -0.10), (-0.26, 0.18, 0.16, 0, -0.04)), ARMOR, axis="Y")
    for side in (-1, 1):
        plate(p, ((-0.66, -0.17), (-0.60, -0.09), (-0.44, -0.01), (-0.50, -0.11)), 0.05, GLOW, GLOW,
              Matrix.Translation((side * 0.195, 0, 0)))
        horn(p, ((side * 0.16, -0.34, -0.04), (side * 0.66, -0.42, -0.04), (side * 0.92, -0.66, 0.24), (side * 0.82, -0.96, 0.78)),
             (0.15, 0.13, 0.09, 0.0), ARMOR)
        horn(p, ((side * 0.875, -0.80, 0.48), (side * 0.82, -0.965, 0.79)), (0.068, 0.0), GLOW)
        # 肩の装甲と、尻の噴射口
        loft(p, ((-0.34, 0.06, 0.08, side * 0.34, 0.12), (-0.16, 0.14, 0.18, side * 0.38, 0.14), (0.14, 0.03, 0.05, side * 0.34, 0.28)), ARMOR, axis="Y")
        horn(p, ((side * 0.14, 0.44, -0.02), (side * 0.24, 0.72, 0.06)), (0.11, 0.07), ARMOR, sides=6)
        horn(p, ((side * 0.235, 0.70, 0.056), (side * 0.25, 0.745, 0.065)), (0.055, 0.045), GLOW, sides=6)
    bend(p, 0, (0, 0.20, -0.10), tilt, axis="Y")
    bend(p, 0, (0, 0.30, -0.20), lean, shift_body)
    for side in (-1, 1):
        for y, swing, thick in ((-0.24, front, 1.25), (0.36, rear, 0.90)):
            start = len(p)
            x = side * 0.46
            # 太い付け根から細いすねへ。先は爪の形
            loft(p, ((-0.54, 0.05 * thick, 0.06 * thick, x * 1.10, y + 0.04), (-0.36, 0.12 * thick, 0.14 * thick, x, y + 0.02),
                     (-0.16, 0.09 * thick, 0.11 * thick, x * 0.72, y), (-0.06, 0.08, 0.10, x * 0.28, y - 0.02)), ARMOR)
            plate(p, ((y - 0.20, -0.80), (y - 0.06, -0.62), (y + 0.06, -0.50), (y + 0.12, -0.54), (y + 0.06, -0.80)), 0.13 * thick, DARK, DARK,
                  Matrix.Translation((x * 1.12, 0, 0)), inset=0.70)
            bend(p, start, (side * 0.36, y, -0.24), swing, (0, shift_body[1] * 0.5, 0))
    return p, (0.7, 0.8, 0.7)


# 胴の前倒し、胴のずれ、砲身の前後、羽の開き
SHOOTER_POSES = {
    None: (0, (0, 0, 0), 0.0, 0),
    "windup": (-6, (0, 0.10, 0.04), 0.10, 34),
    "strike": (-16, (0, 0.24, 0.02), 0.26, 52),
    "recover": (26, (0, -0.04, -0.12), 0.06, -14),
}


def noise_shooter(pose=None):
    """脚のない浮いた砲。太い砲身と、体から離れて浮く2枚の三日月。"""
    lean, shift_body, recoil, spread = SHOOTER_POSES[pose]
    p = []
    # 砲の尻。後ろへすぼめる
    loft(p, ((-0.16, 0.24, 0.24, 0, 0.12), (0.04, 0.29, 0.29, 0, 0.12), (0.28, 0.17, 0.17, 0, 0.14), (0.52, 0.04, 0.05, 0, 0.18)), DARK, axis="Y")
    # 後ろから見ても形が読めるように、尻の継ぎ目を光らせる
    loft(p, ((0.07, 0.30, 0.30, 0, 0.12), (0.11, 0.30, 0.30, 0, 0.12), (0.15, 0.25, 0.25, 0, 0.125)), GLOW, axis="Y")
    loft(p, ((0.47, 0.075, 0.075, 0, 0.175), (0.56, 0.050, 0.050, 0, 0.18)), GLOW, axis="Y")
    # 下は細く尖らせて、浮いているのが分かるようにする
    horn(p, ((0, 0.08, -0.08), (0, 0.08, -0.34), (0, 0.10, -0.86)), (0.17, 0.07, 0.0), ARMOR)
    horn(p, ((0, 0.09, -0.46), (0, 0.09, -0.54)), (0.14, 0.02), GLOW, sides=6)
    plate(p, ((-0.02, 0.36), (0.14, 0.56), (0.50, 0.86), (0.36, 0.46), (0.30, 0.28)), 0.08, ARMOR, ARMOR)
    # 砲身。根元が太く、途中でくびれて、口がラッパに開く
    start = len(p)
    loft(p, ((-0.72, 0.23, 0.23, 0, 0.12), (-0.60, 0.24, 0.24, 0, 0.12), (-0.46, 0.12, 0.12, 0, 0.12),
             (-0.30, 0.14, 0.14, 0, 0.12), (-0.12, 0.22, 0.22, 0, 0.12)), ARMOR, axis="Y")
    loft(p, ((-0.755, 0.10, 0.10, 0, 0.12), (-0.74, 0.16, 0.16, 0, 0.12), (-0.70, 0.12, 0.12, 0, 0.12)), GLOW, axis="Y")
    bend(p, start, offset=(0, recoil, 0))
    for side in (-1, 1):
        start = len(p)
        # 三日月。胴との間を空けて、浮いて見せる
        outline = ((0.44, -0.30), (0.62, -0.06), (0.66, 0.22), (0.58, 0.48), (0.40, 0.74), (0.46, 0.40), (0.45, 0.16), (0.40, -0.08))
        # 板は XZ 平面に立てたいので、YZ で描いて90度回す
        matrix = Matrix.Translation((0, 0.08, 0)) @ Matrix.Rotation(math.radians(-90 * side), 4, "Z")
        plate(p, [(u, v) for u, v in outline], 0.16, ARMOR, GLOW if pose in ("windup", "strike") else DARK, matrix, inset=0.60)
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


def write(name, parts, half, colors=PALETTE, palette="../palette.png", merge=False):
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    pos, nrm, faces = {}, {}, []
    index = lambda table, key: table.setdefault(key, len(table) + 1)
    if merge:
        parts = [(unite(parts), PER_FACE)]
    for bm, color in parts:
        # 立方体と同じ枠へ縮める
        bm.transform(Matrix.Diagonal((1 / half[0], 1 / half[2], 1 / half[1], 1)))
        if not merge:
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.normal_update()
        for f in bm.faces:
            n = f.normal
            ni = index(nrm, "%.4f %.4f %.4f" % (n.x, n.z, -n.y))
            shade = f.material_index if color == PER_FACE else color
            face = ["%d/%d/%d" % (index(pos, "%.5f %.5f %.5f" % (v.co.x, v.co.z, -v.co.y)), shade + 1, ni) for v in f.verts]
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
    write(name, *build(), merge=name != "noise_bolt")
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
        write(name + "_" + pose, *build(pose), merge=True)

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
            obj.color = (*(BOSS_PALETTE[shade] if build is boss else [c * PALETTE[ARMOR if shade == PER_FACE else shade][i] for i, c in enumerate(color)]), 1)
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
                obj.color = (*[0.8 * PALETTE[ARMOR if shade == PER_FACE else shade][i] for i in range(3)], 1)
                scene.collection.objects.link(obj)
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 14.0
    camera.location = (-20.0, 4.2, -1.7)
    camera.rotation_euler = (Vector((0, 4.2, -1.7)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y = 1400, 860
    scene.render.filepath = os.path.join(PREVIEW, "poses.png")
    bpy.ops.render.render(write_still=True)
