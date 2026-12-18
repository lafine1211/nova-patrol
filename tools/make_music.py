#!/usr/bin/env python3
"""音楽(ループ)を合成して assets/music/*.wav に書き出す(22.05kHz / 16bit / モノラル)。
曲はこのファイルのオリジナル。外部の音源は使わない。使い方: make_music.py assets/music

m_map     銀河マップ: ゆったりした和音とアルペジオ
m_battle  戦闘: 刻むベースとドラム、短いリフ
m_boss    旗艦との戦い: 速く、重い
m_danger  船体が危ないとき: 警報のように脈打つ
"""
import math
import os
import struct
import sys
import wave

SR = 22050
_seed = 24680135


def noise():
    global _seed
    _seed = (_seed * 1103515245 + 12345) & 0x7FFFFFFF
    return (_seed / 0x3FFFFFFF) - 1.0


def hz(name):
    """'A2' や 'C#4' を周波数にする"""
    names = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
    p = names[name[0]]
    i = 1
    if name[i] == "#":
        p += 1; i += 1
    elif name[i] == "b":
        p -= 1; i += 1
    octave = int(name[i:])
    return 440.0 * 2 ** ((p + (octave - 4) * 12 - 9) / 12.0)


def tri(ph):
    return 4 * abs(ph - math.floor(ph + 0.5)) - 1


def pulse(ph, w=0.25):
    return 1.0 if (ph % 1.0) < w else -1.0


class Track:
    def __init__(self, bpm, bars):
        self.beat = 60.0 / bpm
        self.n = int(SR * self.beat * 4 * bars)
        self.buf = [0.0] * self.n

    def add(self, beat_pos, dur_beats, freq, vol, kind="tri", attack=0.01, release=0.08, vib=0.0):
        start = int(SR * self.beat * beat_pos)
        length = int(SR * (self.beat * dur_beats + release))
        for k in range(length):
            i = (start + k) % self.n          # 曲の終わりを先頭へ回し込んで、つなぎ目をなくす
            t = k / SR
            hold = self.beat * dur_beats
            if t < attack:
                env = t / attack
            elif t < hold:
                env = 1.0
            else:
                env = max(0.0, 1.0 - (t - hold) / release)
            f = freq * (1 + vib * math.sin(2 * math.pi * 5.5 * t))
            ph = f * t
            if kind == "tri":
                s = tri(ph)
            elif kind == "pulse":
                s = pulse(ph, 0.25) * 0.6
            elif kind == "sq":
                s = pulse(ph, 0.5) * 0.5
            elif kind == "saw":
                s = 2 * (ph - math.floor(ph + 0.5)) * 0.6
            else:
                s = math.sin(2 * math.pi * ph)
            self.buf[i] += s * env * vol

    def kick(self, beat_pos, vol=0.9):
        start = int(SR * self.beat * beat_pos)
        for k in range(int(SR * 0.16)):
            t = k / SR
            f = 120 * math.exp(-t * 28) + 40
            self.buf[(start + k) % self.n] += math.sin(2 * math.pi * f * t) * math.exp(-t * 20) * vol

    def hat(self, beat_pos, vol=0.25, length=0.04):
        start = int(SR * self.beat * beat_pos)
        prev = 0.0
        for k in range(int(SR * length)):
            x = noise()
            y = x - prev          # 高域だけ残す
            prev = x
            self.buf[(start + k) % self.n] += y * math.exp(-k / SR * 90) * vol

    def snare(self, beat_pos, vol=0.5):
        start = int(SR * self.beat * beat_pos)
        for k in range(int(SR * 0.12)):
            t = k / SR
            self.buf[(start + k) % self.n] += (noise() * 0.7 + math.sin(2 * math.pi * 190 * t) * 0.3) * math.exp(-t * 28) * vol

    def save(self, path, peak=0.55):
        top = max(abs(s) for s in self.buf) or 1.0
        g = peak / top
        with wave.open(path, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s * g)) * 32767)) for s in self.buf))


def chord(tr, beat, dur, notes, vol, kind="sine"):
    for n in notes:
        tr.add(beat, dur, hz(n), vol, kind, attack=0.25, release=0.5)


