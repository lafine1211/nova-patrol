#!/usr/bin/env python3
"""効果音を合成して assets/sounds/*.wav に書き出す(22.05kHz / 16bit / モノラル)。
外部の音源は使わない。使い方: make_sounds.py assets/sounds"""
import math
import os
import struct
import sys
import wave

SR = 22050
_seed = 987654321


def noise():
    global _seed
    _seed = (_seed * 1103515245 + 12345) & 0x7FFFFFFF
    return (_seed / 0x3FFFFFFF) - 1.0


def render(dur, fn):
    n = int(SR * dur)
    return [fn(i / SR, i) for i in range(n)]


def lowpass(samples, a):
    out, y = [], 0.0
    for s in samples:
        y += a * (s - y)
        out.append(y)
    return out


def mix(*tracks):
    n = max(len(t) for t in tracks)
    return [sum(t[i] if i < len(t) else 0.0 for t in tracks) for i in range(n)]


def concat(*tracks):
    out = []
    for t in tracks:
        out += t
    return out


def gain(samples, g):
    return [s * g for s in samples]


def sweep(f0, f1, dur, wave_kind="sine", decay=6.0, vol=0.6):
    phase = [0.0]

    def fn(t, i):
        k = t / dur
        f = f0 * ((f1 / f0) ** k)
        phase[0] += 2 * math.pi * f / SR
        s = math.sin(phase[0]) if wave_kind == "sine" else (1.0 if math.sin(phase[0]) >= 0 else -1.0) * 0.6
        return s * vol * math.exp(-decay * k) * min(1.0, t / 0.004)
    return render(dur, fn)


def note(freq, dur, wave_kind="square", vol=0.4, decay=3.0):
    return sweep(freq, freq, dur, wave_kind, decay, vol)


def burst(dur, cutoff, decay, vol):
    raw = render(dur, lambda t, i: noise() * vol * math.exp(-decay * t / dur) * min(1.0, t / 0.003))
    return lowpass(raw, cutoff)


def silence(dur):
    return [0.0] * int(SR * dur)


def write(path, samples):
    peak = max(1e-6, max(abs(s) for s in samples))
    scale = min(1.0, 0.9 / peak)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s * scale)) * 32000)) for s in samples))


def arpeggio(freqs, step, last_hold=None):
    parts = []
    for i, f in enumerate(freqs):
        d = last_hold if (last_hold and i == len(freqs) - 1) else step
        parts.append(note(f, d, "square", 0.35, 4.0 if d == step else 2.0))
    return concat(*parts)


def vibrato_warp():
    phase = [0.0]
    dur = 0.8

    def fn(t, i):
        k = t / dur
        f = 150 * ((2400 / 150) ** k) * (1 + 0.03 * math.sin(2 * math.pi * 30 * t))
        phase[0] += 2 * math.pi * f / SR
        fade = min(1.0, t / 0.05) * min(1.0, (dur - t) / 0.2)
        return (math.sin(phase[0]) * 0.5 + math.sin(phase[0] * 2) * 0.15) * fade
    return render(dur, fn)


def main(out):
    os.makedirs(out, exist_ok=True)
    fx = {
        "move": gain(note(700, 0.04, "sine", 0.5, 4), 1.0),
        "select": concat(note(1000, 0.04, "square", 0.35, 2), note(1400, 0.05, "square", 0.35, 4)),
        "error": mix(note(150, 0.18, "square", 0.45, 3), note(158, 0.18, "square", 0.3, 3)),
        "phaser": mix(sweep(2100, 480, 0.24, "sine", 4.0, 0.6), sweep(1050, 240, 0.24, "square", 5.0, 0.25)),
        "torpedo": mix(burst(0.42, 0.06, 3.0, 0.7), sweep(110, 55, 0.4, "sine", 3.5, 0.7),
                       sweep(300, 1300, 0.38, "sine", 1.5, 0.25)),
        "hit": mix(burst(0.12, 0.25, 4.0, 0.6), sweep(320, 140, 0.12, "sine", 4.0, 0.5)),
        "explode": mix(burst(0.8, 0.07, 3.2, 1.0), sweep(75, 38, 0.8, "sine", 3.0, 0.8)),
        "enemy_fire": sweep(720, 210, 0.2, "square", 3.5, 0.45),
        "shield_hit": mix(note(1250, 0.28, "sine", 0.55, 6), note(1316, 0.28, "sine", 0.4, 6)),
        "hull_hit": mix(burst(0.36, 0.09, 4.0, 0.9), sweep(70, 45, 0.36, "sine", 3.0, 0.9)),
        "shield_up": concat(sweep(440, 520, 0.1, "sine", 1.0, 0.5), sweep(660, 880, 0.2, "sine", 3.0, 0.5)),
        "evade": lowpass(render(0.3, lambda t, i: noise() * 0.6 * math.sin(math.pi * t / 0.3)), 0.18),
        "warp": vibrato_warp(),
        "alert": concat(note(880, 0.09, "square", 0.4, 1.5), silence(0.03), note(660, 0.09, "square", 0.4, 1.5),
                        silence(0.03), note(880, 0.09, "square", 0.4, 1.5), silence(0.03), note(660, 0.12, "square", 0.4, 3)),
        "clear": arpeggio([523, 659, 784, 1047], 0.1, 0.35),
        "win": arpeggio([523, 659, 784, 1047, 784, 1047, 1319], 0.13, 0.55),
        "medal": concat(note(988, 0.07, "sine", 0.5, 2), note(1319, 0.09, "sine", 0.5, 2), mix(note(1568, 0.45, "sine", 0.45, 5), note(2093, 0.45, "sine", 0.2, 7))),
        "scan": concat(sweep(500, 1900, 0.16, "sine", 1.0, 0.45), silence(0.05), sweep(1900, 1900, 0.3, "sine", 5.0, 0.3)),
        "lose": mix(sweep(420, 90, 0.95, "square", 2.0, 0.4), sweep(210, 45, 0.95, "sine", 2.0, 0.5)),
    }
    for name, samples in fx.items():
        write(os.path.join(out, name + ".wav"), samples)
        print(name, round(len(samples) / SR, 2), "s")


if __name__ == "__main__":
    main(sys.argv[1])
