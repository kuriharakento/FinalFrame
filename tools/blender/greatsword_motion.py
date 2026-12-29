"""大剣の攻撃3つを、手と足の位置を決めて作る。make_player_mixamo.py の --greatsword から呼ぶ。

素材の動きを遅くするのではなく、腰・胸・剣・足の置き場所をキーで並べて、腕と脚は計算で曲げる。
座標は自機から見て (右, 前, 高さ) の m。角度は度で、右へ回るのが正。
クリップの区切りはゲーム側と同じで、0〜0.2 が構えと溜め、0.2〜0.4 が振り（当たるのは 0.29 あたり）、後ろが振り抜きと戻り。
"""
import math

import bpy
from mathutils import Matrix, Quaternion, Vector

PREFIX = "mixamorig:"
UP = Vector((0.0, 0.0, 1.0))
# 左手は右手より、この分だけ柄の尻側を握る（m）
LEFT_GRIP_BACK = 0.2
# 手の向きと手首の位置は互いに決まるので、この回数だけ詰め直す
ARM_ITERATIONS = 3


def local(right, forward, height=0.0):
    """自機から見た位置を、Blender の座標に直す（自機は -Y を向く）。"""
    return Vector((-right, -forward, height))


def turn(degrees):
    return Quaternion(UP, -math.radians(degrees))


def key(t, ease, hips, hip_yaw, chest_yaw, lean, hilt, azimuth, elevation, left, right):
    return dict(t=t, ease=ease, v=[*hips, hip_yaw, chest_yaw, lean, *hilt, azimuth, elevation, *left, *right])


# ease はそのキーへ向かう区間の緩急。 in: だんだん速く / out: 急に出て止まる / io: 両端でゆっくり / lin: 一定
# left / right は足の (右, 前, 浮き, 向き)
STAND_L = (-0.20, 0.20, 0.0, -10.0)
STAND_R = (0.23, -0.20, 0.0, 30.0)


def ready(t, ease="io", spin=0.0):
    return key(t, ease, (0.0, 0.0, 0.93), spin, spin, 6.0, (0.10, 0.36, 1.05), 25.0, 30.0, STAND_L, STAND_R)


CLIPS = {
    # 右から左への大きななぎ払い。体を右へねじって溜め、左足を踏み込んで腰から回す
    "attack1": [
        ready(0.00),
        key(0.08, "out", (0.06, -0.04, 0.88), 25, 55, 8, (0.28, 0.30, 1.10), 65, 8, (-0.18, 0.20, 0.03, -5), (0.25, -0.22, 0, 45)),
        key(0.20, "io", (0.11, -0.10, 0.83), 42, 85, 12, (0.30, 0.22, 1.12), 78, 6, (-0.18, 0.28, 0.10, 0), (0.26, -0.22, 0, 55)),
        key(0.29, "in", (-0.02, 0.10, 0.80), 0, 0, 16, (0.04, 0.55, 1.02), 0, -4, (-0.20, 0.50, 0, -20), (0.26, -0.22, 0, 35)),
        key(0.40, "lin", (-0.10, 0.16, 0.81), -35, -70, 14, (-0.20, 0.42, 1.08), -48, 2, (-0.20, 0.50, 0, -40), (0.26, -0.22, 0, 5)),
        key(0.55, "out", (-0.12, 0.16, 0.83), -48, -95, 12, (-0.28, 0.30, 1.20), -65, 14, (-0.20, 0.50, 0, -45), (0.24, -0.20, 0, -5)),
        key(0.72, "io", (-0.08, 0.12, 0.86), -35, -70, 10, (-0.20, 0.34, 1.14), -45, 18, (-0.20, 0.46, 0, -35), (0.24, -0.20, 0, 5)),
        ready(1.00),
    ],
    # 返し。左へ巻き込んでから、体ごと右へ一回転以上回る。足は腰と一緒に回して、交互に浮かせる
    "attack2": [
        key(0.00, "io", (-0.04, 0.0, 0.90), -25, -50, 8, (-0.18, 0.36, 1.10), -45, 14, (-0.20, 0.20, 0, 0), (0.22, -0.16, 0, 0)),
        key(0.20, "out", (-0.08, -0.04, 0.83), -55, -92, 12, (-0.28, 0.26, 1.12), -70, 6, (-0.22, 0.20, 0, 0), (0.22, -0.18, 0.05, 0)),
        key(0.29, "in", (0.0, 0.05, 0.84), -5, 20, 10, (0.02, 0.52, 1.10), -22, -2, (-0.20, 0.18, 0, 0), (0.20, -0.18, 0.14, 0)),
        key(0.40, "lin", (0.0, 0.08, 0.87), 165, 190, 6, (0.10, 0.54, 1.18), 0, 2, (-0.18, 0.14, 0.14, 0), (0.18, -0.16, 0, 0)),
        key(0.55, "lin", (0.04, 0.05, 0.85), 335, 355, 10, (0.20, 0.48, 1.16), 30, 4, (-0.20, 0.18, 0, 0), (0.22, -0.18, 0.12, 0)),
        key(0.72, "out", (0.09, -0.02, 0.84), 392, 425, 12, (0.30, 0.28, 1.14), 60, 10, (-0.20, 0.22, 0, 0), (0.24, -0.22, 0, 0)),
        ready(1.00, spin=360.0),
    ],
    # 振り下ろし。頭の後ろまで担いで小さく跳び、着地と一緒に地面へ叩きつける
    "attack3": [
        ready(0.00),
        key(0.07, "out", (0.0, -0.04, 0.84), 8, 14, 10, (0.14, 0.34, 1.30), 8, 75, (-0.18, 0.22, 0, -10), (0.22, -0.22, 0, 30)),
        key(0.17, "io", (0.0, -0.02, 1.10), 10, 18, -16, (0.10, 0.10, 1.90), 0, 140, (-0.18, 0.28, 0.22, -10), (0.20, -0.14, 0.26, 20)),
        key(0.22, "out", (0.0, 0.04, 1.14), 8, 14, -20, (0.08, 0.08, 1.92), 0, 158, (-0.18, 0.38, 0.24, -10), (0.22, -0.20, 0.22, 25)),
        key(0.255, "in", (0.0, 0.10, 0.96), 0, 0, 8, (0.04, 0.46, 1.66), 0, 70, (-0.20, 0.46, 0.08, -10), (0.25, -0.28, 0.05, 35)),
        key(0.29, "lin", (0.0, 0.16, 0.62), -5, -6, 36, (0.02, 0.58, 0.74), 0, -22, (-0.24, 0.52, 0, -10), (0.28, -0.32, 0, 40)),
        key(0.40, "out", (0.0, 0.17, 0.59), -5, -6, 42, (0.02, 0.58, 0.68), 0, -21, (-0.24, 0.52, 0, -10), (0.28, -0.32, 0, 40)),
        key(0.62, "io", (0.0, 0.16, 0.62), -4, -5, 38, (0.02, 0.57, 0.72), 0, -19, (-0.24, 0.52, 0, -10), (0.28, -0.32, 0, 40)),
        key(0.82, "io", (0.0, 0.08, 0.83), 0, 0, 18, (0.08, 0.45, 0.95), 14, 8, (-0.22, 0.36, 0.05, -10), (0.25, -0.24, 0, 33)),
        ready(1.00),
    ],
}
# 足を腰の向きごと回すクリップ（回転斬り）
SPINNING = {"attack2"}

