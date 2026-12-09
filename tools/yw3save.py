"""妖怪ウォッチ3 スキヤキ のセーブ (head.yw / game*.yw / sys*.yw) の復号・暗号化・セクション解析。

Yo-kai Editor 3 (0.7.1, sha256 e6bfe9a7...ba32) の逆コンパイル結果に合わせてある。詳細は docs/spec_yw3_save.md。
  head.yw : YWCipher + 末尾 {CRC32, 鍵}                         (Editor 3: 0x423360)
  game*.yw: nonce 12 + 0 x4 + AES-CCM {MAC 16, 暗号文}            (0x422b30 / 0x425780 / 0x425a70)
            中身は YWCipher 本体 + {CRC32, 鍵}
            AES 鍵 = genKey(復号した head, 1) を試し、だめなら genKey(head, 2)   (0x422620)
  sys*.yw : 暗号化なし。平文 + {CRC32(平文), 0x00157604}  (Editor 3 は触らない)
  保存時   : F3 直下のセクションを、セクション 1 と 7 の CRC32 を種にして並べ替える (0x4239a0)

usage:
  python yw3save.py tree      <dir>                 セクションの木を表示 (dir に head.yw と game1.yw)
  python yw3save.py decrypt   <dir> <out.bin>       復号した本体 (セクション列のみ) を書き出す
  python yw3save.py ywd       <dir> <out.ywd>       Editor 3 の「復号済みファイル」形式で書き出す
  python yw3save.py encrypt   <dir> <body.bin> <out.yw>   本体を game*.yw に戻す (鍵・nonce は dir の元ファイルから)
  python yw3save.py roundtrip <dir> [...]           復号→(Editor 3 と同じ並べ替え)→暗号化 が元と一致するか
"""
import os
import struct
import sys
import zlib

from cryptography.hazmat.primitives.ciphers.aead import AESCCM

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from yw2save import Xorshift, process_yw  # noqa: E402  YW2 と同じ実装 (Editor 3: 0x424870/0x424ab0/0x423360)


def u32(b, o):
    if o + 4 > len(b):      # QByteArray::mid が空を返し、QDataStream は 0 を読む
        return 0
    return struct.unpack_from('<I', b, o)[0]


# ---------------------------------------------------------------- 鍵
def gen_key(head_plain, index):
    """Editor 3: 0x422620 (genKey)。B2 の SaveManager::genKey と同じ形で、基点だけ 0x36F8 → 0x20。
    head_plain は process_yw(head, False) の戻り (末尾 8 バイト付きでもよい)。"""
    r = index if index > 0 else u32(head_plain, 0x10)
    if r:
        r -= 1
    slot = r * 0xA8 + 0x20                               # 1 スロット 0xA8 バイト
    seed = u32(head_plain, 0x0C) ^ u32(head_plain, slot + 0x38)          # sub  (0x422620 内)
    skip = sum(u32(head_plain, slot + 0x40 + 4 * i) for i in range(6)) & 0xFF   # sub2 (0x423db0)
    rng = Xorshift(seed)
    for _ in range(skip):
        rng.next()
    return bytes(rng.next(0x100) for _ in range(16))


def decrypt_game(game, head):
    """戻り: (aes 鍵, 何番目の鍵か, nonce, {本体, CRC32, YW 鍵})。Editor 3 と同じく 1 → 2 の順に試す。"""
    head_plain = process_yw(head, False)
    nonce, mac, ct = game[:12], game[16:32], game[32:]
    for index in (1, 2):
        key = gen_key(head_plain, index)
        try:
            first = AESCCM(key, tag_length=16).decrypt(nonce, ct + mac, None)
        except Exception:
            continue
        return key, index, nonce, process_yw(first, False)
    raise ValueError('どの鍵でも復号できない')


def encrypt_game(body, ywkey, key, nonce):
    """Editor 3: 0x424260 (writeFile)。本体 + 0 x4 + YW 鍵 → YWCipher (CRC 再計算) → CCM → nonce + 0 x4 を前に。"""
    first = process_yw(body + b'\0' * 4 + struct.pack('<I', ywkey), True)
    sealed = AESCCM(key, tag_length=16).encrypt(nonce, first, None)
    return nonce + b'\0' * 4 + sealed[-16:] + sealed[:-16]


