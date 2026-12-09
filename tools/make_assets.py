"""CIA 用のアイコン (48x48) ・バナー画像 (256x128) ・バナー音 (無音の WAV) を作る。
アイコンとバナーの絵は assets/src/icon_source.png から作る。

usage: python make_assets.py <出力フォルダ (3ds/assets)> [日本語フォントのパス]
"""
import os
import struct
import sys
import wave

from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
font_path = sys.argv[2] if len(sys.argv) > 2 else 'C:/Windows/Fonts/meiryob.ttc'
os.makedirs(out, exist_ok=True)

RED, RED_DARK, GOLD, CREAM, INK, WHITE = (217, 58, 38), (142, 30, 18), (242, 177, 27), (255, 244, 220), (59, 36, 24), (255, 255, 255)


# アイコンの元の絵 (assets/src/icon_source.png)。キャラクターの全身が入るように切り抜く
SRC = os.path.join(out, 'src', 'icon_source.png')
CROP = (20, 0, 310, 290)
picture = Image.open(SRC).convert('RGB').crop(CROP)

# アイコン 48x48
picture.resize((48, 48), Image.LANCZOS).save(os.path.join(out, 'icon.png'))

# バナー 256x128
banner = Image.new('RGBA', (256 * 2, 128 * 2), CREAM + (255,))
d = ImageDraw.Draw(banner)
for x in range(-256, 512, 48):
    d.line((x, 256, x + 256, 0), fill=(247, 230, 196), width=12)
d.rectangle((0, 0, 512, 56), fill=RED)
d.rectangle((0, 56, 512, 62), fill=RED_DARK)
d.rectangle((0, 62, 512, 66), fill=GOLD)
# 左に元の絵を、縁取りした角丸の枠で置く
pic = picture.resize((180, 180), Image.LANCZOS)
mask = Image.new('L', pic.size, 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, 179, 179), radius=22, fill=255)
d.rounded_rectangle((12, 70, 202, 250), radius=26, fill=INK)
banner.paste(pic, (17, 70 + 5 - 0), mask)
font_big = ImageFont.truetype(font_path, 40)
font_small = ImageFont.truetype(font_path, 26)
d.text((256, 28), 'YO-KAI SAVE EDITOR', font=font_small, fill=WHITE, anchor='mm')
d.text((360, 140), '妖怪ウォッチ', font=font_big, fill=INK, anchor='mm')
d.text((360, 196), 'セーブエディタ', font=font_big, fill=RED, anchor='mm')
banner.resize((256, 128), Image.LANCZOS).save(os.path.join(out, 'banner.png'))

# バナー音 (0.5 秒の無音)
with wave.open(os.path.join(out, 'banner.wav'), 'wb') as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(22050)
    w.writeframes(b'\0\0' * 11025)
print('ok')
