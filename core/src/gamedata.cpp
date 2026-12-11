#include "ywcore/gamedata.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace yw {

// ---- UTF-8 と正規化 -----------------------------------------------------------

static std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        uint32_t cp;
        int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; len = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; len = 3; }
        else { cp = c & 0x07; len = 4; }
        for (int k = 1; k < len && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
        out.push_back(cp);
        i += len;
    }
    return out;
}

static void appendUtf8(std::string& s, uint32_t cp) {
    if (cp < 0x80) s += char(cp);
    else if (cp < 0x800) { s += char(0xC0 | cp >> 6); s += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += char(0xE0 | cp >> 12); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    else { s += char(0xF0 | cp >> 18); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
}

static uint32_t foldChar(uint32_t c) {
    if (c >= 0x30A1 && c <= 0x30F6) c -= 0x60;                  // カタカナ → ひらがな
    if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0;                // 全角英数記号 → 半角
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';                   // 英字は小文字に
    switch (c) {                                                // 小書きのかなは並字と同じに扱う
    case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049:
    case 0x3063: case 0x3083: case 0x3085: case 0x3087: case 0x308E:
        c += 1; break;
    default: break;
    }
    return c;
}

// 半角カタカナ (U+FF66〜U+FF9D) → 全角カタカナ。濁点・半濁点 (U+FF9E / U+FF9F) は前の字に付ける
static std::vector<uint32_t> widenKana(const std::vector<uint32_t>& in) {
    static const char16_t kFull[] = u"ヲァィゥェォャュョッーアイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワン";
    std::vector<uint32_t> out;
    for (uint32_t c : in) {
        if (c >= 0xFF66 && c <= 0xFF9D) { out.push_back(kFull[c - 0xFF66]); continue; }
        if ((c == 0xFF9E || c == 0xFF9F) && !out.empty()) {
            uint32_t& p = out.back();
            bool hv = (p >= 0x30CF && p <= 0x30DB && (p - 0x30CF) % 3 == 0);       // ハ行 (ハヒフヘホ)
            if (c == 0xFF9E && p == 0x30A6) { p = 0x30F4; continue; }              // ウ゛ → ヴ
            if (c == 0xFF9E && ((p >= 0x30AB && p <= 0x30C1 && (p - 0x30AB) % 2 == 0) ||   // カ〜チ
                                (p >= 0x30C4 && p <= 0x30C8 && (p - 0x30C4) % 2 == 0) ||   // ツテト
                                hv)) { p += 1; continue; }
            if (c == 0xFF9F && hv) { p += 2; continue; }
            continue;                                                             // 付けられない濁点は捨てる
        }
        out.push_back(c);
    }
    return out;
}

std::string normalizeForSort(const std::string& utf8) {
    std::string out;
    for (uint32_t c : widenKana(decodeUtf8(utf8))) {
        if (c == 0x30FC || c == 0x2605 || c == 0x2606 || c == ' ' || c == 0x3000) continue;  // ー ★ ☆ 空白は無視
        appendUtf8(out, foldChar(c));
    }
    return out;
}

bool matchesQuery(const std::string& name, const std::string& query) {
    if (query.empty()) return true;
    return normalizeForSort(name).find(normalizeForSort(query)) != std::string::npos;
}

// ---- データ表 -------------------------------------------------------------------

bool DataTable::loadTsv(const std::string& text) {
    rows_.clear();
    byId_.clear();
    byIndex_.clear();
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        size_t t1 = line.find('\t'), t2 = line.find('\t', t1 + 1);
        if (t1 == std::string::npos || t2 == std::string::npos) continue;
        DataEntry e;
        e.id = static_cast<uint32_t>(std::strtoul(line.substr(0, t1).c_str(), nullptr, 10));
        std::string idx = line.substr(t1 + 1, t2 - t1 - 1);
        e.index = idx.empty() ? -1 : std::atoi(idx.c_str());
        e.name = line.substr(t2 + 1);
        e.sortKey = normalizeForSort(e.name);
        rows_.push_back(std::move(e));
    }
    for (size_t i = 0; i < rows_.size(); ++i) {
        byId_.emplace(rows_[i].id, i);
        if (rows_[i].index >= 0) byIndex_.emplace(rows_[i].index, i);
    }
    return !rows_.empty();
}

const DataEntry* DataTable::byId(uint32_t id) const {
    auto it = byId_.find(id);
    return it == byId_.end() ? nullptr : &rows_[it->second];
}

const DataEntry* DataTable::byIndex(int index) const {
    auto it = byIndex_.find(index);
    return it == byIndex_.end() ? nullptr : &rows_[it->second];
}

std::string DataTable::nameOf(uint32_t id) const {
    if (const DataEntry* e = byId(id)) return e->name;
    char buf[32];
    std::snprintf(buf, sizeof buf, "(不明 0x%08X)", static_cast<unsigned>(id));
    return buf;
}

// ---- 並べ替え -------------------------------------------------------------------

const char* sortKeyLabel(SortKey k) {
    switch (k) {
    case SortKey::SaveOrder: return "ゲーム内の順";
    case SortKey::Number: return "番号順";
    case SortKey::Name: return "名前順";
    case SortKey::Id: return "ID順";
    case SortKey::Count: return "個数順";
    case SortKey::Level: return "レベル順";
    case SortKey::Value: return "数値順";
    }
    return "";
}

std::vector<int> applyQuery(const std::vector<ListRow>& rows, const ListQuery& q) {
    std::vector<int> idx;
    std::string needle = normalizeForSort(q.text);
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const ListRow& r = rows[i];
        if (q.hideEmpty && r.empty) continue;
        if (q.flaggedOnly > 0 && !r.flagged) continue;
        if (q.flaggedOnly < 0 && r.flagged) continue;
        if (!needle.empty()) {
            const std::string& key = r.sortKey.empty() ? normalizeForSort(r.name) : r.sortKey;
            if (key.find(needle) == std::string::npos) continue;
        }
        idx.push_back(i);
    }
    auto cmp = [&](int a, int b) -> int {          // -1 / 0 / 1
        const ListRow &x = rows[a], &y = rows[b];
        auto three = [](auto u, auto v) { return u < v ? -1 : (v < u ? 1 : 0); };
        switch (q.key) {
        case SortKey::SaveOrder: return three(x.saveIndex, y.saveIndex);
        case SortKey::Number: {
            // 番号の無いものは最後
            if ((x.number < 0) != (y.number < 0)) return x.number < 0 ? 1 : -1;
            return three(x.number, y.number);
        }
        case SortKey::Name: {
            const std::string& kx = x.sortKey.empty() ? x.name : x.sortKey;
            const std::string& ky = y.sortKey.empty() ? y.name : y.sortKey;
            return three(kx, ky);
        }
        case SortKey::Id: return three(x.id, y.id);
        case SortKey::Count: return three(x.count, y.count);
        case SortKey::Level: return three(x.level, y.level);
        case SortKey::Value: return three(x.value, y.value);
        }
        return 0;
    };
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
        const ListRow &x = rows[a], &y = rows[b];
        if (x.empty != y.empty) return !x.empty;              // 降順でも空きは最後
        int c = cmp(a, b);
        if (c == 0) return x.saveIndex < y.saveIndex;          // 同じ値どうしは常にゲーム内の順
        return q.descending ? c > 0 : c < 0;
    });
    return idx;
}

}  // namespace yw