EASES = {
    "lin": lambda x: x,
    "in": lambda x: x * x,
    "out": lambda x: 1.0 - (1.0 - x) * (1.0 - x),
    "io": lambda x: x * x * (3.0 - 2.0 * x),
}


def evaluate(keys, t):
    for a, b in zip(keys, keys[1:]):
        if t <= b["t"]:
            x = EASES[b["ease"]](max(0.0, min(1.0, (t - a["t"]) / (b["t"] - a["t"]))))
            return [p + (q - p) * x for p, q in zip(a["v"], b["v"])]
    return keys[-1]["v"]


class Rig:
    """基本の姿勢（待機の1コマ目）を覚えて、指定の形に曲げる。"""

    def __init__(self, arm, base_action, blade_local):
        self.arm = arm
        arm.animation_data.action = base_action
        bpy.context.scene.frame_set(0)
        self.base = {b.name: b.matrix_basis.copy() for b in arm.pose.bones}
        arm.animation_data.action = None
        self.reset()
        self.hips_rotation = self.bone("Hips").matrix.to_quaternion()
        self.foot_rotation = {side: self.bone(side + "Foot").matrix.to_quaternion() for side in ("Left", "Right")}
        self.ankle_height = min(self.bone(side + "Foot").head.z for side in ("Left", "Right"))
        right, left = self.bone("RightHand"), self.bone("LeftHand")
        along = (right.head - left.head).normalized()
        self.blade_local = {"Right": blade_local, "Left": left.matrix.to_quaternion().inverted() @ along}
        self.palm = {}
        for side, hand in (("Right", right), ("Left", left)):
            palm = hand.head.lerp(self.bone(side + "HandMiddle1").head, 0.8)
            self.palm[side] = hand.matrix.to_quaternion().inverted() @ (palm - hand.head)

    def bone(self, name):
        return self.arm.pose.bones[PREFIX + name]

    def reset(self):
        for bone in self.arm.pose.bones:
            bone.rotation_mode = "QUATERNION"
            bone.matrix_basis = self.base[bone.name]
        bpy.context.view_layer.update()

    def orient(self, name, rotation, position=None):
        bone = self.bone(name)
        bone.matrix = Matrix.LocRotScale(position if position is not None else bone.head.copy(), rotation, None)
        bpy.context.view_layer.update()

    def rotate(self, name, delta):
        self.orient(name, delta @ self.bone(name).matrix.to_quaternion())

    def aim(self, name, child, direction):
        current = self.bone(child).head - self.bone(name).head
        self.rotate(name, current.rotation_difference(direction))

    def reach(self, upper, lower, end, target, pole):
        """2本の骨を曲げて、end の根元を target へ持っていく。肘・膝は pole の側へ出す。"""
        start = self.bone(upper).head.copy()
        a = (self.bone(lower).head - start).length
        b = (self.bone(end).head - self.bone(lower).head).length
        to = target - start
        distance = max(abs(a - b) + 0.001, min(a + b - 0.001, to.length))
        axis = to.normalized()
        side = (pole - axis * pole.dot(axis)).normalized()
        cos = (a * a + distance * distance - b * b) / (2.0 * a * distance)
        joint = start + axis * (a * cos) + side * (a * math.sqrt(max(0.0, 1.0 - cos * cos)))
        self.aim(upper, lower, joint - start)
        self.aim(lower, end, start + axis * distance - self.bone(lower).head)

    def pose(self, values, spinning):
        hr, hf, hz, hip_yaw, chest_yaw, lean, gr, gf, gz, azimuth, elevation = values[:11]
        feet = {"Left": values[11:15], "Right": values[15:19]}
        self.reset()

        hips_position = local(hr, hf, hz)
        hip_turn = turn(hip_yaw)
        self.orient("Hips", hip_turn @ self.hips_rotation, hips_position)
        # 残りのねじりと前傾は、背骨の3つに分ける
        side_axis = turn(chest_yaw) @ local(1.0, 0.0)
        for name in ("Spine", "Spine1", "Spine2"):
            self.rotate(name, Quaternion(side_axis, math.radians(lean / 3.0)))
            self.rotate(name, turn((chest_yaw - hip_yaw) / 3.0))
        # 顔はなるべく正面へ残す。回転斬りは体と一緒に回す
        if not spinning:
            self.rotate("Neck", turn(-max(-55.0, min(55.0, chest_yaw * 0.7))))
        self.rotate("Head", Quaternion(side_axis, math.radians(-lean * 0.6)))

        for side, (fr, ff, lift, foot_yaw) in feet.items():
            sign = -1.0 if side == "Left" else 1.0
            position = local(fr, ff, self.ankle_height + lift)
            if spinning:
                position = hip_turn @ position
                foot_yaw += hip_yaw
            pole = turn(foot_yaw) @ local(sign * 0.15, 1.0)
            self.reach(side + "UpLeg", side + "Leg", side + "Foot", position, pole)
            self.orient(side + "Foot", turn(foot_yaw) @ self.foot_rotation[side])

        chest = turn(chest_yaw)
        hilt = Vector((hips_position.x, hips_position.y, 0.0)) + chest @ local(gr, gf) + UP * gz
        flat = math.cos(math.radians(elevation))
        blade = turn(chest_yaw + azimuth) @ local(0.0, flat) + UP * math.sin(math.radians(elevation))
        for side, grip in (("Right", hilt), ("Left", hilt - blade * LEFT_GRIP_BACK)):
            sign = 1.0 if side == "Right" else -1.0
            pole = chest @ local(sign * 1.0, -0.4, -0.7)
            for _ in range(ARM_ITERATIONS):
                hand = self.bone(side + "Hand")
                rotation = hand.matrix.to_quaternion()
                rotation = (rotation @ self.blade_local[side]).rotation_difference(blade) @ rotation
                self.reach(side + "Arm", side + "ForeArm", side + "Hand", grip - rotation @ self.palm[side], pole)
                rotation = hand.matrix.to_quaternion()
                self.orient(side + "Hand", (rotation @ self.blade_local[side]).rotation_difference(blade) @ rotation)


def author(arm, base_action, blade_local, fps):
    """attack1〜3 のアクションを作る。"""
    rig = Rig(arm, base_action, blade_local)
    for name, keys in CLIPS.items():
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        frames = round(keys[-1]["t"] * fps)
        previous = {}
        baked = []
        arm.animation_data.action = None
        for index in range(frames + 1):
            rig.pose(evaluate(keys, index / fps), name in SPINNING)
            pose = {}
            for bone in arm.pose.bones:
                rotation = bone.matrix_basis.to_quaternion()
                if bone.name in previous and rotation.dot(previous[bone.name]) < 0:
                    rotation.negate()
                previous[bone.name] = rotation
                pose[bone.name] = (rotation, bone.matrix_basis.to_translation())
            baked.append(pose)
        arm.animation_data.action = action
        for index, pose in enumerate(baked):
            for bone in arm.pose.bones:
                rotation, location = pose[bone.name]
                bone.rotation_quaternion = rotation
                bone.keyframe_insert("rotation_quaternion", frame=index)
                if bone.name == PREFIX + "Hips":
                    bone.location = location
                    bone.keyframe_insert("location", frame=index)
