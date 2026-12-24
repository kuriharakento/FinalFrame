"""主人公に付ける自作パーツ（バイザー・装甲・マフラー）を作る。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/make_player_gear.py -- [確認画像のフォルダ]

- application/Resources/models/player_gear/<名前>/<名前>.obj を書き出す
- 寸法は player_mixamo の基本姿勢（T ポーズ、m）に合わせてある。ゲーム側（PlayerGear）が骨の動きをそのまま掛ける
- 元の Mixamo のモデルには手を入れない。確認画像を描くときだけ読む
- Blender の中では Z が上、正面は -Y、キャラの左が +X
- <名前>_glow は光る部分。ライトを受けずに描く
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MODELS = os.path.join(ROOT, "application", "Resources", "models")
OUT = os.path.join(MODELS, "player_gear")
PREVIEW = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else None

# 暗い下地・装甲・明るい装甲・布・布の縁・光（光はゲーム側の色がそのまま出るように白）
PALETTE = [(0.07, 0.08, 0.13), (0.24, 0.28, 0.40), (0.62, 0.68, 0.80), (0.05, 0.34, 0.42), (0.30, 0.95, 1.00), (1.0, 1.0, 1.0)]
DARK, ARMOR, PALE, CLOTH, HEM, GLOW = range(len(PALETTE))
CELL = 16


class Gear:
    """1つの骨に付くパーツ。装甲と光る部分を分けて持つ。"""

    def __init__(self, name, bone):
        self.name, self.bone, self.parts = name, bone, []

    def mesh(self, verts, faces, color):
        bm = bmesh.new()
        made = [bm.verts.new(v) for v in verts]
        for f in faces:
            bm.faces.new([made[i] for i in f])
        self.parts.append((bm, color))
        return bm

    def box(self, center, size, color, rotate=(0, 0, 0), taper=(1.0, 1.0)):
        """箱。taper は上の面の X と Y の縮み。"""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        for v in bm.verts:
            kx, ky = taper if v.co.z > 0 else (1.0, 1.0)
            v.co = Vector((v.co.x * size[0] * kx, v.co.y * size[1] * ky, v.co.z * size[2]))
        matrix = Matrix.Translation(center)
        for angle, axis in zip(rotate, "XYZ"):
            matrix = matrix @ Matrix.Rotation(math.radians(angle), 4, axis)
        bm.transform(matrix)
        self.parts.append((bm, color))

    def band(self, center, radius, z0, z1, a0, a1, thickness, color, steps=8, flare=0.0):
        """頭や首を囲む帯。角度は正面が 0 度、左（+X）が正。flare は上の端の広がり。"""
        verts, faces = [], []
        for i in range(steps + 1):
            a = math.radians(a0 + (a1 - a0) * i / steps)
            for z, grow in ((z0, 0.0), (z1, flare)):
                for r in (0.0, thickness):
                    verts.append((center[0] + math.sin(a) * (radius[0] + r + grow), center[1] - math.cos(a) * (radius[1] + r + grow), z))
        for i in range(steps):
            b, n = i * 4, i * 4 + 4
            for q in ((0, 1, 3, 2), ):
                if i == 0:
                    faces.append([b + k for k in q])
                if i == steps - 1:
                    faces.append([n + k for k in q])
            faces += [(b + 1, n + 1, n + 3, b + 3), (b, b + 2, n + 2, n), (b + 2, b + 3, n + 3, n + 2), (b, n, n + 1, b + 1)]
        self.mesh(verts, faces, color)

    def fin(self, points, side, thickness, color):
        """横から見た形（Y, Z の並び）を、X 方向に厚くした板。side は中心の X。"""
        count = len(points)
        verts = [(side[i] if isinstance(side, (list, tuple)) else side, y, z) for i, (y, z) in enumerate(points)]
        verts = [(x - thickness / 2, y, z) for x, y, z in verts] + [(x + thickness / 2, y, z) for x, y, z in verts]
        faces = [tuple(range(count)), tuple(range(2 * count - 1, count - 1, -1))]
        faces += [(i, (i + 1) % count, count + (i + 1) % count, count + i) for i in range(count)]
        self.mesh(verts, faces, color)


def head():
    g = Gear("head", "Head")
    c = (0.0, 0.004)
    # 顔を横切るバイザー。後ろまで回して、斜め後ろからも光が見えるようにする
    g.band(c, (0.094, 0.130), 1.655, 1.715, -112, 112, 0.012, GLOW, steps=14)
    g.band(c, (0.096, 0.132), 1.715, 1.748, -180, 180, 0.020, ARMOR, steps=20, flare=-0.006)
    g.band(c, (0.093, 0.128), 1.622, 1.655, -112, 112, 0.018, DARK, steps=14)
    # 後頭部の覆い
    g.band(c, (0.094, 0.128), 1.56, 1.715, 118, 242, 0.022, DARK, steps=8)
    # 左だけ長いアンテナ。後ろ姿と影の目印
    long_fin = [(-0.03, 1.66), (0.07, 1.66), (0.20, 1.86), (0.33, 2.10), (0.12, 1.92), (-0.02, 1.76)]
    g.fin(long_fin, [0.118, 0.118, 0.150, 0.190, 0.150, 0.122], 0.022, PALE)
    g.fin([(0.03, 1.70), (0.06, 1.70), (0.19, 1.90), (0.31, 2.075), (0.13, 1.90)], [0.132, 0.132, 0.160, 0.196, 0.160], 0.014, GLOW)
    short_fin = [(-0.03, 1.66), (0.06, 1.66), (0.17, 1.82), (0.05, 1.79), (-0.02, 1.75)]
    g.fin(short_fin, [-0.118, -0.118, -0.140, -0.130, -0.120], 0.022, PALE)
    return g


def chest():
    g = Gear("chest", "Spine2")
    # 高い襟。前は開ける
    g.band((0.0, 0.020), (0.105, 0.112), 1.44, 1.555, 40, 320, 0.018, ARMOR, steps=14, flare=0.035)
    # 胸の装甲
    for side in (-1, 1):
        g.box((side * 0.075, -0.128, 1.375), (0.125, 0.035, 0.13), ARMOR, rotate=(12, 0, side * 14), taper=(1.15, 1.0))
    g.box((0, -0.150, 1.33), (0.030, 0.020, 0.10), GLOW, rotate=(8, 0, 0))
    # 背中の装置。逆三角の背びれと、光る芯
    g.box((0, 0.150, 1.33), (0.15, 0.070, 0.26), DARK, taper=(1.55, 1.0))
    for side in (-1, 1):
        g.box((side * 0.105, 0.185, 1.40), (0.060, 0.045, 0.17), PALE, rotate=(-8, side * 24, 0), taper=(1.2, 0.8))
        g.box((side * 0.060, 0.193, 1.29), (0.018, 0.016, 0.16), GLOW, rotate=(0, side * 14, 0))
    g.box((0, 0.195, 1.40), (0.055, 0.020, 0.055), GLOW, rotate=(0, 45, 0))
    return g


def shoulder(name, bone, side, big):
    """腕の骨に付く。T ポーズなので腕は X 方向に伸びている。"""
    g = Gear(name, bone)
    x = 0.185 * side
    if big:
        # 左だけ大きい三枚重ね
        for i, (dx, w, z, tilt) in enumerate(((0.00, 0.20, 1.545, -8), (0.075, 0.17, 1.520, 10), (0.140, 0.14, 1.492, 24))):
            g.box((x + side * dx, 0.050, z), (w, 0.23 - i * 0.025, 0.030), PALE if i == 0 else ARMOR, rotate=(0, side * tilt, 0), taper=(0.85, 0.80))
            g.box((x + side * (dx + w * 0.42), 0.050, z - 0.004 - 0.022 * i), (0.014, 0.17 - i * 0.02, 0.020), GLOW, rotate=(0, side * tilt, 0))
        for y in (-0.075, 0.175):
            g.box((x + side * 0.055, y, 1.475), (0.20, 0.022, 0.11), ARMOR, rotate=(0, side * 12, 0), taper=(0.9, 1.0))
    else:
        g.box((x + side * 0.02, 0.052, 1.515), (0.15, 0.17, 0.028), ARMOR, rotate=(0, side * 10, 0), taper=(0.85, 0.80))
    return g


def forearm(name, bone, side, big):
    g = Gear(name, bone)
    x0, x1 = 0.47 * side, 0.67 * side
    mid = (x0 + x1) / 2
    if big:
        # 左腕の盾。パリィで前に出る側
        g.box((mid, 0.055, 1.502), (0.24, 0.130, 0.026), PALE, taper=(0.85, 0.75))
        g.box((mid, 0.055, 1.517), (0.17, 0.022, 0.014), GLOW)
    g.box((mid, 0.055, 1.441), (0.17, 0.105, 0.105), DARK)
    return g


def thigh(name, bone, side):
    g = Gear(name, bone)
    # 腰の横に下がる板。脚と一緒に動くので、足を開いても突き抜けない
    g.box((side * 0.182, 0.010, 0.83), (0.030, 0.17, 0.26), ARMOR, rotate=(0, -side * 7, 0), taper=(1.0, 1.1))
    g.box((side * 0.196, 0.010, 0.76), (0.014, 0.11, 0.022), GLOW, rotate=(0, -side * 7, 0))
    return g


def shin(name, bone, side):
    g = Gear(name, bone)
    x = side * 0.082
    g.box((x, -0.052, 0.315), (0.095, 0.050, 0.30), ARMOR, taper=(1.25, 1.2))
    g.box((x, -0.062, 0.505), (0.105, 0.055, 0.085), PALE, rotate=(-10, 0, 0), taper=(0.7, 0.8))
    g.box((x, 0.062, 0.26), (0.080, 0.035, 0.20), DARK, taper=(1.25, 1.4))
    g.box((x, 0.083, 0.28), (0.018, 0.014, 0.15), GLOW)
    return g


def hips():
    g = Gear("hips", "Hips")
    g.band((0.0, 0.005), (0.158, 0.135), 1.005, 1.050, -180, 180, 0.018, DARK, steps=18)
    g.box((0, -0.150, 1.027), (0.060, 0.030, 0.050), PALE)
    return g


def scarf():
    """マフラーの1節。+Z（ゲームの前）へ長さ 1、幅 1。ゲーム側が伸ばして並べる。"""
    g = Gear("scarf", None)
    # 書き出しで (x, z, -y) になるので、長さは -Y 方向に取る
    half = 0.5
    rim = 0.13
    for x0, x1, color in ((-half + rim, half - rim, CLOTH), (-half, -half + rim, HEM), (half - rim, half, HEM)):
        g.box(((x0 + x1) / 2, -0.5, 0.0), (x1 - x0, 1.0, 1.0), color)
    return g


def write(name, parts):
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    pos, nrm, faces = {}, {}, []
    index = lambda table, key: table.setdefault(key, len(table) + 1)
    for bm, color in parts:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.normal_update()
        for f in bm.faces:
            n = f.normal
            ni = index(nrm, "%.4f %.4f %.4f" % (n.x, n.z, -n.y))
            face = ["%d/%d/%d" % (index(pos, "%.5f %.5f %.5f" % (v.co.x, v.co.z, -v.co.y)), color + 1, ni) for v in f.verts]
            faces.append("f " + " ".join(face))
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/blender/make_player_gear.py\nmtllib %s.mtl\no %s\n" % (name, name))
        f.writelines("v %s\n" % k for k in pos)
        f.writelines("vn %s\n" % k for k in nrm)
        f.writelines("vt %.4f 0.5\n" % ((i + 0.5) / len(PALETTE)) for i in range(len(PALETTE)))
        f.write("usemtl gear\n" + "\n".join(faces) + "\n")
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl gear\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../palette.png\n")
    print("MODEL", name, "faces", len(faces))


def build_all():
    return [head(), chest(), hips(),
            shoulder("shoulder_l", "LeftArm", 1, True), shoulder("shoulder_r", "RightArm", -1, False),
            forearm("forearm_l", "LeftForeArm", 1, True), forearm("forearm_r", "RightForeArm", -1, False),
            thigh("thigh_l", "LeftUpLeg", 1), thigh("thigh_r", "RightUpLeg", -1),
            shin("shin_l", "LeftLeg", 1), shin("shin_r", "RightLeg", -1), scarf()]


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)
image = bpy.data.images.new("palette", CELL * len(PALETTE), CELL)
image.pixels = [v for _ in range(CELL) for color in PALETTE for _ in range(CELL) for v in (*color, 1.0)]
image.filepath_raw = os.path.join(OUT, "palette.png")
image.file_format = "PNG"
image.save()

for gear in build_all():
    solid = [p for p in gear.parts if p[1] != GLOW]
    glow = [p for p in gear.parts if p[1] == GLOW]
    if solid:
        write(gear.name, solid)
    if glow:
        write(gear.name + "_glow", glow)

if PREVIEW:
    # 動きごとに、後ろ・斜め前から並べて描く（マフラーはゲーム側で動かすので、ここには出ない）
    os.makedirs(PREVIEW, exist_ok=True)
    scene = bpy.context.scene
    scene.render.fps = 60
    bpy.ops.import_scene.gltf(filepath=os.path.join(MODELS, "player_mixamo", "player_mixamo.gltf"))
    arm = next(o for o in scene.objects if o.type == "ARMATURE")
    body = bpy.data.objects["player_mixamo"]
    for o in [o for o in scene.objects if o.name.startswith("Icosphere")]:
        o.hide_render = True
    body.color = (0.24, 0.27, 0.36, 1)
    attached = []
    for gear in build_all():
        if not gear.bone:
            continue
        rest = arm.data.bones["mixamorig:" + gear.bone].matrix_local
        for bm, shade in gear.parts:
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            mesh = bpy.data.meshes.new("m")
            bm.to_mesh(mesh)
            obj = bpy.data.objects.new("m", mesh)
            obj.color = (0.2, 1.0, 1.0, 1) if shade == GLOW else (*PALETTE[shade], 1)
            scene.collection.objects.link(obj)
            attached.append((obj, "mixamorig:" + gear.bone, (arm.matrix_world @ rest).inverted()))
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "OBJECT"
    scene.render.resolution_x, scene.render.resolution_y = 300, 330
    views = {"back": (1.6, 4.2, 2.3), "front": (-2.2, -3.9, 1.9)}
    shots = [("idle", 0.0), ("run", 0.2), ("attack1", 0.3), ("attack2", 0.3), ("attack3", 0.3), ("dodge", 0.3), ("parry", 0.3), ("hit", 0.2)]
    for name, seconds in shots:
        arm.animation_data.action = bpy.data.actions[name]
        scene.frame_set(round(seconds * 60))
        for obj, bone, inverse in attached:
            obj.matrix_world = arm.matrix_world @ arm.pose.bones[bone].matrix @ inverse
        for view, location in views.items():
            camera.location = location
            camera.rotation_euler = (Vector((0, 0, 1.05)) - camera.location).to_track_quat("-Z", "Y").to_euler()
            scene.render.filepath = os.path.join(PREVIEW, "%s_%s.png" % (view, name))
            bpy.ops.render.render(write_still=True)
