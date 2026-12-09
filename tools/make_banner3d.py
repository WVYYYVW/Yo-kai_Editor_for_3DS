"""HOME メニューでアプリを選んだときに上画面に出る「動くバナー」の元 (glTF) を作る。

3DS の動くバナーは 3D モデル (CGFX) で、モデルに付けた動きが繰り返し再生される。
ここでは板 (四角形) に絵を貼って並べ、板ごとに「位置・回転・大きさ」だけを動かす
(骨で変形させる動きは実機の HOME メニューが固まることがあるため使わない)。

  背景      : 赤い見出し帯とクリーム色の地 (動かない)
  キャラクター: ふわふわ上下に揺れ、少し左右に傾く
  題名      : ゆっくり大きく・小さく (脈打つ)
  きらきら   : 3 つの星が回りながら出たり消えたり

作ったものは pycgfx (https://github.com/skyfloogle/pycgfx, MIT) で CGFX に変換し、
bannertool の -ci で使う (README の「動くバナー」を参照)。

usage: python make_banner3d.py <assets フォルダ> [日本語フォントのパス] [--preview out.gif]
"""
import json
import math
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

argv = sys.argv[1:]
preview = None
if '--preview' in argv:
    k = argv.index('--preview')
    preview = argv[k + 1]
    del argv[k:k + 2]
assets = argv[0]
font_path = argv[1] if len(argv) > 1 else 'C:/Windows/Fonts/meiryob.ttc'
out = os.path.join(assets, 'banner3d')
os.makedirs(out, exist_ok=True)

RED, RED_DARK, GOLD, CREAM, INK, WHITE = (217, 58, 38), (142, 30, 18), (242, 177, 27), (255, 244, 220), (59, 36, 24), (255, 255, 255)

# 大きさと位置は、bannertool が静止画のバナーに使う板 (横 26 × 縦 13、x -13〜13、y -7.5〜5.5、z=0) に合わせる。
# HOME メニューでバナーが出る範囲はここで、これより大きいと画面からはみ出して表示が崩れる。
# (カメラは z=44.786 から縦 30 度で見るので、z=0 では 1 単位 ≒ 10 ピクセル)
PANEL_W, PANEL_H, CENTER_Y = 26.0, 13.0, -1.0
HEADER = 2.6                  # 上の赤い帯の高さ (単位)
BODY_Y = CENTER_Y - HEADER / 2   # 帯の下の部分の真ん中
LOOP = 2.4          # 動きの 1 周 (秒)
STEPS = 24          # 1 周あたりのキーの数 (間は直線でつなぐ)

# ---- 絵 (テクスチャ。3DS の決まりで辺は 2 の累乗、256 以下) ---------------------------------------
font = lambda size: ImageFont.truetype(font_path, size)

# 背景: 26×13 の板に貼る 2:1 の絵 (512x256 で描いて 256x128 に縮める)
hp = int(512 * HEADER / PANEL_W)     # 帯の高さ (ピクセル)
bg = Image.new('RGB', (512, 256), CREAM)
d = ImageDraw.Draw(bg)
for x in range(-256, 512, 40):
    d.line((x, 256, x + 256, 0), fill=(247, 230, 196), width=12)
