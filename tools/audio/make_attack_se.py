"""敵の叩きつけ・爪・突進、必殺技「還界一閃」、負けた時の効果音を作る。

使い方: python tools/audio/make_attack_se.py
材料はこのリポジトリにある CC0 の wav と、ここで合成する音だけ。標準ライブラリで動く。
何度流しても同じ音になる（乱数は種を固定）。
"""
import array
import math
import os
import random
import wave

SE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "application", "Resources", "audio", "se")
RATE = 44100
TAU = math.pi * 2


# --- 材料 ---
def load(name, speed=1.0):
    """リポジトリの wav を読む。speed が 1 より小さいと低く長くなる。"""
    with wave.open(os.path.join(SE, name + ".wav"), "rb") as source:
        data = array.array("h", source.readframes(source.getnframes()))
        channels = source.getnchannels()
        step = source.getframerate() / RATE * speed
    mono = [sum(data[i:i + channels]) / channels / 32768 for i in range(0, len(data), channels)]
    out, pos = [], 0.0
    while pos < len(mono) - 1:
        i = int(pos)
        out.append(mono[i] + (mono[i + 1] - mono[i]) * (pos - i))
        pos += step
    return out


def noise(sec, seed):
    rng = random.Random(seed)
    return [rng.uniform(-1, 1) for _ in range(int(sec * RATE))]


def sweep(sec, start, end, shape="sine"):
    """周波数が start から end へ動く音。"""
    out, phase = [], 0.0
    count = int(sec * RATE)
    for i in range(count):
        phase = (phase + start * (end / start) ** (i / count) / RATE) % 1.0
        if shape == "saw":
            out.append(phase * 2 - 1)
        elif shape == "square":
            out.append(1.0 if phase < 0.5 else -1.0)
        else:
            out.append(math.sin(TAU * phase))
    return out


# --- 加工 ---
def biquad(data, kind, freq, q=0.707):
    """低域・高域・帯域のフィルタ。freq は数値か、0〜1 の位置を受ける関数。"""
    out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    b0 = b1 = b2 = a1 = a2 = 0.0
    for i, x in enumerate(data):
        if i % 64 == 0:
            f = freq(i / len(data)) if callable(freq) else freq
            w = TAU * min(f, RATE * 0.45) / RATE
            alpha, c = math.sin(w) / (2 * q), math.cos(w)
            if kind == "low":
                b = ((1 - c) / 2, 1 - c, (1 - c) / 2)
            elif kind == "high":
                b = ((1 + c) / 2, -(1 + c), (1 + c) / 2)
            else:
                b = (alpha, 0.0, -alpha)
            a0 = 1 + alpha
            b0, b1, b2 = (v / a0 for v in b)
            a1, a2 = -2 * c / a0, (1 - alpha) / a0
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x1, x2, y1, y2 = x, x1, y, y1
        out.append(y)
    return out


def env(data, attack, decay, hold=0.0):
    """立ち上がり attack 秒、hold 秒そのまま、そのあと decay 秒で約 1/e。"""
    return [v * min(1.0, (i / RATE + 1e-4) / attack) * math.exp(-max(0.0, i / RATE - attack - hold) / decay)
            for i, v in enumerate(data)]


def norm(data):
    peak = max(map(abs, data)) or 1.0
    return [v / peak for v in data]


def mix(sec, *parts):
    """parts は (音, 強さ, 始まりの秒)。強さは山をそろえてから掛ける。"""
    out = [0.0] * int(sec * RATE)
    for data, gain, start in parts:
        offset = int(start * RATE)
        for i, v in enumerate(norm(data)[:len(out) - offset]):
            out[offset + i] += v * gain
    return out


