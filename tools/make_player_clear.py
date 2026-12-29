"""クリア演出の専用の動き "clear"（自作）を、手元の player_mixamo.gltf に足す。Python だけで動く。

使い方: python tools/make_player_clear.py [モデルのフォルダ]

- 秒はクリア演出の秒そのまま（application/scene/play/arena/ClearShow.h と合わせる）
- 座標は自機から見た向き（m）。x は左が+、y は上、z は前。yaw は左へ回るのが+、pitch は前へ倒れるのが+（度）
- モデルは git の外なので、足した結果も手元だけに残る。何度流しても同じ結果になる
- 必殺の動きを足す道具（tools/anim）を使う時は、そちらを先に流して、これを後に流す
"""
import json
import math
import os
import struct
import sys

FPS = 60
PREFIX = "mixamorig:"
CLIP = "clear"
# 右手の握りから刃の根元と先端まで（m）。make_player_mixamo.py の剣と合わせる
BLADE_BASE = 0.14
BLADE_TIP = 1.15
# 左手は、右手の握りから柄の下へこれだけずらす（m）
LEFT_GRIP_OFFSET = 0.17
# 足首の高さ（m）
ANKLE = 0.087

here = os.path.dirname(os.path.abspath(__file__))
model_dir = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(
    here, "..", "application", "Resources", "models", "player_mixamo")
gltf_path = os.path.join(model_dir, "player_mixamo.gltf")
if not os.path.isfile(gltf_path):
    sys.exit("player_mixamo.gltf が無い。先に make_player_mixamo.py で作る: " + gltf_path)
with open(gltf_path, encoding="utf-8") as file:
    gltf = json.load(file)
bin_path = os.path.join(model_dir, gltf["buffers"][0]["uri"])
with open(bin_path, "rb") as file:
    blob = bytearray(file.read())

# 前に足した分は、いったん外す
marks = gltf["asset"].get("extras", {}).get("clearBase")
if marks and any(a["name"] == CLIP for a in gltf["animations"]):
    blob = blob[:marks["bytes"]]
    del gltf["accessors"][marks["accessors"]:]
    del gltf["bufferViews"][marks["views"]:]
    gltf["animations"] = [a for a in gltf["animations"] if a["name"] != CLIP]
marks = {"bytes": len(blob), "accessors": len(gltf["accessors"]), "views": len(gltf["bufferViews"])}
gltf["asset"].setdefault("extras", {})["clearBase"] = marks

# ---- 回転（x, y, z, w） ----
def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def length(a):
    return math.sqrt(dot(a, a))


def unit(a):
    size = length(a)
    return mul(a, 1.0 / size) if size > 1e-8 else (0.0, 0.0, 1.0)


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def inv(q):
    return (-q[0], -q[1], -q[2], q[3])


def rot(q, v):
    t = mul(cross(q[:3], v), 2.0)
    return add(add(v, mul(t, q[3])), cross(q[:3], t))


def axis_angle(axis, degrees):
    half = math.radians(degrees) * 0.5
    s = math.sin(half)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(half))


def euler(yaw, pitch):
    return qmul(axis_angle((0, 1, 0), yaw), axis_angle((1, 0, 0), pitch))


def align(a, b):
    """a の向きを b の向きへ、ひねらずに回す。"""
    a, b = unit(a), unit(b)
    c = cross(a, b)
    w = 1.0 + dot(a, b)
    if w < 1e-6:
        side = unit(cross(a, (0, 1, 0) if abs(a[1]) < 0.9 else (1, 0, 0)))
        return (side[0], side[1], side[2], 0.0)
    n = math.sqrt(dot(c, c) + w * w)
    return (c[0] / n, c[1] / n, c[2] / n, w / n)


