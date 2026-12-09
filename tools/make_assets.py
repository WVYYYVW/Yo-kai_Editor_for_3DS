"""CIA 用のアイコン (48x48) とバナー画像 (256x128) を作る。絵は assets/src/icon_source.png から作る。
(バナーの音は tools/make_banner_sound.py で作る)

usage: python make_assets.py <出力フォルダ (3ds/assets)> [使わない (前の版の日本語フォント)] [Ubuntu フォントのフォルダ]
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
os.makedirs(out, exist_ok=True)


# アイコンの元の絵 (assets/src/icon_source.png)。キャラクターの全身が入るように切り抜く
SRC = os.path.join(out, 'src', 'icon_source.png')
CROP = (0, 6, 249, 255)   # 顔が真ん中に来る正方形 (元の絵は 249x264)
picture = Image.open(SRC).convert('RGB').crop(CROP)

# アイコン 48x48
picture.resize((48, 48), Image.LANCZOS).save(os.path.join(out, 'icon.png'))

# バナー 256x128 (HOME メニューの上画面に出る絵)。暗い無地に、左に絵、右に英字の題字と赤い細線
# 題字のフォントは Ubuntu (Ubuntu Font Licence)。2 倍の大きさで描いて縮める
LATIN = sys.argv[3] if len(sys.argv) > 3 else '/usr/share/fonts/truetype/ubuntu/'
BG_TOP, BG_BOTTOM, EDGE, INK, INK_SOFT, ACCENT = (24, 27, 33), (12, 14, 17), (52, 57, 67), (232, 234, 237), (138, 144, 154), (229, 72, 77)
W2, H2 = 512, 256
banner = Image.new('RGBA', (W2, H2))
px = banner.load()
for y in range(H2):
    for x in range(W2):
        k = min(1.0, (y / H2) * 0.75 + (x / W2) * 0.25)
        px[x, y] = tuple(int(a + (b - a) * k) for a, b in zip(BG_TOP, BG_BOTTOM)) + (255,)
d = ImageDraw.Draw(banner)
# 絵: 角の小さい四角に入れ、細い線で囲む
SIDE = 176
pic = picture.resize((SIDE, SIDE), Image.LANCZOS)
mask = Image.new('L', pic.size, 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, SIDE - 1, SIDE - 1), radius=12, fill=255)
PX, PY = 36, (H2 - SIDE) // 2
banner.paste(pic, (PX, PY), mask)
d.rounded_rectangle((PX - 1, PY - 1, PX + SIDE, PY + SIDE), radius=13, outline=EDGE, width=2)
# 題字
f_title = ImageFont.truetype(os.path.join(LATIN, 'Ubuntu-M.ttf'), 50)


def fit(name, size, text, width):
    """幅に収まるまで文字を小さくする"""
    while size > 8:
        f = ImageFont.truetype(os.path.join(LATIN, name), size)
        if d.textlength(text, font=f) <= width:
            return f
        size -= 1
    return f


def spaced(x, y, text, font, fill, track):
    for ch in text:
        d.text((x, y), ch, font=font, fill=fill)
        x += d.textlength(ch, font=font) + track


TX = 250
d.rectangle((TX, 70, TX + 3, 150), fill=ACCENT)
spaced(TX + 18, 62, 'YO-KAI', f_title, INK, 4)
spaced(TX + 18, 112, 'EDITOR', f_title, INK, 4)
SUB, SMALL = 'Save editor', 'YO-KAI WATCH 2 / 3 / Blasters'
d.text((TX + 18, 176), SUB, font=fit('Ubuntu-L.ttf', 22, SUB, W2 - TX - 36), fill=INK_SOFT)
d.text((TX + 18, 204), SMALL, font=fit('Ubuntu-R.ttf', 17, SMALL, W2 - TX - 36), fill=INK_SOFT)
banner.resize((256, 128), Image.LANCZOS).save(os.path.join(out, 'banner.png'))
print('ok')
