"""プレイヤーの仮の人型を作って glTF に書き出す。

使い方:
  blender --background --factory-startup --python make_player_dummy.py -- <出力フォルダ> [確認画像のフォルダ]

Mixamo のモデルが来るまでの代役。クリップ名は本番でも同じ名前を使う。
Blender の中では -Y が正面、Z が上、キャラの右手は -X 側。
"""
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Vector

FPS = 30
MODEL_NAME = "player_dummy"

args = sys.argv[sys.argv.index("--") + 1:]
out_dir = os.path.abspath(args[0])
preview_dir = os.path.abspath(args[1]) if len(args) > 1 else None
os.makedirs(out_dir, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = FPS

# --- 骨。名前: (親, 根元, 先端) ---
BONES = {
    "hips": (None, (0, 0, 0.95), (0, 0, 1.08)),
    "spine": ("hips", (0, 0, 1.08), (0, 0, 1.25)),
    "chest": ("spine", (0, 0, 1.25), (0, 0, 1.50)),
    "head": ("chest", (0, 0, 1.54), (0, 0, 1.80)),
}
for side, sign in (("R", -1), ("L", 1)):
    BONES.update({
        f"upperarm.{side}": ("chest", (0.23 * sign, 0, 1.45), (0.27 * sign, 0, 1.17)),
        f"forearm.{side}": (f"upperarm.{side}", (0.27 * sign, 0, 1.17), (0.29 * sign, 0, 0.91)),
        f"hand.{side}": (f"forearm.{side}", (0.29 * sign, 0, 0.91), (0.30 * sign, 0, 0.80)),
        f"thigh.{side}": ("hips", (0.11 * sign, 0, 0.93), (0.12 * sign, 0, 0.50)),
        f"shin.{side}": (f"thigh.{side}", (0.12 * sign, 0, 0.50), (0.12 * sign, 0, 0.09)),
        f"foot.{side}": (f"shin.{side}", (0.12 * sign, 0, 0.09), (0.12 * sign, -0.16, 0.03)),
    })

arm_data = bpy.data.armatures.new("Armature")
arm = bpy.data.objects.new("Armature", arm_data)
scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
for name, (parent, head, tail) in BONES.items():
    bone = arm_data.edit_bones.new(name)
    bone.head, bone.tail = head, tail
    if parent:
        bone.parent = arm_data.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")

# --- 色。エンジンは材質の色を読まないので、小さな色見本の画像で塗り分ける ---
PALETTE = [(0.80, 0.84, 0.92), (0.16, 0.18, 0.25), (0.25, 0.95, 1.00), (0.42, 0.47, 0.60)]
LIGHT, DARK, GLOW, METAL = range(4)
CELL = 16
image = bpy.data.images.new("palette", CELL * len(PALETTE), CELL)
image.pixels = [v for _ in range(CELL) for color in PALETTE for _ in range(CELL) for v in (*color, 1.0)]
image.filepath_raw = os.path.join(out_dir, "palette.png")
image.file_format = "PNG"
image.save()

verts, faces, face_colors, vert_bones = [], [], [], []


def tapered_box(bone, start, end, size_start, size_end, color):
    """start から end へ伸びる八角柱。size は (幅, 奥行き) の半分。"""
    start, end = Vector(start), Vector(end)
    axis = (end - start).normalized()
    side = Vector((1, 0, 0)) if abs(axis.x) < 0.9 else Vector((0, 1, 0))
    depth = axis.cross(side).normalized()
    side = depth.cross(axis).normalized()
    base = len(verts)
    bevel = 0.55
    ring = [(1, bevel), (bevel, 1), (-bevel, 1), (-1, bevel), (-1, -bevel), (-bevel, -1), (bevel, -1), (1, -bevel)]
    for center, size in ((start, size_start), (end, size_end)):
        for u, v in ring:
            verts.append(center + side * (u * size[0]) + depth * (v * size[1]))
            vert_bones.append(bone)
    n = len(ring)
    for i in range(n):
        j = (i + 1) % n
        faces.append((base + i, base + j, base + n + j, base + n + i))
        face_colors.append(color)
    faces.append(tuple(base + i for i in reversed(range(n))))
    faces.append(tuple(base + n + i for i in range(n)))
    face_colors.extend([color, color])


tapered_box("hips", (0, 0, 0.88), (0, 0, 1.07), (0.13, 0.09), (0.15, 0.10), DARK)
tapered_box("spine", (0, 0, 1.06), (0, 0, 1.26), (0.11, 0.08), (0.14, 0.09), DARK)
tapered_box("chest", (0, 0, 1.23), (0, 0, 1.50), (0.15, 0.10), (0.21, 0.12), LIGHT)
tapered_box("chest", (0, -0.10, 1.38), (0, -0.135, 1.38), (0.05, 0.05), (0.035, 0.035), GLOW)
tapered_box("chest", (0, 0, 1.49), (0, 0, 1.58), (0.05, 0.05), (0.045, 0.045), DARK)
tapered_box("head", (0, 0, 1.56), (0, 0, 1.80), (0.085, 0.10), (0.09, 0.11), LIGHT)
tapered_box("head", (0, -0.09, 1.69), (0, -0.125, 1.69), (0.075, 0.025), (0.065, 0.018), GLOW)
for side, s in (("R", -1), ("L", 1)):
    tapered_box(f"upperarm.{side}", (0.22 * s, 0, 1.52), (0.25 * s, 0, 1.38), (0.07, 0.08), (0.075, 0.075), LIGHT)
    tapered_box(f"upperarm.{side}", (0.24 * s, 0, 1.40), (0.27 * s, 0, 1.17), (0.045, 0.045), (0.04, 0.04), DARK)
    tapered_box(f"forearm.{side}", (0.27 * s, 0, 1.19), (0.29 * s, 0, 0.91), (0.055, 0.055), (0.045, 0.045), LIGHT)
    tapered_box(f"hand.{side}", (0.29 * s, 0, 0.92), (0.30 * s, 0, 0.81), (0.03, 0.045), (0.03, 0.04), DARK)
    tapered_box(f"thigh.{side}", (0.11 * s, 0, 0.95), (0.12 * s, 0, 0.51), (0.08, 0.085), (0.06, 0.06), METAL)
    tapered_box(f"shin.{side}", (0.12 * s, 0, 0.53), (0.12 * s, 0, 0.09), (0.065, 0.07), (0.05, 0.05), LIGHT)
    tapered_box(f"foot.{side}", (0.12 * s, 0.07, 0.05), (0.12 * s, -0.18, 0.035), (0.05, 0.05), (0.05, 0.032), DARK)
# 剣。右手から正面へ伸びる
tapered_box("hand.R", (-0.295, 0.14, 0.86), (-0.295, -0.10, 0.86), (0.018, 0.018), (0.018, 0.018), DARK)
tapered_box("hand.R", (-0.295, -0.10, 0.86), (-0.295, -0.13, 0.86), (0.025, 0.09), (0.025, 0.09), METAL)
tapered_box("hand.R", (-0.295, -0.13, 0.86), (-0.295, -1.05, 0.86), (0.012, 0.045), (0.010, 0.035), GLOW)
tapered_box("hand.R", (-0.295, -1.05, 0.86), (-0.295, -1.18, 0.86), (0.010, 0.035), (0.002, 0.004), GLOW)

mesh = bpy.data.meshes.new(MODEL_NAME)
mesh.from_pydata(verts, [], faces)
uv = mesh.uv_layers.new(name="UVMap")
for polygon, color in zip(mesh.polygons, face_colors):
    for loop in polygon.loop_indices:
        uv.data[loop].uv = ((color + 0.5) / len(PALETTE), 0.5)
body = bpy.data.objects.new(MODEL_NAME, mesh)
scene.collection.objects.link(body)
bpy.context.view_layer.objects.active = body
body.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.normals_make_consistent(inside=False)
bpy.ops.object.mode_set(mode="OBJECT")
for bone in BONES:
    group = body.vertex_groups.new(name=bone)
    group.add([i for i, b in enumerate(vert_bones) if b == bone], 1.0, "REPLACE")
body.parent = arm
body.modifiers.new("Armature", "ARMATURE").object = arm

material = bpy.data.materials.new("palette")
material.use_nodes = True
nodes = material.node_tree.nodes
texture = nodes.new("ShaderNodeTexImage")
texture.image = image
texture.interpolation = "Closest"
material.node_tree.links.new(texture.outputs["Color"], nodes["Principled BSDF"].inputs["Base Color"])
mesh.materials.append(material)

# --- 姿勢。値は骨の根元を中心にした回転（度）。軸はキャラ全体の軸なので、骨の向きを気にしなくていい ---
#   X: 上向きの骨は + で前へ倒れる。ぶら下がる腕と脚は - で前へ上がる
#   Y: + で左へ傾く。右腕は + で外へ開く、左腕は - で外へ開く
#   Z: + で左を向く
GUARD = {
    "hips": (4, 0, -18), "spine": (4, 0, -4), "chest": (4, 0, -4), "head": (-6, 0, 24),
    "upperarm.R": (-30, 14, 0), "forearm.R": (-62, 0, 14), "hand.R": (42, 0, 12),
    "upperarm.L": (-18, -18, 0), "forearm.L": (-58, 0, -18),
    "thigh.R": (14, 6, 0), "shin.R": (20, 0, 0), "foot.R": (-30, 0, 0),
    "thigh.L": (-26, -6, 0), "shin.L": (26, 0, 0), "foot.L": (-4, 0, 0),
    "loc": (0, 0, -0.05),
}


def pose(**changes):
    result = dict(GUARD)
    for key, value in changes.items():
        result[key.replace("_", ".")] = value
    return result


def run_pose(phase):
    """走り。左右の脚は半周ずらす。"""
    a = phase * math.tau
    legs = {}
    for side, offset in (("R", 0.0), ("L", math.pi)):
        swing = math.sin(a + offset)
        lift = max(0.0, math.cos(a + offset))
        legs[f"thigh.{side}"] = (-14 - 42 * swing, 0, 0)
        legs[f"shin.{side}"] = (18 + 78 * lift, 0, 0)
        legs[f"foot.{side}"] = (8 - 14 * swing, 0, 0)
    s = math.sin(a)
    return pose(**{
        "hips": (12, 0, 7 * s), "spine": (6, 0, -6 * s), "chest": (6, 0, -10 * s), "head": (-16, 0, 9 * s),
        "upperarm_R": (34 * s + 14, 16, 0), "forearm_R": (-58, 0, 0), "hand_R": (70, 0, 0),
        "upperarm_L": (-38 * s + 4, -10, 0), "forearm_L": (-78, 0, 0),
        "loc": (0, 0, -0.06 + 0.04 * abs(math.cos(a))),
    }, **legs)


SLASH_R_READY = pose(hips=(4, 0, -34), spine=(2, 0, -14), chest=(0, -4, -22), head=(-2, 0, 58),
    upperarm_R=(-70, 48, -40), forearm_R=(-70, 0, -20), hand_R=(10, 0, -30), upperarm_L=(-48, -10, -20), forearm_L=(-50, 0, -20))
SLASH_R_END = pose(hips=(10, 0, 26), spine=(8, 0, 14), chest=(8, 4, 24), head=(-14, 0, -52),
    upperarm_R=(-76, 0, 52), forearm_R=(-14, 0, 24), hand_R=(66, 0, 24), upperarm_L=(28, -34, 0), forearm_L=(-42, 0, 0),
    thigh_L=(-48, -4, 0), shin_L=(46, 0, 0), thigh_R=(30, 4, 0), shin_R=(16, 0, 0), loc=(0, -0.10, -0.12))
SLASH_L_END = pose(hips=(8, 0, -36), spine=(6, 0, -16), chest=(4, -4, -26), head=(-10, 0, 66),
    upperarm_R=(-82, 40, -34), forearm_R=(-8, 0, -10), hand_R=(70, 0, -30), upperarm_L=(-30, -44, 0), forearm_L=(-30, 0, 0),
    thigh_R=(-46, 4, 0), shin_R=(44, 0, 0), thigh_L=(28, -4, 0), shin_L=(16, 0, 0), loc=(0, -0.10, -0.12))
OVERHEAD = pose(hips=(-8, 0, -10), spine=(-10, 0, -4), chest=(-14, 0, -6), head=(14, 0, 16),
    upperarm_R=(-172, 4, 10), forearm_R=(-46, 0, 10), hand_R=(4, 0, 0), upperarm_L=(-168, -4, -16), forearm_L=(-56, 0, -14),
    thigh_L=(-34, -4, 0), shin_L=(50, 0, 0), thigh_R=(12, 4, 0), shin_R=(8, 0, 0), loc=(0, 0.04, 0.02))
SLAM = pose(hips=(30, 0, 0), spine=(18, 0, 0), chest=(18, 0, 4), head=(-44, 0, 0),
    upperarm_R=(-74, 2, 18), forearm_R=(-12, 0, 10), hand_R=(66, 0, 4), upperarm_L=(-76, -4, -28), forearm_L=(-22, 0, -20),
    thigh_L=(-92, -6, 0), shin_L=(72, 0, 0), foot_L=(-10, 0, 0), thigh_R=(8, 8, 0), shin_R=(52, 0, 0), foot_R=(-40, 0, 0), loc=(0, -0.16, -0.30))
DASH = pose(hips=(40, 0, 0), spine=(12, 0, 0), chest=(8, 0, 0), head=(-46, 0, 0),
    upperarm_R=(52, 18, 0), forearm_R=(-20, 0, 0), hand_R=(80, 0, 0), upperarm_L=(48, -22, 0), forearm_L=(-24, 0, 0),
    thigh_L=(-96, -4, 0), shin_L=(74, 0, 0), thigh_R=(18, 4, 0), shin_R=(30, 0, 0), loc=(0, -0.10, -0.30))
BLOCK = pose(hips=(6, 0, -20), spine=(4, 0, -4), chest=(2, 0, -4), head=(-6, 0, 26),
    upperarm_R=(-74, 10, 14), forearm_R=(-58, 0, 34), hand_R=(18, 0, 78), upperarm_L=(-76, -8, -10), forearm_L=(-62, 0, -26),
    thigh_L=(-46, -8, 0), shin_L=(50, 0, 0), thigh_R=(18, 10, 0), shin_R=(34, 0, 0), foot_R=(-36, 0, 0), loc=(0, 0.02, -0.14))
DEFLECT = pose(hips=(4, 0, 14), spine=(2, 0, 10), chest=(-4, 0, 18), head=(-2, 0, -36),
    upperarm_R=(-104, 20, 20), forearm_R=(-22, 0, 10), hand_R=(20, 0, 30), upperarm_L=(20, -34, 0), forearm_L=(-40, 0, 0), loc=(0, -0.04, -0.08))
HURT = pose(hips=(-14, 6, 10), spine=(-16, 4, 6), chest=(-16, 4, 8), head=(24, 6, -8),
    upperarm_R=(20, 44, 0), forearm_R=(-46, 0, 0), upperarm_L=(14, -50, 0), forearm_L=(-52, 0, 0),
    thigh_R=(24, 4, 0), shin_R=(18, 0, 0), thigh_L=(-10, -4, 0), shin_L=(34, 0, 0), loc=(0, 0.10, -0.06))
BREATH = pose(spine=(6, 0, -4), chest=(7, 0, -4), upperarm_R=(-27, 15, 0), upperarm_L=(-15, -19, 0), loc=(0, 0, -0.065))

# 名前: [(秒, 姿勢)]。攻撃は 0〜0.2 が構え、0.2〜0.4 が判定、0.4〜1.0 が後隙。ゲーム側がこの区切りに速さを合わせる
CLIPS = {
    "idle": [(0.0, GUARD), (1.0, BREATH), (2.0, GUARD)],
    "run": [(i * 0.075, run_pose(i / 8)) for i in range(9)],
    "attack1": [(0.0, GUARD), (0.13, SLASH_R_READY), (0.2, SLASH_R_READY), (0.33, SLASH_R_END), (0.55, SLASH_R_END), (1.0, GUARD)],
    "attack2": [(0.0, SLASH_R_END), (0.2, SLASH_R_END), (0.33, SLASH_L_END), (0.55, SLASH_L_END), (1.0, GUARD)],
    "attack3": [(0.0, GUARD), (0.13, OVERHEAD), (0.2, OVERHEAD), (0.3, SLAM), (0.65, SLAM), (1.0, GUARD)],
    # 0〜0.7 が移動、0.7〜1.0 が後隙
    "dodge": [(0.0, GUARD), (0.1, DASH), (0.6, DASH), (1.0, GUARD)],
    # 0〜0.5 が構え、0.5〜1.0 が後隙
    "parry": [(0.0, GUARD), (0.07, BLOCK), (0.5, BLOCK), (0.63, DEFLECT), (1.0, GUARD)],
    "hit": [(0.0, GUARD), (0.07, HURT), (0.17, HURT), (0.4, GUARD)],
}

rest = {name: arm_data.bones[name].matrix_local.to_3x3() for name in BONES}
arm.animation_data_create()
for bone in arm.pose.bones:
    bone.rotation_mode = "QUATERNION"


def apply_pose(values):
    for bone in arm.pose.bones:
        degrees = values.get(bone.name, (0, 0, 0))
        delta = Euler([math.radians(d) for d in degrees], "XYZ").to_matrix()
        basis = rest[bone.name].inverted() @ delta @ rest[bone.name]
        quaternion = basis.to_quaternion()
        if quaternion.dot(bone.rotation_quaternion) < 0:
            quaternion.negate()
        bone.rotation_quaternion = quaternion
        if bone.name == "hips":
            bone.location = rest["hips"].inverted() @ Vector(values.get("loc", (0, 0, 0)))


for clip_name, keys in CLIPS.items():
    action = bpy.data.actions.new(clip_name)
    action.use_fake_user = True
    arm.animation_data.action = action
    for seconds, values in keys:
        apply_pose(values)
        for bone in arm.pose.bones:
            bone.keyframe_insert("rotation_quaternion", frame=seconds * FPS)
            if bone.name == "hips":
                bone.keyframe_insert("location", frame=seconds * FPS)

# --- 確認画像。クリップごとに数枚を並べる ---
if preview_dir:
    os.makedirs(preview_dir, exist_ok=True)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.location = (-3.0, -4.2, 1.9)
    camera.rotation_euler = (Vector((0, -0.1, 0.95)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "TEXTURE"
    scene.display.shading.light = "STUDIO"
    scene.render.resolution_x = scene.render.resolution_y = 260
    for clip_name, keys in CLIPS.items():
        arm.animation_data.action = bpy.data.actions[clip_name]
        for index in range(6):
            scene.frame_set(0, subframe=0)
            frame = keys[-1][0] * FPS * index / 6
            scene.frame_set(int(frame), subframe=frame - int(frame))
            scene.render.filepath = os.path.join(preview_dir, f"{clip_name}_{index}.png")
            bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera)

arm.animation_data.action = bpy.data.actions["idle"]
scene.frame_set(0)

# エンジンの読み込みは、根の直下から Armature を探す。根が1つだけだと Armature 自身が根になって見つからないので、空を並べておく
marker = bpy.data.objects.new("Root_Marker", None)
scene.collection.objects.link(marker)

bpy.ops.export_scene.gltf(
    filepath=os.path.join(out_dir, MODEL_NAME + ".gltf"),
    export_format="GLTF_SEPARATE",
    export_keep_originals=False,
    export_animation_mode="ACTIONS",
    export_force_sampling=True,
    export_yup=True,
)