d.rectangle((0, 0, 512, hp - 8), fill=RED)
d.rectangle((0, hp - 8, 512, hp - 3), fill=RED_DARK)
d.rectangle((0, hp - 3, 512, hp), fill=GOLD)
d.text((256, (hp - 8) // 2), 'YO-KAI SAVE EDITOR', font=font(30), fill=WHITE, anchor='mm')
d.rectangle((0, 0, 511, 255), outline=INK, width=4)
bg.resize((256, 128), Image.LANCZOS).save(os.path.join(out, 'bg.png'))

# キャラクター: 角を丸めて縁取り
src = Image.open(os.path.join(assets, 'src', 'icon_source.png')).convert('RGB').crop((20, 0, 310, 290))
S = 512
chara = Image.new('RGBA', (S, S), (0, 0, 0, 0))
ImageDraw.Draw(chara).rounded_rectangle((0, 0, S - 1, S - 1), radius=64, fill=INK + (255,))
inner = src.resize((S - 28, S - 28), Image.LANCZOS)
mask = Image.new('L', inner.size, 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, inner.width - 1, inner.height - 1), radius=52, fill=255)
chara.paste(inner, (14, 14), mask)
chara.resize((128, 128), Image.LANCZOS).save(os.path.join(out, 'chara.png'))

# 題名: 透明の地に 2 行
title = Image.new('RGBA', (1024, 512), (0, 0, 0, 0))
d = ImageDraw.Draw(title)
for dx, dy in [(-6, 0), (6, 0), (0, -6), (0, 6), (-4, -4), (4, 4), (-4, 4), (4, -4)]:   # 白い縁取り
    d.text((512 + dx, 150 + dy), '妖怪ウォッチ', font=font(150), fill=WHITE, anchor='mm')
    d.text((512 + dx, 360 + dy), 'セーブエディタ', font=font(150), fill=WHITE, anchor='mm')
d.text((512, 150), '妖怪ウォッチ', font=font(150), fill=INK, anchor='mm')
d.text((512, 360), 'セーブエディタ', font=font(150), fill=RED, anchor='mm')
title.resize((256, 128), Image.LANCZOS).save(os.path.join(out, 'title.png'))

# きらきら (4 本の光の星)
st = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
d = ImageDraw.Draw(st)
c = 128
pts = []
for i in range(8):
    a = i * math.pi / 4 - math.pi / 2
    r = 124 if i % 2 == 0 else 30
    pts.append((c + math.cos(a) * r, c + math.sin(a) * r))
d.polygon(pts, fill=GOLD + (255,), outline=WHITE + (255,))
d.ellipse((c - 26, c - 26, c + 26, c + 26), fill=WHITE + (255,))
st.resize((32, 32), Image.LANCZOS).save(os.path.join(out, 'star.png'))

# ---- 動き -------------------------------------------------------------------------------------
times = [LOOP * i / STEPS for i in range(STEPS + 1)]


def quat_z(deg):
    a = math.radians(deg) / 2
    return [0.0, 0.0, math.sin(a), math.cos(a)]


def chara_t(t):
    p = 2 * math.pi * t / LOOP
    return [-7.4, BODY_Y + 0.3 * math.sin(p), 0.3]


def chara_r(t):
    return quat_z(3.0 * math.sin(2 * math.pi * t / LOOP + math.pi / 2))


def title_s(t):
    k = 1.0 + 0.04 * math.sin(2 * math.pi * t / LOOP * 2)    # 1 周に 2 回
    return [k, k, 1.0]


STARS = [(-11.6, 2.2, 0.0), (-3.0, 1.6, 1 / 3), (-3.4, -6.4, 2 / 3)]   # 板の中心からの位置と、ずらす割合


def star_s(phase):
    def f(t):
        u = (t / LOOP + phase) % 1.0
        k = max(0.0, math.sin(2 * math.pi * u)) * 1.1       # 半周だけ見える
        k = max(k, 0.001)                                    # 0 だと行列が壊れるので、ごく小さく
        return [k, k, 1.0]
    return f


def star_r(phase):
    return lambda t: quat_z(-360.0 * ((t / LOOP + phase) % 1.0))


# ---- glTF を組み立てる --------------------------------------------------------------------------
blob = bytearray()
accessors, views = [], []


def add(data_bytes, comp, count, typ, target=None, minmax=None):
    while len(blob) % 4:
        blob.append(0)
    views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data_bytes)})
    if target:
        views[-1]['target'] = target
    blob.extend(data_bytes)
    acc = {'bufferView': len(views) - 1, 'componentType': comp, 'count': count, 'type': typ}
    if minmax:
        acc['min'], acc['max'] = minmax
    accessors.append(acc)
    return len(accessors) - 1


FLOAT, USHORT = 5126, 5123


def quad(w, h):
    """中心が原点、手前 (+z) を向いた w×h の板"""
    x, y = w / 2, h / 2
    pos = [-x, -y, 0, x, -y, 0, x, y, 0, -x, y, 0]
    nrm = [0, 0, 1] * 4
    uv = [0, 1, 1, 1, 1, 0, 0, 0]          # glTF の UV は上が v=0
    idx = [0, 1, 2, 0, 2, 3]
    p = add(struct.pack('<12f', *pos), FLOAT, 4, 'VEC3', 34962, ([-x, -y, 0], [x, y, 0]))
    n = add(struct.pack('<12f', *nrm), FLOAT, 4, 'VEC3', 34962)
    u = add(struct.pack('<8f', *uv), FLOAT, 4, 'VEC2', 34962)
    i = add(struct.pack('<6H', *idx), USHORT, 6, 'SCALAR', 34963)
    return {'attributes': {'POSITION': p, 'NORMAL': n, 'TEXCOORD_0': u}, 'indices': i}


CHARA, TITLE_W, STAR = 9.0, 13.6, 2.4
TITLE_POS = [5.8, BODY_Y]
images = ['bg.png', 'chara.png', 'title.png', 'star.png']
materials = [
    {'name': 'bg', 'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': 0, 'roughnessFactor': 1}},
    {'name': 'chara', 'alphaMode': 'BLEND', 'pbrMetallicRoughness': {'baseColorTexture': {'index': 1}, 'metallicFactor': 0, 'roughnessFactor': 1}},
    {'name': 'title', 'alphaMode': 'BLEND', 'pbrMetallicRoughness': {'baseColorTexture': {'index': 2}, 'metallicFactor': 0, 'roughnessFactor': 1}},
    {'name': 'star', 'alphaMode': 'BLEND', 'pbrMetallicRoughness': {'baseColorTexture': {'index': 3}, 'metallicFactor': 0, 'roughnessFactor': 1}},
]
meshes = [
    {'name': 'bg', 'primitives': [dict(quad(PANEL_W, PANEL_H), material=0)]},
    {'name': 'chara', 'primitives': [dict(quad(CHARA, CHARA), material=1)]},
    {'name': 'title', 'primitives': [dict(quad(TITLE_W, TITLE_W / 2), material=2)]},
    {'name': 'star', 'primitives': [dict(quad(STAR, STAR), material=3)]},
]
nodes = [
    {'name': 'root', 'children': [1, 2, 3, 4, 5, 6]},
    {'name': 'bg', 'mesh': 0, 'translation': [0, CENTER_Y, 0]},
    {'name': 'chara', 'mesh': 1, 'translation': chara_t(0)},
    {'name': 'title', 'mesh': 2, 'translation': TITLE_POS + [0.4]},
]
for k, (sx, sy, ph) in enumerate(STARS):
    nodes.append({'name': 'star%d' % k, 'mesh': 3, 'translation': [sx, CENTER_Y + sy, 0.5 + 0.05 * k]})

