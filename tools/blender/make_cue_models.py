"""攻撃の合図に使う平らなモデル（円・輪・帯・十字の光）を書き出す。Blender は要らない。
python tools/blender/make_cue_models.py
"""
import math
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "application", "Resources", "models", "cue")
SEGMENTS = 48
# 輪の内側の半径（外側が 1）
RING_INNER = 0.94
# 十字の光。くびれの太さと、縦の長さ
STAR_WAIST = 0.075


def circle(radius):
    return [(math.cos(math.tau * i / SEGMENTS) * radius, 0.0, math.sin(math.tau * i / SEGMENTS) * radius) for i in range(SEGMENTS)]


def fan(points):
    """原点を中心にした扇。"""
    vertices = [(0.0, 0.0, 0.0)] + points
    count = len(points)
    return vertices, [(1, i + 2, (i + 1) % count + 2) for i in range(count)]


def ring():
    vertices = circle(1.0) + circle(RING_INNER)
    faces = []
    for i in range(SEGMENTS):
        j = (i + 1) % SEGMENTS
        faces += [(i + 1, j + 1, j + SEGMENTS + 1), (i + 1, j + SEGMENTS + 1, i + SEGMENTS + 1)]
    return vertices, faces


def star():
    w = STAR_WAIST
    return fan([(1, 0, 0), (w, w, 0), (0, 1, 0), (-w, w, 0), (-1, 0, 0), (-w, -w, 0), (0, -1, 0), (w, -w, 0)])


def write(name, shape, normal):
    vertices, faces = shape
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    # 裏からも見えるように、向きを逆にした面も入れる
    faces = faces + [tuple(reversed(f)) for f in faces]
    with open(os.path.join(folder, name + ".obj"), "w", newline="\n") as f:
        f.write("# tools/blender/make_cue_models.py\nmtllib %s.mtl\no %s\n" % (name, name))
        f.writelines("v %.5f %.5f %.5f\n" % v for v in vertices)
        f.write("vt 0.5 0.5\nvn %d %d %d\nusemtl cue\n" % normal)
        f.writelines("f %s\n" % " ".join("%d/1/1" % i for i in face) for face in faces)
    with open(os.path.join(folder, name + ".mtl"), "w", newline="\n") as f:
        f.write("newmtl cue\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../../../textures/white1x1.png\n")


write("cue_disc", fan(circle(1.0)), (0, 1, 0))
write("cue_ring", ring(), (0, 1, 0))
write("cue_lane", ([(-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1)], [(1, 2, 3), (1, 3, 4)]), (0, 1, 0))
write("cue_star", star(), (0, 0, -1))
