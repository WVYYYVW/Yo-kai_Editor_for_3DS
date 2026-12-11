// 妖怪ウォッチ2 (元祖・本家・真打) のセーブの編集項目。
// 位置と大きさは docs/spec_items_player.md と docs/spec_youkai.md (Yo-kai Editor 2 の解析と実セーブで確認) による。
#include <algorithm>
#include <cstring>
#include <ctime>
#include <set>
#include <vector>

#include "ywcore/specs.hpp"

namespace yw {

namespace {

constexpr uint32_t SEC_YOUKAI = 0x07, SEC_YOUKAI_ORDER = 0x0a, SEC_ITEMS = 0x04, SEC_EQUIP = 0x05,
                   SEC_IMPORTANT = 0x06, SEC_SOUL = 0x13, SEC_MEDAL = 0x01, SEC_MONEY = 0x09, SEC_MYID = 0x14;
// 入手の通し番号: 妖怪の枠の +0x52 (u16)。最後に配った番号はセクション 9 の +0x12 (u16)。
// 実セーブ 20 個で、どの妖怪の番号もこれ以下で、いちばん新しい妖怪の番号がここと同じか 1 小さい (逃がした分)
constexpr uint32_t Y_GOT = 0x52, GOT_LAST = 0x12;
// 技 3 つ (こうげき・ようじゅつ・ひっさつわざ) の記録: 妖怪の枠の +0x28 から 4 バイトずつ。
// +0 次のレベルまでの残り (レベル 10 では 0)、+2 レベル (1〜10)、+3 ふつうは 8 (意味は不明)。
// 実セーブ 24 個・約 5,000 体で、レベルは 0 (エディタで加えた妖怪) か 1〜10 だけ
constexpr uint32_t Y_TECH = 0x28, TECH_COUNT = 3, TECH_MAX = 10;
// 持ち物 (そうびか魂の枠のキー)。+0x24 にも魂のキーが入っている妖怪がいるが、意味は未確認
constexpr uint32_t Y_HELD = 0x20;
// 元祖・本家の区分と見られる 1 バイト (推定。ゲームで仲間にした妖怪はほぼ 1)
constexpr uint32_t Y_ORIGIN = 0x39;
const char* const kTechName[TECH_COUNT] = {"こうげき", "ようじゅつ", "ひっさつわざ"};
const char* const kTechKey[TECH_COUNT] = {"atkLv", "inspLv", "soulLv"};

FieldDef num(const char* key, const char* label, uint32_t off, int width, long long mn, long long mx,
             const char* help = "", bool isSigned = false) {
    FieldDef f;
    f.key = key; f.label = label; f.help = help; f.kind = FieldKind::Number;
    f.offset = off; f.width = width; f.min = mn; f.max = mx; f.isSigned = isSigned;
    return f;
}
FieldDef table(const char* key, const char* label, uint32_t off, int width, const DataTable* t, const char* help = "") {
    FieldDef f = num(key, label, off, width, 0, 0xFFFFFFFFll, help);
    f.kind = FieldKind::Table;
    f.table = t;
    return f;
}
FieldDef advanced(FieldDef f) {   // 番号1・番号2 など、ふつうは変えない項目
    f.help = "ゲームが中で使う通し番号です。ふつうは変えないでください (一覧の「自動付番」で振り直せます)";
    return f;
}

bool idIsZero(const Bytes& e) { return e.size() >= 8 && !(e[4] | e[5] | e[6] | e[7]); }

uint32_t rd32(const Bytes& e, size_t o) { return e[o] | e[o + 1] << 8 | e[o + 2] << 16 | static_cast<uint32_t>(e[o + 3]) << 24; }
void wr32(Bytes& e, size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) e[o + i] = static_cast<uint8_t>(v >> (8 * i)); }
uint16_t rd16(const Bytes& e, size_t o) { return static_cast<uint16_t>(e[o] | e[o + 1] << 8); }
void wr16(Bytes& e, size_t o, uint16_t v) { e[o] = static_cast<uint8_t>(v); e[o + 1] = static_cast<uint8_t>(v >> 8); }

}  // namespace

// 一覧の自動付番 (Editor 2 と同じ): ID が 0 でない枠に、番号1 = 基準値 + k、番号2 = k + 1
int autoNumber(SaveBody& b, const EntrySpec& s, uint16_t base) {
    int k = 0;
    for (uint32_t i = 0; i < s.count; ++i) {
        Bytes e = readEntry(b, s, i);
        if (idIsZero(e)) continue;
        wr16(e, 0, static_cast<uint16_t>(base + k));
        wr16(e, 2, static_cast<uint16_t>(k + 1));
        writeEntry(b, s, i, e);
        ++k;
    }
    return k;
}

