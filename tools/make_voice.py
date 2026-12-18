#!/usr/bin/env python3
"""男性の英語音声を合成して assets/voice/*.wav に書き出す(espeak-ng が必要)。
そのあとで、無線のような帯域(約 250〜3400Hz)にそろえ、無音を削り、音量をそろえる。
使い方: make_voice.py assets/voice [声の名前。省略時 en-us+m3]
espeak-ng は brew install espeak-ng で入る。出力した WAV はリポジトリに含める(実機に espeak-ng は要らない)。"""
import math
import os
import struct
import subprocess
import sys
import tempfile
import wave

VOICE = sys.argv[2] if len(sys.argv) > 2 else "en-us+m3"
SPEED, PITCH = "150", "30"

PHRASES = {
    "v_red_alert": "Red alert",
    "v_torpedo": "Torpedo away",
    "v_destroyed": "Enemy destroyed",
    "v_shields_up": "Shields up",
    "v_evade": "Evasive maneuvers",
    "v_charging": "Warbird charging. Raise shields",
    "v_hull_critical": "Hull critical",
    "v_low_energy": "Energy low",
    "v_sector_clear": "Sector clear",
    "v_warping": "Warping",
    "v_docking": "Starbase docking. Resupplying",
    "v_complete": "Mission complete",
    "v_failed": "Mission failed",
    "v_base_attack": "Starbase under attack",
    "v_reinforce": "Enemy reinforcements detected",
    "v_ambush": "Ambush",
    "v_ally": "Allied patrol arriving",
    "v_warbird": "Warbird destroyed",
    "v_lock_on": "Locked on. Evade",
}


def read_wav(path):
    with wave.open(path, "rb") as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2
        sr = w.getframerate()
        raw = w.readframes(w.getnframes())
    return sr, [v / 32768.0 for v in struct.unpack("<%dh" % (len(raw) // 2), raw)]


def onepole_lp(x, sr, fc):
    a = 1 - math.exp(-2 * math.pi * fc / sr)
    y, out = 0.0, []
    for s in x:
        y += a * (s - y)
        out.append(y)
    return out


def highpass(x, sr, fc):
    lp = onepole_lp(x, sr, fc)
    return [s - l for s, l in zip(x, lp)]


def trim(x, thr=0.015, pad=0.03, sr=22050):
    idx = [i for i, s in enumerate(x) if abs(s) > thr]
    if not idx:
        return x
    a, b = max(0, idx[0] - int(pad * sr)), min(len(x), idx[-1] + int(pad * sr))
    return x[a:b]


def radio(x, sr):
    y = highpass(highpass(x, sr, 260), sr, 260)          # 低音を削る
    y = onepole_lp(onepole_lp(y, sr, 3400), sr, 3400)    # 高音を削る
    y = [math.tanh(1.8 * s) for s in y]                  # 少し歪ませて、無線らしく
    y = trim(y, sr=sr)
    fade = int(0.006 * sr)
    for i in range(min(fade, len(y))):
        y[i] *= i / fade
        y[-1 - i] *= i / fade
    # 話し終わりの「ピッ」(送信を切る音)
    n = int(0.045 * sr)
    y += [0.0] * int(0.02 * sr)
    y += [0.18 * math.sin(2 * math.pi * 1800 * i / sr) * (1 - i / n) for i in range(n)]
    peak = max(1e-6, max(abs(s) for s in y))
    return [s * 0.9 / peak for s in y]


def main(out):
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, text in PHRASES.items():
            raw = os.path.join(tmp, name + ".wav")
            subprocess.run(["espeak-ng", "-v", VOICE, "-s", SPEED, "-p", PITCH, "-w", raw, text], check=True)
            sr, x = read_wav(raw)
            y = radio(x, sr)
            with wave.open(os.path.join(out, name + ".wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(sr)
                w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 32000)) for s in y))
            print("%-18s %.2fs  %r" % (name, len(y) / sr, text))


if __name__ == "__main__":
    main(sys.argv[1])
