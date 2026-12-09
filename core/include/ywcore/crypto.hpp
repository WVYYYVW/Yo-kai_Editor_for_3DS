// 妖怪ウォッチのセーブで使われる暗号・検査値。PC と 3DS で共通 (外部ライブラリなし)。
// 手順は Yo-kai Editor 2 の逆コンパイル結果 (関数アドレスを各所に記載) と、
// 同じ作者の Yo-kai Editor B2 (MIT, (c) togenyan) のソースに合わせてある。
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace yw {

using Bytes = std::vector<uint8_t>;

// xorshift128。初期化は MT19937 と同じ漸化式で 3 語を作る (Editor 2: 0x420b40 / 0x420ba0)
class Xorshift {
public:
    explicit Xorshift(uint32_t seed);
    uint32_t next(uint32_t divisor = 0);   // divisor > 0 なら剰余を返す
private:
    uint32_t s_[4];
};

uint32_t crc32(const uint8_t* p, size_t n);
inline uint32_t crc32(const Bytes& b) { return crc32(b.data(), b.size()); }

// YWCipher: xorshift で作った置換表による XOR。暗号化と復号は同じ操作 (Editor 2: 0x420be0 / 0x420cf0)
void ywcipher(uint8_t* p, size_t n, uint32_t seed, int rounds = 0x1000);

// {本体, CRC32, 鍵} の形のデータを処理する (Editor 2: 0x41f610)
//   復号: CRC32 (暗号文に対する値) を検査してから復号。合わなければ nullopt
//   暗号化: 暗号化してから CRC32 を作り直す
std::optional<Bytes> processYW(const Bytes& in, bool encrypt);

// AES-128 (ブロック単位の暗号化のみ。CCM は暗号化方向しか使わない)
class Aes128 {
public:
    explicit Aes128(const uint8_t key[16]);
    void encryptBlock(const uint8_t in[16], uint8_t out[16]) const;
private:
    std::array<uint32_t, 44> rk_;
};

// AES-CCM (タグ 16 バイト、nonce 12 バイト、追加データなし)。Crypto++ の CCM<AES,16> と同じ結果
// 戻り値・入力の並びはセーブファイルと同じ {MAC 16 バイト, 暗号文}
Bytes ccmEncrypt(const uint8_t key[16], const uint8_t nonce[12], const Bytes& plain);
std::optional<Bytes> ccmDecrypt(const uint8_t key[16], const uint8_t nonce[12], const Bytes& macAndCipher);

}  // namespace yw
