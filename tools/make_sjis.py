"""romfs/data/sjis.bin (Shift_JIS 2 バイト文字 → Unicode の表) を作る。
先頭バイト 0x81–0x9F, 0xE0–0xFC × 後続バイト 0x40–0xFC の順に u16 (リトルエンディアン、0 は無効)。
usage: python make_sjis.py <出力ファイル>
"""
import struct
import sys

leads = list(range(0x81, 0xA0)) + list(range(0xE0, 0xFD))
out = bytearray()
for lead in leads:
    for trail in range(0x40, 0xFD):
        try:
            c = bytes([lead, trail]).decode('cp932')
            v = ord(c) if len(c) == 1 else 0
        except UnicodeDecodeError:
            v = 0
        out += struct.pack('<H', v)
open(sys.argv[1], 'wb').write(out)