# ---------------------------------------------------------------- セクション
class Section:
    __slots__ = ('id', 'size', 'off', 'children', 'parent')

    def __init__(self, sid, size, off, parent=None):
        self.id, self.size, self.off, self.children, self.parent = sid, size, off, [], parent


def parse(bs):
    """Editor 3: 0x422f90 (B2 の parseSavedata と同じ。section 36 の分割はしない)。
    ヘッダ {u32 下位 16bit 0xFFFE, u32 (size<<8)|id}、フッタ u32 下位 16bit 0xFEFF。
    off = 本体の先頭 (ヘッダの直後)、size = 子を含む本体の長さ (フッタは含まない)。"""
    h1, h2 = struct.unpack_from('<II', bs, 0)
    if h1 & 0xFFFF != 0xFFFE:
        raise ValueError('magic がない')
    root = Section(h2 & 0xFF, h2 >> 8, 8)
    stack, pos = [root], 8
    while pos < len(bs):
        h1 = u32(bs, pos)
        pos += 4
        size = 4
        while h1 & 0xFFFF == 0xFFFE:
            h2 = u32(bs, pos)
            pos += 4
            size = h2 >> 8
            if not stack:
                raise ValueError('親のないセクション')
            if pos + size + 4 > len(bs):
                raise ValueError('サイズが大きすぎる')
            sec = Section(h2 & 0xFF, size, pos, stack[-1])
            stack[-1].children.append(sec)
            stack.append(sec)
            h1 = u32(bs, pos)
            pos += 4
        if h1 & 0xFFFF == 0xFEFF:
            stack.pop()
        pos += size - 4
    if stack:
        raise ValueError('閉じていないセクションがある')
    return root


def walk(sec, depth=0):
    yield sec, depth
    for c in sec.children:
        yield from walk(c, depth + 1)


def find(root, sid):
    """Editor 3: 0x4227a0。木を前から探して最初に見つかったもの。"""
    for s, _ in walk(root):
        if s.id == sid:
            return s
    return None


def section_bytes(bs, sec, with_header_footer=True):
    """Editor 3: 0x422870 (getSectionData)。"""
    if with_header_footer:
        return bs[sec.off - 8:sec.off + sec.size + 4]
    return bs[sec.off:sec.off + sec.size]


def serialize(bs, sec, out):
    """Editor 3: 0x424640 (writeoutRec)。ヘッダ・本体・フッタを元の bytes からそのまま写す。"""
    out += bs[sec.off - 8:sec.off]
    if not sec.children:
        out += bs[sec.off:sec.off + sec.size + 4]
    else:
        for c in sec.children:
            serialize(bs, c, out)
        out += bs[sec.off + sec.size:sec.off + sec.size + 4]
    return out


# Editor 3 の .rdata 0x45cc6c にある 22 バイト
DEFAULT_ORDER = [1, 3, 11, 15, 17, 2, 23, 24, 35, 7, 8, 29, 12, 13, 14, 18, 20, 21, 32, 33, 34, 41]


def legit_order(bs, root):
    """Editor 3: 0x4239a0 (reorderF3)。並べ替えたあとの id の列を返す。"""
    rng1 = Xorshift(zlib.crc32(section_bytes(bs, find(root, 0x01))))
    rng7 = Xorshift(zlib.crc32(section_bytes(bs, find(root, 0x07))))
    order = list(DEFAULT_ORDER)
    for i in range(7, 0, -1):                     # 添字 1..8 を混ぜる (0 = セクション 1 は固定)
        r = rng1.next(i + 1)
        order[r + 1], order[i + 1] = order[i + 1], order[r + 1]
    for i in range(11, 0, -1):                    # 添字 10..21 を混ぜる (9 = セクション 7 は固定)
        r = rng7.next(i + 1)
        order[r + 10], order[i + 10] = order[i + 10], order[r + 10]
    f2 = find(root, 0xF2)
    if f2 is not None and bs[f2.off] >= 4:        # 0xF2 の先頭 1 バイトが 4 以上なら 42 も末尾へ
        order.append(42)
    return order


