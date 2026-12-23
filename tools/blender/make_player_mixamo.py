"""Mixamo の X Bot と大剣の動きから、ゲーム用のプレイヤーモデル（glTF）を作る。

使い方:
  blender --background --factory-startup --python make_player_mixamo.py -- <素材フォルダ> <出力フォルダ> [確認画像のフォルダ]

素材フォルダには great_sword_pack/（Great Sword Pack を展開したもの）と Stand To Roll.fbx を置く。
素材と出力は再配布できないので、git には入れない。

クリップの区切りは player_model.json の値に合わせる。
  攻撃: 0〜0.2 構え、0.2〜0.4 判定、0.4〜1.0 後隙 / 回避: 0〜0.7 移動 / パリィ: 0〜0.5 構え
"""
import os
import sys

import bpy
from mathutils import Vector

FPS = 60
MODEL_NAME = "player_mixamo"
PREFIX = "mixamorig:"

# 剣が速く動いている範囲を「判定」にする。ピークの何割以上かで切る
SWING_THRESHOLD = 0.4
# 振り始めより前を構えとして使う最大の秒数と、振り終わりより後を後隙として使う最大の秒数
MAX_WINDUP_SEC = 0.6
MAX_FOLLOW_SEC = 0.8
# 剣の長さ（m）
SWORD_LENGTH = 1.15

ATTACKS = {"attack1": "great sword slash", "attack2": "great sword slash (3)", "attack3": "great sword slash (2)"}

args = sys.argv[sys.argv.index("--") + 1:]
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
    **ATTACKS, "idle": "great sword idle", "run": "great sword run (2)", "parry": "great sword blocking",
    "hit": "great sword impact (2)", "death": "two handed sword death"}.items()}
sources["dodge"] = load_action(os.path.join(source_dir, "Stand To Roll.fbx"))

# --- 剣の向き。待機の構えで、左手から右手へ向かう向きを右手の骨の座標で覚える ---
assign(sources["idle"])
set_time(sources["idle"][0].frame_range[0] / scene.render.fps)
right, left = bone_world("RightHand"), bone_world("LeftHand")
grip_direction = (right.to_translation() - left.to_translation()).normalized()
blade_local = right.to_3x3().normalized().inverted() @ grip_direction
idle_hips = arm.pose.bones[PREFIX + "Hips"].matrix.to_translation().copy()


def swing_window(loaded):
    """剣先が一番速いところを中心に、振っている範囲（秒）を返す。"""
    assign(loaded)
    first = loaded[0].frame_range[0]
    tips = []
    for i in range(int(loaded[0].frame_range[1] - first) + 1):
        scene.frame_set(int(first) + i)
        hand = bone_world("RightHand")
        tips.append(hand.to_translation() + (hand.to_3x3().normalized() @ blade_local) * SWORD_LENGTH
                    - bone_world("Hips").to_translation())
    speed = [(tips[i + 1] - tips[i]).length for i in range(len(tips) - 1)]
    peak = max(range(len(speed)), key=speed.__getitem__)
    start = end = peak
    while start > 0 and speed[start - 1] > speed[peak] * SWING_THRESHOLD:
        start -= 1
    while end < len(speed) - 1 and speed[end + 1] > speed[peak] * SWING_THRESHOLD:
        end += 1
    return start / scene.render.fps, (end + 1) / scene.render.fps


def piecewise(points, t):
    for (t0, s0), (t1, s1) in zip(points, points[1:]):
        if t <= t1:
            return s0 + (s1 - s0) * ((t - t0) / (t1 - t0))
    return points[-1][1]


# クリップ名: (元の動き, [(出力の秒, 元の秒)])
timelines = {}
for name in ATTACKS:
    start, end = swing_window(sources[name])
    total = duration_of(sources[name])
    timelines[name] = [(0.0, max(0.0, start - MAX_WINDUP_SEC)), (0.2, start), (0.4, end),
                       (1.0, min(total, end + MAX_FOLLOW_SEC))]
    print(f"{name}: swing {start:.2f}-{end:.2f} / {total:.2f}s")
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
PALETTE = [(0.80, 0.84, 0.92), (0.16, 0.18, 0.25), (0.25, 0.95, 1.00), (0.42, 0.47, 0.60)]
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
    color = DARK if "Joint" in o.name else LIGHT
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
