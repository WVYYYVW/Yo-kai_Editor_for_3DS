#include "ywcore/crypto.hpp"

#include <cstring>

namespace yw {

// ---- xorshift ---------------------------------------------------------------

Xorshift::Xorshift(uint32_t seed) : s_{0x6C078966u, 0xDD5254A5u, 0xB9523B81u, 0x03DF95B3u} {
    if (seed == 0) return;                       // 種 0 のときは既定の状態のまま (元のまま)
    for (uint32_t i = 0; i < 3; ++i) {
        seed = (seed ^ (seed >> 30)) * 0x6C078965u + i + 1;
        s_[i] = seed;
    }
}

uint32_t Xorshift::next(uint32_t divisor) {
    uint32_t t = s_[0] ^ (s_[0] << 11);
    s_[0] = s_[1];
    s_[1] = s_[2];
    s_[2] = s_[3];
    s_[3] = s_[3] ^ (s_[3] >> 19) ^ t ^ (t >> 8);
    return divisor ? s_[3] % divisor : s_[3];
}

// ---- CRC32 (zlib と同じ多項式 0xEDB88320) ----------------------------------

uint32_t crc32(const uint8_t* p, size_t n) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// ---- YWCipher -----------------------------------------------------------------

// 3 から始まる素数 256 個 (B2 の oddPrimes と同じ)
static const uint16_t* oddPrimes() {
    static uint16_t primes[256];
    static bool ready = false;
    if (!ready) {
        int n = 0;
        for (int v = 3; n < 256; v += 2) {
            bool prime = true;
            for (int d = 3; d * d <= v; d += 2)
                if (v % d == 0) { prime = false; break; }
            if (prime) primes[n++] = static_cast<uint16_t>(v);
        }
        ready = true;
    }
    return primes;
}

void ywcipher(uint8_t* p, size_t n, uint32_t seed, int rounds) {
    uint8_t table[256];
    for (int i = 0; i < 256; ++i) table[i] = static_cast<uint8_t>(i);
    Xorshift rng(seed);
    for (int i = 0; i < rounds; ++i) {
        uint32_t r = rng.next(0x10000);
        uint8_t a = r & 0xFF, b = (r >> 8) & 0xFF;
        if (a != b) {
            // 元の実装どおり、表の「値」を添字にして入れ替える
            uint8_t ia = table[a], ib = table[b];
            uint8_t tmp = table[ia];
            table[ia] = table[ib];
            table[ib] = tmp;
        }
    }
    const uint16_t* primes = oddPrimes();
    uint32_t ka = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i % 0x100 == 0) ka = primes[table[(i & 0xFF00) >> 8]];
        p[i] ^= table[(ka * (i + 1)) & 0xFF];
    }
}

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
static void wr32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

std::optional<Bytes> processYW(const Bytes& in, bool encrypt) {
    if (in.size() < 8) return std::nullopt;
    size_t n = in.size() - 8;
    uint32_t crc = rd32(&in[n]);
    uint32_t key = rd32(&in[n + 4]);
    if (!encrypt && crc32(in.data(), n) != crc) return std::nullopt;
    Bytes out(in);
    ywcipher(out.data(), n, key);
    if (encrypt) wr32(&out[n], crc32(out.data(), n));
    return out;
}

// ---- AES-128 --------------------------------------------------------------------

static uint8_t sbox[256];
static void initSbox() {
    static bool ready = false;
    if (ready) return;
    // GF(2^8) の逆元とアフィン変換から S-box を作る
    uint8_t p = 1, q = 1;
    do {
        p = p ^ (p << 1) ^ (p & 0x80 ? 0x1B : 0);
        q ^= q << 1; q ^= q << 2; q ^= q << 4;
        if (q & 0x80) q ^= 0x09;
        uint8_t x = q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4);
        sbox[p] = x ^ 0x63;
    } while (p != 1);
    sbox[0] = 0x63;
    ready = true;
}

static uint8_t xtime(uint8_t x) { return static_cast<uint8_t>((x << 1) ^ (x & 0x80 ? 0x1B : 0)); }

