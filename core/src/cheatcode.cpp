#include "ywcore/cheatcode.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <sstream>

namespace yw {

namespace {

// コードのアドレスは「復号済みファイル」の先頭からの位置。本体はその 0x20 バイト後から始まる
constexpr int kHeaderSize = 32;

struct Ctx {
    SaveBody& body;
    int offset = 0;             // 本体の先頭からの位置

    bool inRange(long long addr, int width) const {
        return addr >= 0 && addr + width <= static_cast<long long>(body.raw().size());
    }
    uint32_t readRaw(long long addr, int width) const {
        if (!inRange(addr, width)) return 0;
        uint32_t v = 0;
        for (int i = 0; i < width; ++i) v |= uint32_t(body.raw()[addr + i]) << (8 * i);
        return v;
    }
    void writeRaw(long long addr, int width, uint32_t v) {
        if (!inRange(addr, width)) return;          // 範囲外 (ヘッダ部分など) には書かない
        for (int i = 0; i < width; ++i) body.raw()[addr + i] = static_cast<uint8_t>(v >> (8 * i));
    }
    long long target(uint32_t addr, bool useOffset) const {
        return static_cast<long long>(addr) + (useOffset ? offset : -kHeaderSize);
    }
};

using Op = std::function<void(Ctx&)>;

bool isHex8(const std::string& s) {
    return s.size() == 8 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c); });
}
uint32_t hex(const std::string& s) { return static_cast<uint32_t>(std::strtoul(s.c_str(), nullptr, 16)); }
int widthOf(char c) { return c == '0' ? 1 : c == '1' ? 2 : c == '2' ? 4 : 0; }

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

CheatResult applyCheatCode(SaveBody& body, const std::string& text) {
    CheatResult res;
    std::vector<Op> ops;
    enum State { Next, LoopSecond, SearchMore } state = Next;
    // 複数行にまたがるコードの途中の情報
    struct { bool useOffset; uint32_t addr, count, addrDiff, size; } loop{};
    struct { bool useOffset; uint32_t count; int remaining; std::vector<uint8_t> data; } search{};

    auto addSearchBytes = [&](uint32_t v, int n) {
        for (int i = 0; i < n; ++i) search.data.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    auto pushSearch = [&]() {
        auto data = search.data;
        uint32_t count = search.count;
        ops.push_back([data, count](Ctx& c) {
            const auto& raw = c.body.raw();
            long long from = 0;
            for (uint32_t i = 0; i < count; ++i) {
                auto it = std::search(raw.begin() + from, raw.end(), data.begin(), data.end());
                if (it == raw.end()) return;               // 見つからなければ何もしない
                from = (it - raw.begin()) + static_cast<long long>(data.size());
            }
            if (count) c.offset = static_cast<int>(from);
        });
    };

    std::istringstream in(text);
    std::string line;
    int lineno = 0;
    auto fail = [&](const char* fmt) {
        res.ok = false;
        res.line = lineno;
        res.message = std::to_string(lineno) + fmt;
        return res;
    };

    while (std::getline(in, line)) {
        ++lineno;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        // @section N
        if (line.rfind("@section", 0) == 0) {
            if (state != Next) return fail("行目: 無効な構文です");
            std::string n = trim(line.substr(8));
            if (n.empty() || line.size() == 8 || !std::isspace(static_cast<unsigned char>(line[8])))
                return fail("行目: 無効な形式です");
            char* end = nullptr;
            long id = (n.rfind("0x", 0) == 0) ? std::strtol(n.c_str() + 2, &end, 16) : std::strtol(n.c_str(), &end, 10);
            if (*end) return fail("行目: 無効な形式です");
            ops.push_back([id](Ctx& c) {
                if (const Section* s = c.body.find(static_cast<uint32_t>(id))) c.offset = static_cast<int>(s->offset);
            });
            continue;
        }

        bool special = line[0] == '@';
        std::istringstream ls(special ? line.substr(1) : line);
        std::string a, v, rest;
        ls >> a >> v;
        if (!isHex8(a) || !isHex8(v) || (ls >> rest)) return fail("行目: 無効な形式です");
        if (special && state != Next) return fail("行目: 無効な構文です");
        bool useOffset = a[1] == '8';
        uint32_t addrN = hex(a.substr(2)), valN = hex(v);

        if (state == LoopSecond) {
            auto L = loop;
            uint32_t start = hex(a), step = valN;
            ops.push_back([L, start, step](Ctx& c) {
                uint32_t val = start;
                long long addr = c.target(L.addr, L.useOffset);
                int width = L.size == 2 ? 1 : L.size == 1 ? 2 : 4;     // 単純書き込みと逆の対応
                for (uint32_t i = 0; i < L.count; ++i, val += step, addr += L.addrDiff) c.writeRaw(addr, width, val);
            });
            state = Next;
            continue;
        }
        if (state == SearchMore) {
            addSearchBytes(hex(a), std::min(search.remaining, 4));
            search.remaining -= 4;
            if (search.remaining > 0) {
                addSearchBytes(valN, std::min(search.remaining, 4));
                search.remaining -= 4;
            }
            if (search.remaining <= 0) { pushSearch(); state = Next; }
            continue;
        }

        if (special) {                                   // @0XXYYYYY: セクション XX の中への書き込み
            int w = widthOf(a[0]);
            if (!w) return fail("行目: 無効な構文です");
            uint32_t sid = hex(a.substr(1, 2)), off = addrN & 0xFFFFF;
            ops.push_back([sid, off, w, valN](Ctx& c) { c.body.write(sid, off, w, valN); });
            continue;
        }
        switch (a[0]) {
        case '0': case '1': case '2': {
            int w = widthOf(a[0]);
            ops.push_back([addrN, useOffset, w, valN](Ctx& c) { c.writeRaw(c.target(addrN, useOffset), w, valN); });
            break;
        }
        case '4':
            loop = {useOffset, addrN, (valN >> 16) & 0xFFF, valN & 0xFFFF, valN >> 28};
            if (loop.size > 2) return fail("行目: 無効な構文です");
            state = LoopSecond;
            break;
        case '7': {
            int w = widthOf(a[1]);
            if (!w) return fail("行目: 無効な構文です");   // 元の実装は黙って無視していた
            bool off7 = a[2] == '8';
            uint32_t addr7 = addrN & 0xFFFFF;
            ops.push_back([addr7, off7, w, valN](Ctx& c) {
                long long t = c.target(addr7, off7);
                c.writeRaw(t, w, c.readRaw(t, 4) | valN);
            });
            break;
        }
        case '8': {
            uint32_t tmp = hex(a.substr(1));
            search = {useOffset, (tmp >> 16) & 0xFFF, static_cast<int>(tmp & 0xFFFF), {}};
            addSearchBytes(valN, std::min(search.remaining, 4));
            search.remaining -= 4;
            if (search.remaining > 0) state = SearchMore;
            else pushSearch();
            break;
        }
        case '9':
            if (a[1] != '3') return fail("行目: 無効な構文です");
            ops.push_back([valN](Ctx& c) { c.offset -= static_cast<int>(valN); });
            break;
        default:
            return fail("行目: 無効な構文です");
        }
    }
    if (state != Next) return fail("行目: コードが不完全です");

    Ctx ctx{body};
    for (auto& op : ops) op(ctx);
    res.applied = static_cast<int>(ops.size());
    return res;
}

}  // namespace yw
