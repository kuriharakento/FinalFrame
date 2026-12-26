"""合体攻撃の斬撃（三日月形の板）のモデルを作る。使い方（リポジトリ直下で）: python tools/make_union_slash_model.py

長さは X の -1〜1、太さは Z の約 -1〜1。色と大きさはゲーム側が掛ける。
"""
import math
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "application", "Resources", "models", "union", "slash")
SEGMENTS = 24
# 反りの深さ（太さに対する割合）と、いちばん太い所を先のほうへ寄せる量
BOW = 0.9
SKEW = 0.35


def main():
    os.makedirs(OUT, exist_ok=True)
    lines = ["# tools/make_union_slash_model.py", "mtllib slash.mtl", "o slash"]
    for i in range(SEGMENTS + 1):
        x = -1.0 + 2.0 * i / SEGMENTS
        width = max(0.0, 1.0 - x * x) * (1.0 + SKEW * x)
        center = BOW * (1.0 - x * x) - BOW * 0.5
        lines.append("v %.5f 0.00000 %.5f" % (x, center + width))
        lines.append("v %.5f 0.00000 %.5f" % (x, center - width))
    lines += ["vt 0.50000 0.50000", "vn 0 1 0", "usemtl fx"]
    for i in range(SEGMENTS):
        a, b, c, d = 2 * i + 1, 2 * i + 2, 2 * i + 3, 2 * i + 4
        # 裏からも見えるように、両面ぶん張る
        for tri in ((a, b, c), (b, d, c), (c, b, a), (c, d, b)):
            lines.append("f " + " ".join("%d/1/1" % v for v in tri))
    with open(os.path.join(OUT, "slash.obj"), "w", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(OUT, "slash.mtl"), "w", newline="\r\n") as f:
        f.write("newmtl fx\nKd 1.000000 1.000000 1.000000\nd 1.000000\nillum 1\nmap_Kd ../../../textures/white1x1.png\n")


if __name__ == "__main__":
    main()