def frame_of(direction, pole):
    """向きと、曲がる側の向きから回転を作る。"""
    d = unit(direction)
    p = unit(sub(pole, mul(d, dot(pole, d))))
    s = cross(d, p)
    m = ((d[0], p[0], s[0]), (d[1], p[1], s[1]), (d[2], p[2], s[2]))
    trace = m[0][0] + m[1][1] + m[2][2]
    if trace > 0:
        k = math.sqrt(trace + 1.0) * 2
        return ((m[2][1] - m[1][2]) / k, (m[0][2] - m[2][0]) / k, (m[1][0] - m[0][1]) / k, k / 4)
    i = max(range(3), key=lambda j: m[j][j])
    j, h = (i + 1) % 3, (i + 2) % 3
    k = math.sqrt(1.0 + m[i][i] - m[j][j] - m[h][h]) * 2
    q = [0.0, 0.0, 0.0, (m[h][j] - m[j][h]) / k]
    q[i] = k / 4
    q[j] = (m[j][i] + m[i][j]) / k
    q[h] = (m[h][i] + m[i][h]) / k
    return tuple(q)


# ---- 骨組み ----
nodes = gltf["nodes"]
parent = {child: i for i, node in enumerate(nodes) for child in node.get("children", [])}
index = {node["name"].replace(PREFIX, ""): i for i, node in enumerate(nodes)}
bones = [i for i, node in enumerate(nodes) if node["name"].startswith(PREFIX)]
rest_t = {i: tuple(nodes[i].get("translation", (0, 0, 0))) for i in range(len(nodes))}
rest_r = {i: tuple(nodes[i].get("rotation", (0, 0, 0, 1))) for i in range(len(nodes))}


def world(i, rotations, translations):
    """節の位置と回転（モデル基準）。"""
    if i not in parent:
        return translations.get(i, rest_t[i]), rotations.get(i, rest_r[i])
    position, rotation = world(parent[i], rotations, translations)
    return (add(position, rot(rotation, translations.get(i, rest_t[i]))),
            qmul(rotation, rotations.get(i, rest_r[i])))


def set_world(name, value, rotations, translations):
    i = index[name]
    _, above = world(parent[i], rotations, translations)
    rotations[i] = qmul(inv(above), value)


rest_world = {i: world(i, {}, {}) for i in bones}


# ---- 手元のモデルから読むもの ----
def read(accessor):
    a = gltf["accessors"][accessor]
    view = gltf["bufferViews"][a["bufferView"]]
    size = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", size * 4)
    return [struct.unpack_from("<%df" % size, blob, start + n * stride) for n in range(a["count"])]


def first_key(clip):
    animation = next(a for a in gltf["animations"] if a["name"] == clip)
    return {(c["target"]["node"], c["target"]["path"]): read(animation["samplers"][c["sampler"]]["output"])[0]
            for c in animation["channels"]}


idle = first_key("idle")
attack = first_key("attack1")
fingers = {i: idle[(i, "rotation")] for i in bones
           if any(part in nodes[i]["name"] for part in ("Thumb", "Index", "Middle", "Ring", "Pinky")) and (i, "rotation") in idle}

# 剣の向きと握りの位置を、右手の骨の座標で求める。trail.json は attack1 の剣の根元と先端（X が反転）
with open(os.path.join(model_dir, "trail.json"), encoding="utf-8") as file:
    sample = json.load(file)["clips"]["attack1"][0]
base = (-sample[0], sample[1], sample[2])
tip = (-sample[3], sample[4], sample[5])
hand_at, hand_rot = world(index["RightHand"], {i: q for (i, path), q in attack.items() if path == "rotation"},
                          {i: t for (i, path), t in attack.items() if path == "translation"})
blade_local = unit(rot(inv(hand_rot), sub(tip, base)))
grip_local = rot(inv(hand_rot), sub(sub(base, mul(unit(sub(tip, base)), BLADE_BASE)), hand_at))


