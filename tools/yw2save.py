"""妖怪ウォッチ2 のセーブ (head.yw / game*.yw) の復号・暗号化の試作 (C++ 版 core の検証用)。

手順は Yo-kai Editor 2 の逆コンパイル結果と、同じ作者の Yo-kai Editor B2 (MIT) のソースに合わせてある。
  head.yw : YWCipher (xorshift で作った置換表による XOR) + 末尾 8 バイト {CRC32, 鍵}
  game*.yw: 先頭 12 バイト nonce + 4 バイト 0 + AES-CCM ({MAC 16 バイト, 暗号文}) の中に、
            さらに YWCipher で暗号化された本体 + {CRC32, 鍵}
            AES の鍵は、真打と元祖・本家 1.x では固定。元祖・本家 2.x では、復号した head.yw の 0x0C に
            ある 32bit 値を種にした xorshift から 16 バイト作る。

usage:
  python -I yw2save.py decrypt <game.yw> <head.yw> <out.bin>   復号 (Editor 2 の「復号済みファイル」と同じ形)
  python -I yw2save.py roundtrip <game.yw> <head.yw>           復号→暗号化で元と一致するか
"""
import struct
import sys
import zlib

from cryptography.hazmat.primitives.ciphers.aead import AESCCM

M32 = 0xFFFFFFFF


class Xorshift:
    """xorshift128。初期化は MT19937 と同じ漸化式 (0x6C078965) で 3 語を作る。Editor 2: 0x420b40 / 0x420ba0。"""

    def __init__(self, seed):
        self.s = [0x6C078966, 0xDD5254A5, 0xB9523B81, 0x03DF95B3]
        if seed:
            for i in range(3):
                seed = ((seed ^ (seed >> 30)) * 0x6C078965 + i + 1) & M32
                self.s[i] = seed

    def next(self, divisor=0):
        s = self.s
        t = (s[0] ^ (s[0] << 11)) & M32
        s[0], s[1], s[2] = s[1], s[2], s[3]
        s[3] = (s[3] ^ (s[3] >> 19) ^ t ^ (t >> 8)) & M32
        return s[3] % divisor if divisor > 0 else s[3]


ODD_PRIMES = [p for p in range(3, 1622) if all(p % d for d in range(2, int(p ** 0.5) + 1))][:256]


def ywcipher(data, seed, count=0x1000):
    """YWCipher: 暗号化と復号は同じ操作。Editor 2: 0x420be0 で置換表を作る。"""
    rng = Xorshift(seed)
    table = list(range(256))
    for _ in range(count):
        r = rng.next(0x10000)
        a, b = r & 0xFF, (r >> 8) & 0xFF
        if a != b:
            a, b = table[a], table[b]          # 元の実装どおり「値」を添字として入れ替える
            table[a], table[b] = table[b], table[a]
    out = bytearray(len(data))
    ka = 0
    for i, c in enumerate(data):
        if i % 0x100 == 0:
            ka = ODD_PRIMES[table[(i & 0xFF00) >> 8]]
        out[i] = c ^ table[(ka * (i + 1)) & 0xFF]
    return bytes(out)


def process_yw(blob, encrypt):
    """{本体, CRC32, 鍵}。復号時は CRC を検査し、暗号化時は CRC を作り直す。"""
    body, crc, key = blob[:-8], *struct.unpack('<II', blob[-8:])
    if not encrypt and zlib.crc32(body) != crc:
        raise ValueError('CRC32 が合わない')
    out = ywcipher(body, key)
    if encrypt:
        crc = zlib.crc32(out)
    return out + struct.pack('<II', crc, key)


def aes_key(head_plain):
    rng = Xorshift(struct.unpack_from('<I', head_plain, 0x0C)[0])
    return bytes(rng.next(0x100) for _ in range(16))


# 真打と、元祖・本家 1.x が使う固定の鍵 (Editor 2: 0x41b9e0 で最初に試す)
FIXED_KEY = b'5+NI8WVq09V7LI5w'


def decrypt_game(game, head):
    """Editor 2 と同じ順: 固定の鍵 → head.yw から作った鍵 (元祖・本家 2.x)。"""
    nonce, mac, ct = game[:12], game[16:32], game[32:]
    keys = [FIXED_KEY]
    if head is not None:
        keys.append(aes_key(process_yw(head, False)))
    for key in keys:
        try:
            first = AESCCM(key, tag_length=16).decrypt(nonce, ct + mac, None)
        except Exception:
            continue
        return key, nonce, process_yw(first, False)
    raise ValueError('どの鍵でも復号できない')


def encrypt_game(plain_with_tail, key, nonce):
    first = process_yw(plain_with_tail, True)
    sealed = AESCCM(key, tag_length=16).encrypt(nonce, first, None)
    return nonce + b'\0' * 4 + sealed[-16:] + sealed[:-16]


if __name__ == '__main__':
    cmd, game_p, head_p = sys.argv[1:4]
    game, head = open(game_p, 'rb').read(), open(head_p, 'rb').read()
    key, nonce, plain = decrypt_game(game, head)
    if cmd == 'decrypt':
        # Editor 2 の「復号済みファイル」形式: nonce, 0 x4, 鍵, 本体, CRC, YW 鍵
        open(sys.argv[4], 'wb').write(nonce + b'\0' * 4 + key + plain)
        print('ok', len(plain))
    elif cmd == 'roundtrip':
        again = encrypt_game(plain, key, nonce)
        print('一致' if again == game else '不一致', len(game), len(again))
