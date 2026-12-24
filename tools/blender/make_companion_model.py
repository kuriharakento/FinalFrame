"""ファンタジー側のお供（光の精霊）のモデルを作る。

使い方（リポジトリ直下で）:
  blender --background --factory-startup --python tools/blender/make_companion_model.py -- [確認画像のフォルダ]

- application/Resources/models/companion/<名前>/<名前>.obj を書き出す（spirit と halo、動かすために分けた部品）
- 部品は PIVOTS の付け根が原点。全部を付け根に置くと spirit と同じ形になる。付け根を変えたら CompanionBody.cpp も直す
- 立方体と同じ ±1 の枠。Blender の中では Z が上、正面は -Y
- 影は付けずに描くので、陰影は面の向きで色を塗り分けて焼き込む
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "application", "Resources", "models", "companion")
PREVIEW = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else None

# 毛並み（クリーム）・金の飾り・目（紺）・宝石（水色）。それぞれ暗い方から3段
BASE = [(1.0, 0.93, 0.76), (1.0, 0.68, 0.22), (0.07, 0.07, 0.20), (0.45, 0.95, 0.90)]
SHADES = (0.62, 0.82, 1.0)
PALETTE = [tuple(c * s for c in color) for color in BASE for s in SHADES]
FUR, GOLD, EYE, GEM = range(4)
# 部品の付け根。左右は side が -1 / 1（ゲームでは X が反転するので、1 が左）
PIVOTS = {
    "body": (0, 0, 0),
    "eyes": (0, -0.40, 0.14),
    "ear_r": (-0.24, 0.02, 0.42), "ear_l": (0.24, 0.02, 0.42),
    "fin_r": (-0.30, 0.22, -0.12), "fin_l": (0.30, 0.22, -0.12),
    "tail": (0, 0.14, -0.46),
}
LIGHT = Vector((-0.4, -0.6, 0.7)).normalized()
CELL = 16


def ball(parts, center, radius, color, scale=(1, 1, 1), subdivisions=3):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=radius)
    bm.transform(Matrix.Translation(center) @ Matrix.Diagonal((*scale, 1)))
    parts.append((bm, color))


def spike(parts, start, end, radius, color, sides=6, flat=1.0):
    """根元から先端へ細くなる形。flat を小さくすると羽のように平たくなる。"""
    start, end = Vector(start), Vector(end)
    axis = end - start
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=radius, radius2=0.0, depth=axis.length)
    bm.transform(Matrix.Diagonal((1, flat, 1, 1)))
    matrix = Matrix.Translation((start + end) / 2) @ Vector((0, 0, 1)).rotation_difference(axis).to_matrix().to_4x4()
    bm.transform(matrix)
    parts.append((bm, color))


def spirit():
    """大きな頭と耳、羽、ふわっとした尾を持つ小さな精霊。部品ごとに分けて返す。"""
    parts = {name: [] for name in PIVOTS}
    p = parts["body"]
    ball(p, (0, 0, 0.12), 0.46, FUR, scale=(1.06, 0.94, 0.94))
    ball(p, (0, 0.04, -0.36), 0.24, FUR, scale=(1, 0.9, 1.1))
    for side in (-1, 1):
        ear, fin = (parts[name + ("_l" if side > 0 else "_r")] for name in ("ear", "fin"))
        # 耳（先は金）
        spike(ear, (side * 0.24, 0.02, 0.42), (side * 0.55, 0.08, 1.00), 0.18, FUR, flat=0.55)
        spike(ear, (side * 0.43, 0.055, 0.78), (side * 0.57, 0.08, 1.04), 0.085, GOLD, flat=0.6)
        # 目とほっぺ
        ball(parts["eyes"], (side * 0.19, -0.40, 0.14), 0.095, EYE, scale=(0.85, 0.5, 1.25))
        ball(parts["eyes"], (side * 0.17, -0.455, 0.19), 0.028, GEM, subdivisions=2)
        ball(p, (side * 0.31, -0.355, -0.01), 0.06, GOLD, scale=(1.2, 0.4, 0.6), subdivisions=2)
        # 羽（3枚ずつ）
        for i, (tip_x, tip_z, radius) in enumerate(((1.00, 0.34, 0.15), (0.96, -0.02, 0.13), (0.76, -0.34, 0.10))):
            spike(fin, (side * 0.30, 0.22, -0.06 - i * 0.07), (side * tip_x, 0.38, tip_z), radius, GEM if i != 1 else FUR, flat=0.22)
    # 額の宝石と尾
    spike(p, (0, -0.42, 0.34), (0, -0.47, 0.52), 0.08, GEM, sides=4, flat=0.5)
    spike(p, (0, -0.42, 0.34), (0, -0.45, 0.22), 0.08, GEM, sides=4, flat=0.5)
    spike(parts["tail"], (0, 0.14, -0.46), (0, 0.46, -0.96), 0.17, FUR)
    spike(parts["tail"], (0, 0.34, -0.77), (0, 0.55, -1.02), 0.08, GOLD)
    return parts


def halo():
    """まわりを回る金の輪。4か所に小さな結晶。"""
    p = []
    count = 28
    for k in range(count):
        if k % 7 == 3:
            continue
        a = math.tau * k / count
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bm.transform(Matrix.Translation((math.cos(a) * 0.86, math.sin(a) * 0.86, 0)) @ Matrix.Rotation(a, 4, "Z") @ Matrix.Diagonal((0.05, 0.2, 0.045, 1)))
        p.append((bm, GOLD))
    for k in range(4):
        a = math.tau * (k * 7 + 3) / count
        at = Vector((math.cos(a) * 0.86, math.sin(a) * 0.86, 0))
        spike(p, at, at + Vector((0, 0, 0.17)), 0.08, GEM, sides=4)
        spike(p, at, at - Vector((0, 0, 0.17)), 0.08, GEM, sides=4)
    return p


def shade_of(normal):
    d = normal.dot(LIGHT)
    return 2 if d > 0.35 else 1 if d > -0.3 else 0


def write(name, parts, pivot=(0, 0, 0)):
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
            uv = color * len(SHADES) + (2 if color == EYE else shade_of(n)) + 1
            face = ["%d/%d/%d" % (index(pos, "%.5f %.5f %.5f" % (v.co.x - pivot[0], v.co.z - pivot[2], pivot[1] - v.co.y)), uv, ni) for v in f.verts]
            faces.append("f " + " ".join(face))
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/blender/make_companion_model.py\nmtllib %s.mtl\no %s\n" % (name, name))
        f.writelines("v %s\n" % k for k in pos)
        f.writelines("vn %s\n" % k for k in nrm)
        f.writelines("vt %.4f 0.5\n" % ((i + 0.5) / len(PALETTE)) for i in range(len(PALETTE)))
        f.write("usemtl companion\n" + "\n".join(faces) + "\n")
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl companion\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../palette.png\n")
    print("MODEL", name, "faces", len(faces))


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)
image = bpy.data.images.new("palette", CELL * len(PALETTE), CELL)
image.pixels = [v for _ in range(CELL) for color in PALETTE for _ in range(CELL) for v in (*color, 1.0)]
image.filepath_raw = os.path.join(OUT, "palette.png")
image.file_format = "PNG"
image.save()

models = {"spirit": [part for parts in spirit().values() for part in parts], "halo": halo()}
for name, parts in models.items():
    write(name, parts)
# write は形を書き換えるので、部品は作り直して渡す（使い回すと面の向きが変わる）
for name, parts in spirit().items():
    write(name, parts, PIVOTS[name])

if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    scene = bpy.context.scene
    for name, parts in models.items():
        for bm, color in parts:
            for f in bm.faces:
                mesh = bpy.data.meshes.new("m")
                mesh.from_pydata([v.co for v in f.verts], [], [list(range(len(f.verts)))])
                obj = bpy.data.objects.new("m", mesh)
                obj.color = (*PALETTE[color * 3 + (2 if color == EYE else shade_of(f.normal))], 1)
                if name == "halo":
                    obj.matrix_world = Matrix.Translation((0, 0, -0.35)) @ Matrix.Rotation(math.radians(12), 4, "X") @ Matrix.Diagonal((1.3, 1.3, 1.3, 1))
                scene.collection.objects.link(obj)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.location = (-2.0, -5.0, 1.6)
    camera.rotation_euler = (Vector((0, 0, 0)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "FLAT"
    scene.display.shading.color_type = "OBJECT"
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x, scene.render.resolution_y = 700, 600
    scene.render.filepath = os.path.join(PREVIEW, "companion.png")
    bpy.ops.render.render(write_still=True)