# ---- 姿勢を解く ----
def limb(upper, lower, end, target, pole, rest_pole, rotations, translations):
    """2本の骨を、end が target に届くように曲げる。pole は肘や膝が向く側。"""
    start, _ = world(index[upper], rotations, translations)
    a = length(sub(rest_world[index[lower]][0], rest_world[index[upper]][0]))
    b = length(sub(rest_world[index[end]][0], rest_world[index[lower]][0]))
    to = sub(target, start)
    reach = min(max(length(to), abs(a - b) + 1e-3), a + b - 1e-3)
    direction = unit(to)
    along = (a * a - b * b + reach * reach) / (2 * reach)
    side = unit(sub(pole, mul(direction, dot(pole, direction))))
    middle = add(add(start, mul(direction, along)), mul(side, math.sqrt(max(a * a - along * along, 0.0))))
    finish = add(start, mul(direction, reach))
    for name, child, origin, goal in ((upper, lower, start, middle), (lower, end, middle, finish)):
        rest_direction = sub(rest_world[index[child]][0], rest_world[index[name]][0])
        turn = qmul(frame_of(sub(goal, origin), pole), inv(frame_of(rest_direction, rest_pole)))
        set_world(name, qmul(turn, rest_world[index[name]][1]), rotations, translations)


def solve(p):
    rotations = dict(fingers)
    hips = index["Hips"]
    translations = {hips: tuple(p["hips"])}
    body = euler(p["yaw"], p["pitch"])
    set_world("Hips", qmul(body, rest_world[hips][1]), rotations, translations)
    spine_pitch, spine_yaw = p["spine"]
    for step, name in enumerate(("Spine", "Spine1", "Spine2"), 1):
        turn = euler(p["yaw"] + spine_yaw * step / 3.0, p["pitch"] + spine_pitch * step / 3.0)
        set_world(name, qmul(turn, rest_world[index[name]][1]), rotations, translations)
    # 頭は体の向きに、見る向きを足す
    head_pitch, head_yaw = p["head"]
    chest_yaw = p["yaw"] + spine_yaw
    chest_pitch = p["pitch"] + spine_pitch
    for name, part in (("Neck", 0.5), ("Head", 1.0)):
        turn = euler(chest_yaw + head_yaw * part, chest_pitch * (1.0 - part * 0.6) + head_pitch * part)
        set_world(name, qmul(turn, rest_world[index[name]][1]), rotations, translations)

    for side, key in (("Left", "footL"), ("Right", "footR")):
        x, lift, z, yaw = p[key]
        turn = euler(yaw, 0.0)
        limb(side + "UpLeg", side + "Leg", side + "Foot", (x, ANKLE + lift, z),
             rot(turn, (0, 0, 1)), (0, 0, 1), rotations, translations)
        # 浮かせた足は、かかとを上げて爪先で支える
        set_world(side + "Foot", qmul(euler(yaw, lift * 500.0), rest_world[index[side + "Foot"]][1]), rotations, translations)

    chest = euler(chest_yaw, chest_pitch * 0.5)
    blade = unit(p["blade"])
    elbow_r = rot(chest, p["elbowR"])
    hand = index["RightHand"]
    wrist = sub(p["hand"], mul(blade, 0.08))
    value = rest_r[hand]
    for _ in range(3):
        limb("RightArm", "RightForeArm", "RightHand", wrist, elbow_r, (0, 0, -1), rotations, translations)
        _, above = world(parent[hand], rotations, translations)
        follow = qmul(above, rest_r[hand])
        value = qmul(align(rot(follow, blade_local), blade), follow)
        wrist = sub(p["hand"], rot(value, grip_local))
    limb("RightArm", "RightForeArm", "RightHand", wrist, elbow_r, (0, 0, -1), rotations, translations)
    set_world("RightHand", value, rotations, translations)

    grip = add(world(hand, rotations, translations)[0], rot(value, grip_local))
    two_hands = sub(grip, mul(blade, LEFT_GRIP_OFFSET))
    free = p["left"] if p["left"] else two_hands
    target = add(mul(two_hands, 1.0 - p["freeness"]), mul(free, p["freeness"]))
    limb("LeftArm", "LeftForeArm", "LeftHand", sub(target, mul(unit(sub(target, world(index["LeftArm"], rotations, translations)[0])), 0.07)),
         rot(chest, p["elbowL"]), (0, 0, -1), rotations, translations)
    rotations[index["LeftHand"]] = rest_r[index["LeftHand"]]
    return rotations, translations


