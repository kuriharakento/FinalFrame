"""床と地面のモデルを、クリア演出で近い所から順に直せるように切り分ける。

使い方: python tools/make_awaken_floor.py
床は中心からの輪（5本）、地面は向き（12区画）で分ける。面は重心の位置で振り分けるので、見た目は変わらない。
出力は application/Resources/models/awaken/<遺跡か森>_<名前>_<番号>/
"""
import math
import os

MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "application", "Resources", "models")
# 床の輪の境（m。モデルの大きさ基準）
RING_EDGES = (6.0, 12.0, 18.0, 25.0)
GROUND_SECTORS = 12


def split(stage, name, count, part_of):
    with open(os.path.join(MODELS, stage, name, name + ".obj"), encoding="utf-8") as file:
        lines = file.read().splitlines()
    data = {"v": [], "vt": [], "vn": []}
    faces = [[] for _ in range(count)]
    material = "stage"
    for line in lines:
        head, _, rest = line.partition(" ")
        if head in data:
            data[head].append(rest)
        elif head == "usemtl":
            material = rest
        elif head == "f":
            corners = [tuple(int(v) if v else 0 for v in c.split("/")) for c in rest.split()]
            points = [tuple(map(float, data["v"][c[0] - 1].split()[:3])) for c in corners]
            x = sum(p[0] for p in points) / len(points)
            z = sum(p[2] for p in points) / len(points)
            faces[part_of(x, z)].append(corners)
    for index, part in enumerate(faces):
        output = "%s_%s_%d" % (stage, name, index)
        folder = os.path.join(MODELS, "awaken", output)
        os.makedirs(folder, exist_ok=True)
        maps = [{}, {}, {}]
        keys = ("v", "vt", "vn")
        body = []
        for corners in part:
            text = []
            for corner in corners:
                out = []
                for slot, number in enumerate(corner):
                    if number:
                        out.append(str(maps[slot].setdefault(number, len(maps[slot]) + 1)))
                    else:
                        out.append("")
                text.append("/".join(out))
            body.append("f " + " ".join(text))
        with open(os.path.join(folder, output + ".obj"), "w", encoding="utf-8", newline="\n") as file:
            file.write("# tools/make_awaken_floor.py\nmtllib %s.mtl\no %s\n" % (output, output))
            for slot, key in enumerate(keys):
                for number in maps[slot]:
                    file.write("%s %s\n" % (key, data[key][number - 1]))
            file.write("usemtl %s\n" % material)
            file.write("\n".join(body) + "\n")
        with open(os.path.join(folder, output + ".mtl"), "w", encoding="utf-8", newline="\n") as file:
            file.write("newmtl %s\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../../%s/palette.png\n" % (material, stage))
        print(output, len(part))


def ring_of(x, z):
    radius = math.hypot(x, z)
    return sum(1 for edge in RING_EDGES if radius >= edge)


def sector_of(x, z):
    return int((math.atan2(z, x) + math.pi) / (2.0 * math.pi) * GROUND_SECTORS) % GROUND_SECTORS


for stage in ("stage", "forest"):
    for name in ("floor_a", "floor_b"):
        split(stage, name, len(RING_EDGES) + 1, ring_of)
    split(stage, "ground", GROUND_SECTORS, sector_of)
