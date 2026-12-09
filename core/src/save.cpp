#include "ywcore/save.hpp"

#include <algorithm>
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

void SaveBody::reorder(std::vector<Section*>& order) const {
    // ゲームと同じく、セクション 1 と 7 (見出し・末尾込み) の CRC32 を種にした乱数で並びを混ぜる
    std::vector<uint8_t> ids(kYW2Order, kYW2Order + 16);
    Xorshift r1(crc32(withHeaderFooter(0x01)));
    Xorshift r7(crc32(withHeaderFooter(0x07)));
    for (uint32_t i = 5; i > 0; --i) std::swap(ids[r1.next(i + 1) + 1], ids[i + 1]);
    for (uint32_t i = 6; i > 0; --i) std::swap(ids[r7.next(i + 1) + 8], ids[i + 8]);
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
    if (shuffle && game == Game::YW2) {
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

LoadError SaveFile::load(const Bytes& game, const Bytes& head, Game g) {
    if (game.size() < 32 + 8) return LoadError::Decrypt;
    std::memcpy(nonce_, game.data(), 12);
    Bytes sealed(game.begin() + 16, game.end());

    std::vector<std::array<uint8_t, 16>> keys;
    std::array<uint8_t, 16> k;
    std::memcpy(k.data(), kYW2FixedKey, 16);
    keys.push_back(k);
    if (!head.empty()) {
        // 元祖・本家 2.x: 復号した head.yw の 0x0C の値を種に鍵を作る (Editor 2: 0x41f020)
        auto h = processYW(head, false);
        if (!h) return LoadError::HeadDecrypt;
        if (h->size() >= 0x10) {
            Xorshift rng(rd32(h->data() + 0x0C));
            for (auto& b : k) b = static_cast<uint8_t>(rng.next(0x100));
            keys.push_back(k);
        }
    }
    std::optional<Bytes> first;
    for (size_t i = 0; i < keys.size() && !first; ++i) {
        first = ccmDecrypt(keys[i].data(), nonce_, sealed);
        if (first) {
            std::memcpy(key_, keys[i].data(), 16);
            usedFixedKey = (i == 0);
        }
    }
    if (!first) return LoadError::Decrypt;
    auto second = processYW(*first, false);
    if (!second) return LoadError::YWLayer;
    std::memcpy(ywTail_, second->data() + second->size() - 8, 8);
    second->resize(second->size() - 8);
    body.game = g;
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
