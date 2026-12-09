"""HOME メニューでアプリにカーソルを合わせたときに鳴る短い曲 (3ds/assets/banner.wav) を作る。

usage: python -I make_banner_sound.py <出力 WAV (3ds/assets/banner.wav)>

このアプリのために作った曲 (約 2.9 秒)。木琴のような音のメロディに、ベース・和音・軽い打楽器を重ね、
最後にきらっと鳴らして終わる。HOME メニューのバナーの音は 3 秒ほどまでなので、それより短くしてある。
外部のライブラリは使わない (標準の math と wave だけ)。
"""
import math
import random
import struct
import sys
import wave

RATE = 22050
BPM = 172
EIGHTH = 60.0 / BPM / 2
LENGTH = 16 * EIGHTH + 0.1
N = int(LENGTH * RATE)
buf = [0.0] * N


def freq(midi):
    return 440.0 * 2 ** ((midi - 69) / 12.0)


def tone(midi, start, dur, vol, kind, decay):
    f = freq(midi)
    s0 = int(start * RATE)
    n = int((dur + decay * 3) * RATE)
    for i in range(n):
        k = s0 + i
        if k >= N:
            break
        t = i / RATE
        # 立ち上がりは速く、あとは減衰。音の長さを過ぎたら早めに消す
        env = min(1.0, t / 0.004) * math.exp(-t / decay)
        if t > dur:
            env *= math.exp(-(t - dur) / 0.03)
        ph = 2 * math.pi * f * t
        if kind == 'mallet':      # 木琴風: 基音 + 4 倍音 (すぐ消える)
            v = math.sin(ph) + 0.35 * math.sin(4 * ph) * math.exp(-t / 0.03) + 0.15 * math.sin(2 * ph)
        elif kind == 'bass':      # 丸いベース
            v = math.sin(ph) + 0.25 * math.sin(2 * ph)
        elif kind == 'pad':       # やわらかい和音
            v = math.sin(ph) * (0.6 + 0.4 * math.sin(2 * math.pi * 5 * t))
        else:                     # きらきら (鈴)
            v = math.sin(ph) + 0.4 * math.sin(2.76 * ph)
        buf[k] += vol * env * v


def noise(start, dur, vol, decay, color):
    rnd = random.Random(int(start * 1000))
    s0 = int(start * RATE)
    prev = 0.0
    for i in range(int(dur * RATE)):
        k = s0 + i
        if k >= N:
            break
        t = i / RATE
        x = rnd.uniform(-1, 1)
        prev = prev + color * (x - prev)          # color が小さいほどこもった音
        buf[k] += vol * math.exp(-t / decay) * (x - prev if color > 0.5 else prev)


def kick(start, vol):
    s0 = int(start * RATE)
    ph = 0.0
    for i in range(int(0.12 * RATE)):
        k = s0 + i
        if k >= N:
            break
        t = i / RATE
        ph += 2 * math.pi * (55 + 90 * math.exp(-t / 0.02)) / RATE
        buf[k] += vol * math.exp(-t / 0.05) * math.sin(ph)


# メロディ (MIDI 番号, 8 分音符いくつ分)
melody = [(79, 1), (76, 1), (79, 1), (84, 1), (83, 1), (79, 1), (81, 2),
          (77, 1), (81, 1), (84, 1), (88, 1), (86, 1), (84, 3)]
t = 0.0
for note, n in melody:
    tone(note, t, n * EIGHTH * 0.9, 0.30, 'mallet', 0.22 if n < 3 else 0.5)
    tone(note - 12, t, n * EIGHTH * 0.9, 0.08, 'mallet', 0.15)
    t += n * EIGHTH

# ベースと和音 (C → Am → F → G → C)
prog = [(48, [60, 64, 67], 4), (45, [60, 64, 69], 4), (41, [60, 65, 69], 4), (43, [59, 62, 67], 2), (48, [60, 64, 67], 2)]
t = 0.0
for bass, chord, n in prog:
    for j in range(n):
        tone(bass if j % 2 == 0 else bass + 12, t + j * EIGHTH, EIGHTH * 0.8, 0.22, 'bass', 0.18)
    for c in chord:
        tone(c, t, n * EIGHTH, 0.035, 'pad', 0.6)
    t += n * EIGHTH

# 打楽器: 拍の頭にキック、8 分ごとに軽いハイハット、2・4 拍にクラップ
for j in range(16):
    s = j * EIGHTH
    noise(s, 0.04, 0.05 if j % 2 else 0.08, 0.012, 0.9)
    if j % 4 == 0 and j < 14:
        kick(s, 0.35)
    if j % 4 == 2:
        noise(s, 0.12, 0.12, 0.04, 0.9)

# 最後のきらきら (上がっていく分散和音)
for j, m in enumerate([96, 100, 103, 108]):
    tone(m, 13 * EIGHTH + j * 0.045, 0.3, 0.07, 'bell', 0.25)

# 音量をそろえ、最後をなめらかに消す
peak = max(abs(v) for v in buf) or 1.0
fade = int(0.08 * RATE)
out = []
for i, v in enumerate(buf):
    g = 0.7 / peak
    if i > N - fade:
        g *= (N - i) / fade
    out.append(int(max(-1.0, min(1.0, v * g)) * 32767))

with wave.open(sys.argv[1], 'wb') as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(struct.pack('<%dh' % len(out), *out))
print(sys.argv[1], '%.2f 秒' % (N / RATE))