int addAllMissing(SaveBody& b, const EntrySpec& s, const DataTable& t, uint16_t base) {
    const FieldDef *idf = nullptr, *n1 = nullptr, *n2 = nullptr, *cnt = nullptr;
    for (auto& f : s.fields) {
        if (f.key == "id") idf = &f;
        else if (f.key == "num1") n1 = &f;
        else if (f.key == "num2") n2 = &f;
        else if (f.key == "count") cnt = &f;
    }
    if (!idf) return 0;
    std::set<long long> have, usedN1;
    long long maxN1 = static_cast<long long>(base) - 1, maxN2 = 0;
    for (uint32_t i = 0; i < s.count; ++i) {
        Bytes e = readEntry(b, s, i);
        if (entryIsEmpty(s, e)) continue;
        have.insert(readField(e, *idf));
        if (n1) {
            long long v = readField(e, *n1);
            usedN1.insert(v);
            maxN1 = std::max(maxN1, v);
        }
        if (n2) maxN2 = std::max(maxN2, readField(e, *n2));
    }
    int added = 0;
    for (auto& d : t.entries()) {
        if (!d.id || have.count(d.id)) continue;
        int idx = firstEmpty(b, s);
        if (idx < 0) break;
        Bytes e(s.size, 0);
        if (n1) {
            long long v = static_cast<long long>(base) + idx;
            if (usedN1.count(v)) v = maxN1 + 1;
            writeField(e, *n1, std::min(v, n1->max));
            usedN1.insert(v);
            maxN1 = std::max(maxN1, v);
        }
        if (n2) writeField(e, *n2, ++maxN2);
        writeField(e, *idf, d.id);
        if (cnt) writeField(e, *cnt, 1);
        writeEntry(b, s, static_cast<uint32_t>(idx), e);
        have.insert(d.id);
        ++added;
    }
    return added;
}

// ---- 妖怪の持ち物 ----

namespace {
const FieldDef* fieldByKey(const EntrySpec& s, const char* key) {
    for (auto& f : s.fields)
        if (f.key == key) return &f;
    return nullptr;
}
// key の物がある一覧と枠の位置を探す
bool findHeld(const SaveBody& b, const GameSpecs& s, const HeldSlot& slot, uint32_t key, const HeldSource** src,
              uint32_t* index) {
    if (!key) return false;
    for (auto& hs : slot.sources) {
        if (hs.list >= s.lists.size()) continue;
        const EntrySpec& l = s.lists[hs.list];
        for (uint32_t i = 0; i < l.count; ++i) {
            Bytes e = readEntry(b, l, i);
            if (entryIsEmpty(l, e) || rd32(e, 0) != key) continue;
            *src = &hs;
            *index = i;
            return true;
        }
    }
    return false;
}
std::string heldLabel(const EntrySpec& l, const HeldSource& hs, const Bytes& e, bool* available) {
    const FieldDef* idf = fieldByKey(l, "id");
    uint32_t id = idf ? static_cast<uint32_t>(readField(e, *idf)) : 0;
    std::string name = idf && idf->table ? idf->table->nameOf(id) : std::to_string(id);
    if (hs.flag) {
        *available = e[hs.mark] == 0;
        std::string lv;
        if (const FieldDef* f = fieldByKey(l, "level")) lv = " Lv" + std::to_string(readField(e, *f));
        return name + lv + (*available ? "" : " (持たせ中)");
    }
    int left = static_cast<int>(e[hs.countAt]) - static_cast<int>(e[hs.mark]);
    *available = left > 0;
    return name + " (残り " + std::to_string(std::max(left, 0)) + ")";
}
}  // namespace

const HeldSlot* findHeldSlot(const GameSpecs& s, uint32_t offset) {
    for (auto& h : s.heldSlots)
        if (h.offset == offset) return &h;
    return nullptr;
}

std::vector<HeldChoice> heldChoices(const SaveBody& b, const GameSpecs& s, uint32_t offset) {
    std::vector<HeldChoice> out;
    const HeldSlot* slot = findHeldSlot(s, offset);
    if (!slot) return out;
    for (auto& hs : slot->sources) {
        if (hs.list >= s.lists.size()) continue;
        const EntrySpec& l = s.lists[hs.list];
        for (uint32_t i = 0; i < l.count; ++i) {
            Bytes e = readEntry(b, l, i);
            if (entryIsEmpty(l, e)) continue;
            if (hs.only && !hs.only->byId(rd32(e, 4))) continue;
            HeldChoice c;
            c.key = rd32(e, 0);
            c.label = heldLabel(l, hs, e, &c.available);
            out.push_back(c);
        }
    }
    return out;
}

std::string heldName(const SaveBody& b, const GameSpecs& s, uint32_t offset, uint32_t key) {
    if (!key) return "(なし)";
    const HeldSlot* slot = findHeldSlot(s, offset);
    const HeldSource* hs = nullptr;
    uint32_t i = 0;
    if (slot && findHeld(b, s, *slot, key, &hs, &i)) {
        const EntrySpec& l = s.lists[hs->list];
        Bytes e = readEntry(b, l, i);
        const FieldDef* idf = fieldByKey(l, "id");
        uint32_t id = idf ? static_cast<uint32_t>(readField(e, *idf)) : 0;
        return idf && idf->table ? idf->table->nameOf(id) : std::to_string(id);
    }
    return "(見つからない 番号 " + std::to_string(key & 0xFFFF) + "-" + std::to_string(key >> 16) + ")";
}

