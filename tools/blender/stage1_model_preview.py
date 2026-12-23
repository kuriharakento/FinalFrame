"""stage1_models.py が書き出した OBJ を読み直して、確認画像を描く。

  blender --background --factory-startup --python tools/blender/stage1_model_preview.py -- <出力フォルダ>

書き出したファイルそのものを読むので、面の裏表・法線・大きさの確認も兼ねる（裏向きの面はマゼンタになる）。
"""
import math
import os
import sys

import bpy
from mathutils import Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MODELS = os.path.join(ROOT, "application", "Resources", "models", "stage")
OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])

# 名前: (ゲームの既定の色, ライト無しで描くか)
TINTS = {
    "pillar": ((0.50, 0.48, 0.45), False), "pillar_broken": ((0.50, 0.48, 0.45), False), "arch": ((0.50, 0.48, 0.45), False),
    "rock_a": ((0.40, 0.40, 0.40), False), "rock_b": ((0.40, 0.40, 0.40), False), "rock_c": ((0.40, 0.40, 0.40), False),
    "tree": ((0.36, 0.30, 0.26), False), "crystal": ((1.7, 0.95, 0.35), True), "torch": ((0.45, 0.42, 0.40), False),
    "flame": ((2.6, 1.15, 0.30), True), "floor_a": ((0.32, 0.31, 0.30), False), "floor_b": ((0.32, 0.31, 0.30), False),
    "ground": ((0.26, 0.27, 0.22), False), "island": ((0.26, 0.28, 0.30), False),
}


def material(name, tint, unlit):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    n, l = mat.node_tree.nodes, mat.node_tree.links
    n.clear()
    tex = n.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(MODELS, "palette.png"), check_existing=True)
    mul = n.new("ShaderNodeVectorMath")
    mul.operation = "MULTIPLY"
    mul.inputs[1].default_value = tint
    l.new(tex.outputs["Color"], mul.inputs[0])
    shader = n.new("ShaderNodeEmission" if unlit else "ShaderNodeBsdfDiffuse")
    l.new(mul.outputs[0], shader.inputs["Color"])
    back = n.new("ShaderNodeEmission")
    back.inputs["Color"].default_value = (1, 0, 1, 1)
    geo = n.new("ShaderNodeNewGeometry")
    mix = n.new("ShaderNodeMixShader")
    out = n.new("ShaderNodeOutputMaterial")
    l.new(geo.outputs["Backfacing"], mix.inputs[0])
    l.new(shader.outputs[0], mix.inputs[1])
    l.new(back.outputs[0], mix.inputs[2])
    l.new(mix.outputs[0], out.inputs["Surface"])
    return mat


def load(name):
    bpy.ops.wm.obj_import(filepath=os.path.join(MODELS, name, name + ".obj"))
    obj = bpy.context.selected_objects[0]
    tint, unlit = TINTS[name]
    obj.data.materials.clear()
    obj.data.materials.append(material(name, tint, unlit))
    return obj


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(OUT, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.view_settings.view_transform = "Standard"
    scene.world = bpy.data.worlds.new("w")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.24, 0.29, 0.40, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4.0
    sun.data.color = (1.0, 0.86, 0.66)
    sun.rotation_euler = (math.radians(48), 0, math.radians(-50))
    scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 50
    cam.data.clip_end = 1000
    scene.collection.objects.link(cam)
    scene.camera = cam

    person = None
    objects = {name: load(name) for name in TINTS}
    bpy.ops.mesh.primitive_cube_add(size=1)
    person = bpy.context.object
    person.scale = (0.5, 0.5, 1.8)  # 大きさの目安（プレイヤーの高さ）

    # 地面。岩や根がどれだけ埋まるかを見る
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    plane = bpy.context.object
    plane.data.materials.append(bpy.data.materials.new("plane"))
    plane.data.materials[0].diffuse_color = (0.2, 0.2, 0.2, 1)

    def shot(filename, names, target, distance, yaw, pitch, size=(900, 700), scale_ref=None, ground=True):
        for k, o in objects.items():
            o.hide_render = k not in names
        for k, x in names.items():
            objects[k].location = x
        plane.hide_render = not ground
        person.hide_render = scale_ref is None
        if scale_ref:
            person.location = (scale_ref[0], scale_ref[1], 0.9)
        a, p = math.radians(yaw), math.radians(pitch)
        t = Vector(target)
        cam.location = t + Vector((math.cos(a) * math.cos(p), math.sin(a) * math.cos(p), math.sin(p))) * distance
        cam.rotation_euler = (t - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = size
        scene.render.filepath = os.path.join(OUT, filename)
        bpy.ops.render.render(write_still=True)

    shot("01_pillars.png", {"pillar": (-2.6, 0, 0), "pillar_broken": (2.4, 0, 0)}, (0, 0, 4), 17, -90, 12, scale_ref=(0, -1.5))
    shot("02_arch.png", {"arch": (0, 0, 0)}, (0, 0, 6.3), 29, -68, 8, scale_ref=(0, 0))
    shot("03_rocks.png", {"rock_a": (-3.2, 0, 0), "rock_b": (0, 0, 0), "rock_c": (3.4, 0, 0)}, (0, 0, 0.8), 13, -90, 22, size=(1000, 560), scale_ref=(1.6, 1))
    shot("04_tree.png", {"tree": (0, 0, 0)}, (0.3, 0, 3.0), 13, -90, 8, scale_ref=(1.8, 0))
    shot("05_crystal_torch.png", {"crystal": (-1.6, 0, 0), "torch": (1.2, 0, 0), "flame": (1.2, 0, 1.8)}, (0, 0, 1.3), 6.5, -90, 12, scale_ref=(-0.1, 0.8))
    shot("06_floor_close.png", {"floor_a": (0, 0, 0)}, (18, 4.6, 0), 11, -120, 35, scale_ref=(18, 4), ground=False)
    shot("07_floor_sector.png", {"floor_a": (0, 0, 0)}, (17, 5, 0), 42, -90, 55, ground=False)
    shot("08_ground.png", {"ground": (0, 0, 0)}, (0, 0, 0), 175, -90, 30, ground=False)
    shot("09_island.png", {"island": (0, 0, 0)}, (0, 0, -0.45), 4.6, -90, 6, ground=False)


main()
