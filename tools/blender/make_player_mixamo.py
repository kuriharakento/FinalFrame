"""Mixamo の X Bot と大剣の動きから、ゲーム用のプレイヤーモデル（glTF）を作る。

使い方:
  blender --background --factory-startup --python make_player_mixamo.py -- <素材フォルダ> <出力フォルダ> [確認画像のフォルダ]

素材フォルダには great_sword_pack/（Great Sword Pack を展開したもの）と Stand To Roll.fbx を置く。
素材と出力は再配布できないので、git には入れない。

大剣版（player_mixamo_great）は、最後に --greatsword を足して作る。出力フォルダは models/player_mixamo_great/。
攻撃の3つは greatsword_motion.py で作った物に差し替えて、剣も大きい物にする。ほかの動きは同じ。

クリップの区切りは player_model.json の値に合わせる。
  攻撃: 0〜0.2 構え、0.2〜0.4 判定、0.4〜1.0 後隙 / 回避: 0〜0.7 移動 / パリィ: 0〜0.5 構え
"""
import json
import os
import sys

import bpy
from mathutils import Vector

FPS = 60
GREATSWORD = "--greatsword" in sys.argv
MODEL_NAME = "player_mixamo_great" if GREATSWORD else "player_mixamo"
PREFIX = "mixamorig:"

# 剣の長さ（m）
SWORD_LENGTH = 1.9 if GREATSWORD else 1.15
# 軌跡の内側の端（持ち手から。m）
TRAIL_ROOT = 0.3 if GREATSWORD else 0.14

# 攻撃に使う動きと、元の動きの中の秒（構えの始め・判定の始め・判定の終わり・後隙の終わり）。
# 1振りで終わる区間を選び、剣が体の正面を通るところを判定にする
ATTACKS = {
    "attack1": ("great sword slash", (0.40, 0.62, 0.77, 1.10)),
    "attack2": ("great sword slash (3)", (0.60, 0.83, 1.00, 1.15)),
    "attack3": ("great sword jump attack", (0.70, 1.07, 1.23, 1.33)),
}

# 通常の剣は5段。振る向きが毎回変わるように選ぶ。締め（attack5）は跳び斬り。大剣は3段のまま
if not GREATSWORD:
    ATTACKS = {
        # 右上から左下
        "attack1": ATTACKS["attack1"],
        # 左から右へ水平
        "attack2": ATTACKS["attack2"],
        # 低い構えで右から左
        "attack3": ("great sword slash (5)", (0.20, 0.36, 0.56, 0.85)),
        # 高い所を左から右
        "attack4": ("great sword slash (2)", (1.56, 1.67, 1.83, 2.00)),
        "attack5": ATTACKS["attack3"],
    }