bool duplicateYoukai(SaveBody& b, const GameSpecs& s, uint32_t srcIndex, int& newIndex, std::string& err) {
    if (srcIndex >= s.youkai.count) { err = "妖怪の枠が見つかりません。"; return false; }
    Bytes src = readEntry(b, s.youkai, srcIndex);
    if (idIsZero(src)) { err = "空きの枠は複製できません。"; return false; }
    if (!s.addYoukai) { err = "このゲームでは妖怪を加えられません。"; return false; }
    if (!s.addYoukai(b, rd32(src, 4), newIndex, err)) return false;
    Bytes made = readEntry(b, s.youkai, static_cast<uint32_t>(newIndex));
    Bytes e = src;
    for (auto& [off, len] : s.youkaiOwnBytes)
        for (uint32_t k = off; k < off + len && k < e.size(); ++k) e[k] = made[k];
    for (uint32_t off : s.youkaiRefOffsets)
        if (off + 4 <= e.size()) wr32(e, off, 0);
    if (!writeEntry(b, s.youkai, static_cast<uint32_t>(newIndex), e)) { err = "書き込めませんでした。"; return false; }
    return true;
}

bool duplicateListEntry(SaveBody& b, const GameSpecs& s, const EntrySpec& list, uint32_t srcIndex, int& newIndex,
                        std::string& err) {
    if (srcIndex >= list.count) { err = "枠が見つかりません。"; return false; }
    Bytes e = readEntry(b, list, srcIndex);
    if (entryIsEmpty(list, e)) { err = "空きの枠は複製できません。"; return false; }
    int idx = firstEmpty(b, list);
    if (idx < 0) { err = list.name + "の枠がいっぱいです。"; return false; }
    assignNewKey(b, s, list, static_cast<uint32_t>(idx), e);
    for (auto& h : s.heldSlots)
        for (auto& src : h.sources)
            if (src.list < s.lists.size() && &s.lists[src.list] == &list && src.mark < e.size()) e[src.mark] = 0;
    if (!writeEntry(b, list, static_cast<uint32_t>(idx), e)) { err = "書き込めませんでした。"; return false; }
    newIndex = idx;
    return true;
}

void assignNewKey(const SaveBody& b, const GameSpecs& s, const EntrySpec& list, uint32_t index, Bytes& e) {
    const FieldDef *n1 = nullptr, *n2 = nullptr;
    for (auto& f : list.fields) {
        if (f.key == "num1") n1 = &f;
        else if (f.key == "num2") n2 = &f;
    }
    if (!n1 && !n2) return;
    long long base = n1 ? n1->min : 0;
    std::set<long long> usedN1;
    long long maxN1 = base - 1, maxN2 = 0;
    for (uint32_t i = 0; i < list.count; ++i) {
        Bytes o = readEntry(b, list, i);
        if (entryIsEmpty(list, o)) continue;
        if (n1) {
            long long v = readField(o, *n1);
            usedN1.insert(v);
            maxN1 = std::max(maxN1, v);
        }
        if (n2) maxN2 = std::max(maxN2, readField(o, *n2));
    }
    // 妖怪の参照のうち、この一覧の番号1 の範囲 (基準値から 0x1000) にあるもの
    if (n1)
        for (uint32_t i = 0; i < s.youkai.count; ++i) {
            Bytes y = readEntry(b, s.youkai, i);
            if (entryIsEmpty(s.youkai, y)) continue;
            for (uint32_t off : s.youkaiRefOffsets) {
                if (off + 4 > y.size()) continue;
                uint32_t k = rd32(y, off);
                long long v = k & 0xFFFF;
                if (!k || v < base || v >= base + 0x1000) continue;
                usedN1.insert(v);
                maxN1 = std::max(maxN1, v);
                maxN2 = std::max(maxN2, static_cast<long long>(k >> 16));
            }
        }
    if (n1) {
        long long v = base + index;
        if (usedN1.count(v)) v = maxN1 + 1;
        writeField(e, *n1, std::min(v, n1->max));
    }
    if (n2) writeField(e, *n2, std::min(maxN2 + 1, n2->max));
}

bool setHeld(SaveBody& b, const GameSpecs& s, uint32_t youkaiIndex, uint32_t offset, uint32_t key, std::string& err) {
    const HeldSlot* slot = findHeldSlot(s, offset);
    const EntrySpec& ys = s.youkai;
    if (!slot || youkaiIndex >= ys.count) { err = "持ち物の場所がありません。"; return false; }
    Bytes ye = readEntry(b, ys, youkaiIndex);
    uint32_t old = rd32(ye, offset);
    if (old == key) return true;
    // 新しい物が持たせられるか
    const HeldSource* nsrc = nullptr;
    uint32_t ni = 0;
    if (key) {
        if (!findHeld(b, s, *slot, key, &nsrc, &ni)) { err = "選んだ物が見つかりません。"; return false; }
        Bytes ne = readEntry(b, s.lists[nsrc->list], ni);
        bool ok = false;
        heldLabel(s.lists[nsrc->list], *nsrc, ne, &ok);
        if (!ok) {
            err = nsrc->flag ? "この魂は、ほかの妖怪が持っています。先にその妖怪から外してください。"
                             : "この そうびは、残りがありません (全部 ほかの妖怪が持っています)。";
            return false;
        }
    }
    // 前の物を戻す (魂は、ほかの妖怪がまだ同じ魂を指していれば印を残す)
    const HeldSource* osrc = nullptr;
    uint32_t oi = 0;
    if (findHeld(b, s, *slot, old, &osrc, &oi)) {
        const EntrySpec& l = s.lists[osrc->list];
        Bytes oe = readEntry(b, l, oi);
        if (osrc->flag) {
            bool other = false;
            for (uint32_t i = 0; i < ys.count && !other; ++i) {
                if (i == youkaiIndex) continue;
                Bytes y2 = readEntry(b, ys, i);
                if (!entryIsEmpty(ys, y2) && rd32(y2, offset) == old) other = true;
            }
            if (!other) oe[osrc->mark] = 0;
        } else if (oe[osrc->mark]) {
            --oe[osrc->mark];
        }
        writeEntry(b, l, oi, oe);
    }
    if (nsrc) {
        const EntrySpec& l = s.lists[nsrc->list];
        Bytes ne = readEntry(b, l, ni);
        if (nsrc->flag) ne[nsrc->mark] = 1;
        else ++ne[nsrc->mark];
        writeEntry(b, l, ni, ne);
    }
    wr32(ye, offset, key);
    writeEntry(b, ys, youkaiIndex, ye);
    return true;
}

