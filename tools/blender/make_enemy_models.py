"""サイバー側の敵モデル（雑魚・突進型・ボス）を作る。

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


def boss():
    """浮いた下半身と大きな肩、胸の核を持つ番人。"""
    p = []
    spike(p, (0, 0, -0.30), (0, 0, -1.70), 0.50, DARK, sides=6)
    for i, radius in enumerate((0.62, 0.46, 0.30)):
        z = -0.55 - i * 0.34
        for k in range(6):
            a = math.tau * k / 6 + i * 0.5
            box(p, (math.cos(a) * radius, math.sin(a) * radius, z), (0.16, 0.16, 0.07), GLOW if i == 1 else ARMOR, rotate=(0, 0, math.degrees(a)))
    box(p, (0, 0, 0.30), (0.80, 0.56, 0.90), DARK, taper=1.45)
    box(p, (0, -0.34, 0.34), (0.34, 0.14, 0.34), GLOW, rotate=(0, 45, 0))
    for side in (-1, 1):
        box(p, (side * 0.42, -0.30, 0.56), (0.42, 0.10, 0.16), ARMOR, rotate=(0, side * 30, 0))
        box(p, (side * 0.42, -0.30, 0.10), (0.34, 0.08, 0.12), ARMOR, rotate=(0, -side * 30, 0))
        box(p, (side * 0.98, 0, 0.84), (0.58, 0.62, 0.34), ARMOR, rotate=(0, side * 24, 0), taper=0.7)
        box(p, (side * 0.98, -0.33, 0.82), (0.40, 0.04, 0.06), GLOW, rotate=(0, side * 24, 0))
        spike(p, (side * 1.08, 0, 0.94), (side * 1.38, 0.10, 1.72), 0.18, DARK)
        box(p, (side * 1.04, -0.04, 0.24), (0.26, 0.30, 0.56), DARK, taper=1.2)
        box(p, (side * 1.10, -0.08, -0.32), (0.40, 0.44, 0.52), ARMOR, taper=0.75)
        for k in (-1, 0, 1):
            spike(p, (side * 1.10 + k * 0.13, -0.16, -0.54), (side * 1.14 + k * 0.17, -0.44, -1.06), 0.08, GLOW)
        spike(p, (side * 0.16, 0, 1.30), (side * 0.56, 0.06, 1.78), 0.11, ARMOR)
    box(p, (0, -0.04, 1.08), (0.44, 0.42, 0.40), DARK, taper=0.75)
    box(p, (0, -0.27, 1.10), (0.36, 0.05, 0.07), GLOW)
    spike(p, (0, 0, 1.28), (0, -0.04, 1.80), 0.10, GLOW)
    return p, (1.4, 1.8, 1.4)


def write(name, parts, half):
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
        f.writelines("vt %.4f 0.5\n" % ((i + 0.5) / len(PALETTE)) for i in range(len(PALETTE)))
        f.write("usemtl enemy\n" + "\n".join(faces) + "\n")
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl enemy\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../palette.png\n")
    print("MODEL", name, "faces", len(faces))


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)
image = bpy.data.images.new("palette", CELL * len(PALETTE), CELL)
image.pixels = [v for _ in range(CELL) for color in PALETTE for _ in range(CELL) for v in (*color, 1.0)]
image.filepath_raw = os.path.join(OUT, "palette.png")
image.file_format = "PNG"
image.save()

for name, build in (("noise_soldier", noise_soldier), ("rush_enemy", rush_enemy), ("boss", boss)):
    write(name, *build())
# ポーズ違い。ゲーム側が状態で差し替える（EnemyModel.h）
for name, build in (("noise_soldier", noise_soldier), ("rush_enemy", rush_enemy)):
    for pose in ("windup", "strike", "recover"):
        write(name + "_" + pose, *build(pose))

if PREVIEW:
    # ゲームと同じ大きさと色で並べて描く
    os.makedirs(PREVIEW, exist_ok=True)
    scene = bpy.context.scene
    for x, (build, color) in zip((-2.6, -0.6, 2.2), ((noise_soldier, (0.7, 0.15, 0.85)), (rush_enemy, (0.8, 0.1, 0.15)), (boss, (0.55, 0.1, 0.9)))):
        parts, half = build()
        for bm, shade in parts:
            bm.transform(Matrix.Translation((x, 0, half[1])))
            mesh = bpy.data.meshes.new("m")
            bm.to_mesh(mesh)
            obj = bpy.data.objects.new("m", mesh)
            obj.color = (*[c * PALETTE[shade][i] for i, c in enumerate(color)], 1)
            scene.collection.objects.link(obj)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.location = (-4.5, -10.0, 4.2)
    camera.rotation_euler = (Vector((0, 0, 1.5)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "OBJECT"
    scene.render.resolution_x, scene.render.resolution_y = 1100, 600
    scene.render.filepath = os.path.join(PREVIEW, "enemies.png")
    bpy.ops.render.render(write_still=True)

    # ポーズ確認用。横（正面は左）から、素立ち・構え・踏み込み・硬直の順に並べる
    for obj in [o for o in scene.collection.objects if o.type == "MESH"]:
        bpy.data.objects.remove(obj)
    for row, build in enumerate((noise_soldier, rush_enemy)):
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
    camera.data.ortho_scale = 11.5
    camera.location = (-20.0, 4.2, -0.4)
    camera.rotation_euler = (Vector((0, 4.2, -0.4)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y = 1400, 700
    scene.render.filepath = os.path.join(PREVIEW, "poses.png")
    bpy.ops.render.render(write_still=True)
