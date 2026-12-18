#!/usr/bin/env python3
"""ストア用アイコン(256x256)を作る。使い方: make_icon.py out.png"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ppm2png import write_png  # noqa: E402

W = H = 256


def clamp(v):
    return max(0, min(255, int(v)))


def main(out):
    px = bytearray(W * H * 3)
    for y in range(H):
        for x in range(W):
            t = y / H
            r, g, b = 4 + 10 * t, 6 + 12 * t, 20 + 30 * t
            # 星
            h = (x * 73856093 ^ y * 19349663) & 0xFFFF
            if h < 40:
                v = 120 + (h * 5) % 135
                r = g = b = v
            # 惑星(左下)
            dx, dy = x - 70, y - 190
            d2 = (dx * dx + dy * dy) / (95.0 * 95.0)
            if d2 < 1:
                nz = math.sqrt(1 - d2)
                nx, ny = dx / 95.0, dy / 95.0
                lit = max(0.1, 0.12 + 0.9 * (-0.55 * nx - 0.45 * ny + 0.7 * nz))
                band = 1 + 0.1 * math.sin(ny * 9)
                r, g, b = 70 * lit * band, 130 * lit * band, 210 * lit * band
            # 敵の船(右上): 2 枚の面
            sx, sy = x - 175, y - 90
            if abs(sy) < 38 * (1 - abs(sx) / 96.0) and abs(sx) < 96:
                top = sy < 0
                k = 1.0 if (sx < 0) == top else 0.7
                r, g, b = 235 * k, 90 * k, 70 * k
                if abs(sy) < 2:
                    r, g, b = 255, 200, 150
            # 光線
            ex = x - 20
            if 0 <= ex < 140:
                ly = 240 - ex * (150.0 / 140.0)
                if abs(y - ly) < 2.2:
                    r, g, b = 255, 250, 170
            i = (y * W + x) * 3
            px[i], px[i + 1], px[i + 2] = clamp(r), clamp(g), clamp(b)
    write_png(out, W, H, bytes(px))


if __name__ == "__main__":
    main(sys.argv[1])
