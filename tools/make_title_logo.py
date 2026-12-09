"""タイトル画面の題字「妖怪ウォッチ / セーブエディタ」の絵を作る。

usage: python -I make_title_logo.py <MochiyPopOne-Regular.ttf> <出力 PNG (3ds/assets/title_logo.png)>
その後 3DS 用に変換する (devkitPro の tex3ds):
  tex3ds -f rgba8 -z auto -o 3ds/romfs/gfx/title.t3x 3ds/assets/title_logo.png

フォント: Mochiy Pop One (SIL Open Font License 1.1、https://github.com/google/fonts/tree/main/ofl/mochiypopone)
アプリには絵だけを入れ、フォントのファイルは入れない (ライセンス文は 3ds/assets/fonts/OFL.txt)。
"""
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ttf, out = sys.argv[1], sys.argv[2]
W, H = 384, 94


def layer(text, size, y, fill_top, fill_bottom, stroke, stroke_w, canvas):
    font = ImageFont.truetype(ttf, size)
    d = ImageDraw.Draw(Image.new('L', (1, 1)))
    l, t, r, b = d.textbbox((0, 0), text, font=font, stroke_width=stroke_w)
    x = (W - (r - l)) // 2 - l
    # 影 (右下に少しずらしてぼかす)
    sh = Image.new('L', (W, H), 0)
    ImageDraw.Draw(sh).text((x + 3, y + 4), text, font=font, fill=255, stroke_width=stroke_w, stroke_fill=255)
    sh = sh.filter(ImageFilter.GaussianBlur(2))
    canvas.alpha_composite(Image.merge('RGBA', [Image.new('L', (W, H), 0)] * 3 + [sh.point(lambda v: v * 150 // 255)]))
    # 縁取り
    edge = Image.new('L', (W, H), 0)
    ImageDraw.Draw(edge).text((x, y), text, font=font, fill=255, stroke_width=stroke_w, stroke_fill=255)
    canvas.alpha_composite(Image.merge('RGBA', [Image.new('L', (W, H), c) for c in stroke] + [edge]))
    # 文字 (上から下へのグラデーション)
    mask = Image.new('L', (W, H), 0)
    ImageDraw.Draw(mask).text((x, y), text, font=font, fill=255)
    grad = Image.new('RGBA', (W, H))
    top, bottom = y + t, y + b
    px = grad.load()
    for yy in range(H):
        k = min(1.0, max(0.0, (yy - top) / max(1, bottom - top)))
        c = tuple(int(a + (b2 - a) * k) for a, b2 in zip(fill_top, fill_bottom)) + (255,)
        for xx in range(W):
            px[xx, yy] = c
    grad.putalpha(mask)
    canvas.alpha_composite(grad)


img = Image.new('RGBA', (W, H), (0, 0, 0, 0))
layer('妖怪ウォッチ', 40, 0, (255, 236, 130), (242, 150, 10), (90, 18, 6), 4, img)
layer('セーブエディタ', 28, 50, (255, 255, 255), (255, 214, 200), (200, 40, 26), 3, img)
img.save(out)
print(out, img.size)