# 動きのキー
t_acc = add(struct.pack('<%df' % len(times), *times), FLOAT, len(times), 'SCALAR', None, ([0.0], [LOOP]))


def track(fn, n):
    vals = [v for t in times for v in fn(t)]
    return add(struct.pack('<%df' % len(vals), *vals), FLOAT, len(times), 'VEC%d' % n)


samplers, channels = [], []


def anim(node, path, fn, n):
    samplers.append({'input': t_acc, 'output': track(fn, n), 'interpolation': 'LINEAR'})
    channels.append({'sampler': len(samplers) - 1, 'target': {'node': node, 'path': path}})


anim(2, 'translation', chara_t, 3)
anim(2, 'rotation', chara_r, 4)
anim(3, 'scale', title_s, 3)
for k, (_, _, ph) in enumerate(STARS):
    anim(4 + k, 'scale', star_s(ph), 3)
    anim(4 + k, 'rotation', star_r(ph), 4)

gltf = {
    'asset': {'version': '2.0', 'generator': 'yw2edit3ds make_banner3d.py'},
    'scene': 0,
    'scenes': [{'nodes': [0]}],
    'nodes': nodes,
    'meshes': meshes,
    'materials': materials,
    'images': [{'uri': u, 'name': u.split('.')[0]} for u in images],
    'samplers': [{'magFilter': 9729, 'minFilter': 9729, 'wrapS': 33071, 'wrapT': 33071}],
    'textures': [{'source': i, 'sampler': 0} for i in range(len(images))],
    'buffers': [{'uri': 'banner.bin', 'byteLength': len(blob)}],
    'bufferViews': views,
    'accessors': accessors,
    'animations': [{'name': 'loop', 'samplers': samplers, 'channels': channels}],
}
open(os.path.join(out, 'banner.bin'), 'wb').write(bytes(blob))
with open(os.path.join(out, 'banner.gltf'), 'w', encoding='utf-8') as f:
    json.dump(gltf, f, indent=1)
print('ok:', os.path.join(out, 'banner.gltf'))

# ---- 確認用: 動きを 2D で描いた GIF (実機の見え方の目安。遠近は無視) -----------------------------------
if preview:
    PX = 10   # 1 単位のピクセル数

    def place(canvas, img, w, h, pos, rot_deg=0.0, scale=(1, 1)):
        iw, ih = max(1, int(w * PX * scale[0])), max(1, int(h * PX * scale[1]))
        im = img.convert('RGBA').resize((iw, ih), Image.LANCZOS)
        if rot_deg:
            im = im.rotate(rot_deg, resample=Image.BICUBIC, expand=True)
        cx = 200 + pos[0] * PX
        cy = 120 - (pos[1] - 1.0) * PX          # カメラの高さ y=1 が画面の真ん中
        canvas.alpha_composite(im, (int(cx - im.width / 2), int(cy - im.height / 2)))

    frames = []
    big_bg = bg.resize((int(PANEL_W * PX), int(PANEL_H * PX)), Image.LANCZOS).convert('RGBA')
    for i in range(48):
        t = LOOP * i / 48
        cv = Image.new('RGBA', (400, 240), (205, 205, 205, 255))      # まわりは HOME メニューの地の色の目安
        place(cv, big_bg, PANEL_W, PANEL_H, [0, CENTER_Y])
        q = chara_r(t)
        place(cv, chara, CHARA, CHARA, chara_t(t), math.degrees(2 * math.atan2(q[2], q[3])))
        place(cv, title, TITLE_W, TITLE_W / 2, TITLE_POS, 0, title_s(t))
        for (sx, sy, ph) in STARS:
            s = star_s(ph)(t)
            if s[0] > 0.01:
                qs = star_r(ph)(t)
                place(cv, st, STAR, STAR, [sx, CENTER_Y + sy], math.degrees(2 * math.atan2(qs[2], qs[3])), s)
        frames.append(cv.convert('RGB'))
    frames[0].save(preview, save_all=True, append_images=frames[1:], duration=int(LOOP * 1000 / 48), loop=0)
    print('preview:', preview)