def ease(kind, t):
    if kind == "accel":
        return t * t * t
    if kind == "snap":
        return 1.0 - (1.0 - t) ** 3
    if kind == "hold":
        return t
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    if isinstance(a, (tuple, list)):
        return tuple(mix(x, y, t) for x, y in zip(a, b))
    return a + (b - a) * t


def pose_at(keys, time):
    for a, b in zip(keys, keys[1:]):
        if time <= b["time"] or b is keys[-1]:
            t = ease(b["ease"], min(max((time - a["time"]) / (b["time"] - a["time"]), 0.0), 1.0))
            result = {k: mix(a[k], b[k], t) for k in ("hips", "yaw", "pitch", "spine", "head", "footL", "footR", "hand", "blade", "elbowR", "elbowL")}
            free_a, free_b = a["left"] is not None, b["left"] is not None
            result["freeness"] = mix(1.0 if free_a else 0.0, 1.0 if free_b else 0.0, t)
            if free_a or free_b:
                result["left"] = mix(a["left"] or b["left"], b["left"] or a["left"], t)
            else:
                result["left"] = None
            return result
    raise ValueError("キーが足りない")



# ---- 動き ----
def pose(time, ease="smooth", **change):
    result = dict(BASE, time=time, ease=ease)
    result.update(change)
    return result


_L = (0.19, 0.0, 0.17, 10)
_R = (-0.20, 0.0, -0.17, -28)
_BACK = (-0.24, 0.0, -0.44, -32)
BASE = dict(hips=(0.0, 0.93, 0.0), yaw=0, pitch=4, spine=(0, 0), head=(0, 0), footL=_L, footR=_R,
            hand=(-0.18, 1.02, 0.34), blade=(0.25, 0.25, 0.93), left=None, elbowR=(-0.7, -0.6, -0.4), elbowL=(0.7, -0.6, -0.4))

_REST = dict(hand=(-0.40, 0.88, 0.26), blade=(-0.22, -0.55, 0.80), left=(0.34, 0.90, 0.06))
_SHEATH = dict(hand=(0.16, 1.00, 0.20), blade=(0.22, -0.40, -0.89), left=(0.27, 0.99, 0.12))
_UP = dict(hand=(-0.34, 1.82, 0.26), blade=(-0.22, 0.93, 0.28), elbowR=(-0.9, -0.2, -0.3))

