"""本編の入場のカメラ（arena_intro.json / arena_retry.json）を書き出す。
python tools/make_entrance_camera.py
通る点だけを決めて、間はなめらかな曲線でつなぐ。秒は ArenaEntrance の区切りとそろえる。
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "application", "Resources", "json", "sequence")
KEY_SEC = 0.1
# 最後は、いつもの戦闘カメラと同じ位置（follow_camera.json の初期値）
BATTLE = ((0.0, 3.9, -7.6), (0.0, 1.5, 0.0), 0.873)

# (秒, カメラの位置, 見る場所, 画角)
FULL = [
    (0.0, (3.1, 1.5, 3.0), (0.0, 2.2, -5.5), 0.80),
    (1.2, (2.5, 1.2, 1.9), (0.0, 2.1, -5.5), 0.74),
    (2.0, (3.4, 1.3, 3.2), (0.0, 1.2, -0.4), 0.80),
    (2.6, (4.6, 1.8, 2.2), (0.2, 1.3, 0.0), 0.80),
    (3.4, (5.6, 3.0, -2.6), (0.1, 1.4, 0.0), 0.84),
    (4.1, (2.4, 3.8, -6.9), (0.0, 1.5, 0.0), 0.87),
    (4.6,) + BATTLE,
]
QUICK = [
    (0.0, (4.4, 1.7, 1.4), (0.0, 1.9, -4.0), 0.84),
    (1.0, (5.0, 2.0, 0.0), (0.0, 1.4, -0.8), 0.84),
    (1.6, (3.6, 3.3, -5.3), (0.0, 1.5, 0.0), 0.86),
    (2.1,) + BATTLE,
]


def hermite(points, index, time):
    """時間の間隔がばらばらでも、行き過ぎにくい曲線。"""
    i = 0
    while i < len(points) - 2 and time > points[i + 1][0]:
        i += 1
    value = lambda k: points[k][index] if isinstance(points[k][index], tuple) else (points[k][index],)
    def slope(k):
        if k == 0 or k == len(points) - 1:
            return [0.0] * len(value(k))
        span = points[k + 1][0] - points[k - 1][0]
        return [(b - a) / span for a, b in zip(value(k - 1), value(k + 1))]
    h = points[i + 1][0] - points[i][0]
    t = (time - points[i][0]) / h
    basis = (2 * t**3 - 3 * t**2 + 1, (t**3 - 2 * t**2 + t) * h, -2 * t**3 + 3 * t**2, (t**3 - t**2) * h)
    rows = zip(value(i), slope(i), value(i + 1), slope(i + 1))
    return [round(sum(b * v for b, v in zip(basis, row)), 4) for row in rows]


def keys(points, index):
    count = round(points[-1][0] / KEY_SEC)
    result = []
    for k in range(count + 1):
        time = round(k * KEY_SEC, 3)
        value = hermite(points, index, time)
        result.append({"time": time, "value": value if len(value) > 1 else value[0], "interp": "linear"})
    return result


def write(file, name, points, captions):
    tracks = [{
        "type": "Camera", "name": "Camera", "binding": "MainCam", "muted": False,
        "position": keys(points, 1), "aimOffset": keys(points, 2), "fov": keys(points, 3),
    }]
    if captions:
        tracks.append({
            "type": "Text", "name": "Caption", "binding": "", "muted": False, "kind": "Lyric", "charsPerSecond": 20.0,
            "entries": [{"start": s, "duration": d, "speaker": "", "text": t} for s, d, t in captions],
        })
    data = {
        "version": 1,
        "meta": {"name": name, "duration": points[-1][0], "bpm": 0.0, "offset": 0.0, "audioClip": ""},
        "bindings": [{"role": "MainCam", "type": "Camera", "description": "演出のカメラ（自動で割り当て）"}],
        "tracks": tracks,
        "markers": [],
    }
    with open(os.path.join(OUT, file), "w", newline="\r\n", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=4)
        f.write("\n")


write("arena_intro.json", "Arena Intro", FULL, [(0.4, 1.7, "バグで止まった、魔法の世界。"), (2.4, 1.8, "直せるのは、君だけだ。")])
write("arena_retry.json", "Arena Retry", QUICK, [])
