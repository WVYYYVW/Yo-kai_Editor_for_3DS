"""CIA 用のアイコン (48x48) ・バナー画像 (256x128) ・バナー音 (無音の WAV) を作る。
ゲームの絵は使わず、図形と文字だけで描くオリジナルの絵。

usage: python make_assets.py <出力フォルダ (3ds/assets)> [日本語フォントのパス]
"""
import math
import os
import struct
import sys
import wave

from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
font_path = sys.argv[2] if len(sys.argv) > 2 else 'C:/Windows/Fonts/meiryob.ttc'
os.makedirs(out, exist_ok=True)

RED, RED_DARK, GOLD, CREAM, INK, WHITE = (217, 58, 38), (142, 30, 18), (242, 177, 27), (255, 244, 220), (59, 36, 24), (255, 255, 255)


def emblem(d, cx, cy, r):
    """時計の文字盤を思わせる丸い印 (アプリ内の ui::Gfx::emblem と同じ形)"""
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=INK)
    r1 = r * 0.92
    d.ellipse((cx - r1, cy - r1, cx + r1, cy + r1), fill=GOLD)
    r2 = r * 0.80
    d.ellipse((cx - r2, cy - r2, cx + r2, cy + r2), fill=CREAM)
    for i in range(12):
        a = i * math.pi / 6
        d.line((cx + math.cos(a) * r * 0.62, cy + math.sin(a) * r * 0.62, cx + math.cos(a) * r * 0.74, cy + math.sin(a) * r * 0.74),
               fill=INK, width=max(1, int(r / 12)))
    r3 = r * 0.34
    d.ellipse((cx - r3, cy - r3, cx + r3, cy + r3), fill=RED)
    r4 = r3 * 0.7
    d.ellipse((cx - r4, cy - r4, cx + r4, cy + r4), fill=WHITE)
    r5 = r3 * 0.45
    d.ellipse((cx - r5, cy - r5, cx + r5, cy + r5), fill=RED)


# アイコン 48x48 (大きく描いてから縮める)
S = 4
icon = Image.new('RGBA', (48 * S, 48 * S), (0, 0, 0, 0))
d = ImageDraw.Draw(icon)
d.rounded_rectangle((0, 0, 48 * S - 1, 48 * S - 1), radius=10 * S, fill=RED, outline=INK, width=2 * S)
emblem(d, 24 * S, 22 * S, 16 * S)
d.rectangle((6 * S, 38 * S, 42 * S, 44 * S), fill=GOLD)
icon.resize((48, 48), Image.LANCZOS).save(os.path.join(out, 'icon.png'))

# バナー 256x128
banner = Image.new('RGBA', (256 * 2, 128 * 2), CREAM + (255,))
d = ImageDraw.Draw(banner)
for x in range(-256, 512, 48):
    d.line((x, 256, x + 256, 0), fill=(247, 230, 196), width=12)
d.rectangle((0, 0, 512, 56), fill=RED)
d.rectangle((0, 56, 512, 62), fill=RED_DARK)
d.rectangle((0, 62, 512, 66), fill=GOLD)
emblem(d, 96, 160, 70)
font_big = ImageFont.truetype(font_path, 44)
font_small = ImageFont.truetype(font_path, 26)
d.text((256, 28), 'YO-KAI SAVE EDITOR', font=font_small, fill=WHITE, anchor='mm')
d.text((330, 140), '妖怪ウォッチ', font=font_big, fill=INK, anchor='mm')
d.text((330, 196), 'セーブエディタ', font=font_big, fill=RED, anchor='mm')
banner.resize((256, 128), Image.LANCZOS).save(os.path.join(out, 'banner.png'))

# バナー音 (0.5 秒の無音)
with wave.open(os.path.join(out, 'banner.wav'), 'wb') as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(22050)
    w.writeframes(b'\0\0' * 11025)
print('ok')