namespace {

// 日本語版か (文字列が Shift_JIS か)。Editor 2 の判定 (0x420220) と同じ:
// セクション 0xf2 の先頭が 4 なら真打 (日本語)、そうでなくセクション 0x0b の長さが 0x1394 なら日本語
struct Variant { bool japanese = true, shinuchi = true; };
Variant detect(const SaveBody& b) {
    Variant v;
    v.shinuchi = b.find(0xf2) && b.read(0xf2, 0, 1) == 4;
    const Section* s0b = b.find(0x0b);
    v.japanese = v.shinuchi || (s0b && s0b->size == 0x1394);
    return v;
}

// 図鑑の 1 ビット (図鑑番号 n → start + n/8 の n%8 ビット目、下位ビットから)
bool getBit(const SaveBody& b, uint32_t start, int n) {
    if (n < 1 || n > 448) return false;
    return (b.read(SEC_MEDAL, start + n / 8, 1) >> (n % 8)) & 1;
}
void setBit(SaveBody& b, uint32_t start, int n, bool on) {
    if (n < 1 || n > 448) return;
    uint32_t v = static_cast<uint32_t>(b.read(SEC_MEDAL, start + n / 8, 1));
    v = on ? (v | 1u << (n % 8)) : (v & ~(1u << (n % 8)));
    b.write(SEC_MEDAL, start + n / 8, 1, v);
}

// 妖怪の並び (セクション 0x0a)。使っている枠の (番号1 | 番号2 << 16) が詰めて並ぶ (ゲーム内の一覧の順と思われる)
void orderAdd(SaveBody& b, uint32_t v) {
    const Section* s = b.find(SEC_YOUKAI_ORDER);
    if (!s) return;
    for (uint32_t o = 0; o + 4 <= s->size; o += 4)
        if (static_cast<uint32_t>(b.read(SEC_YOUKAI_ORDER, o, 4)) == 0) { b.write(SEC_YOUKAI_ORDER, o, 4, v); return; }
}
void orderRemove(SaveBody& b, uint32_t v) {
    const Section* s = b.find(SEC_YOUKAI_ORDER);
    if (!s || !v) return;
    uint32_t n = s->size / 4;
    std::vector<uint32_t> list;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t x = static_cast<uint32_t>(b.read(SEC_YOUKAI_ORDER, 4 * i, 4));
        if (x && x != v) list.push_back(x);
    }
    for (uint32_t i = 0; i < n; ++i) b.write(SEC_YOUKAI_ORDER, 4 * i, 4, i < list.size() ? list[i] : 0);
}

// 並びを直す: 使っている枠をすべて 1 回ずつ、隙間なく並べる (今の順は保ち、抜けている妖怪は最後に足す)。
// 並びに無い妖怪はゲームの一覧に出ないため、追加のたびにそろえる
void orderSync(SaveBody& b, const EntrySpec& ys) {
    const Section* s = b.find(SEC_YOUKAI_ORDER);
    if (!s) return;
    std::vector<uint32_t> keys;          // 使っている枠のキー (枠の順)
    for (uint32_t i = 0; i < ys.count; ++i) {
        Bytes e = readEntry(b, ys, i);
        if (!idIsZero(e)) keys.push_back(rd16(e, 0) | static_cast<uint32_t>(rd16(e, 2)) << 16);
    }
    std::set<uint32_t> want(keys.begin(), keys.end()), done;
    std::vector<uint32_t> list;
    uint32_t n = s->size / 4;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t x = static_cast<uint32_t>(b.read(SEC_YOUKAI_ORDER, 4 * i, 4));
        if (x && want.count(x) && done.insert(x).second) list.push_back(x);
    }
    for (uint32_t k : keys)
        if (done.insert(k).second) list.push_back(k);
    for (uint32_t i = 0; i < n; ++i) b.write(SEC_YOUKAI_ORDER, 4 * i, 4, i < list.size() ? list[i] : 0);
}

}  // namespace

namespace {
const char* const kLoafHelp =
    "さぼり度 (サボり癖) です。戦闘中にどれだけサボるかを表します。"
    "セーブには 0〜5 の数で入っていて、ゲーム内では「超まじめ」〜「超ずぼら」と表示されます。"
    "(数と表示の対応は実セーブの分布からの推定です)";
const char* const kIvHelp =
    "IV (個体値): 妖怪ごとに生まれつき決まる、能力の伸び方の配分。"
    "HP は 2 倍の値で入ります。正しい値は「HP÷2 + ちから + ようりょく + まもり + すばやさ = 40」。"
    "合わないと改造と判定されることがあります (一覧の L メニュー「IVを修正」で直せます)";
const char* const kEvHelp =
    "EV (努力値): 戦闘やアイテムで後から増える分。0〜127。上げるほど各能力が伸びます";
const char* const kScHelp =
    "スポーツクラブで鍛えた分 (−10〜25)。マイナスにもなります";
}  // namespace

