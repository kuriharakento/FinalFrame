"""sounds.json にあるファイルのうち、まだ無い wav を仮の音で作る。本物を置いたら上書きしてよい。

使い方: python tools/audio/make_placeholder_se.py
自分で合成した音なので、ライセンスの心配はない。
"""
import json
import math
import os
import random
import struct
import wave

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "application", "Resources")
RATE = 44100
TAU = math.pi * 2


def noise(sec, low, high, attack, seed):
    """帯域を絞ったノイズ。中心の周波数を low から high へ動かすと風切りになる。"""
    rng = random.Random(seed)
    out, slow, fast = [], 0.0, 0.0
    count = int(sec * RATE)
    for i in range(count):
        t = i / count
        cutoff = low + (high - low) * t
        k = 1 - math.exp(-TAU * cutoff / RATE)
        fast += (rng.uniform(-1, 1) - fast) * k
        slow += (fast - slow) * k * 0.3
        env = min(1.0, t / attack) * (1 - t) ** 2
        out.append((fast - slow) * env)
    return out


def tone(sec, start, end, decay, partials=((1.0, 1.0),)):
    """周波数が start から end へ下がる音。partials は (倍率, 強さ)。"""
    out, phase = [], 0.0
    count = int(sec * RATE)
    for i in range(count):
        t = i / count
        phase += TAU * (start * (end / start) ** t) / RATE
        out.append(sum(a * math.sin(phase * m) for m, a in partials) * math.exp(-decay * t) * min(1.0, i / 40))
    return out


def mix(*layers):
    out = [0.0] * max(len(layer) for layer, _ in layers)
    for layer, gain in layers:
        peak = max(map(abs, layer)) or 1.0
        for i, value in enumerate(layer):
            out[i] += value / peak * gain
    return out


METAL = ((1.0, 1.0), (2.76, 0.7), (5.4, 0.4), (8.9, 0.25))


def synth(name, seed):
    rise = 1.0 + seed * 0.08
    if "swing_heavy" in name:
        return mix((noise(0.42, 300, 2600, 0.45, seed), 1.0), (tone(0.42, 420, 90, 3), 0.35))
    if "swing" in name:
        return mix((noise(0.22, 900 * rise, 4200, 0.4, seed), 1.0))
    if "deflect" in name:
        # 硬くて響かない音。パリィより低く、すぐ消す
        return mix((tone(0.2, 430, 410, 9, METAL), 1.0), (tone(0.12, 150, 90, 6), 0.7), (noise(0.04, 4000, 1500, 0.02, seed), 0.6))
    if "parry" in name:
        return mix((tone(0.7, 1250, 1230, 5, METAL), 1.0), (noise(0.09, 6000, 3000, 0.02, seed), 0.8))
    if "low" in name or "boom" in name:
        return mix((tone(0.35, 130, 45, 5), 1.0), (noise(0.08, 500, 200, 0.02, seed), 0.4))
    if "tail" in name or "ring" in name:
        return mix((tone(1.0, 660 * rise, 650, 4, METAL), 1.0))
    if "hit_weak" in name:
        return mix((noise(0.11, 5000, 1500, 0.03, seed), 1.0), (tone(0.11, 320 * rise, 120, 6), 0.8))
    if "hit" in name or "damage" in name or "hurt" in name:
        return mix((noise(0.2, 6000 * rise, 700, 0.02, seed), 1.0), (tone(0.25, 240 * rise, 60, 5), 1.0))
    if "dodge" in name or "dash" in name:
        return mix((noise(0.28, 2400, 500, 0.3, seed), 1.0))
    if "warn" in name or "telegraph" in name or "ready" in name or "ui" in name:
        return mix((tone(0.16, 880 * rise, 1320, 3, ((1.0, 1.0), (2.0, 0.3))), 1.0))
    if "companion" in name or "assist" in name or "magic" in name:
        return mix((tone(0.6, 520, 1560, 3, ((1.0, 1.0), (1.5, 0.5), (2.0, 0.3))), 1.0), (noise(0.6, 1500, 7000, 0.6, seed), 0.25))
    return mix((tone(0.2, 440 * rise, 220, 4), 1.0), (noise(0.1, 3000, 800, 0.05, seed), 0.5))


def files_of(node):
    """json の中の "files" を全部拾う。"""
    if isinstance(node, dict):
        for key, value in node.items():
            if key == "files":
                yield from (v if isinstance(v, str) else v.get("file", "") for v in value)
            else:
                yield from files_of(value)
    elif isinstance(node, list):
        for value in node:
            yield from files_of(value)


with open(os.path.join(ROOT, "json", "audio", "sounds.json"), encoding="utf-8") as source:
    config = json.load(source)
layer_files = [v for s in config["sounds"] for v in s.get("layers", []) if isinstance(v, str)]
for index, relative in enumerate(sorted(set(files_of(config)) | {v for v in layer_files if v.endswith(".wav")})):
    path = os.path.join(ROOT, "audio", relative)
    if not relative.endswith(".wav") or relative.startswith("bgm") or os.path.exists(path):
        continue
    os.makedirs(os.path.dirname(path), exist_ok=True)
    samples = synth(os.path.basename(relative), int(relative[-6:-4]) if relative[-6:-4].isdigit() else 1)
    peak = max(map(abs, samples)) or 1.0
    with wave.open(path, "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(b"".join(struct.pack("<h", int(v / peak * 26000)) for v in samples))
    print(relative)
