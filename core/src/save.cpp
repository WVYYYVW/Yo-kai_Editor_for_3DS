#include "ywcore/save.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <map>

namespace yw {

const char* describe(LoadError e) {
    switch (e) {
    case LoadError::None: return "OK";
    case LoadError::HeadDecrypt: return "head.yw を復号できません";
    case LoadError::Decrypt: return "game*.yw を復号できません (鍵が合いません)";
    case LoadError::YWLayer: return "セーブの検査値 (CRC32) が合いません";
    case LoadError::Parse: return "セーブの構造を読み取れません";
    }
    return "?";
}

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

// ---- 区切り (Editor 2: 0x41f240、B2: SaveManager::parseSavedata と同じ手順) ----------------

bool SaveBody::parse(const Bytes& b) {
    root_.reset();
    size_t pos = 0;
    auto get = [&](uint32_t& v) {
        if (pos + 4 > b.size()) return false;
        v = rd32(&b[pos]);
        pos += 4;
        return true;
    };
    uint32_t h1, h2;
    if (!get(h1) || (h1 & 0xFFFF) != 0xFFFE || !get(h2)) return false;
    auto root = std::make_unique<Section>();
    root->id = h2 & 0xFF;
    root->size = h2 >> 8;
    root->offset = static_cast<uint32_t>(pos);
    std::vector<Section*> stack{root.get()};

    while (pos < b.size()) {
        uint32_t size = 4;
        if (!get(h1)) break;
        while ((h1 & 0xFFFF) == 0xFFFE) {                // 新しいセクションの見出し
            if (!get(h2) || stack.empty()) return false;
            size = h2 >> 8;
            if (pos + size > b.size()) return false;
            auto s = std::make_unique<Section>();
            s->id = h2 & 0xFF;
            s->size = size;
            s->offset = static_cast<uint32_t>(pos);
            s->parent = stack.back();
            Section* raw = s.get();
            stack.back()->children.push_back(std::move(s));
            stack.push_back(raw);
            if (!get(h1)) return false;
        }
        if ((h1 & 0xFFFF) == 0xFEFF) {                   // セクションの末尾
            if (stack.empty()) return false;
            stack.pop_back();
        }
        pos += size - 4;
    }
    if (!stack.empty()) return false;
    data_ = b;
    root_ = std::move(root);
    return true;
}

const Section* SaveBody::find(uint32_t id) const {
    const Section* hit = nullptr;
    std::function<void(const Section*)> walk = [&](const Section* s) {
        if (hit) return;
        if (s != root_.get() && s->id == id) { hit = s; return; }
        for (auto& c : s->children) walk(c.get());
    };
    if (root_) walk(root_.get());
    return hit;
}

std::vector<const Section*> SaveBody::all() const {
    std::vector<const Section*> out;
    std::function<void(const Section*)> walk = [&](const Section* s) {
        out.push_back(s);
        for (auto& c : s->children) walk(c.get());
    };
    if (root_) walk(root_.get());
    return out;
}

uint32_t SaveBody::read(uint32_t id, uint32_t off, int width) const {
    const Section* s = find(id);
    if (!s || off + width > s->size) return 0;
    uint32_t v = 0;
    for (int i = 0; i < width; ++i) v |= uint32_t(data_[s->offset + off + i]) << (8 * i);
    return v;
}

bool SaveBody::write(uint32_t id, uint32_t off, int width, uint32_t value) {
    const Section* s = find(id);
    if (!s || off + width > s->size) return false;      // セクション境界を越える書き込みはしない
    for (int i = 0; i < width; ++i) data_[s->offset + off + i] = static_cast<uint8_t>(value >> (8 * i));
    return true;
}

Bytes SaveBody::readBytes(uint32_t id, uint32_t off, uint32_t len) const {
    const Section* s = find(id);
    if (!s || off + len > s->size) return {};
    return Bytes(data_.begin() + s->offset + off, data_.begin() + s->offset + off + len);
}

bool SaveBody::writeBytes(uint32_t id, uint32_t off, const Bytes& d) {
    const Section* s = find(id);
    if (!s || off + d.size() > s->size) return false;
    std::copy(d.begin(), d.end(), data_.begin() + s->offset + off);
    return true;
}

Bytes SaveBody::withHeaderFooter(uint32_t id) const {
    const Section* s = find(id);
    if (!s) return {};
    return Bytes(data_.begin() + s->offset - 8, data_.begin() + s->offset + s->size + 4);
}

// ---- 書き出し (Editor 2: 0x41fe70 の並べ替え + 書き出し) ---------------------------------

// 妖怪ウォッチ2 のセクションの既定の順 (Editor 2: 0x441c40 の 16 バイト)
static const uint8_t kYW2Order[16] = {0x01, 0x03, 0x0b, 0x0f, 0x10, 0x11, 0x02, 0x07,
                                      0x08, 0x0c, 0x0d, 0x0e, 0x12, 0x14, 0x15, 0x00};

// 妖怪ウォッチ3 の既定の順 (Editor 3: .rdata 0x45cc6c の 22 バイト)。docs/spec_yw3_save.md §5.3
static const uint8_t kYW3Order[22] = {1, 3, 11, 15, 17, 2, 23, 24, 35, 7, 8, 29, 12, 13, 14, 18, 20, 21, 32, 33, 34, 41};

// バスターズ: セクション 0xF3 の中は 1, 3, 7 の後に、この 8 つを混ぜた順で並ぶ (yw_save の gamefix/busters.py)
static const uint8_t kYWBOrder[8] = {0x0B, 0x0E, 0x02, 0x08, 0x0D, 0x12, 0x0F, 0x0C};

void SaveBody::reorder(std::vector<Section*>& order) const {
    // ゲームと同じく、セクション 1 と 7 (見出し・末尾込み) の CRC32 を種にした乱数で並びを混ぜる
    Xorshift r1(crc32(withHeaderFooter(0x01)));
    Xorshift r7(crc32(withHeaderFooter(0x07)));
    std::vector<uint8_t> ids;
    if (game == Game::YWB) {
        // セクション 1, 3, 7 の CRC32 を種にした乱数で、順に 3 回混ぜる。ゲームはこの順でないと読まない
        Xorshift r3(crc32(withHeaderFooter(0x03)));
        ids = {0x01, 0x03, 0x07};
        std::vector<uint8_t> st(kYWBOrder, kYWBOrder + 8);
        for (Xorshift* r : {&r1, &r3, &r7})
            for (uint32_t i = 7; i > 0; --i) std::swap(st[r->next(i + 1)], st[i]);
        ids.insert(ids.end(), st.begin(), st.end());
    } else if (game == Game::YW2) {
        ids.assign(kYW2Order, kYW2Order + 16);
        for (uint32_t i = 5; i > 0; --i) std::swap(ids[r1.next(i + 1) + 1], ids[i + 1]);
        for (uint32_t i = 6; i > 0; --i) std::swap(ids[r7.next(i + 1) + 8], ids[i + 8]);
    } else {
        // 妖怪ウォッチ3 (Editor 3: 0x4239a0)。添字 0 (セクション 1) と 9 (セクション 7) は動かさない
        ids.assign(kYW3Order, kYW3Order + 22);
        for (uint32_t i = 7; i > 0; --i) std::swap(ids[r1.next(i + 1) + 1], ids[i + 1]);
        for (uint32_t i = 11; i > 0; --i) std::swap(ids[r7.next(i + 1) + 10], ids[i + 10]);
        // セクション 0xF2 の先頭 1 バイトが 4 以上なら、42 も末尾へ
        if (const Section* f2 = find(0xF2))
            if (f2->size > 0 && data_[f2->offset] >= 4) ids.push_back(42);
    }
    for (uint8_t id : ids)
        if (const Section* s = find(id)) order.push_back(const_cast<Section*>(s));
}

Bytes SaveBody::serialize(bool shuffle) const {
    Bytes out;
    out.reserve(data_.size());
    if (!root_) return out;
    // 親ごとの子の並び (元の木は変えずに、書き出す順だけを決める)
    std::map<const Section*, std::vector<const Section*>> kids;
    for (const Section* s : all())
        for (auto& c : s->children) kids[s].push_back(c.get());
    if (shuffle) {
        std::vector<Section*> order;
        reorder(order);
        for (Section* s : order) {                       // 指定順に、親の子の末尾へ移す
            auto& v = kids[s->parent];
            v.erase(std::remove(v.begin(), v.end(), s), v.end());
            v.push_back(s);
        }
    }
    std::function<void(const Section*)> emit = [&](const Section* s) {
        out.insert(out.end(), data_.begin() + s->offset - 8, data_.begin() + s->offset);     // 見出し
        auto it = kids.find(s);
        if (it == kids.end() || it->second.empty()) {
            out.insert(out.end(), data_.begin() + s->offset, data_.begin() + s->offset + s->size + 4);
        } else {
            for (const Section* c : it->second) emit(c);
            out.insert(out.end(), data_.begin() + s->offset + s->size, data_.begin() + s->offset + s->size + 4);
        }
    };
    emit(root_.get());
    // 本体の後ろに余分なデータがあれば残す (Editor 2 v0.2.2 の修正と同じ扱い)
    size_t end = root_->offset + root_->size + 4;
    if (end < data_.size()) out.insert(out.end(), data_.begin() + end, data_.end());
    return out;
}

// ---- game*.yw ------------------------------------------------------------------------------

// 真打、元祖・本家 1.x の固定の鍵 (Editor 2: 0x41b9e0 で最初に試す)
static const uint8_t kYW2FixedKey[16] = {'5', '+', 'N', 'I', '8', 'W', 'V', 'q', '0', '9', 'V', '7', 'L', 'I', '5', 'w'};

// 妖怪ウォッチ3 の鍵 (Editor 3: 0x422620 genKey)。復号した head.yw のスロット index (1, 2) の要約から作る。
// docs/spec_yw3_save.md §4.2。範囲外の読みは 0 (Editor 3 と同じ)
static std::array<uint8_t, 16> yw3Key(const Bytes& h, int index) {
    auto u32at = [&](size_t o) -> uint32_t { return o + 4 <= h.size() ? rd32(h.data() + o) : 0; };
    uint32_t r = index > 0 ? static_cast<uint32_t>(index) : u32at(0x10);
    if (r) r -= 1;
    size_t slot = r * 0xA8 + 0x20;
    Xorshift rng(u32at(0x0C) ^ u32at(slot + 0x38));
    uint32_t skip = 0;
    for (int i = 0; i < 6; ++i) skip += u32at(slot + 0x40 + 4 * i);
    for (uint32_t i = skip & 0xFF; i > 0; --i) rng.next();
    std::array<uint8_t, 16> k;
    for (auto& b : k) b = static_cast<uint8_t>(rng.next(0x100));
    return k;
}

// バスターズの鍵 (yw_save: ywb_proc を元に、実際のセーブで確かめたもの)。
// 復号した head.yw の、スロット index (1〜3) の要約 (0x39C8 + 0x78 × (index - 1)) から作る。
// game1.yw はスロット 1、game2.yw はスロット 2 … の要約を使う (yw_save は「今のスロット」0x10 だけを使うので、
// 他のスロットを開けない)。月兎組 (getto) では、要約の先頭の値の 0x4000 が立っていれば種を反転する
static std::array<uint8_t, 16> ywbKey(const Bytes& h, int index, bool getto) {
    auto u32at = [&](size_t o) -> uint32_t { return o + 4 <= h.size() ? rd32(h.data() + o) : 0; };
    auto sub = [&](uint32_t r1) -> uint32_t {
        size_t pos = static_cast<size_t>(index - 1) * 0x78 + 0x39C8;
        return u32at(pos + r1 * 4 + 0x18);
    };
    uint32_t seed = u32at(0x0C) ^ sub(0x0C);
    if (getto && (sub(0) & 0x4000)) seed = ~seed;
    Xorshift rng(seed);
    for (uint32_t i = sub(0x0A) & 0xFF; i > 0; --i) rng.next();     // YWCipher の表を作る分だけ進める
    std::array<uint8_t, 16> k;
    for (auto& b : k) b = static_cast<uint8_t>(rng.next(0x100));
    return k;
}

LoadError SaveFile::load(const Bytes& game, const Bytes& head, Game g) {
    if (game.size() < 32 + 8) return LoadError::Decrypt;
    std::memcpy(nonce_, game.data(), 12);
    Bytes sealed(game.begin() + 16, game.end());

    // 試す鍵の候補 (鍵, どのゲームの鍵か)。MAC が合った鍵でゲームの種類も決まる。
    // 指定されたゲームの鍵を先に試す
    struct Cand { std::array<uint8_t, 16> key; Game game; bool fixed; };
    std::vector<Cand> yw2, yw3, ywb;
    std::array<uint8_t, 16> k;
    std::memcpy(k.data(), kYW2FixedKey, 16);
    yw2.push_back({k, Game::YW2, true});
    if (!head.empty()) {
        auto h = processYW(head, false);
        if (!h) return LoadError::HeadDecrypt;
        // 元祖・本家 2.x: 復号した head.yw の 0x0C の値を種に鍵を作る (Editor 2: 0x41f020)
        if (h->size() >= 0x10) {
            Xorshift rng(rd32(h->data() + 0x0C));
            for (auto& b : k) b = static_cast<uint8_t>(rng.next(0x100));
            yw2.push_back({k, Game::YW2, false});
        }
        yw3.push_back({yw3Key(*h, 1), Game::YW3, false});
        yw3.push_back({yw3Key(*h, 2), Game::YW3, false});
        for (int i = 1; i <= 3; ++i) {
            ywb.push_back({ywbKey(*h, i, true), Game::YWB, false});
            auto plain = ywbKey(*h, i, false);
            if (plain != ywb.back().key) ywb.push_back({plain, Game::YWB, false});
        }
    }
    // 指定されたゲームの鍵を先に、残りをその後に試す
    std::vector<Cand> keys;
    for (auto* list : {&yw2, &yw3, &ywb})
        if (!list->empty() && list->front().game == g) keys.insert(keys.end(), list->begin(), list->end());
    for (auto* list : {&yw2, &yw3, &ywb})
        if (list->empty() || list->front().game != g) keys.insert(keys.end(), list->begin(), list->end());

    std::optional<Bytes> first;
    Game found = g;
    for (size_t i = 0; i < keys.size() && !first; ++i) {
        first = ccmDecrypt(keys[i].key.data(), nonce_, sealed);
        if (first) {
            std::memcpy(key_, keys[i].key.data(), 16);
            usedFixedKey = keys[i].fixed;
            found = keys[i].game;
        }
    }
    if (!first) return LoadError::Decrypt;
    auto second = processYW(*first, false);
    if (!second) return LoadError::YWLayer;
    std::memcpy(ywTail_, second->data() + second->size() - 8, 8);
    second->resize(second->size() - 8);
    body.game = found;
    return body.parse(*second) ? LoadError::None : LoadError::Parse;
}

LoadError SaveFile::loadDecrypted(const Bytes& d, Game g) {
    if (d.size() < 0x20 + 8) return LoadError::Parse;
    std::memcpy(nonce_, d.data(), 12);
    std::memcpy(key_, d.data() + 0x10, 16);
    std::memcpy(ywTail_, d.data() + d.size() - 8, 8);
    body.game = g;
    return body.parse(Bytes(d.begin() + 0x20, d.end() - 8)) ? LoadError::None : LoadError::Parse;
}

Bytes SaveFile::save() const {
    Bytes plain = body.serialize(true);
    plain.insert(plain.end(), ywTail_, ywTail_ + 8);
    Bytes second = *processYW(plain, true);
    Bytes sealed = ccmEncrypt(key_, nonce_, second);
    Bytes out(nonce_, nonce_ + 12);
    out.insert(out.end(), 4, 0);
    out.insert(out.end(), sealed.begin(), sealed.end());
    return out;
}

Bytes SaveFile::saveDecrypted() const {
    Bytes out(nonce_, nonce_ + 12);
    out.insert(out.end(), 4, 0);
    out.insert(out.end(), key_, key_ + 16);
    Bytes b = body.serialize(false);
    out.insert(out.end(), b.begin(), b.end());
    out.insert(out.end(), ywTail_, ywTail_ + 8);
    return out;
}

}  // namespace yw