void setupYw2Specs(const SaveBody& body, const GameData& d, GameSpecs& s) {
    Variant var = detect(body);
    s = GameSpecs{};
    s.japanese = var.japanese;
    s.shinuchi = var.shinuchi;
    GameSpecs* self = &s;
    const GameData* data = &d;

    // ---- ともだち妖怪 (セクション 7、0x5C × 406) ----
    EntrySpec& y = s.youkai;
    y.name = "ともだち妖怪";
    y.section = SEC_YOUKAI; y.start = 0; y.size = 0x5C; y.count = 406;
    y.isEmpty = idIsZero;
    y.fields.push_back(table("id", "妖怪", 0x04, 4, &d.youkai, "妖怪の種類"));
    {
        FieldDef f; f.key = "nickname"; f.label = "ニックネーム"; f.kind = FieldKind::Text;
        f.offset = 0x08; f.textBytes = 0x18; f.sjis = var.japanese;
        f.help = "空にすると元の名前で表示されます";
        y.fields.push_back(f);
    }
    y.fields.push_back(num("level", "レベル", 0x4F, 1, 1, 99));
    y.fields.push_back(num("exp", "経験値 (このレベル)", 0x34, 4, 0, 999999, "今のレベルになってからためた経験値"));
    // 技レベル (妖怪ウォッチ3 と同じ名前の項目)
    for (uint32_t t = 0; t < TECH_COUNT; ++t) {
        std::string name = kTechName[t];
        FieldDef f = num("", "", Y_TECH + 4 * t + 2, 1, 1, TECH_MAX, "");
        f.key = kTechKey[t];
        f.label = name + "レベル";
        f.help = name + "のレベル (1〜10)。バトルで使うと上がります。"
                 "10 にしたときは、詳しい項目の「" + name + " 次まで」も 0 にしておくとゲームと同じ形になります";
        y.fields.push_back(f);
    }
    {
        FieldDef f = num("loaf", "さぼり度", 0x54, 1, 0, 15, kLoafHelp);
        f.kind = FieldKind::Choice; f.shift = 4; f.bits = 4;
        const char* labels[] = {"超まじめ", "まじめ", "すなお", "気まま", "ずぼら", "超ずぼら"};
        for (int i = 0; i < 6; ++i) f.choices.push_back({i, labels[i]});
        y.fields.push_back(f);
    }
    {
        FieldDef f = num("ai", "せいかく", 0x54, 1, 1, 12, "戦い方の性格 (短気・れいせい など)");
        f.kind = FieldKind::Choice; f.shift = 0; f.bits = 4;
        for (auto& e : d.ai.entries()) f.choices.push_back({static_cast<long long>(e.id), e.name});
        y.fields.push_back(f);
    }
    {
        // 元祖・本家の区分 (推定)。実セーブ 24 個 (すべて真打) で、ゲームで仲間にした妖怪はほぼ 1、
        // 黒鬼・豪怪・厄怪は 2、エディタで加えた妖怪は 0。どの値がゲームのどの表示かは、実機で確かめていない
        FieldDef f = num("origin", "元祖・本家の区分", Y_ORIGIN, 1, 0, 255,
                         "元祖・本家の区分と見られる値 (推定)。ゲームで仲間にした妖怪はほとんど 1、黒鬼・豪怪・厄怪は 2 です。"
                         "ゲームの表示とどう対応するかは、まだ実機で確かめていません");
        f.kind = FieldKind::Choice;
        f.choices = {{0, "0: なし"}, {1, "1: 元祖? (ふつうの妖怪)"}, {2, "2: 本家? (黒鬼など)"}, {3, "3: (未確認)"}};
        y.fields.push_back(f);
    }
    const char* stat[] = {"HP", "ちから", "ようりょく", "まもり", "すばやさ"};
    for (int i = 0; i < 5; ++i) {
        std::string label = std::string("IV ") + stat[i];
        FieldDef f = num("", "", 0x40 + i, 1, 0, i == 0 ? 80 : 40, kIvHelp);
        f.key = "iv" + std::to_string(i); f.label = label;
        y.fields.push_back(f);
    }
    for (int i = 0; i < 5; ++i) {
        FieldDef f = num("", "", 0x45 + i, 1, 0, 127, kEvHelp);
        f.key = "ev" + std::to_string(i); f.label = std::string("EV ") + stat[i];
        y.fields.push_back(f);
    }
    for (int i = 0; i < 5; ++i) {
        FieldDef f = num("", "", 0x4A + i, 1, -10, 25, kScHelp, true);
        f.key = "sc" + std::to_string(i); f.label = std::string("SC ") + stat[i];
        y.fields.push_back(f);
    }
    y.fields.push_back(num("owner", "持ち主 ID", 0x3C, 4, 0, 0xFFFFFFFFll,
                           "最初の持ち主のプレイヤー ID。自分の ID と違うと「もらった妖怪」扱いになります"));
    {
        // 持ち物: そうびか魂を 1 つ (実機で そうび・魂を 1 つずつ持たせたセーブを比べて確かめた)
        FieldDef f = num("held", "持ち物", Y_HELD, 4, 0, 0xFFFFFFFFll,
                         "持たせている そうび か 魂 (どちらか 1 つ)。選ぶと、そうびの「持たせている数」や魂の印も合わせて直します");
        f.kind = FieldKind::Held;
        y.fields.push_back(f);
    }
    y.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, 0, 0xFFFF)));
    y.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));
    for (uint32_t t = 0; t < TECH_COUNT; ++t) {
        FieldDef f = num("", "", Y_TECH + 4 * t, 1, 0, 255, "次のレベルに上がるまでの残り (レベル 10 では 0)");
        f.key = std::string(kTechKey[t]) + "Next";
        f.label = std::string(kTechName[t]) + " 次まで";
        y.fields.push_back(advanced(f));
    }
    y.fields.push_back(advanced(num("got", "入手番号", Y_GOT, 2, 0, 0xFFFF,
                                    "手に入れた順の通し番号 (大きいほど新しい)。ゲームの「新しい順」の並びに使われます")));

    // ---- どうぐ・そうび・だいじなもの・魂 ----
    auto list = [&](const char* name, uint32_t sec, uint32_t size, uint32_t count, uint16_t base, const DataTable* t) {
        EntrySpec e;
        e.name = name; e.section = sec; e.start = 0; e.size = size; e.count = count;
        e.isEmpty = idIsZero;
        e.fields.push_back(table("id", "種類", 0x04, 4, t));
        e.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, base, 0xFFFF)));
        e.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));
        return e;
    };
    EntrySpec items = list("どうぐ", SEC_ITEMS, 0x0C, 430, 0x0000, &d.item);
    items.fields.insert(items.fields.begin() + 1, num("count", "個数", 0x08, 1, 0, 99));
    EntrySpec equip = list("そうび", SEC_EQUIP, 0x10, 90, 0x1000, &d.equipment);
    equip.fields.insert(equip.fields.begin() + 1, num("count", "個数", 0x08, 1, 0, 99));
    equip.fields.insert(equip.fields.begin() + 2,
                        num("count2", "持たせている数", 0x0C, 1, 0, 99, "この そうびを妖怪に持たせている数 (実セーブで確認)"));
    EntrySpec important = list("だいじなもの", SEC_IMPORTANT, 0x08, 180, 0x2000, &d.important);
    EntrySpec soul = list("魂", SEC_SOUL, 0x0C, 100, 0x3000, &d.soul);
    soul.fields.insert(soul.fields.begin() + 1, num("level", "レベル", 0x0A, 1, 1, 10));
    soul.fields.insert(soul.fields.begin() + 2, num("exp", "経験値", 0x08, 2, 0, 0xFFFF));
    s.lists = {items, equip, important, soul};
    s.listBase = {0x0000, 0x1000, 0x2000, 0x3000};
    s.listTools = {{{"いきもの全部",
                     "いきもの (虫・魚) のうち、まだ持っていない種類を すべて どうぐに 1 つずつ加えます (Editor 3 の「いきもの全部」)。",
                     [self, data](SaveBody& b) {
                         int n = addAllMissing(b, self->lists[0], data->creature, 0x0000);
                         return std::to_string(n) + " 種類のいきものを加えました。";
                     }}}};
    // 持ち物の場所: 妖怪の +0x20。そうび (一覧 1) は +0x0C が持たせている数、魂 (一覧 3) は +0x0B が印
    s.heldSlots = {{Y_HELD, {{1, 0x0C, false, 0x08}, {3, 0x0B, true, 0x08}}}};
    s.youkaiOwnBytes = {{0, 4}, {Y_GOT, 2}};          // 番号1・番号2、入手番号
    s.youkaiRefOffsets = {Y_HELD, 0x24};               // 持ち物と、魂・そうびのキーが入ることのある +0x24

    // ---- プレイヤー (お金・ガシャ) ----
    EntrySpec money;
    money.name = "お金"; money.section = SEC_MONEY; money.start = 0x14; money.size = 4; money.count = 1;
    money.fields.push_back(num("money", "お金", 0, 4, 0, 999999, "所持金 (最大 999999)"));
    EntrySpec gasha;
    gasha.name = "ガシャ"; gasha.section = SEC_MEDAL; gasha.start = 0x150; gasha.size = 1; gasha.count = 1;
    gasha.fields.push_back(num("gasha", "今日の残りガシャ回数", 0, 1, 0, 255, "その日にまわせる残りの回数"));
    s.player = money;
    s.playerExtra = {gasha};

    // ---- 妖怪大辞典 (セクション 1) ----
    uint32_t seenAt = var.shinuchi ? 0x408 : 0x400;
    std::vector<uint32_t> friendAt = var.shinuchi ? std::vector<uint32_t>{0x448} : std::vector<uint32_t>{0x440, 0x5EC};
    s.seen = [seenAt](const SaveBody& b, int n) { return getBit(b, seenAt, n); };
    s.befriended = [friendAt](const SaveBody& b, int n) {
        for (uint32_t a : friendAt)
            if (getBit(b, a, n)) return true;
        return false;
    };
    s.setMedallium = [seenAt, friendAt](SaveBody& b, int n, bool seen, bool fr) {
        setBit(b, seenAt, n, seen || fr);
        for (uint32_t a : friendAt) setBit(b, a, n, fr);
    };

    // ---- 妖怪を新しく加える ----
    s.addYoukai = [self, data](SaveBody& b, uint32_t id, int& newIndex, std::string& err) {
        const EntrySpec& ys = self->youkai;
        int idx = firstEmpty(b, ys);
        if (idx < 0) { err = "妖怪の枠 (406) がいっぱいです。"; return false; }
        uint16_t maxN1 = 0, maxN2 = 0, maxGot = 0;
        std::vector<bool> n1used(0x10000, false);
        for (uint32_t i = 0; i < ys.count; ++i) {
            Bytes e = readEntry(b, ys, i);
            if (idIsZero(e)) continue;
            n1used[rd16(e, 0)] = true;
            maxN1 = std::max(maxN1, rd16(e, 0));
            maxN2 = std::max(maxN2, rd16(e, 2));
            maxGot = std::max(maxGot, rd16(e, Y_GOT));
        }
        // ゲーム (と Editor 2) が作る新しい妖怪と同じく、0 から作る。
        // 以前はほかの妖怪を見本に写していたが、意味の分からない部分 (0x28〜0x33、0x38、0x50〜0x5B。
        // 技・パーティの位置などと見られる) まで写るため、ゲームの一覧に出ないことがあった
        Bytes e(ys.size, 0);
        wr32(e, 4, id);
        e[0x4F] = 1;                                         // レベル 1
        e[Y_ORIGIN] = 1;                                     // 元祖・本家の区分: ゲームで仲間にした妖怪と同じ 1
        // IV: 40 点を均等に (HP は 2 倍で入る) → HP 16, 他 8
        e[0x40] = 16; e[0x41] = e[0x42] = e[0x43] = e[0x44] = 8;
        e[0x54] = static_cast<uint8_t>(2 << 4 | 7);          // すなお・せいかく 7
        // 技 3 つ: レベル 1。次までの残りは、同じ妖怪がいればその値 (技ごとに決まっている) を使う
        for (uint32_t t = 0; t < TECH_COUNT; ++t) {
            e[Y_TECH + 4 * t + 2] = 1;
            e[Y_TECH + 4 * t + 3] = 8;
        }
        for (uint32_t i = 0; i < ys.count; ++i) {
            Bytes o = readEntry(b, ys, i);
            if (idIsZero(o) || rd32(o, 4) != id) continue;
            for (uint32_t t = 0; t < TECH_COUNT; ++t)
                if (o[Y_TECH + 4 * t + 2] == 1 && !e[Y_TECH + 4 * t]) e[Y_TECH + 4 * t] = o[Y_TECH + 4 * t];
        }
        wr32(e, 0x3C, static_cast<uint32_t>(b.read(SEC_MYID, 0, 4)));   // 持ち主 = 自分
        // 入手の通し番号: ゲームの「新しい順」で一番上に来るように、いちばん新しい番号にし、最後に配った番号も進める
        uint16_t got = static_cast<uint16_t>(std::max<uint32_t>(b.read(SEC_MONEY, GOT_LAST, 2), maxGot) + 1);
        wr16(e, Y_GOT, got);
        b.write(SEC_MONEY, GOT_LAST, 2, got);
        // 大辞典: ゲームでともだちになったときと同じく「ともだち」にする
        if (const DataEntry* de = data->youkai.byId(id))
            if (de->index > 0 && self->setMedallium) self->setMedallium(b, de->index, true, true);
        // 番号1 はほかと重ならない値 (ゲームの作る値と同じく枠の位置を優先)、番号2 は最後
        uint16_t n1 = static_cast<uint16_t>(idx);
        if (n1used[n1]) n1 = static_cast<uint16_t>(maxN1 + 1);
        uint16_t n2 = static_cast<uint16_t>(maxN2 + 1);
        wr16(e, 0, n1);
        wr16(e, 2, n2);
        if (!writeEntry(b, ys, idx, e)) { err = "書き込めませんでした。"; return false; }
        orderAdd(b, n1 | static_cast<uint32_t>(n2) << 16);
        orderSync(b, ys);
        newIndex = idx;
        return true;
    };
    s.onClearYoukai = [self](SaveBody& b, uint32_t index) {
        Bytes e = readEntry(b, self->youkai, index);
        if (!idIsZero(e)) orderRemove(b, rd16(e, 0) | static_cast<uint32_t>(rd16(e, 2)) << 16);
    };

    // ---- 一覧のツール (Editor 2 の機能) ----
    s.youkaiTools.push_back({"IVを修正",
        "IV の合計が正しくない妖怪 (HP が奇数、または HP÷2 + 他 4 つ ≠ 40) の IV を、40 点を無作為に配り直して直します。",
        [self](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int fixed = 0;
            uint32_t seed = static_cast<uint32_t>(std::time(nullptr)) | 1;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e)) continue;
                if (!(e[0x40] & 1) && e[0x40] / 2 + e[0x41] + e[0x42] + e[0x43] + e[0x44] == 40) continue;
                int pts[5] = {};
                for (int k = 0; k < 40; ++k) {
                    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                    int st;
                    do { st = static_cast<int>(seed % 5); seed = seed * 1103515245u + 12345u; }
                    while (pts[st] >= 40);
                    ++pts[st];
                }
                e[0x40] = static_cast<uint8_t>(pts[0] * 2);
                for (int k = 1; k < 5; ++k) e[0x40 + k] = static_cast<uint8_t>(pts[k]);
                writeEntry(b, ys, i, e);
                ++fixed;
            }
            return std::to_string(fixed) + " 体の IV を直しました。";
        }});
    s.youkaiTools.push_back({"IDを修正",
        "すべての妖怪の「持ち主 ID」を、自分のプレイヤー ID にそろえます (もらった妖怪も自分の妖怪になります)。",
        [self, data](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            uint32_t my = static_cast<uint32_t>(b.read(SEC_MYID, 0, 4));
            int n = 0;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e) || !data->youkai.byId(rd32(e, 4))) continue;
                wr32(e, 0x3C, my);
                writeEntry(b, ys, i, e);
                ++n;
            }
            return std::to_string(n) + " 体の持ち主 ID を自分にしました。";
        }});
    s.youkaiTools.push_back({"自動付番",
        "使っている枠に、番号1・番号2 を前から順に振り直します。あわせて妖怪の並び (セクション 0x0a) も枠の順に作り直します。",
        [self](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int n = autoNumber(b, ys, 0);
            const Section* sec = b.find(SEC_YOUKAI_ORDER);
            if (sec) {
                uint32_t k = 0;
                for (uint32_t i = 0; i < ys.count && 4 * k + 4 <= sec->size; ++i) {
                    Bytes e = readEntry(b, ys, i);
                    if (idIsZero(e)) continue;
                    b.write(SEC_YOUKAI_ORDER, 4 * k++, 4, rd16(e, 0) | static_cast<uint32_t>(rd16(e, 2)) << 16);
                }
                for (; 4 * k + 4 <= sec->size; ++k) b.write(SEC_YOUKAI_ORDER, 4 * k, 4, 0);
            }
            return std::to_string(n) + " 体に番号を振り直しました。";
        }});
    s.youkaiTools.push_back({"技レベルを最大に",
        "すべての妖怪の こうげき・ようじゅつ・ひっさつわざ のレベルを 10 にします (次までの残りは 0 にします)。",
        [self](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int n = 0;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e)) continue;
                bool changed = false;
                for (uint32_t t = 0; t < TECH_COUNT; ++t) {
                    uint8_t* r = &e[Y_TECH + 4 * t];
                    if (r[2] == TECH_MAX && r[0] == 0 && r[3] == 8) continue;
                    r[0] = 0; r[2] = TECH_MAX; r[3] = 8;
                    changed = true;
                }
                if (!changed) continue;
                writeEntry(b, ys, i, e);
                ++n;
            }
            return std::to_string(n) + " 体の技レベルを 10 にしました。";
        }});
}