Aes128::Aes128(const uint8_t key[16]) {
    initSbox();
    for (int i = 0; i < 4; ++i)
        rk_[i] = uint32_t(key[4 * i]) << 24 | key[4 * i + 1] << 16 | key[4 * i + 2] << 8 | key[4 * i + 3];
    uint8_t rcon = 1;
    for (int i = 4; i < 44; ++i) {
        uint32_t t = rk_[i - 1];
        if (i % 4 == 0) {
            t = (t << 8) | (t >> 24);
            t = uint32_t(sbox[t >> 24]) << 24 | sbox[(t >> 16) & 0xFF] << 16 | sbox[(t >> 8) & 0xFF] << 8 | sbox[t & 0xFF];
            t ^= uint32_t(rcon) << 24;
            rcon = xtime(rcon);
        }
        rk_[i] = rk_[i - 4] ^ t;
    }
}

void Aes128::encryptBlock(const uint8_t in[16], uint8_t out[16]) const {
    uint8_t s[16];
    for (int i = 0; i < 16; ++i) s[i] = in[i] ^ static_cast<uint8_t>(rk_[i / 4] >> (24 - 8 * (i % 4)));
    for (int round = 1; round <= 10; ++round) {
        uint8_t t[16];
        for (int i = 0; i < 16; ++i) t[i] = sbox[s[(i + 4 * (i % 4)) % 16]];   // SubBytes + ShiftRows
        if (round != 10) {
            for (int c = 0; c < 4; ++c) {                                    // MixColumns
                uint8_t* col = &t[4 * c];
                uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3], all = a0 ^ a1 ^ a2 ^ a3;
                col[0] ^= all ^ xtime(a0 ^ a1);
                col[1] ^= all ^ xtime(a1 ^ a2);
                col[2] ^= all ^ xtime(a2 ^ a3);
                col[3] ^= all ^ xtime(a3 ^ a0);
            }
        }
        for (int i = 0; i < 16; ++i) s[i] = t[i] ^ static_cast<uint8_t>(rk_[4 * round + i / 4] >> (24 - 8 * (i % 4)));
    }
    std::memcpy(out, s, 16);
}

// ---- AES-CCM (RFC 3610, M=16, L=3) ----------------------------------------------

static void ccmCore(const Aes128& aes, const uint8_t nonce[12], uint8_t* data, size_t n, bool encrypt, uint8_t tagOut[16]) {
    // CBC-MAC は平文に対して計算する
    uint8_t x[16], b[16];
    b[0] = 0x3A;                                   // (M-2)/2 << 3 | (L-1)、追加データなし
    std::memcpy(b + 1, nonce, 12);
    b[13] = n >> 16; b[14] = n >> 8; b[15] = n;
    aes.encryptBlock(b, x);
    uint8_t a[16], s[16];
    a[0] = 0x02;                                   // L-1
    std::memcpy(a + 1, nonce, 12);
    uint32_t counter = 1;
    for (size_t off = 0; off < n; off += 16, ++counter) {
        size_t len = n - off < 16 ? n - off : 16;
        a[13] = counter >> 16; a[14] = counter >> 8; a[15] = counter;
        aes.encryptBlock(a, s);
        if (encrypt) {
            for (size_t i = 0; i < len; ++i) x[i] ^= data[off + i];
            aes.encryptBlock(x, x);
            for (size_t i = 0; i < len; ++i) data[off + i] ^= s[i];
        } else {
            for (size_t i = 0; i < len; ++i) data[off + i] ^= s[i];
            for (size_t i = 0; i < len; ++i) x[i] ^= data[off + i];
            aes.encryptBlock(x, x);
        }
    }
    a[13] = a[14] = a[15] = 0;
    aes.encryptBlock(a, s);
    for (int i = 0; i < 16; ++i) tagOut[i] = x[i] ^ s[i];
}

Bytes ccmEncrypt(const uint8_t key[16], const uint8_t nonce[12], const Bytes& plain) {
    Aes128 aes(key);
    Bytes out(16 + plain.size());
    std::memcpy(out.data() + 16, plain.data(), plain.size());
    ccmCore(aes, nonce, out.data() + 16, plain.size(), true, out.data());
    return out;
}

std::optional<Bytes> ccmDecrypt(const uint8_t key[16], const uint8_t nonce[12], const Bytes& in) {
    if (in.size() < 16) return std::nullopt;
    Aes128 aes(key);
    Bytes out(in.begin() + 16, in.end());
    uint8_t tag[16];
    ccmCore(aes, nonce, out.data(), out.size(), false, tag);
    uint8_t diff = 0;
    for (int i = 0; i < 16; ++i) diff |= tag[i] ^ in[i];
    if (diff) return std::nullopt;
    return out;
}

}  // namespace yw
