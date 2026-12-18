#!/usr/bin/env python3
"""ストア用アイコン(256x256)を作る。使い方: make_icon.py out.png
512x512 で描いてから 2x2 で縮小し、縁を滑らかにする。すべてオリジナルの絵。"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ppm2png import write_png  # noqa: E402

N = 512          # 描画解像度
OUT = 256


def clamp(v, lo=0.0, hi=255.0):
    return lo if v < lo else hi if v > hi else v


def mix(a, b, t):
    t = clamp(t, 0.0, 1.0)
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def smooth(t):
    t = clamp(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


buf = [0.0] * (N * N * 3)


def put(x, y, c):
    i = (y * N + x) * 3
    buf[i], buf[i + 1], buf[i + 2] = c


def get(x, y):
    i = (y * N + x) * 3
    return buf[i], buf[i + 1], buf[i + 2]


def add_glow(cx, cy, radius, color, power=1.0):
    r = int(radius)
    for y in range(max(0, int(cy) - r), min(N, int(cy) + r + 1)):
        for x in range(max(0, int(cx) - r), min(N, int(cx) + r + 1)):
            d = math.hypot(x - cx, y - cy) / radius
            if d >= 1:
                continue
            k = (1 - d) ** 2 * power
            i = (y * N + x) * 3
            buf[i] = clamp(buf[i] + color[0] * k)
            buf[i + 1] = clamp(buf[i + 1] + color[1] * k)
            buf[i + 2] = clamp(buf[i + 2] + color[2] * k)


# ---------- 背景: 深い青から紫がかった星雲へ ----------
for y in range(N):
    for x in range(N):
        t = y / N
        base = mix((5, 8, 26), (14, 10, 40), t)
        d = math.hypot(x - 380, y - 150) / 330
        neb = max(0.0, 1 - d) ** 2
        c = (base[0] + 38 * neb, base[1] + 18 * neb, base[2] + 70 * neb)
        d2 = math.hypot(x - 90, y - 380) / 260
        n2 = max(0.0, 1 - d2) ** 2
        put(x, y, (c[0] + 10 * n2, c[1] + 30 * n2, c[2] + 60 * n2))

# 星(位置は固定の疑似乱数)
seed = 12345
for k in range(140):
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    sx = seed % N
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    sy = seed % N
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    b = 110 + seed % 146
    big = seed % 11 == 0
    add_glow(sx, sy, 5 if big else 2.5, (b, b, min(255, b + 30)), 1.0 if big else 0.9)

# ---------- 惑星(左下): 陰影と大気の縁の光 ----------
PCX, PCY, PR = 120, 430, 170
for y in range(max(0, PCY - PR - 14), min(N, PCY + PR + 14)):
    for x in range(max(0, PCX - PR - 14), min(N, PCX + PR + 14)):
        dx, dy = (x - PCX) / PR, (y - PCY) / PR
        d2 = dx * dx + dy * dy
        if d2 <= 1:
            nz = math.sqrt(1 - d2)
            lit = clamp(0.10 + 0.95 * (0.55 * dx * -1 * -1 * -1 + 0.0) , 0, 1)
            # 光は右上から当たる
            lit = clamp(0.08 + 0.95 * (-0.0 + 0.62 * dx * 1.0 * -1 * -1 - 0.45 * dy + 0.62 * nz) * 0.9, 0.05, 1.0)
            band = 1 + 0.10 * math.sin(dy * 14 + dx * 2)
            c = (60 * lit * band, 120 * lit * band, 205 * lit * band)
            rim = smooth((math.sqrt(d2) - 0.86) / 0.14) * (0.4 + 0.6 * clamp(-dy * 0.6 + dx * 0.6 + 0.5, 0, 1))
            c = (c[0] + 90 * rim, c[1] + 150 * rim, c[2] + 230 * rim)
            put(x, y, (clamp(c[0]), clamp(c[1]), clamp(c[2])))
        else:
            glow = max(0.0, 1 - (math.sqrt(d2) - 1) / 0.08) ** 2
            if glow > 0:
                r, g, b = get(x, y)
                put(x, y, (clamp(r + 30 * glow), clamp(g + 70 * glow), clamp(b + 130 * glow)))

# ---------- 艦: 斜めに飛ぶ、上下 2 トーンの細長い船体 ----------
ANG = math.radians(-20)       # 左下から右上へ
SCX, SCY = 262, 232
L, H = 205, 52                # 半長さ、半高さ(ローカル座標)
cosA, sinA = math.cos(-ANG), math.sin(-ANG)


def envelope(u):
    if u >= 0:
        return max(0.0, (1 - u ** 1.7)) ** 0.62
    return max(0.0, (1 - (-u) ** 4.5)) ** 0.5


TOP_G0, TOP_G1 = (38, 112, 92), (122, 214, 170)      # 上: 緑系(暗 → 明)
BOT_B0, BOT_B1 = (18, 30, 78), (70, 120, 205)        # 下: 紺(暗 → 明)
AMBER = (255, 190, 50)
LIGHTS = [(-0.60, 0.16, 0.05, 0.035), (-0.42, 0.16, 0.07, 0.04), (0.12, 0.16, 0.05, 0.035),
          (0.28, 0.16, 0.07, 0.042), (0.44, 0.16, 0.05, 0.035)]
VENT = (-0.08, 0.15, 0.17, 0.03)      # 白っぽい通気口 (中心 u, v, 半幅, 半高)
BUMPS = [(-0.45, 0.07), (-0.05, 0.075), (0.38, 0.06)]   # 背中の出っ張り (u, 半幅)


def ship_pixel(x, y):
    dx, dy = x - SCX, y - SCY
    lx = dx * cosA - dy * sinA
    ly = dx * sinA + dy * cosA
    u, v = lx / L, ly / H
    if u < -1.15 or u > 1.05 or v < -2.2 or v > 1.4:
        return None
    env = envelope(max(-1.0, min(1.0, u)))
    top_ext = 0.98 * env      # 上方向(v が負)
    bot_ext = 0.78 * env
    # 尾びれ
    fin = -0.97 < u < -0.62 and v < 0 and v > -(0.98 + 1.1 * (1 - abs((u + 0.80) / 0.18)) if abs(u + 0.80) < 0.18 else 0)
    # 背中の出っ張り
    bump = False
    for bu, bw in BUMPS:
        if abs(u - bu) < bw:
            by = -top_ext * 1.0 - 0.22 * math.sqrt(max(0.0, 1 - ((u - bu) / bw) ** 2))
            if by < v < -top_ext * 0.8:
                bump = True
    inside = (-bot_ext < v < 0 and True) or (0 <= v < bot_ext)
    upper = -top_ext < v < 0
    lower = 0 <= v < bot_ext
    if not (upper or lower or fin or bump):
        return None
    if bump and not upper:
        t = 0.7
        return mix(TOP_G0, TOP_G1, t)
    if fin and not upper and not lower:
        return mix(TOP_G0, TOP_G1, 0.35)
    if upper:
        t = 1 - (-v) / max(top_ext, 1e-6)          # 0: 外側(上) → 1: 水面
        c = mix(TOP_G1, TOP_G0, 0.15 + 0.85 * (1 - t) ** 0.8)
        c = mix(c, TOP_G1, 0.35 * smooth((0.3 - abs(u + 0.1)) / 0.5))  # 中ほどを少し明るく
    else:
        t = v / max(bot_ext, 1e-6)
        c = mix(BOT_B1, BOT_B0, smooth(t) * 0.95)
        c = mix(c, (150, 190, 255), 0.25 * smooth((0.12 - v) / 0.12) if v < 0.12 else 0)
    # 水面の線(上下の境)
    if abs(v) < 0.025:
        c = mix(c, (10, 18, 40), 0.75)
    # パネルの継ぎ目
    for pu in (-0.62, -0.25, 0.22, 0.58):
        if abs(u - pu) < 0.004 and abs(v) < bot_ext * 0.96:
            c = mix(c, (10, 20, 40), 0.55)
    # 灯りと通気口
    for lu, lv, lw, lh in LIGHTS:
        e = ((u - lu) / lw) ** 2 + ((v - lv) / lh) ** 2 if lw else 9
        if e < 1:
            c = mix(AMBER, (255, 235, 150), 1 - e) if e < 0.6 else mix(c, AMBER, 1.0)
            c = mix((255, 150, 30), (255, 230, 140), max(0.0, 0.8 - e))
    vu, vv, vw, vh = VENT
    ev = ((u - vu) / vw) ** 2 + ((v - vv) / vh) ** 2
    if ev < 1:
        stripes = 0.5 + 0.5 * math.sin((u - vu) / vw * 14)
        c = mix((170, 180, 200), (235, 240, 250), stripes)
    return c


SHIP_GLOWS = []
for lu, lv, lw, lh in LIGHTS:
    lx, ly = lu * L, lv * H
    SHIP_GLOWS.append((SCX + lx * cosA + ly * sinA * -1 * -1 * 0 + (-ly) * -sinA * 0, 0, 0))

for y in range(N):
    for x in range(N):
        # 8 点サンプルせず、1 点で判定(最後の縮小で滑らかになる)
        c = ship_pixel(x, y)
        if c is not None:
            put(x, y, (clamp(c[0]), clamp(c[1]), clamp(c[2])))


def to_screen(u, v):
    lx, ly = u * L, v * H
    return (SCX + lx * math.cos(ANG) - ly * math.sin(ANG) * -1 * -1 * 0 + (-ly) * math.sin(ANG) * 0 +
            0, 0)


def local_to_xy(u, v):
    lx, ly = u * L, v * H
    x = SCX + lx * math.cos(ANG) - ly * math.sin(ANG)
    y = SCY + lx * math.sin(ANG) + ly * math.cos(ANG)
    return x, y


# 灯りのにじみ、エンジンの光
for lu, lv, lw, lh in LIGHTS:
    gx, gy = local_to_xy(lu, lv)
    add_glow(gx, gy, 18, (170, 110, 20), 0.9)
ex, ey = local_to_xy(-1.04, 0.0)
add_glow(ex, ey, 64, (255, 130, 40), 1.1)
add_glow(ex, ey, 26, (255, 230, 170), 1.0)
for off in (-0.16, 0.16):
    gx, gy = local_to_xy(-1.0, off)
    add_glow(gx, gy, 20, (255, 170, 80), 0.8)

# 艦首の先に、細い光線
bx, by = local_to_xy(1.04, 0.05)
for i in range(120):
    k = i / 119
    px = bx + k * 62 * math.cos(ANG)
    py = by + k * 62 * math.sin(ANG)
    add_glow(px, py, 7 * (1 - k) + 2, (255, 245, 170), 0.8)

# ---------- 縮小(2x2 平均)と出力 ----------
out = bytearray(OUT * OUT * 3)
for y in range(OUT):
    for x in range(OUT):
        acc = [0.0, 0.0, 0.0]
        for oy in (0, 1):
            for ox in (0, 1):
                r, g, b = get(x * 2 + ox, y * 2 + oy)
                acc[0] += r; acc[1] += g; acc[2] += b
        i = (y * OUT + x) * 3
        out[i] = int(clamp(acc[0] / 4)); out[i + 1] = int(clamp(acc[1] / 4)); out[i + 2] = int(clamp(acc[2] / 4))
write_png(sys.argv[1], OUT, OUT, bytes(out))
