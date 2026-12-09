// Shift_JIS (日本語版のセーブの文字列) と UTF-8 (画面) の変換。
// 2 バイト文字の表は romfs/data/sjis.bin (tools/ で cp932 から作る) を読み込んで使う。
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace yw {

// 表を設定する。data = 先頭バイト 0x81–0x9F,0xE0–0xFC × 後続 0x40–0xFC の u16 (リトルエンディアン、0 は無効)
bool setSjisTable(const std::vector<uint8_t>& data);
bool hasSjisTable();
// Shift_JIS のバイト列 → UTF-8 (表に無い文字は "?")
std::string sjisToUtf8(const uint8_t* p, size_t n);
// UTF-8 → Shift_JIS。表に無い文字は "?" にする。maxBytes を超える文字は入れない (文字の途中で切らない)
std::vector<uint8_t> utf8ToSjis(const std::string& s, size_t maxBytes, bool* lossy = nullptr);

}  // namespace yw
