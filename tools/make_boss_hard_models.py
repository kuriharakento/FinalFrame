"""赤い溜めで固まったボスのモデル（enemy/boss_*_hard）を作る。形は元のまま、色だけ鉄色のパレットにする。

使い方: python tools/make_boss_hard_models.py
ボスのモデルか palette.png を作り直したら、もう一度実行する。
"""
import os
import struct
import zlib

ENEMY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "application", "Resources", "models", "enemy")
POSES = ("boss", "boss_rush", "boss_slam", "boss_combo", "boss_wave", "boss_strike")
PALETTE = "palette_hard.png"
# 明暗は元の色から残す。暗い所も鉄に見えるように底上げする
FLOOR = 70
GAIN = 0.75
COOL = (0.94, 1.0, 1.06)


def read_png(path):
    data = open(path, "rb").read()
    pos, body, header = 8, b"", None
    while pos < len(data):
        size, kind = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + size]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", chunk)
        elif kind == b"IDAT":
            body += chunk
        pos += size + 12
    width, height, depth, color, *_ = header
    assert depth == 8 and color in (2, 6), header
    n = 3 if color == 2 else 4
    raw, rows, last = zlib.decompress(body), [], bytes(width * n)
    for y in range(height):
        start = y * (width * n + 1)
        mode, row = raw[start], bytearray(raw[start + 1:start + 1 + width * n])
        for i in range(len(row)):
            a = row[i - n] if i >= n else 0
            b, c = last[i], last[i - n] if i >= n else 0
            p = a + b - c
            paeth = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
            row[i] = (row[i] + (0, a, b, (a + b) // 2, paeth)[mode]) & 255
        rows.append(bytes(row))
        last = rows[-1]
    return width, height, n, rows


def write_png(path, width, height, n, rows):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2 if n == 3 else 6, 0, 0, 0))
                  + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + r for r in rows), 9)) + chunk(b"IEND", b""))


def steel(pixel):
    light = min(255.0, FLOOR + GAIN * max(pixel[:3]))
    return bytes(min(255, int(light * k)) for k in COOL) + bytes(pixel[3:])


width, height, n, rows = read_png(os.path.join(ENEMY, "boss", "palette.png"))
hard = [b"".join(steel(r[i:i + n]) for i in range(0, len(r), n)) for r in rows]
write_png(os.path.join(ENEMY, "boss", PALETTE), width, height, n, hard)
print("元の色:", sorted({tuple(r[i:i + 3]) for r in rows for i in range(0, len(r), n)}))

for pose in POSES:
    name = pose + "_hard"
    os.makedirs(os.path.join(ENEMY, name), exist_ok=True)
    for ext in (".obj", ".mtl"):
        with open(os.path.join(ENEMY, pose, pose + ext), "rb") as source:
            text = source.read()
        text = text.replace(b"mtllib " + pose.encode(), b"mtllib " + name.encode()).replace(b"palette.png", PALETTE.encode())
        # boss は自分のフォルダのパレットを見ているので、どれも ../boss/ から読ませる
        text = text.replace(b"map_Kd " + PALETTE.encode(), b"map_Kd ../boss/" + PALETTE.encode())
        with open(os.path.join(ENEMY, name, name + ext), "wb") as output:
            output.write(text)
    print(name)