bool GameData::load(const std::function<std::string(const std::string&)>& readTsv) {
    auto L = [&](DataTable& t, const char* name) { return t.loadTsv(readTsv(name)); };
    auto join = [](std::string a, const std::string& b) {
        if (!a.empty() && a.back() != '\n') a += '\n';
        return a + b;
    };
    // 妖怪ウォッチバスターズ (わざの表があるのはバスターズだけ)
    std::string tech = readTsv("technic");
    if (!tech.empty()) {
        busters = true;
        bool ok = L(youkai, "youkai") & technic.loadTsv(tech) & L(soul, "soul") & L(consume, "consume") &
                  L(equipment, "equipment") & L(important, "important") & L(aura, "aura");
        ok &= item.loadTsv(join(readTsv("consume"), readTsv("element")));          // どうぐ・そざい
        ok &= battleEquip.loadTsv(join(readTsv("battle"), readTsv("equipment")));  // バトル・そうび
        techDefault.loadTsv(readTsv("techdefault"));
        // 図鑑の一覧 (図鑑番号の順。妖怪の表の index が図鑑番号)
        std::vector<const DataEntry*> rows;
        for (auto& e : youkai.entries())
            if (e.index > 0) rows.push_back(&e);
        std::stable_sort(rows.begin(), rows.end(), [](const DataEntry* a, const DataEntry* b) { return a->index < b->index; });
        std::string num;
        int last = 0;
        for (const DataEntry* e : rows) {
            if (e->index == last) continue;       // 同じ番号が 2 つあれば最初のもの
            last = e->index;
            num += "\t" + std::to_string(e->index) + "\t" + e->name + "\n";
        }
        ok &= youkaiNum.loadTsv(num);
        return ok;
    }
    bool ok = L(youkai, "youkai") & L(youkaiNum, "youkaiNum") & L(soul, "soul") & L(consume, "consume") &
              L(equipment, "equipment") & L(important, "important") & L(creature, "creature") & L(ai, "ai");
    // どうぐ一覧の選択肢: Editor 2 と同じく いきもの → どうぐ の順
    std::string c = readTsv("creature"), u = readTsv("consume");
    if (!c.empty() && c.back() != '\n') c += '\n';
    ok &= item.loadTsv(c + u);
    // 妖怪ウォッチ3 だけの表 (無ければ空のまま)
    auto opt = [&](DataTable& t, const char* name) {
        std::string text = readTsv(name);
        if (!text.empty()) t.loadTsv(text);
    };
    opt(hackslash, "hackslash");
    opt(bustersEquipment, "busters_equipment");
    opt(bustersTreasure, "busters_hidden_treasure");
    opt(map, "map");
    opt(flags, "flags");
    std::string h = readTsv("hackslash"), be = readTsv("busters_equipment");
    if (!h.empty() && h.back() != '\n') h += '\n';
    if (!h.empty() || !be.empty()) bustersItem.loadTsv(h + be);
    return ok;
}

}  // namespace yw