def save(name, data, drive, peak):
    """drive で軽く歪ませて厚くしてから、山を peak にそろえる（音割れしないように）。"""
    data = biquad(data, "high", 28)
    data = norm([math.tanh(v * drive) for v in norm(data)])
    fade = int(0.02 * RATE)
    for i in range(fade):
        data[-1 - i] *= i / fade
    with wave.open(os.path.join(SE, name + ".wav"), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(array.array("h", (int(v * peak * 32767) for v in data)).tobytes())
    print(name)


# --- 敵 ---
def enemy_slam():
    """低い衝撃＋石が割れる＋短い余韻。"""
    rng = random.Random(11)
    parts = [
        (env(sweep(0.6, 105, 34), 0.002, 0.13), 1.0, 0.0),
        (env(load("hit_low_02", 0.78), 0.001, 0.2), 0.8, 0.0),
        # 割れ始めの鋭い一発
        (env(biquad(noise(0.09, 12), "band", 1700, 0.8), 0.001, 0.018), 0.85, 0.006),
        (env(load("hit_medium_03", 0.55), 0.001, 0.1), 0.55, 0.012),
        # 余韻: こもった地響き
        (env(biquad(noise(0.7, 13), "low", 320), 0.03, 0.17), 0.4, 0.05),
    ]
    # 石のかけら。だんだん間があいて、小さくなる
    at = 0.03
    for i in range(14):
        grain = env(biquad(noise(0.04, 100 + i), "band", rng.uniform(700, 3200), 3.5), 0.0008, rng.uniform(0.004, 0.011))
        parts.append((grain, 0.6 * (1 - i / 18), at))
        at += rng.uniform(0.008, 0.018) * (1 + i / 9)
    save("enemy_slam_01", mix(0.8, *parts), 1.6, 0.92)


def enemy_slash(index, speed):
    """3本の爪がざらっと裂く。自機の剣（高い風切り）よりずっと低くする。"""
    parts = []
    for claw in range(3):
        seed = index * 10 + claw
        body = biquad(noise(0.26, seed), "band", lambda t: (2300 - 1700 * t) * speed, 1.6)
        # 音量を細かく刻んで、ざらつきを出す
        rate = (68 + claw * 17) * speed
        body = [v * (1.0 if (i * rate / RATE) % 1.0 < 0.55 else 0.15) for i, v in enumerate(body)]
        parts.append((env(body, 0.012, 0.07), 0.8 - claw * 0.12, claw * 0.022))
    parts.append((env(biquad(load("swing_heavy_01", 0.3 * speed), "low", 2600), 0.02, 0.08), 0.45, 0.0))
    parts.append((env(biquad(sweep(0.25, 190 * speed, 80 * speed, "saw"), "low", 900), 0.008, 0.07), 0.45, 0.0))
    save(f"enemy_slash_{index:02d}", mix(0.38, *parts), 2.2, 0.8)


def enemy_dash():
    """重い体が地面を蹴って走り出す。回避（軽くて短い）と違い、低くて長い。"""
    growl = biquad(sweep(0.55, 46, 98, "saw"), "low", lambda t: 180 + 520 * t)
    growl = [v * (0.6 + 0.4 * math.sin(TAU * 27 * i / RATE)) for i, v in enumerate(growl)]
    wind = biquad(noise(0.55, 31), "band", lambda t: 180 + 700 * t, 0.9)
    save("enemy_dash_01", mix(
        0.6,
        (env(sweep(0.3, 130, 42), 0.002, 0.08), 1.0, 0.0),
        (env(load("hit_low_01", 0.9), 0.001, 0.09), 0.6, 0.0),
        (env(biquad(noise(0.08, 32), "low", 1100), 0.001, 0.02), 0.5, 0.0),
        (env(growl, 0.09, 0.11, 0.16), 0.75, 0.02),
        (env(wind, 0.2, 0.1, 0.08), 0.55, 0.03),
        # 2歩目の踏み込み
        (env(sweep(0.2, 110, 45), 0.002, 0.05), 0.55, 0.17),
    ), 1.5, 0.85)


# --- 必殺技。音程のある電子音にする（雷のようなばちばちや、煮えるような低音は入れない） ---
def stutter(data, rate, floor):
    return [v * (1.0 if (i * rate / RATE) % 1.0 < 0.6 else floor) for i, v in enumerate(data)]


def ult_ready():
    """構え: 音階を駆け上がる電子音と、吸い込む音。0.35秒で斬りにつながる。"""
    parts = []
    for i, semitone in enumerate((0, 7, 12, 19, 24, 31, 36, 43)):
        note = biquad(sweep(0.07, 220 * 2 ** (semitone / 12), 220 * 2 ** (semitone / 12), "square"), "low", 5200)
        parts.append((env(note, 0.002, 0.03), 0.3 + i * 0.06, i * 0.038))
    swell = list(reversed(env(load("parry_tail_01"), 0.001, 0.14)[:int(0.34 * RATE)]))
    parts.append((swell, 0.5, 0.0))
    parts.append((env(sweep(0.36, 55, 220), 0.3, 0.05), 0.55, 0.0))
    save("ult_ready_01", mix(0.4, *parts), 1.3, 0.8)


def ult_slash():
    """連続の斬り1本: 短く鋭い光の刃。"""
    ring = [a * b for a, b in zip(sweep(0.16, 3400, 700), sweep(0.16, 1900, 1100))]
    save("ult_slash_01", mix(
        0.16,
        (env(sweep(0.16, 4200, 520, "saw"), 0.001, 0.028), 0.6, 0.0),
        (env(ring, 0.001, 0.045), 0.7, 0.0),
        (env(biquad(noise(0.08, 41), "high", 4500), 0.001, 0.016), 0.55, 0.0),
        (env(sweep(0.14, 240, 70), 0.001, 0.035), 0.75, 0.0),
    ), 1.8, 0.82)


def chord(sec, root, seed):
    """少しずつずらしたのこぎり波の和音。"""
    rng = random.Random(seed)
    voices = [sweep(sec, f * d, f * d, "saw") for f in (root, root * 1.5, root * 2, root * 3, root * 4)
              for d in (1 - rng.uniform(0.002, 0.006), 1 + rng.uniform(0.002, 0.006))]
    return [sum(v) for v in zip(*voices)]


def ult_strike():
    """還界一閃の一撃: 頭の鋭い音、落ちる低音、世界を裂く下降音、電子の和音。"""
    pad = biquad(chord(1.2, 110, 51), "low", lambda t: 6500 * (1 - t) + 600)
    save("ult_strike_01", mix(
        1.3,
        (env(biquad(noise(0.06, 52), "high", 2500), 0.0005, 0.012), 0.8, 0.0),
        (env(load("hit_strong_01"), 0.001, 0.2), 0.7, 0.0),
        (env(sweep(1.0, 170, 36), 0.002, 0.3, 0.05), 1.0, 0.0),
        (env(sweep(0.5, 5200, 160, "saw"), 0.001, 0.11), 0.55, 0.0),
        (env(stutter(pad, 22, 0.45), 0.004, 0.33, 0.08), 0.65, 0.01),
        (env(load("parry_01", 0.67), 0.001, 0.35), 0.4, 0.0),
    ), 2.4, 0.95)


def ult_burst():
    """戻った後の爆発: 低い衝撃と、四角いデータの粒が散る音。"""
    rng = random.Random(61)
    parts = [
        (env(sweep(1.1, 90, 30), 0.002, 0.34, 0.05), 1.0, 0.0),
        (env(load("boss_defeat_01", 1.25), 0.001, 0.3), 0.7, 0.0),
        (env(biquad(noise(0.5, 62), "band", lambda t: 3200 - 2700 * t, 0.7), 0.004, 0.11), 0.65, 0.0),
        (env(chord(0.9, 55, 63), 0.01, 0.2), 0.35, 0.0),
    ]
    scale = (0, 3, 5, 7, 10)
    for i in range(30):
        freq = 440 * 2 ** ((scale[rng.randrange(5)] + 12 * (3 - i // 11)) / 12)
        grain = env(biquad(sweep(0.06, freq, freq * 0.97, "square"), "low", 6000), 0.001, rng.uniform(0.01, 0.025))
        parts.append((grain, 0.26 * (1 - i / 36), 0.02 + i * 0.024 + rng.uniform(0, 0.012)))
    save("ult_burst_01", mix(1.25, *parts), 1.9, 0.92)


# --- 負け ---
# 体力が尽きてから膝をつく光までの秒（ArenaScene の kDefeatKneelSec と合わせる）
KNEEL_SEC = 0.85


def player_down():
    """信号が切れて力が抜ける: 重い当たり → 途切れながら下がる音 → 膝をつく低い音。

    結果の画面（1.8秒）より前に鳴り終える。
    """
    rng = random.Random(71)
    voice = [a * 0.6 + b * 0.4 for a, b in zip(sweep(0.82, 620, 62, "square"), sweep(0.82, 927, 90, "saw"))]
    voice = biquad(voice, "low", lambda t: 4200 * (1 - t) + 350)
    # 後ろへ行くほど長く途切れて、音程も段になって落ちる
    cut, at = [0.0] * len(voice), 0
    while at < len(voice):
        t = at / len(voice)
        on = int(rng.uniform(0.028, 0.06) * (1 - 0.6 * t) * RATE)
        hold = 1 + int(t * 9)
        for i in range(at, min(at + on, len(voice))):
            cut[i] = voice[i - i % hold] * (1 - 0.55 * t)
        at += on + int((0.006 + 0.05 * t) * RATE)
    save("player_down_01", mix(
        1.75,
        (env(sweep(0.5, 140, 38), 0.001, 0.13), 1.0, 0.0),
        (env(load("hit_strong_02", 0.8), 0.001, 0.12), 0.75, 0.0),
        (env(biquad(noise(0.07, 72), "band", 2600, 0.8), 0.0005, 0.016), 0.55, 0.0),
        (env(cut, 0.003, 0.5, 0.2), 0.6, 0.04),
        # 膝をつく
        (env(sweep(0.8, 82, 30), 0.004, 0.22), 0.95, KNEEL_SEC),
        (env(load("hit_low_02", 0.7), 0.001, 0.2), 0.7, KNEEL_SEC),
        (env(biquad(noise(0.5, 73), "low", 260), 0.01, 0.13), 0.35, KNEEL_SEC),
    ), 1.5, 0.92)


if __name__ == "__main__":
    enemy_slam()
    enemy_slash(1, 1.0)
    enemy_slash(2, 0.9)
    enemy_dash()
    ult_ready()
    ult_slash()
    ult_strike()
    ult_burst()
    player_down()