KEYS = [
    # 斬り終えた構え
    pose(0.00, hips=(0.0, 0.84, 0.02), pitch=15, spine=(4, 6), head=(-6, 0), hand=(-0.20, 0.96, 0.40), blade=(0.40, 0.08, 0.91)),
    # 息を吸って、吐きながら残心
    pose(0.55, hips=(0.0, 0.96, 0.0), pitch=-2, spine=(-5, 0), head=(-6, 0), hand=(-0.22, 1.08, 0.34), blade=(0.15, 0.35, 0.92)),
    pose(1.35, hips=(0.01, 0.90, 0.0), pitch=10, spine=(5, 0), head=(14, 0), **_REST),
    # お供を見上げる（右上）
    pose(2.05, hips=(-0.03, 0.93, 0.0), yaw=-8, pitch=2, spine=(-2, -10), head=(-14, -46), **_REST),
    pose(2.95, hips=(-0.04, 0.94, 0.0), yaw=-10, pitch=0, spine=(-4, -12), head=(-20, -52), **_REST),
    # 両手で持ち直して沈み、振り上げて合図
    pose(3.38, hips=(-0.02, 0.86, 0.0), yaw=-4, pitch=14, spine=(5, -4), head=(-8, -40), hand=(-0.22, 0.95, 0.30), blade=(0.05, -0.05, 1.0)),
    pose(3.60, hips=(0.02, 0.80, -0.02), yaw=14, pitch=18, spine=(8, 14), head=(-8, -46), hand=(0.02, 0.94, 0.28), blade=(0.75, -0.20, 0.55)),
    pose(3.80, "snap", hips=(-0.02, 0.98, 0.02), yaw=-12, pitch=-6, spine=(-6, -8), head=(-28, -34), left=(0.36, 1.05, 0.16), **_UP),
    # 光を受けて押される。右足を引いて踏ん張る
    pose(3.95, "snap", hips=(-0.02, 0.95, -0.08), yaw=-12, pitch=-11, spine=(-10, -8), head=(-24, -30), left=(0.50, 1.14, 0.06),
         footR=(-0.23, 0.12, -0.32, -30), **_UP),
    pose(4.14, "snap", hips=(-0.03, 0.86, -0.17), yaw=-14, pitch=-9, spine=(-10, -8), head=(-22, -28), left=(0.54, 1.10, -0.04),
         footR=_BACK, hand=(-0.40, 1.70, 0.08), blade=(-0.24, 0.93, -0.06), elbowR=(-0.9, -0.2, -0.3)),
    pose(4.80, hips=(-0.02, 0.91, -0.12), yaw=-10, pitch=-1, spine=(-4, -8), head=(-18, -34), left=(0.44, 1.00, 0.0),
         footR=_BACK, hand=(-0.40, 1.68, 0.18), blade=(-0.22, 0.95, 0.12), elbowR=(-0.9, -0.2, -0.3)),
    # 剣を払って、腰へ納める
    pose(5.30, "accel", hips=(0.0, 0.92, -0.10), yaw=-6, pitch=8, spine=(3, -6), head=(4, -6), footR=_BACK,
         hand=(-0.56, 0.98, 0.20), blade=(-0.66, -0.62, 0.34), left=(0.28, 0.98, 0.08)),
    pose(5.46, hips=(0.0, 0.92, -0.09), yaw=2, pitch=9, spine=(4, 0), head=(6, -6), footR=_BACK,
         hand=(-0.28, 1.08, 0.46), blade=(0.05, -0.20, 0.98), left=(0.30, 0.98, 0.14)),
    pose(5.62, hips=(0.0, 0.92, -0.08), yaw=12, pitch=9, spine=(4, 8), head=(10, -6), footR=_BACK,
         hand=(0.06, 1.08, 0.40), blade=(0.90, -0.10, -0.42), left=(0.26, 0.99, 0.18)),
    pose(5.95, "snap", hips=(0.0, 0.90, -0.04), yaw=18, pitch=13, spine=(7, 8), head=(20, -10), footR=_BACK, **_SHEATH),
    # 世界のほうへ向き直る（向きはゲームが回す）。足を1歩ずつ上げる
    pose(6.20, hips=(0.0, 0.93, 0.0), yaw=8, pitch=6, head=(6, 0), footR=(-0.21, 0.12, -0.28, -28), **_SHEATH),
    pose(6.45, hips=(0.0, 0.94, 0.0), pitch=4, **_SHEATH),
    pose(6.65, hips=(-0.03, 0.95, 0.0), pitch=3, footL=(0.19, 0.10, 0.12, 10), **_SHEATH),
    pose(6.90, hips=(0.0, 0.95, 0.0), pitch=3, footL=(0.19, 0.0, 0.06, 14), **_SHEATH),
    # 見渡す
    pose(7.55, hips=(0.0, 0.97, 0.0), pitch=0, spine=(-3, 0), head=(-10, 0), footL=(0.19, 0.0, 0.06, 14), **_SHEATH),
    pose(8.35, hips=(-0.02, 0.97, 0.0), yaw=-6, pitch=0, spine=(-4, -10), head=(-9, -38), footL=(0.19, 0.0, 0.06, 14), **_SHEATH),
    pose(9.45, hips=(0.02, 0.97, 0.0), yaw=6, pitch=0, spine=(-4, 9), head=(-11, 30), footL=(0.19, 0.0, 0.06, 14), **_SHEATH),
    pose(10.00, hips=(0.0, 0.965, 0.0), pitch=1, spine=(-2, 3), head=(-7, 12), footL=(0.19, 0.0, 0.06, 14), **_SHEATH),
]

