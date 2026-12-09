// 妖怪ウォッチバスターズ (赤猫団・白犬隊・月兎組) のセーブの編集項目。
// 位置は Yo-kai Editor Getto v0.4 (画面の項目名・逆アセンブル) と実セーブ 3 個 (月兎組の前 2 個・後 1 個) で確かめたもの。
// docs/spec_ywb_save.md も参照。
//
// 月兎組のアップデートの前と後で、一覧の枠の数が違う (妖怪 414 → 418、どうぐ 450 → 500 など)。
// 枠の数はセーブのセクションの大きさから決める。
#include <algorithm>
#include <ctime>
#include <map>
#include <set>
#include <sstream>
#include <vector>

#include "ywcore/specs.hpp"

namespace yw {

namespace {

constexpr uint32_t SEC_INFO1 = 0x01, SEC_ITEMS = 0x04, SEC_EQUIP = 0x05, SEC_IMPORTANT = 0x06, SEC_YOUKAI = 0x07,
                   SEC_INFO2 = 0x09, SEC_YOUKAI_ORDER = 0x0a, SEC_SOUL = 0x11, SEC_AURA = 0x13;
constexpr uint32_t Y_SIZE = 0x48;
// 最後に配った入手の通し番号 (セクション 9 の +0x08、u32)。妖怪の枠の +0x40 (Y_UNK1) がその妖怪の番号
constexpr uint32_t GOT_LAST = 0x08;
// 妖怪の枠の中の位置
constexpr uint32_t Y_NICK = 0x08, Y_EQUIP = 0x20, Y_SOUL = 0x24, Y_TECH = 0x28, Y_EXP = 0x34, Y_OWNER = 0x38, Y_IV = 0x3C,
                   Y_UNK1 = 0x40, Y_UNK2 = 0x42, Y_FLAGS = 0x44, Y_LEVEL = 0x45;
// 図鑑 (セクション 1)。ビット n = 図鑑番号 n (1〜470)
constexpr uint32_t MEDAL_SEEN = 0x240, MEDAL_FRIEND = 0x280;
constexpr int MEDAL_MAX = 470;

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
FieldDef flag(const char* key, const char* label, uint32_t off, int bit, const char* help = "") {
    FieldDef f = num(key, label, off, 1, 0, 1, help);
    f.kind = FieldKind::Flag;
    f.shift = bit;
    f.bits = 1;
    return f;
}
FieldDef advanced(FieldDef f) {
    f.help = "ゲームが中で使う通し番号です。ふつうは変えないでください (一覧の「自動付番」で振り直せます)";
    return f;
}

bool idIsZero(const Bytes& e) { return e.size() >= 8 && !(e[4] | e[5] | e[6] | e[7]); }
uint32_t rd32(const Bytes& e, size_t o) { return e[o] | e[o + 1] << 8 | e[o + 2] << 16 | static_cast<uint32_t>(e[o + 3]) << 24; }
void wr32(Bytes& e, size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) e[o + i] = static_cast<uint8_t>(v >> (8 * i)); }
uint16_t rd16(const Bytes& e, size_t o) { return static_cast<uint16_t>(e[o] | e[o + 1] << 8); }
void wr16(Bytes& e, size_t o, uint16_t v) { e[o] = static_cast<uint8_t>(v); e[o + 1] = static_cast<uint8_t>(v >> 8); }

uint32_t countOf(const SaveBody& b, uint32_t sec, uint32_t size) {
    const Section* s = b.find(sec);
    return s ? s->size / size : 0;
}

bool getBit(const SaveBody& b, uint32_t start, int n) {
    if (n < 1 || n > MEDAL_MAX) return false;
    return (b.read(SEC_INFO1, start + n / 8, 1) >> (n % 8)) & 1;
}
void setBit(SaveBody& b, uint32_t start, int n, bool on) {
    if (n < 1 || n > MEDAL_MAX) return;
    uint32_t v = static_cast<uint32_t>(b.read(SEC_INFO1, start + n / 8, 1));
    v = on ? (v | 1u << (n % 8)) : (v & ~(1u << (n % 8)));
    b.write(SEC_INFO1, start + n / 8, 1, v);
}

// 妖怪の並び (セクション 0x0a、u32 = 番号1 | 番号2 << 16 を隙間なく)。妖怪ウォッチ2 と同じ形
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
// 使っている枠をすべて 1 回ずつ並べる (今の順は保ち、抜けている妖怪は最後に足す)
void orderSync(SaveBody& b, const EntrySpec& ys) {
    const Section* s = b.find(SEC_YOUKAI_ORDER);
    if (!s) return;
    std::vector<uint32_t> keys;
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

const char* const kIvHelp =
    "IV (個体値): 妖怪ごとに生まれつき決まる、能力の伸び方の配分。バスターズは 4 つ (HP・ちから・ようりょく・まもり)。"
    "HP は 2 倍の値で入ります。正しい値は「HP÷2 + ちから + ようりょく + まもり = 40」。"
    "合わないと改造と判定されることがあります (一覧の L メニュー「IVを修正」で直せます)";
const char* const kTechHelp = "妖怪の技 (こうげき・わざ)。新しく加えた妖怪には、その妖怪の初期の技が入ります";
const char* const kUnknownHelp = "意味は分かっていない値です (Yo-kai Editor Getto でも「不明」)。ふつうは変えないでください";

}  // namespace

void setupYwbSpecs(const SaveBody& body, const GameData& d, GameSpecs& s) {
    s = GameSpecs{};
    s.japanese = true;      // 日本版のセーブの文字列は Shift_JIS
    s.shinuchi = false;
    GameSpecs* self = &s;
    const GameData* data = &d;

    // ---- ともだち妖怪 (セクション 7、0x48 × 414 / 月兎組 418) ----
    EntrySpec& y = s.youkai;
    y.name = "ともだち妖怪";
    y.section = SEC_YOUKAI; y.start = 0; y.size = Y_SIZE; y.count = countOf(body, SEC_YOUKAI, Y_SIZE);
    y.isEmpty = idIsZero;
    y.fields.push_back(table("id", "妖怪", 0x04, 4, &d.youkai, "妖怪の種類"));
    {
        FieldDef f; f.key = "nickname"; f.label = "ニックネーム"; f.kind = FieldKind::Text;
        f.offset = Y_NICK; f.textBytes = 0x18; f.sjis = true;
        f.help = "空にすると元の名前で表示されます";
        y.fields.push_back(f);
    }
    y.fields.push_back(num("level", "レベル", Y_LEVEL, 1, 1, 99));
    y.fields.push_back(num("exp", "経験値 (このレベル)", Y_EXP, 4, 0, 9999999, "今のレベルになってからためた経験値"));
    const char* stat[] = {"HP", "ちから", "ようりょく", "まもり"};
    for (int i = 0; i < 4; ++i) {
        FieldDef f = num("", "", Y_IV + i, 1, 0, i == 0 ? 80 : 40, kIvHelp);
        f.key = "iv" + std::to_string(i); f.label = std::string("IV ") + stat[i];
        y.fields.push_back(f);
    }
    for (int i = 0; i < 3; ++i) {
        FieldDef f = table("", "", Y_TECH + 4 * i, 4, &d.technic, kTechHelp);
        f.key = "tech" + std::to_string(i); f.label = "わざ " + std::to_string(i + 1);
        y.fields.push_back(f);
    }
    y.fields.push_back(flag("new", "NEW!", Y_FLAGS, 2, "一覧で「NEW」と出る印"));
    y.fields.push_back(num("owner", "持ち主 ID", Y_OWNER, 4, 0, 0xFFFFFFFFll,
                           "最初の持ち主のプレイヤー ID。自分の ID と違うと「もらった妖怪」扱いになります"));
    {
        FieldDef f = num("equip", "持たせた そうび", Y_EQUIP, 4, 0, 0xFFFFFFFFll,
                         "持たせている バトル・そうび。選ぶと「持たせている数」も合わせて直します");
        f.kind = FieldKind::Held;
        y.fields.push_back(f);
        FieldDef g = num("soul", "持たせた 魂", Y_SOUL, 4, 0, 0xFFFFFFFFll, "持たせている魂。選ぶと魂の印も合わせて直します");
        g.kind = FieldKind::Held;
        y.fields.push_back(g);
    }
    y.fields.push_back(num("unk1", "入手番号", Y_UNK1, 2, 0, 0xFFFF,
                           "手に入れた順の通し番号 (大きいほど新しい)。ふつうは変えないでください"));
    y.fields.push_back(num("unk2", "不明2", Y_UNK2, 2, 0, 0xFFFF, kUnknownHelp));
    y.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, 0, 0xFFFF)));
    y.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));

    // ---- 一覧 ----
    auto list = [&](const char* name, uint32_t sec, uint32_t size, uint16_t base, const DataTable* t) {
        EntrySpec e;
        e.name = name; e.section = sec; e.start = 0; e.size = size; e.count = countOf(body, sec, size);
        e.isEmpty = idIsZero;
        e.fields.push_back(table("id", "種類", 0x04, 4, t));
        e.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, base, 0xFFFF)));
        e.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));
        return e;
    };
    EntrySpec items = list("どうぐ・そざい", SEC_ITEMS, 0x0C, 0x0000, &d.item);
    items.fields.insert(items.fields.begin() + 1, num("count", "個数", 0x08, 1, 0, 99));
    EntrySpec equip = list("バトル・そうび", SEC_EQUIP, 0x0C, 0x1000, &d.battleEquip);
    equip.fields.insert(equip.fields.begin() + 1, num("count", "個数", 0x08, 1, 0, 99));
    equip.fields.insert(equip.fields.begin() + 2,
                        num("count2", "持たせている数", 0x09, 1, 0, 99, "妖怪に持たせている (そうびしている) 数。ふつうは変えないでください"));
    EntrySpec important = list("だいじなもの", SEC_IMPORTANT, 0x08, 0x2000, &d.important);
    // 魂: +8 u16 経験値、+0x0A u8 レベル、+0x0B は妖怪に持たせているか
    EntrySpec soul = list("魂", SEC_SOUL, 0x0C, 0x3000, &d.soul);
    soul.fields.insert(soul.fields.begin() + 1, num("level", "レベル", 0x0A, 1, 0, 10));
    soul.fields.insert(soul.fields.begin() + 2, num("exp", "経験値", 0x08, 2, 0, 0xFFFF));
    s.lists = {items, equip, important, soul};
    s.listBase = {0x0000, 0x1000, 0x2000, 0x3000};
    s.listGroup = {"", "", "", ""};
    s.listHeld = {false, true, false, true};
    // 持ち物の場所: そうび (+0x20、一覧 1 の +9 が持たせている数) と 魂 (+0x24、一覧 3 の +0x0B が印)
    s.heldSlots = {{Y_EQUIP, {{1, 0x09, false, 0x08, &d.equipment}}}, {Y_SOUL, {{3, 0x0B, true, 0x08}}}};
    s.youkaiOwnBytes = {{0, 4}, {Y_UNK1, 2}};         // 番号1・番号2、入手番号

    // 妖怪の持ち物を外す: 妖怪の +0x20 (そうび) / +0x24 (魂) はそれぞれの枠の 番号1 | 番号2 << 16。
    // そうびの枠の +9 (持たせている数) を 1 減らし、魂の枠の +0x0B (持たせている印) を 0 にする
    s.clearHeldItems = [](SaveBody& b) {
        int n = 0;
        std::map<uint32_t, uint32_t> equipAt, soulAt;          // キー → 枠の位置
        if (const Section* e = b.find(SEC_EQUIP))
            for (uint32_t o = 0; o + 0x0C <= e->size; o += 0x0C)
                if (b.read(SEC_EQUIP, o + 4, 4)) equipAt[static_cast<uint32_t>(b.read(SEC_EQUIP, o, 4))] = o;
        if (const Section* so = b.find(SEC_SOUL))
            for (uint32_t o = 0; o + 0x0C <= so->size; o += 0x0C)
                if (b.read(SEC_SOUL, o + 4, 4)) soulAt[static_cast<uint32_t>(b.read(SEC_SOUL, o, 4))] = o;
        const Section* y = b.find(SEC_YOUKAI);
        if (!y) return 0;
        for (uint32_t i = 0; i < y->size / Y_SIZE; ++i) {
            uint32_t o = i * Y_SIZE;
            if (!b.read(SEC_YOUKAI, o + 4, 4)) continue;
            uint32_t ek = static_cast<uint32_t>(b.read(SEC_YOUKAI, o + Y_EQUIP, 4));
            uint32_t sk = static_cast<uint32_t>(b.read(SEC_YOUKAI, o + Y_SOUL, 4));
            if (!ek && !sk) continue;
            ++n;
            if (ek) {
                auto it = equipAt.find(ek);
                if (it != equipAt.end()) {
                    uint32_t c = static_cast<uint32_t>(b.read(SEC_EQUIP, it->second + 9, 1));
                    b.write(SEC_EQUIP, it->second + 9, 1, c ? c - 1 : 0);
                }
            }
            if (sk) {
                auto it = soulAt.find(sk);
                if (it != soulAt.end()) b.write(SEC_SOUL, it->second + 0x0B, 1, 0);
            }
            b.write(SEC_YOUKAI, o + Y_EQUIP, 4, 0);
            b.write(SEC_YOUKAI, o + Y_SOUL, 4, 0);
        }
        return n;
    };

    // ---- プレイヤー (Getto の「情報2」「情報1」「オーラ」) ----
    EntrySpec info;
    info.name = "鬼玉・記章"; info.section = SEC_INFO2; info.start = 0; info.size = 0xA0; info.count = 1;
    info.fields.push_back(num("onidama", "鬼玉", 0x0C, 4, 0, 9999999, "上限は未確認です。大きくしすぎないでください"));
    info.fields.push_back(num("badge", "記章", 0x9C, 4, 0, 9999999, "上限は未確認です。大きくしすぎないでください"));
    EntrySpec gasha;
    gasha.name = "ガシャ"; gasha.section = SEC_INFO1; gasha.start = 0x142; gasha.size = 2; gasha.count = 1;
    gasha.fields.push_back(num("gashaLeft", "今日の残りガシャ回数", 0, 1, 0, 255, "その日にまわせる残りの回数"));
    gasha.fields.push_back(num("gashaMax", "1日のガシャ回数", 1, 1, 0, 255, "1 日にまわせる回数"));
    EntrySpec aura;
    aura.name = "オーラ"; aura.section = SEC_AURA; aura.start = 0; aura.size = 8; aura.count = 1;
    aura.fields.push_back(table("aura", "オーラ", 0x04, 4, &d.aura, "身につけているオーラ"));
    s.player = info;
    s.playerExtra = {gasha, aura};

    // ---- 妖怪大辞典 ----
    s.seen = [](const SaveBody& b, int n) { return getBit(b, MEDAL_SEEN, n); };
    s.befriended = [](const SaveBody& b, int n) { return getBit(b, MEDAL_FRIEND, n); };
    s.setMedallium = [](SaveBody& b, int n, bool seen, bool fr) {
        setBit(b, MEDAL_SEEN, n, seen || fr);
        setBit(b, MEDAL_FRIEND, n, fr);
    };

    // ---- 妖怪を新しく加える ----
    s.addYoukai = [self, data](SaveBody& b, uint32_t id, int& newIndex, std::string& err) {
        const EntrySpec& ys = self->youkai;
        int idx = firstEmpty(b, ys);
        if (idx < 0) { err = "妖怪の枠 (" + std::to_string(ys.count) + ") がいっぱいです。"; return false; }
        uint16_t maxN1 = 0, maxN2 = 0, maxU1 = 0;
        std::vector<bool> n1used(0x10000, false);
        std::map<uint32_t, int> owners;                    // 持ち主 ID → 体数 (いちばん多いものを自分の ID とみなす)
        for (uint32_t i = 0; i < ys.count; ++i) {
            Bytes e = readEntry(b, ys, i);
            if (idIsZero(e)) continue;
            n1used[rd16(e, 0)] = true;
            maxN1 = std::max(maxN1, rd16(e, 0));
            maxN2 = std::max(maxN2, rd16(e, 2));
            maxU1 = std::max(maxU1, rd16(e, Y_UNK1));
            ++owners[rd32(e, Y_OWNER)];
        }
        uint32_t myId = 0;
        int best = 0;
        for (auto& [k, c] : owners)
            if (c > best) { best = c; myId = k; }
        // ほかの妖怪を写さず 0 から作る
        Bytes e(ys.size, 0);
        wr32(e, 4, id);
        e[Y_LEVEL] = 1;
        e[Y_IV] = 20; e[Y_IV + 1] = e[Y_IV + 2] = e[Y_IV + 3] = 10;     // HP÷2 + 10 × 3 = 40
        e[Y_FLAGS] = 1 << 2;                                             // NEW
        wr32(e, Y_OWNER, myId);
        // 入手の通し番号: ゲームの「新しい順」で一番上に来るように、いちばん新しい番号にし、
        // 最後に配った番号 (セクション 9 の +0x08) も進める
        uint32_t got = std::max<uint32_t>(b.read(SEC_INFO2, GOT_LAST, 4), maxU1) + 1;
        wr16(e, Y_UNK1, static_cast<uint16_t>(got));
        b.write(SEC_INFO2, GOT_LAST, 4, got);
        // わざの初期値 (Getto の表)。無ければ同じ妖怪の枠から写す
        bool tech = false;
        if (const DataEntry* t = data->techDefault.byId(id)) {
            std::istringstream in(t->name);
            uint32_t v[3] = {};
            if (in >> v[0] >> v[1] >> v[2]) {
                for (int k = 0; k < 3; ++k) wr32(e, Y_TECH + 4 * k, v[k]);
                tech = true;
            }
        }
        if (!tech)
            for (uint32_t i = 0; i < ys.count && !tech; ++i) {
                Bytes o = readEntry(b, ys, i);
                if (!idIsZero(o) && rd32(o, 4) == id) {
                    std::copy(o.begin() + Y_TECH, o.begin() + Y_TECH + 12, e.begin() + Y_TECH);
                    tech = true;
                }
            }
        if (!tech) { err = "この妖怪のわざの初期値が分からないため、加えられません。"; return false; }
        if (const DataEntry* de = data->youkai.byId(id))
            if (de->index > 0 && self->setMedallium) self->setMedallium(b, de->index, true, true);
        uint16_t n1 = static_cast<uint16_t>(idx);
        if (n1used[n1]) n1 = static_cast<uint16_t>(maxN1 + 1);
        uint16_t n2 = static_cast<uint16_t>(maxN2 + 1);
        wr16(e, 0, n1);
        wr16(e, 2, n2);
        if (!writeEntry(b, ys, idx, e)) { err = "書き込めませんでした。"; return false; }
        orderSync(b, ys);
        newIndex = idx;
        return true;
    };
    s.onClearYoukai = [self](SaveBody& b, uint32_t index) {
        Bytes e = readEntry(b, self->youkai, index);
        if (!idIsZero(e)) orderRemove(b, rd16(e, 0) | static_cast<uint32_t>(rd16(e, 2)) << 16);
    };

    // ---- 一覧のツール (Getto の「個体値修正」「ID更新」「妖怪番号更新」と自動付番) ----
    s.youkaiTools.push_back({"IVを修正",
        "IV の合計が正しくない妖怪の IV を、40 点を無作為に配り直して直します (HP は 2 倍の値で入ります)。",
        [self, data](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int fixed = 0;
            uint32_t seed = static_cast<uint32_t>(std::time(nullptr)) | 1;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e) || !data->youkai.byId(rd32(e, 4))) continue;
                uint8_t* iv = &e[Y_IV];
                if (!(iv[0] & 1) && iv[0] / 2 + iv[1] + iv[2] + iv[3] == 40) continue;
                int pts[4] = {0, 0, 0, 0};
                for (int k = 0; k < 40; ++k) {
                    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                    ++pts[seed % 4];
                }
                iv[0] = static_cast<uint8_t>(pts[0] * 2);
                for (int k = 1; k < 4; ++k) iv[k] = static_cast<uint8_t>(pts[k]);
                writeEntry(b, ys, i, e);
                ++fixed;
            }
            return std::to_string(fixed) + " 体の IV を直しました。";
        }});
    s.youkaiTools.push_back({"IDを修正",
        "すべての妖怪の「持ち主 ID」を、自分のプレイヤー ID (いちばん多くの妖怪に入っている ID) にそろえます。",
        [self, data](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            std::map<uint32_t, int> owners;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (!idIsZero(e)) ++owners[rd32(e, Y_OWNER)];
            }
            uint32_t my = 0;
            int best = 0;
            for (auto& [k, c] : owners)
                if (c > best) { best = c; my = k; }
            int n = 0;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e) || !data->youkai.byId(rd32(e, 4)) || rd32(e, Y_OWNER) == my) continue;
                wr32(e, Y_OWNER, my);
                writeEntry(b, ys, i, e);
                ++n;
            }
            return std::to_string(n) + " 体の持ち主 ID を自分にしました。";
        }});
    s.youkaiTools.push_back({"並びを直す",
        "追加した妖怪がゲームの一覧に出てこないときに使います。妖怪の並び (セクション 0x0a) に、抜けている妖怪を足します。",
        [self](SaveBody& b) {
            orderSync(b, self->youkai);
            return std::string("妖怪の並びを直しました。");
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
}

}  // namespace yw
