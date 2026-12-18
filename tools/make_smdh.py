"""3DS のアイコンファイル (SMDH) を作る。タイトルは UTF-16 で入れるので、日本語でも文字化けしない
(Windows でコマンドラインのツールに日本語を渡すと文字コードが崩れることがあるため、ここで作っておく)。

usage: python make_smdh.py <icon.png 48x48> <出力 .smdh>
       python make_smdh.py --yw2 <icon.png 48x48> <出力 .smdh>   (妖怪ウォッチ2 専用版: 名前・説明を変え、右下に「2」の印を付ける)
       python make_smdh.py --dump <.smdh> <出力 .png>     (確認用: 中の大きいアイコンを PNG に戻す)
"""
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

TITLE = '妖怪ウォッチ セーブエディタ'
DESCRIPTION = '妖怪ウォッチ2・3・バスターズのセーブを 3DS 上で編集'
PUBLISHER = 'WVYYYVW'
BADGE = ''


def morton(x, y):
    """8x8 タイルの中の位置 (3DS の画像の並び)"""
    m = 0
    for i in range(3):
        m |= ((x >> i) & 1) << (2 * i)
        m |= ((y >> i) & 1) << (2 * i + 1)
    return m


def tiled_rgb565(img, size):
    img = img.convert('RGBA').resize((size, size), Image.LANCZOS)
    px = img.load()
    out = [0] * (size * size)
    for y in range(size):
        for x in range(size):
            r, g, b, a = px[x, y]
            # 透明な所は白地に重ねる (SMDH のアイコンは透明を持たない)
            r = (r * a + 255 * (255 - a)) // 255
            g = (g * a + 255 * (255 - a)) // 255
            b = (b * a + 255 * (255 - a)) // 255
            tile = (y // 8) * (size // 8) + (x // 8)
            out[tile * 64 + morton(x % 8, y % 8)] = (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)
    return struct.pack('<%dH' % len(out), *out)


def utf16(s, nbytes):
    b = s.encode('utf-16-le')[: nbytes - 2]
    return b + b'\0' * (nbytes - len(b))


def badge(img, text):
    """アイコンの右下に、赤い丸と白い字の印を付ける (専用版を HOME メニューで見分けるため)"""
    img = img.convert('RGBA').resize((48, 48), Image.LANCZOS)
    d = ImageDraw.Draw(img)
    d.ellipse((27, 27, 47, 47), fill=(208, 31, 43, 255), outline=(255, 255, 255, 255), width=2)
    try:
        font = ImageFont.truetype('arialbd.ttf', 15)
    except OSError:
        font = ImageFont.load_default()
    d.text((37, 37.5), text, fill=(255, 255, 255, 255), font=font, anchor='mm')
    return img


def make(png, out):
    data = bytearray(b'SMDH' + struct.pack('<HH', 0, 0))
    for _ in range(16):                       # 16 言語ぶん、同じ文字を入れる
        data += utf16(TITLE, 0x80) + utf16(DESCRIPTION, 0x100) + utf16(PUBLISHER, 0x80)
    data += b'\0' * 0x10                      # 年齢制限 (なし)
    data += struct.pack('<I', 0x7FFFFFFF)     # 地域: すべて
    data += b'\0' * 0x0C                      # すれちがい通信の ID
    data += struct.pack('<I', 0x0001 | 0x0004 | 0x0100)   # HOME に表示・3D 可・使用記録
    data += struct.pack('<HHfI', 0, 0, 0.0, 0)            # EULA・予約・バナーのフレーム・CEC ID
    data += b'\0' * 8                         # 予約
    img = Image.open(png)
    if BADGE:
        img = badge(img, BADGE)
    data += tiled_rgb565(img, 24) + tiled_rgb565(img, 48)
    assert len(data) == 0x36C0, hex(len(data))
    open(out, 'wb').write(data)


def dump(smdh, out):
    d = open(smdh, 'rb').read()
    assert d[:4] == b'SMDH' and len(d) == 0x36C0
    px = struct.unpack('<%dH' % (48 * 48), d[0x24C0:])
    img = Image.new('RGB', (48, 48))
    for y in range(48):
        for x in range(48):
            v = px[((y // 8) * 6 + x // 8) * 64 + morton(x % 8, y % 8)]
            img.putpixel((x, y), ((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3))
    img.resize((192, 192), Image.NEAREST).save(out)
    print(d[8:8 + 0x80].decode('utf-16-le').rstrip('\0'))


if __name__ == '__main__':
    if sys.argv[1] == '--dump':
        dump(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == '--yw2':
        TITLE = '妖怪ウォッチ2 セーブエディタ'
        DESCRIPTION = '妖怪ウォッチ2 (元祖・本家・真打) のセーブを 3DS 上で編集'
        BADGE = '2'
        make(sys.argv[2], sys.argv[3])
    else:
        make(sys.argv[1], sys.argv[2])