def music_map():
    """75 BPM・6 小節。Am - F - C - G - Am - E の和音の上で、ゆっくりアルペジオ"""
    t = Track(75, 6)
    prog = [("A2", ["A3", "C4", "E4"]), ("F2", ["F3", "A3", "C4"]), ("C3", ["G3", "C4", "E4"]),
            ("G2", ["G3", "B3", "D4"]), ("A2", ["A3", "C4", "E4"]), ("E2", ["G#3", "B3", "E4"])]
    arp = {0: ["A4", "C5", "E5", "C5"], 1: ["A4", "C5", "F5", "C5"], 2: ["G4", "C5", "E5", "C5"],
           3: ["G4", "B4", "D5", "B4"], 4: ["A4", "C5", "E5", "A5"], 5: ["G#4", "B4", "E5", "B4"]}
    for bar, (root, notes) in enumerate(prog):
        b = bar * 4
        t.add(b, 4, hz(root), 0.5, "tri", attack=0.05, release=0.4)
        chord(t, b, 4, notes, 0.16)
        for k, n in enumerate(arp[bar] * 2):
            t.add(b + k * 0.5, 0.45, hz(n), 0.17, "pulse", attack=0.005, release=0.25)
    return t


def music_battle():
    """128 BPM・8 小節。Am のベースの刻みと、短いリフ"""
    t = Track(128, 8)
    roots = ["A2", "A2", "F2", "G2", "A2", "A2", "F2", "E2"]
    riff = [["A4", None, "C5", "E5", None, "D5", "C5", None], ["A4", None, "C5", "E5", None, "G5", "E5", None],
            ["F4", None, "A4", "C5", None, "B4", "A4", None], ["G4", None, "B4", "D5", None, "C5", "B4", None]] * 2
    for bar, r in enumerate(roots):
        b = bar * 4
        for k in range(8):
            t.add(b + k * 0.5, 0.4, hz(r), 0.5, "tri", attack=0.005, release=0.06)
        for k, n in enumerate(riff[bar]):
            if n:
                t.add(b + k * 0.5, 0.4, hz(n), 0.2, "pulse", attack=0.005, release=0.1)
        for beat in range(4):
            t.kick(b + beat, 0.8)
            t.hat(b + beat + 0.5, 0.22)
        t.snare(b + 1, 0.4); t.snare(b + 3, 0.4)
    return t


def music_boss():
    """144 BPM・8 小節。E の低いうなりと、下りるリフ"""
    t = Track(144, 8)
    roots = ["E2", "E2", "F2", "E2", "E2", "E2", "G2", "F2"]
    riffs = [["E4", "F4", "E4", "B3"], ["E4", "G4", "F4", "E4"], ["F4", "A4", "G4", "F4"], ["E4", "F4", "E4", "D4"]] * 2
    for bar, r in enumerate(roots):
        b = bar * 4
        for k in range(8):
            t.add(b + k * 0.5, 0.45, hz(r), 0.55, "saw", attack=0.005, release=0.05)
        for k, n in enumerate(riffs[bar]):
            t.add(b + k, 0.9, hz(n), 0.2, "pulse", attack=0.005, release=0.15)
            t.add(b + k, 0.9, hz(n) * 2, 0.08, "sq", attack=0.005, release=0.15)
        for beat in range(4):
            t.kick(b + beat, 0.95)
            t.hat(b + beat + 0.5, 0.25)
            t.hat(b + beat + 0.25, 0.12, 0.025)
        t.snare(b + 1, 0.5); t.snare(b + 3, 0.55)
    return t


def music_danger():
    """160 BPM・8 小節。トライトーンの警報のような脈動"""
    t = Track(160, 8)
    for bar in range(8):
        b = bar * 4
        r = "B2" if bar % 2 == 0 else "F3"
        for k in range(8):
            t.add(b + k * 0.5, 0.35, hz(r), 0.5, "tri", attack=0.003, release=0.04)
        for k in range(4):
            hi = "F5" if (k + bar) % 2 == 0 else "B4"
            t.add(b + k, 0.45, hz(hi), 0.2, "pulse", attack=0.003, release=0.1, vib=0.01)
        for beat in range(4):
            t.kick(b + beat, 0.85)
        t.hat(b + 0.5, 0.2); t.hat(b + 1.5, 0.2); t.hat(b + 2.5, 0.2); t.hat(b + 3.5, 0.2)
    return t


TRACKS = {"m_map": music_map, "m_battle": music_battle, "m_boss": music_boss, "m_danger": music_danger}


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "assets/music"
    os.makedirs(out, exist_ok=True)
    for name, fn in TRACKS.items():
        tr = fn()
        tr.save(os.path.join(out, name + ".wav"))
        print(f"{name:10s} {tr.n / SR:5.1f}s")


if __name__ == "__main__":
    main()
