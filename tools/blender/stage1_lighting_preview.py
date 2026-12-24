"""ステージ1の照明を、ゲームと同じ計算式で試し描きする（近似。ゲーム画面そのものではない）。

  blender --background --factory-startup --python tools/blender/stage1_lighting_preview.py -- <出力フォルダ> <プリセット名...>

- LightPass.PS.hlsl の式を写している: 色 x (0.1 x 環境光 + 主光 x NdotL x 影 + 点光源) → 霧 → 露出 → ACES
- 配置は StageField.cpp の写し。乱数の順番は合わせていないので、柱や岩の位置は少し違う
- 赤い範囲は AttackCue の色・濃さ・線の間隔に合わせた帯。敵と赤い範囲が浮いて見えるかを見る
- プリセット名に +nosun / +noambient / +noaccent を付けると、その光を消す
"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RES = os.path.join(ROOT, "application", "Resources")
MODELS = os.path.join(RES, "models", "stage")
ARGS = sys.argv[sys.argv.index("--") + 1:]
OUT, PRESETS = os.path.abspath(ARGS[0]), ARGS[1:]
HALF = 22.5
PLAZA = HALF * math.sqrt(2) + 0.5
EXPOSURE = 0.93  # editor_settings.json の tonemap
SIZE = (960, 540)
FAR = 400.0

with open(os.path.join(RES, "json/arena/stage/stage1.json"), encoding="utf8") as f:
    BASE = json.load(f)


def vec(c):
    return (c["x"], c["y"], c["z"])


def build(t):
    """ゲームの座標 (x, y, z) を Blender の (x, z, y) に置いて組む。"""
    rng = random.Random(5)
    items, lights = [], []

    def put(model, x, y, z, scale, yaw, color, emissive=False):
        items.append((model, Vector((x, z, y)), scale, yaw, vec(color), emissive))

    def gate(x, z):
        return (z > 0 and abs(x) < 9) or (x < 0 and abs(z) < 9)

    for i in range(16):
        put("floor_a" if i % 2 == 0 else "floor_b", 0, 0, 0, (1, 1, 1), math.tau * i / 16, t["tileColorA"])
    put("ground", 0, 0, 0, (1, 1, 1), 0, t["groundColor"])
    for i in range(t["pillarCount"]):
        a = math.tau * (i + 0.5) / t["pillarCount"]
        r = PLAZA + t["pillarDistance"]
        x, z = math.cos(a) * r, math.sin(a) * r
        if gate(x, z):
            continue
        broken = rng.random() < t["brokenRatio"]
        h = 1.0 if broken else rng.uniform(t["pillarMinHeight"], t["pillarMaxHeight"]) / 8.5
        put("pillar_broken" if broken else "pillar", x, 0, z, (1, h, 1), rng.uniform(0, 6), t["pillarColor"])
    put("arch", 0, 0, PLAZA + t["archDistance"], (1, 1, 1), 0, t["pillarColor"])
    put("arch", -PLAZA - t["archDistance"], 0, 0, (1, 1, 1), -math.pi / 2, t["pillarColor"])
    for count, kind in ((t["rockCount"], "rock"), (t["treeCount"], "tree")):
        for i in range(count):
            a = math.tau * (i + rng.random()) / count
            r = PLAZA + rng.uniform(t["rockDistanceMin"], t["rockDistanceMax"])
            x, z = math.cos(a) * r, math.sin(a) * r
            if gate(x, z):
                continue
            s = rng.uniform(1.2, 3.0) * 0.9 if kind == "rock" else rng.uniform(0.9, 1.5)
            put("rock_" + "abc"[i % 3] if kind == "rock" else "tree", x, -0.2, z, (s, s, s), rng.uniform(0, 6), t["rockColor" if kind == "rock" else "woodColor"])
    gates = ((0, 1), (-1, 0), (1, 0), (0, -1))
    for i in range(t["torchCount"]):
        dx, dz = gates[i % 4]
        side = (1 if i < 4 else -1) * HALF * 0.5
        x, z = dx * (HALF + 2) + dz * side, dz * (HALF + 2) - dx * side
        put("torch", x, 0, z, (1, 1, 1), rng.uniform(0, 6), t["pillarColor"])
        put("flame", x, 1.8, z, (1, 1, 1), rng.uniform(0, 6), t["flameColor"], True)
        lights.append((Vector((x, z, 2.7)), "torch"))
    for i in range(t["crystalCount"]):
        a = math.tau * ((i * 16) // t["crystalCount"] + 1) / 16
        x, z = math.cos(a), math.sin(a)
        if gate(x * PLAZA, z * PLAZA):
            continue
        put("crystal", x * (PLAZA + 1.8), 0, z * (PLAZA + 1.8), (1, 1, 1), rng.uniform(0, 6), t["crystalColor"], True)
        lights.append((Vector((x * PLAZA, z * PLAZA, 1.6)), "crystal"))
    lights.append((Vector((0, 0, 2.5)), "rune"))
    # 浮島
    for i in range(t["islandCount"]):
        a = math.tau * (i + 0.2) / t["islandCount"]
        s = rng.uniform(5, 10)
        put("island", math.cos(a) * 70, rng.uniform(16, 30), math.sin(a) * 70, (s, s, s), 0, t["islandColor"])
    return items, lights


def shader(name, color, unlit, t, lights, mute, textured):
    """環境光と点光源は Emission で、主光だけ Diffuse + Sun（影つき）で出す。"""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    n, l = nt.nodes, nt.links
    n.clear()
    out = n.new("ShaderNodeOutputMaterial")

    def vm(op, a, b):
        node = n.new("ShaderNodeVectorMath")
        node.operation = op
        for k, x in enumerate((a, b)):
            if isinstance(x, bpy.types.NodeSocket):
                l.new(x, node.inputs[k])
            elif x is not None:
                node.inputs[k].default_value = x if hasattr(x, "__len__") else (x, x, x)
        return node.outputs["Value" if op in ("DOT_PRODUCT", "LENGTH") else 0]

    def m(op, a, b=0.0, clamp=False):
        node = n.new("ShaderNodeMath")
        node.operation = op
        node.use_clamp = clamp
        for k, x in enumerate((a, b)):
            if isinstance(x, bpy.types.NodeSocket):
                l.new(x, node.inputs[k])
            else:
                node.inputs[k].default_value = x
        return node.outputs[0]

    if textured:
        tex = n.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(os.path.join(MODELS, "palette.png"), check_existing=True)
        albedo = vm("MULTIPLY", tex.outputs["Color"], color)
    else:
        albedo = vm("MULTIPLY", (1, 1, 1), color)
    emit = n.new("ShaderNodeEmission")
    if unlit:
        l.new(albedo, emit.inputs["Color"])
        l.new(emit.outputs[0], out.inputs["Surface"])
        return mat
    geo = n.new("ShaderNodeNewGeometry")
    total = vm("MULTIPLY", (0.1, 0.1, 0.1), (0, 0, 0) if "noambient" in mute else vec(t["ambientColor"]))
    if "noaccent" not in mute:
        for pos, kind in lights:
            r = t[kind + "LightRadius"]
            to = vm("SUBTRACT", tuple(pos), geo.outputs["Position"])
            dist = vm("LENGTH", to, None)
            ndl = m("MAXIMUM", m("DIVIDE", vm("DOT_PRODUCT", geo.outputs["Normal"], to), dist), 0.0)
            att = m("POWER", m("SUBTRACT", 1.0, m("DIVIDE", dist, r), True), 1.5)
            k = m("MULTIPLY", m("MULTIPLY", ndl, att), t[kind + "LightIntensity"])
            comb = n.new("ShaderNodeCombineXYZ")
            for i in range(3):
                l.new(k, comb.inputs[i])
            total = vm("ADD", total, vm("MULTIPLY", comb.outputs[0], vec(t[kind + "LightColor"])))
    l.new(vm("MULTIPLY", albedo, total), emit.inputs["Color"])
    diffuse = n.new("ShaderNodeBsdfDiffuse")
    l.new(albedo, diffuse.inputs["Color"])
    add = n.new("ShaderNodeAddShader")
    l.new(emit.outputs[0], add.inputs[0])
    l.new(diffuse.outputs[0], add.inputs[1])
    l.new(add.outputs[0], out.inputs["Surface"])
    return mat


def render(tag, view):
    name, *mute = tag.split("+")
    t = dict(BASE)
    with open(os.path.join(RES, "json/arena/stage/lighting", name + ".json"), encoding="utf8") as f:
        t.update(json.load(f))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    c = scene.cycles
    c.samples, c.max_bounces, c.use_denoising = 12, 0, False
    c.pixel_filter_type = "BOX"
    items, lights = build(t)
    meshes, mats = {}, {}
    for i, (model, pos, scale, yaw, color, unlit) in enumerate(items):
        if model not in meshes:
            bpy.ops.wm.obj_import(filepath=os.path.join(MODELS, model, model + ".obj"))
            o = bpy.context.selected_objects[0]
            # 読み込みの既定の向きから、ゲームの左手系の見え方へ（Z まわりに 180 度）
            o.data.transform(Matrix.Rotation(math.pi, 4, "Z") @ o.matrix_world)
            meshes[model] = o.data
            bpy.data.objects.remove(o)
            meshes[model].materials.clear()
            meshes[model].materials.append(shader(model, color, unlit, t, lights, mute, True))
        o = bpy.data.objects.new(model + str(i), meshes[model])
        o.location, o.scale, o.rotation_euler = pos, (scale[0], scale[2], scale[1]), (0, 0, -yaw)
        scene.collection.objects.link(o)

    # プレイヤー・雑魚・突進（色はゲームの定数。cube.png の平均 0.577 を掛ける）と、赤い攻撃範囲
    def box(x, z, size, color, unlit=False, y=None):
        bpy.ops.mesh.primitive_cube_add(size=2, location=(x, z, size[1] if y is None else y))
        o = bpy.context.object
        o.scale = (size[0], size[2], size[1])
        o.data.materials.append(shader("box", color, unlit, t, lights, mute, False))

    cube = 0.577
    px, pz = 0.0, -3.0
    box(px, pz, (0.5, 0.9, 0.5), (0.9 * cube, 0.9 * cube, 1.0 * cube))
    for x, z in ((-3.2, 1.5), (3.0, 2.2), (-9.0, 6.0), (8.5, 9.0)):
        box(x, z, (0.5, 0.8, 0.5), (0.7 * cube, 0.15 * cube, 0.85 * cube))
    box(0.5, 6.5, (0.7, 0.8, 0.9), (0.8 * cube, 0.1 * cube, 0.15 * cube))
    # 魔法陣の線（1 画素の線なので、細い輪で代用）
    for r in (HALF * 0.08, HALF * 0.28, HALF * 0.5):
        bpy.ops.mesh.primitive_torus_add(major_radius=r, minor_radius=0.012, major_segments=96, minor_segments=4, location=(0, 0, 0.02))
        bpy.context.object.data.materials.append(shader("rune", vec(t["runeColor"]), True, t, lights, mute, False))

    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.angle = 0
    sun.data.energy = 0.0 if "nosun" in mute else t["sunIntensity"] * math.pi
    sun.data.color = vec(t["sunColor"])
    az, el = math.radians(t["sunAzimuthDeg"]), math.radians(t["sunElevationDeg"])
    travel = Vector((-math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), -math.sin(el)))
    sun.rotation_euler = travel.to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(sun)

    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.sensor_fit, cam.data.angle = "VERTICAL", math.radians(50)
    cam.data.clip_end = FAR
    yaw = math.radians({"front": 0, "left": -90}.get(view, 0))
    target = Vector((px, pz, 1.0))
    if view == "top":
        cam.location, target = Vector((0, -52, 48)), Vector((0, -2, 0))
    else:
        cam.location = Vector((px - math.sin(yaw) * 9, pz - math.cos(yaw) * 9, 6))
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.view_layers[0].use_pass_z = True
    scene.view_layers[0].use_pass_position = True
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = SIZE
    scene.render.image_settings.media_type = "MULTI_LAYER_IMAGE"
    scene.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"
    scene.render.image_settings.color_depth = "32"
    label = "%s_%s" % (tag.replace("+", "_"), view)
    exr = os.path.join(bpy.app.tempdir, label + ".exr")
    scene.render.filepath = exr
    bpy.ops.render.render(write_still=True)
    grade(exr, os.path.join(OUT, "lighting_%s.png" % label), t, np.array(cam.location), label)


def grade(exr, png, t, eye, label):
    """赤い範囲 → 霧 → 露出 → ACES → sRGB。ゲームの描画順と同じ。"""
    import OpenImageIO as oiio
    src = oiio.ImageInput.open(exr)
    # パスごとに別の画像（subimage）に分かれているので、つなげる
    names, blocks, index = [], [], 0
    while src.seek_subimage(index, 0):
        spec = src.spec()
        prefix = spec.getattribute("oiio:subimagename") or ""
        names += [prefix + "." + c for c in spec.channelnames]
        blocks.append(np.asarray(src.read_image(index, 0, 0, spec.nchannels, "float")).reshape(SIZE[1], SIZE[0], -1))
        index += 1
    data = np.concatenate(blocks, -1)
    src.close()

    def layer(kind, parts):
        assert any(kind in c for c in names), names
        return np.stack([data[..., next(i for i, c in enumerate(names) if c.endswith(kind + "." + p))] for p in parts], -1)

    rgb, alpha = layer("Combined", "RGB"), layer("Combined", "A")
    pos = layer("Position", "XYZ")
    # 赤い範囲。塗りの線の間隔（0.22m）に対して線は 1 画素なので、見た目の濃さは塗りの半分くらいで見積もる
    floor = np.abs(pos[..., 2]) < 0.02
    d = np.hypot(pos[..., 0] + 3.2, pos[..., 1] + 1.0)
    fill, edge = floor & (d < 2.2), floor & (np.abs(d - 2.2) < 0.035)
    red = np.array(RED)
    rgb = np.where(fill[..., None], rgb * (1 - FILL) + red * FILL, rgb)
    rgb = np.where(edge[..., None], rgb * 0.1 + red * 0.9, rgb)
    fog = np.array(vec(t["fogColor"]))
    dist = np.linalg.norm(pos - eye, axis=-1, keepdims=True)
    height = np.exp(-0.1 * np.maximum(pos[..., 2:3], 0))
    f = np.clip((1 - np.exp(-t["fogDensity"] * dist)) * height, 0, 1) * t["fogMaxOpacity"]
    sky_amount = t["fogSkyAmount"] * t["fogMaxOpacity"]
    sky = np.array((0.15, 0.3, 0.6)) * (1 - sky_amount) + fog * sky_amount
    a = np.clip(alpha, 0, 1)
    rgb = (rgb / np.maximum(a, 1e-4) * (1 - f) + fog * f) * a + sky * (1 - a)
    x = rgb * EXPOSURE
    x = np.clip(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0, 1)
    y = np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - 0.055)
    lum = (y * (0.2126, 0.7152, 0.0722)).sum(-1)
    clear = floor & (d > 2.3) & (np.hypot(pos[..., 0], pos[..., 1]) < HALF)
    print("STAT %-26s 戦う床の明るさ(0-1) 暗い側10%%=%.2f 中央=%.2f 明るい側10%%=%.2f  赤い範囲=%s" % (
        label, *np.percentile(lum[clear], (10, 50, 90)), np.round(y[fill].mean(0), 2) if fill.any() else "-"))
    out = oiio.ImageOutput.create(png)
    out.open(png, oiio.ImageSpec(SIZE[0], SIZE[1], 3, "uint8"))
    out.write_image((y * 255 + 0.5).astype(np.uint8).copy())
    out.close()


RED = (3.5, 0.35, 0.3)  # AttackCue の dangerColor
FILL = 0.22

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for entry in PRESETS:
        tag, _, view = entry.partition(":")
        render(tag, view or "front")
