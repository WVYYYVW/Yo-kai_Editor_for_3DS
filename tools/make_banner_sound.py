"""HOME メニューでアプリにカーソルを合わせたときに鳴る短い曲 (3ds/assets/banner.wav) を作る。

usage: python -I make_banner_sound.py <出力 WAV (3ds/assets/banner.wav)>

このアプリのために作った、静かでミニマルな曲 (約 1.9 秒)。やわらかい和音 (Cmaj9) が広がる上で、
鈴のような音が分散和音を上がっていき、こだまして消える。打楽器は入れない。
HOME メニューのバナーの音は、ステレオ・16 ビット・44.1 kHz・3 秒未満にする (モノラルや低いサンプリング周波数だと
HOME メニューで鳴らないことがある。bannertool は WAV の中身をそのまま CWAV に入れるだけで変換しない)。
外部のライブラリは使わない (標準の math と wave だけ)。
長さは 1.9 秒にとどめる。2.8 秒 (WAV で約 490 KB) にしたら、アプリを閉じたときに HOME メニューが
「ソフトを終了しています」のまま止まった。バナーの音は変換されずにそのまま入るので、長さがそのまま大きさになる。
"""
import math
import struct
import sys
import wave

RATE = 44100
LENGTH = 1.9
N = int(LENGTH * RATE)
dry = [0.0] * N


def freq(midi):
    return 440.0 * 2 ** ((midi - 69) / 12.0)


def bell(midi, start, vol, decay=0.7):
    """やわらかい鈴の音 (FM: 変調を少しだけかけ、すぐ丸くなる)"""
    f = freq(midi)
    s0 = int(start * RATE)
    for i in range(int(decay * 4 * RATE)):
        k = s0 + i
        if k >= N:
            break
        t = i / RATE
        env = min(1.0, t / 0.006) * math.exp(-t / decay)
        mod = 1.2 * math.exp(-t / 0.15) * math.sin(2 * math.pi * f * 2 * t)
        dry[k] += vol * env * math.sin(2 * math.pi * f * t + mod)


def pad(midis, start, dur, vol):
    """ゆっくりふくらんで消える和音 (少しずらした 2 つの正弦波で厚みを出す)"""
    s0 = int(start * RATE)
    for i in range(int(dur * RATE)):
        k = s0 + i
        if k >= N:
            break
        t = i / RATE
        env = min(1.0, t / 0.5) * min(1.0, (dur - t) / 0.9)
        v = 0.0
        for m in midis:
            f = freq(m)
            v += math.sin(2 * math.pi * f * t) + 0.5 * math.sin(2 * math.pi * f * 1.003 * t)
        dry[k] += vol * env * v / len(midis)


# 和音: Cmaj9 (C3・G3・B3・D4・E4) と、低い C
pad([48, 55, 59, 62, 64], 0.0, LENGTH, 0.16)
pad([36], 0.0, 1.2, 0.10)

# 鈴: C5 → G5 → D6 → E6 と上がり、B5 で一息つき、最後に高い G6
for midi, t, v in [(72, 0.05, 0.30), (79, 0.27, 0.26), (86, 0.49, 0.24), (88, 0.71, 0.24),
                   (83, 0.95, 0.18), (91, 1.15, 0.16)]:
    bell(midi, t, v)

# こだま (0.23 秒ごとに小さくなって 3 回。右・左・右と交互に返す)
left, right = dry[:], dry[:]
for n, g in [(1, 0.32), (2, 0.14), (3, 0.06)]:
    d = int(0.23 * n * RATE)
    gl, gr = (g * 0.4, g) if n % 2 else (g, g * 0.4)
    for i in range(d, N):
        left[i] += gl * dry[i - d]
        right[i] += gr * dry[i - d]

# 音量をそろえ、最後をなめらかに消す
peak = max(max(abs(v) for v in left), max(abs(v) for v in right)) or 1.0
fade = int(0.4 * RATE)
pcm = []
for i in range(N):
    g = 0.6 / peak
    if i > N - fade:
        g *= ((N - i) / fade) ** 2
    for v in (left[i], right[i]):
        pcm.append(int(max(-1.0, min(1.0, v * g)) * 32767))

with wave.open(sys.argv[1], 'wb') as w:
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(struct.pack('<%dh' % len(pcm), *pcm))
print(sys.argv[1], '%.2f s' % (N / RATE))