def reorder(bs, root):
    """見つかった id を順に「親から外して親の末尾へ付け直す」。リストにないものは前に残る。"""
    for sid in legit_order(bs, root):
        s = find(root, sid)
        if s is None or s.parent is None:
            continue
        s.parent.children.remove(s)
        s.parent.children.append(s)


def rebuild(bs):
    """Editor 3 が保存するときの本体 (並べ替え込み)。"""
    root = parse(bs)
    reorder(bs, root)
    return bytes(serialize(bs, root, bytearray()))


# ---------------------------------------------------------------- head / sys
def sys_check(blob):
    """sys*.yw は平文 + {CRC32(平文), 鍵}。戻り: (本体, 鍵)。"""
    body, crc, key = blob[:-8], *struct.unpack('<II', blob[-8:])
    if zlib.crc32(body) != crc:
        raise ValueError('sys の CRC32 が合わない')
    return body, key


def sys_build(body, key=0x00157604):
    return body + struct.pack('<II', zlib.crc32(body), key)


# ---------------------------------------------------------------- CLI
def load(d, game_name='game1.yw'):
    game = open(os.path.join(d, game_name), 'rb').read()
    head = open(os.path.join(d, 'head.yw'), 'rb').read()
    key, index, nonce, plain = decrypt_game(game, head)
    body, crc, ywkey = plain[:-8], *struct.unpack('<II', plain[-8:])
    return game, head, key, index, nonce, body, crc, ywkey


def print_tree(body):
    root = parse(body)
    for s, depth in walk(root):
        hi = u32(body, s.off - 8) >> 16
        print('%s0x%02X (%3d)  size=0x%05X  off=0x%05X  hdr_hi=0x%04X%s' % (
            '  ' * depth, s.id, s.id, s.size, s.off, hi,
            '  children=%d' % len(s.children) if s.children else ''))
    return root


def main(argv):
    cmd = argv[1]
    if cmd == 'tree':
        _, _, key, index, _, body, _, ywkey = load(argv[2])
        print('aes key #%d = %s, ywkey = 0x%08X, body = %d bytes' % (index, key.hex(), ywkey, len(body)))
        print_tree(body)
    elif cmd == 'decrypt':
        body = load(argv[2])[5]
        open(argv[3], 'wb').write(body)
        print('ok', len(body))
    elif cmd == 'ywd':
        _, _, key, _, nonce, body, crc, ywkey = load(argv[2])
        open(argv[3], 'wb').write(nonce + b'\0' * 4 + key + body + struct.pack('<II', crc, ywkey))
        print('ok')
    elif cmd == 'encrypt':
        _, _, key, _, nonce, _, _, ywkey = load(argv[2])
        body = open(argv[3], 'rb').read()
        open(argv[4], 'wb').write(encrypt_game(rebuild(body), ywkey, key, nonce))
        print('ok')
    elif cmd == 'roundtrip':
        ok = True
        for d in argv[2:]:
            game, head, key, index, nonce, body, _, ywkey = load(d)
            same_order = rebuild(body) == body
            again = encrypt_game(rebuild(body), ywkey, key, nonce)
            head_again = process_yw(process_yw(head, False), True)
            sys_path = os.path.join(d, 'sys1.yw')
            sys_ok = None
            if os.path.exists(sys_path):
                sb = open(sys_path, 'rb').read()
                sys_ok = sys_build(*sys_check(sb)) == sb
            r = again == game and head_again == head and sys_ok is not False
            ok &= r
            print('%s: game1 %s (key #%d, 並びが Editor 3 の並べ替えと同じ: %s), head %s, sys1 %s' % (
                d, '一致' if again == game else '不一致', index, same_order,
                '一致' if head_again == head else '不一致',
                {None: 'なし', True: '一致', False: '不一致'}[sys_ok]))
        sys.exit(0 if ok else 1)
    else:
        print(__doc__)


if __name__ == '__main__':
    main(sys.argv)