args = [a for a in sys.argv[sys.argv.index("--") + 1:] if not a.startswith("--")]
source_dir = os.path.abspath(args[0])
out_dir = os.path.abspath(args[1])
preview_dir = os.path.abspath(args[2]) if len(args) > 2 else None
pack_dir = os.path.join(source_dir, "great_sword_pack")
os.makedirs(out_dir, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 30

bpy.ops.import_scene.fbx(filepath=os.path.join(pack_dir, "X Bot.fbx"))
arm = next(o for o in scene.objects if o.type == "ARMATURE")
meshes = [o for o in scene.objects if o.type == "MESH"]
for action in list(bpy.data.actions):
    bpy.data.actions.remove(action)
arm.animation_data_clear()


def load_action(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    source = next(o for o in new if o.type == "ARMATURE")
    result = (source.animation_data.action, source.animation_data.action_slot)
    for o in new:
        bpy.data.objects.remove(o)
    return result


def assign(loaded):
    arm.animation_data_create()
    arm.animation_data.action, arm.animation_data.action_slot = loaded


def set_time(seconds):
    frame = seconds * scene.render.fps
    scene.frame_set(int(frame), subframe=frame - int(frame))


def duration_of(loaded):
    first, last = loaded[0].frame_range
    return (last - first) / scene.render.fps


def sample(loaded, seconds):
    """元の動きのある時刻の姿勢を、骨ごとの (回転, 位置) で取る。"""
    assign(loaded)
    set_time(loaded[0].frame_range[0] / scene.render.fps + seconds)
    result = {}
    for bone in arm.pose.bones:
        location, rotation, _ = bone.matrix_basis.decompose()
        result[bone.name] = (rotation, location)
    return result


def bone_world(name):
    return arm.matrix_world @ arm.pose.bones[PREFIX + name].matrix


sources = {name: load_action(os.path.join(pack_dir, file + ".fbx")) for name, file in {
    **{name: file for name, (file, _) in ATTACKS.items()}, "idle": "great sword idle", "run": "great sword run (2)", "parry": "great sword blocking",
    "hit": "great sword impact (2)", "death": "two handed sword death"}.items()}
sources["dodge"] = load_action(os.path.join(source_dir, "Stand To Roll.fbx"))

# --- 剣の向き。待機の構えで、左手から右手へ向かう向きを右手の骨の座標で覚える ---
assign(sources["idle"])
set_time(sources["idle"][0].frame_range[0] / scene.render.fps)
right, left = bone_world("RightHand"), bone_world("LeftHand")
grip_direction = (right.to_translation() - left.to_translation()).normalized()
blade_local = right.to_3x3().normalized().inverted() @ grip_direction
idle_hips = arm.pose.bones[PREFIX + "Hips"].matrix.to_translation().copy()


def piecewise(points, t):
    for (t0, s0), (t1, s1) in zip(points, points[1:]):
        if t <= t1:
            return s0 + (s1 - s0) * ((t - t0) / (t1 - t0))
    return points[-1][1]


# クリップ名: (元の動き, [(出力の秒, 元の秒)])
timelines = {}
for name, (_, times) in ATTACKS.items():
    timelines[name] = list(zip((0.0, 0.2, 0.4, 1.0), times))
for name in ("idle", "run"):
    total = duration_of(sources[name])
    timelines[name] = [(0.0, 0.0), (total, total)]
block = duration_of(sources["parry"])
timelines["parry"] = [(0.0, 0.0), (0.15, block), (0.5, block), (0.6, block), (1.0, 0.0)]
roll = duration_of(sources["dodge"])
timelines["dodge"] = [(0.0, roll * 0.1), (0.7, roll * 0.7), (1.0, roll * 0.95)]
timelines["hit"] = [(0.0, 0.0), (0.4, duration_of(sources["hit"]))]
total = duration_of(sources["death"])
timelines["death"] = [(0.0, 0.0), (total, total)]

# --- 先に全部の姿勢を取ってから、元の動きを消して書き直す（書き出しが全アクションを拾うため） ---
baked = {}
for name, points in timelines.items():
    length = points[-1][0]
    frames = round(length * FPS)
    baked[name] = [sample(sources[name], piecewise(points, length * i / frames)) for i in range(frames + 1)]
arm.animation_data_clear()
for action in list(bpy.data.actions):
    bpy.data.actions.remove(action)

# --- 大きさと向きを確定させる。以後、位置のキーはメートル ---
unit = arm.matrix_world.to_scale().x
hand_rest = arm.matrix_world @ arm.data.bones[PREFIX + "RightHand"].matrix_local
palm = arm.matrix_world @ arm.data.bones[PREFIX + "RightHandMiddle1"].head_local
grip = hand_rest.to_translation().lerp(palm, 0.8)
axis = (hand_rest.to_3x3().normalized() @ blade_local).normalized()
bpy.ops.object.select_all(action="DESELECT")
for o in [arm, *meshes]:
    o.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

# --- 色。エンジンは材質の色を読まないので、色見本の画像で塗り分ける ---
PALETTE = [(0.24, 0.29, 0.40), (0.16, 0.18, 0.25), (0.25, 0.95, 1.00), (0.42, 0.47, 0.60)]
LIGHT, DARK, GLOW, METAL = range(4)
CELL = 16
image = bpy.data.images.new("palette", CELL * len(PALETTE), CELL)
image.pixels = [v for _ in range(CELL) for color in PALETTE for _ in range(CELL) for v in (*color, 1.0)]
image.filepath_raw = os.path.join(out_dir, "palette.png")
image.file_format = "PNG"
image.save()
material = bpy.data.materials.new("palette")
material.use_nodes = True
texture = material.node_tree.nodes.new("ShaderNodeTexImage")
texture.image = image
texture.interpolation = "Closest"
material.node_tree.links.new(texture.outputs["Color"], material.node_tree.nodes["Principled BSDF"].inputs["Base Color"])


def paint(mesh, color_of_face):
    mesh.materials.clear()
    mesh.materials.append(material)
    while mesh.uv_layers:
        mesh.uv_layers.remove(mesh.uv_layers[0])
    uv = mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        polygon.material_index = 0
        for loop in polygon.loop_indices:
            uv.data[loop].uv = ((color_of_face(polygon.index) + 0.5) / len(PALETTE), 0.5)


for o in meshes:
    color = GLOW if "Joint" in o.name else LIGHT
    paint(o.data, lambda _, c=color: c)

# --- 剣。持ち手を中心に、刃を axis の向きへ伸ばす ---
side = axis.cross(Vector((0, 0, 1)) if abs(axis.z) < 0.9 else Vector((1, 0, 0))).normalized()
flat = axis.cross(side).normalized()
verts, faces, colors = [], [], []


def segment(start, end, size_start, size_end, color):
    base = len(verts)
    for along, (width, thickness) in ((start, size_start), (end, size_end)):
        center = grip + axis * along
        for u, v in ((1, 0), (0, 1), (-1, 0), (0, -1)):
            verts.append(center + side * (u * width) + flat * (v * thickness))
    for i in range(4):
        j = (i + 1) % 4
        faces.append((base + i, base + j, base + 4 + j, base + 4 + i))
    faces.append((base + 3, base + 2, base + 1, base))
    faces.append((base + 4, base + 5, base + 6, base + 7))
    colors.extend([color] * 6)


if GREATSWORD:
    # 影だけで刀と分かる形: 長い柄、横に張った鍔、幅の広い刃、先が太くなって斜めに落ちる
    # 柄は床と見分けられる明るさと太さにして、鍔は手のすぐ先に置く（手から浮いて見えないように）
    segment(-0.38, -0.30, (0.065, 0.055), (0.065, 0.055), METAL)
    segment(-0.30, 0.09, (0.042, 0.042), (0.042, 0.042), METAL)
    segment(0.09, 0.19, (0.26, 0.075), (0.2, 0.07), METAL)
    segment(0.19, SWORD_LENGTH - 0.34, (0.12, 0.062), (0.16, 0.055), DARK)
    segment(SWORD_LENGTH - 0.34, SWORD_LENGTH - 0.24, (0.16, 0.055), (0.21, 0.05), DARK)
    segment(SWORD_LENGTH - 0.24, SWORD_LENGTH, (0.21, 0.05), (0.012, 0.006), METAL)
    # 刃の両縁と中心を光らせる
    for offset in (-1.0, 1.0):
        saved = grip
        grip = saved + side * (offset * 0.125)
        segment(0.19, SWORD_LENGTH - 0.34, (0.022, 0.068), (0.026, 0.060), GLOW)
        grip = saved + side * (offset * 0.15)
        segment(SWORD_LENGTH - 0.34, SWORD_LENGTH - 0.2, (0.026, 0.060), (0.026, 0.055), GLOW)
        grip = saved
    segment(0.26, SWORD_LENGTH - 0.45, (0.028, 0.074), (0.024, 0.064), GLOW)
else:
    segment(-0.30, 0.10, (0.025, 0.025), (0.025, 0.025), DARK)
    segment(0.10, 0.14, (0.14, 0.035), (0.14, 0.035), METAL)
    segment(0.14, SWORD_LENGTH - 0.16, (0.065, 0.016), (0.055, 0.014), GLOW)
    segment(SWORD_LENGTH - 0.16, SWORD_LENGTH, (0.055, 0.014), (0.003, 0.002), GLOW)
sword_mesh = bpy.data.meshes.new("sword")
sword_mesh.from_pydata(verts, [], faces)
paint(sword_mesh, colors.__getitem__)
sword = bpy.data.objects.new("sword", sword_mesh)
scene.collection.objects.link(sword)
sword.vertex_groups.new(name=PREFIX + "RightHand").add(list(range(len(verts))), 1.0, "REPLACE")

# 1つのメッシュにまとめる
bpy.ops.object.select_all(action="DESELECT")
for o in [*meshes, sword]:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
bpy.ops.object.join()
body = meshes[0]
body.name = body.data.name = MODEL_NAME
body.data.materials.clear()
body.data.materials.append(material)
for polygon in body.data.polygons:
    polygon.material_index = 0

# --- 書き直し。腰の水平の移動は消して、移動はゲーム側に任せる（倒れる動きはそのまま） ---
hips_name = PREFIX + "Hips"
hips_rest = arm.data.bones[hips_name].matrix_local
idle_hips_world = idle_hips * unit
# idle_hips は骨組みの座標なので、向きの確定ぶんを掛ける
scene.render.fps = FPS
for name, poses in baked.items():
    if GREATSWORD and name in ATTACKS:
        continue
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = action
    anchor = None
    previous = {}
    for index, frame_pose in enumerate(poses):
        for bone in arm.pose.bones:
            rotation, location = frame_pose[bone.name]
            rotation = rotation.copy()
            if bone.name in previous and rotation.dot(previous[bone.name]) < 0:
                rotation.negate()
            previous[bone.name] = rotation
            bone.rotation_mode = "QUATERNION"
            bone.rotation_quaternion = rotation
            bone.keyframe_insert("rotation_quaternion", frame=index)
            if bone.name != hips_name:
                continue
            position = hips_rest @ (location * unit)
            if anchor is None:
                anchor = position.copy()
            if name != "death":
                position.x = hips_rest.translation.x
                position.y = hips_rest.translation.y
            bone.location = hips_rest.inverted() @ position
            bone.keyframe_insert("location", frame=index)

if GREATSWORD:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import greatsword_motion

    # 手の骨の座標で見た刃の向き。待機の姿勢を当てた状態で取り直す
    arm.animation_data.action = bpy.data.actions["idle"]
    scene.frame_set(0)
    rest = arm.data.bones[PREFIX + "RightHand"].matrix_local
    hand_blade = rest.to_3x3().normalized().inverted() @ axis
    hand_flat = rest.to_3x3().normalized().inverted() @ flat
    greatsword_motion.author(arm, bpy.data.actions["idle"], hand_blade, hand_flat, FPS)
    for name in ("dodge", "death"):
        action = bpy.data.actions[name]
        greatsword_motion.lift(arm, action, hand_blade, SWORD_LENGTH, [int(v) for v in action.frame_range])

# --- 剣の軌跡。ゲーム側が同じ軌道に光の線を引く。座標はエンジンの向き（X 反転、Y が上、Z が前） ---
rest_inverse = arm.data.bones[PREFIX + "RightHand"].matrix_local.inverted()
trail = {}
for name in ATTACKS:
    arm.animation_data.action = bpy.data.actions[name]
    samples = []
    for index in range(len(baked[name])):
        scene.frame_set(index)
        follow = arm.pose.bones[PREFIX + "RightHand"].matrix @ rest_inverse
        row = []
        for along in (TRAIL_ROOT, SWORD_LENGTH):
            point = follow @ (grip + axis * along)
            row += [round(-point.x, 4), round(point.z, 4), round(-point.y, 4)]
        samples.append(row)
    trail[name] = samples
with open(os.path.join(out_dir, "trail.json"), "w", encoding="utf-8") as file:
    json.dump({"samplesPerSec": FPS, "clips": trail}, file)

arm.animation_data.action = bpy.data.actions["idle"]
scene.frame_set(0)

if preview_dir:
    os.makedirs(preview_dir, exist_ok=True)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.location = (-3.6, -5.0, 2.2)
    camera.rotation_euler = (Vector((0, -0.1, 0.95)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = 240
    for name, points in timelines.items():
        arm.animation_data.action = bpy.data.actions[name]
        length = points[-1][0]
        for index, ratio in enumerate((0.0, 0.2, 0.3, 0.4, 0.55, 0.85)):
            scene.frame_set(round(length * ratio * FPS))
            scene.render.filepath = os.path.join(preview_dir, f"{name}_{index}.png")
            bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera)
    arm.animation_data.action = bpy.data.actions["idle"]
    scene.frame_set(0)

# エンジンの読み込みは根の直下から Armature を探すので、空を1つ並べておく
marker = bpy.data.objects.new("Root_Marker", None)
scene.collection.objects.link(marker)
arm.name = "Armature"
bpy.ops.export_scene.gltf(filepath=os.path.join(out_dir, MODEL_NAME + ".gltf"), export_format="GLTF_SEPARATE",
                          export_animation_mode="ACTIONS", export_force_sampling=True, export_yup=True)
