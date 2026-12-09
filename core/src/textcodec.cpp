#include "ywcore/textcodec.hpp"

#include <map>

namespace yw {

namespace {
std::vector<uint16_t> g_table;                 // 60 × 189
std::map<uint32_t, uint16_t> g_reverse;        // Unicode → Shift_JIS 2 バイト

int leadIndex(uint8_t b) {
    if (b >= 0x81 && b <= 0x9F) return b - 0x81;
    if (b >= 0xE0 && b <= 0xFC) return b - 0xE0 + 31;
    return -1;
}
uint8_t leadByte(int i) { return static_cast<uint8_t>(i < 31 ? 0x81 + i : 0xE0 + i - 31); }

void appendUtf8(std::string& s, uint32_t cp) {
    if (cp < 0x80) s += static_cast<char>(cp);
    else if (cp < 0x800) { s += static_cast<char>(0xC0 | cp >> 6); s += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        s += static_cast<char>(0xE0 | cp >> 12);
        s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        s += static_cast<char>(0xF0 | cp >> 18);
        s += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    }
}
}  // namespace

bool setSjisTable(const std::vector<uint8_t>& data) {
    if (data.size() != 60 * 189 * 2) return false;
    g_table.assign(60 * 189, 0);
    g_reverse.clear();
    for (size_t i = 0; i < g_table.size(); ++i) {
        uint16_t v = static_cast<uint16_t>(data[2 * i] | data[2 * i + 1] << 8);
        g_table[i] = v;
        if (!v) continue;
        uint16_t code = static_cast<uint16_t>(leadByte(static_cast<int>(i / 189)) << 8 | (0x40 + i % 189));
        g_reverse.emplace(v, code);            // 同じ文字が 2 か所にあるときは先の方 (JIS の方) を使う
    }
    return true;
}

bool hasSjisTable() { return !g_table.empty(); }

std::string sjisToUtf8(const uint8_t* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) {
        uint8_t b = p[i];
        if (!b) break;
        if (b < 0x80) { appendUtf8(s, b); continue; }
        if (b >= 0xA1 && b <= 0xDF) { appendUtf8(s, 0xFF61 + (b - 0xA1)); continue; }   // 半角カナ
        int li = leadIndex(b);
        if (li >= 0 && i + 1 < n && p[i + 1] >= 0x40 && p[i + 1] <= 0xFC && !g_table.empty()) {
            uint16_t v = g_table[li * 189 + (p[i + 1] - 0x40)];
            appendUtf8(s, v ? v : '?');
            ++i;
            continue;
        }
        s += '?';
    }
    return s;
}

std::vector<uint8_t> utf8ToSjis(const std::string& s, size_t maxBytes, bool* lossy) {
    std::vector<uint8_t> out;
    if (lossy) *lossy = false;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        uint32_t cp;
        size_t len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; len = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; len = 3; }
        else { cp = c & 0x07; len = 4; }
        for (size_t k = 1; k < len && i + k < s.size(); ++k) cp = cp << 6 | (s[i + k] & 0x3F);
        i += len;
        std::vector<uint8_t> enc;
        if (cp < 0x80) enc = {static_cast<uint8_t>(cp)};
        else if (cp >= 0xFF61 && cp <= 0xFF9F) enc = {static_cast<uint8_t>(0xA1 + cp - 0xFF61)};
        else {
            auto it = g_reverse.find(cp);
            if (it != g_reverse.end()) enc = {static_cast<uint8_t>(it->second >> 8), static_cast<uint8_t>(it->second)};
            else { enc = {'?'}; if (lossy) *lossy = true; }
        }
        if (out.size() + enc.size() > maxBytes) break;
        out.insert(out.end(), enc.begin(), enc.end());
    }
    return out;
}

}  // namespace yw