def write(values, kind):
    while len(blob) % 4:
        blob.append(0)
    size = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[kind]
    start = len(blob)
    for value in values:
        blob.extend(struct.pack("<%df" % size, *value))
    gltf["bufferViews"].append({"buffer": 0, "byteOffset": start, "byteLength": len(blob) - start})
    accessor = {"bufferView": len(gltf["bufferViews"]) - 1, "componentType": 5126, "count": len(values), "type": kind}
    if kind == "SCALAR":
        accessor["min"] = [min(v[0] for v in values)]
        accessor["max"] = [max(v[0] for v in values)]
    gltf["accessors"].append(accessor)
    return len(gltf["accessors"]) - 1



def segment_distance(p, a, b):
    ab = sub(b, a)
    t = min(max(dot(sub(p, a), ab) / max(dot(ab, ab), 1e-9), 0.0), 1.0)
    return length(sub(p, add(a, mul(ab, t))))


frames = round(KEYS[-1]["time"] * FPS)
poses = []
# 足の滑り・剣のめり込みと体への重なりを数字で見る
worst_tip, worst_body, worst_foot = (9.0, 0), (9.0, 0), (0.0, 0)
for n in range(frames + 1):
    p = pose_at(KEYS, n / FPS)
    rotations, translations = solve(p)
    poses.append((rotations, translations))
    at = lambda name: world(index[name], rotations, translations)
    hand_at_, hand_rot_ = at("RightHand")
    grip = add(hand_at_, rot(hand_rot_, grip_local))
    direction = rot(hand_rot_, blade_local)
    for step in range(11):
        point = add(grip, mul(direction, BLADE_BASE + (BLADE_TIP - BLADE_BASE) * step / 10.0))
        worst_tip = min(worst_tip, (point[1], n / FPS))
        body_distance = min(segment_distance(point, at(x)[0], at(y)[0]) for x, y in (("Hips", "Spine2"), ("Spine2", "Head"),
                            ("LeftUpLeg", "LeftLeg"), ("LeftLeg", "LeftFoot"), ("RightUpLeg", "RightLeg"), ("RightLeg", "RightFoot")))
        worst_body = min(worst_body, (body_distance, n / FPS))
    for side, key in (("Left", "footL"), ("Right", "footR")):
        x, lift, z, _ = p[key]
        worst_foot = max(worst_foot, (length(sub(at(side + "Foot")[0], (x, ANKLE + lift, z))), n / FPS))
print("刃のいちばん低い所 %.3fm (%.2fs) / 体の芯にいちばん近い所 %.3fm (%.2fs) / 足首の目標とのずれ %.3fm (%.2fs)" % (worst_tip + worst_body + worst_foot))

times = write([(n / FPS,) for n in range(frames + 1)], "SCALAR")
ends = write([(0.0,), (frames / FPS,)], "SCALAR")
samplers, channels = [], []


def channel(node, path, output, source):
    samplers.append({"input": source, "interpolation": "LINEAR", "output": output})
    channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})


for bone in bones:
    keys_r, previous = [], None
    for rotations, _ in poses:
        q = rotations.get(bone, rest_r[bone])
        if previous and sum(a * b for a, b in zip(q, previous)) < 0:
            q = tuple(-v for v in q)
        keys_r.append(q)
        previous = q
    channel(bone, "rotation", write(keys_r, "VEC4"), times)
    if bone == index["Hips"]:
        channel(bone, "translation", write([t[bone] for _, t in poses], "VEC3"), times)
    else:
        channel(bone, "translation", write([rest_t[bone]] * 2, "VEC3"), ends)
    channel(bone, "scale", write([(1.0, 1.0, 1.0)] * 2, "VEC3"), ends)
gltf["animations"].append({"name": CLIP, "channels": channels, "samplers": samplers})

gltf["buffers"][0]["byteLength"] = len(blob)
with open(bin_path, "wb") as file:
    file.write(blob)
with open(gltf_path, "w", encoding="utf-8") as file:
    json.dump(gltf, file)
print("足した: %s %.2fs" % (CLIP, KEYS[-1]["time"]))
