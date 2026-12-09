// 妖怪ウォッチ3 (スシ・テンプラ・スキヤキ) のセーブの編集項目。
// 位置と大きさは docs/spec_yw3_tabs.md (Yo-kai Editor 3 の解析と実セーブ 3 個で確認) による。
// 主人公が 2 人いる: 男の子 = ケータ、女の子 = イナホ。図鑑はケータのものを扱う。
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <ctime>
#include <set>
#include <vector>

#include "ywcore/specs.hpp"

namespace yw {

namespace {

constexpr uint32_t SEC_YOUKAI = 0x07, SEC_YOUKAI_ORDER = 0x0a, SEC_INFO1 = 0x01, SEC_MONEY = 0x09, SEC_MYID = 0x14,
                   SEC_INFO242 = 0xF2, SEC_MONEY_F = 0x1E;
constexpr uint32_t Y_SIZE = 0x54, Y_COUNT = 656;
// 妖怪の枠の中の位置
constexpr uint32_t Y_NICK = 0x08, Y_OWNER = 0x30, Y_IV = 0x34, Y_SC = 0x39, Y_ATK = 0x46, Y_INSP = 0x47, Y_SOUL = 0x48,
                   Y_LEVEL = 0x49, Y_WINPOSE = 0x4B, Y_LOAF_AI = 0x4C, Y_FLAGS = 0x4D;
constexpr uint8_t YF_SPECIAL = 1 << 4;
// 図鑑 (セクション 1)。ケータの 見た / ともだち。ビット n = 図鑑番号 n (1〜954)
constexpr uint32_t MEDAL_SEEN = 0x774, MEDAL_FRIEND = 0x7F4;
constexpr int MEDAL_MAX = 954;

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

// 妖怪の並び (セクション 0x0a、u32 × 656 = 番号1 | 番号2 << 16)。ケータの一覧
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

const char* const kLoafHelp =
    "さぼり度 (サボり癖) です。戦闘中にどれだけサボるかを表します。"
    "セーブには 0〜5 の数で入っていて、ゲーム内では「超まじめ」〜「超ずぼら」と表示されます。"
    "(数と表示の対応は妖怪ウォッチ2 の実セーブからの推定です)";
const char* const kIvHelp =
    "IV (個体値): 妖怪ごとに生まれつき決まる、能力の伸び方の配分。"
    "HP は 2 倍の値で入ります。正しい値は「HP÷2 + ちから + ようりょく + まもり + すばやさ = 40」。"
    "合わないと改造と判定されることがあります (一覧の L メニュー「IVを修正」で直せます)";
const char* const kScHelp = "スポーツクラブで鍛えた分 (−10〜25)。マイナスにもなります";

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

void setupYw3Specs(const SaveBody& body, const GameData& d, GameSpecs& s) {
    (void)body;
    s = GameSpecs{};
    s.japanese = true;      // 妖怪ウォッチ3 の文字列は常に Shift_JIS (Editor 3 と同じ)
    s.shinuchi = false;
    GameSpecs* self = &s;
    const GameData* data = &d;

    // ---- ともだち妖怪 (セクション 7、0x54 × 656) ----
    EntrySpec& y = s.youkai;
    y.name = "ともだち妖怪";
    y.section = SEC_YOUKAI; y.start = 0; y.size = Y_SIZE; y.count = Y_COUNT;
    y.isEmpty = idIsZero;
    y.fields.push_back(table("id", "妖怪", 0x04, 4, &d.youkai, "妖怪の種類"));
    {
        FieldDef f; f.key = "nickname"; f.label = "ニックネーム"; f.kind = FieldKind::Text;
        f.offset = Y_NICK; f.textBytes = 0x18; f.sjis = true;
        f.help = "空にすると元の名前で表示されます";
        y.fields.push_back(f);
    }
    y.fields.push_back(num("level", "レベル", Y_LEVEL, 1, 1, 99));
    {
        FieldDef f = num("loaf", "さぼり度", Y_LOAF_AI, 1, 0, 15, kLoafHelp);
        f.kind = FieldKind::Choice; f.shift = 4; f.bits = 4;
        const char* labels[] = {"超まじめ", "まじめ", "すなお", "気まま", "ずぼら", "超ずぼら"};
        for (int i = 0; i < 6; ++i) f.choices.push_back({i, labels[i]});
        y.fields.push_back(f);
    }
    {
        FieldDef f = num("ai", "せいかく", Y_LOAF_AI, 1, 1, 12, "戦い方の性格 (短気・れいせい など)");
        f.kind = FieldKind::Choice; f.shift = 0; f.bits = 4;
        for (auto& e : d.ai.entries()) f.choices.push_back({static_cast<long long>(e.id), e.name});
        y.fields.push_back(f);
    }
    const char* stat[] = {"HP", "ちから", "ようりょく", "まもり", "すばやさ"};
    for (int i = 0; i < 5; ++i) {
        FieldDef f = num("", "", Y_IV + i, 1, 0, i == 0 ? 80 : 40, kIvHelp);
        f.key = "iv" + std::to_string(i); f.label = std::string("IV ") + stat[i];
        y.fields.push_back(f);
    }
    for (int i = 0; i < 5; ++i) {
        FieldDef f = num("", "", Y_SC + i, 1, -10, 25, kScHelp, true);
        f.key = "sc" + std::to_string(i); f.label = std::string("SC ") + stat[i];
        y.fields.push_back(f);
    }
    y.fields.push_back(num("atkLv", "こうげきレベル", Y_ATK, 1, 1, 10, "こうげき技のレベル (1〜10)"));
    y.fields.push_back(num("inspLv", "ようじゅつレベル", Y_INSP, 1, 1, 10, "ようじゅつのレベル (1〜10)"));
    y.fields.push_back(num("soulLv", "ひっさつレベル", Y_SOUL, 1, 1, 10, "ひっさつ技のレベル (1〜10)"));
    y.fields.push_back(flag("special", "特別", Y_FLAGS, 4,
                            "特別な妖怪 (配信・イベントなど) の印。特別な妖怪の IV は HP16・他 8 で決まっています"));
    y.fields.push_back(flag("new", "NEW!", Y_FLAGS, 5, "一覧で「NEW!」と出る印"));
    y.fields.push_back(flag("cheated", "改造の印", Y_FLAGS, 7, "ゲームが改造と判定した印と見られます。ふつうは OFF"));
    y.fields.push_back(num("owner", "持ち主 ID", Y_OWNER, 4, 0, 0xFFFFFFFFll,
                           "最初の持ち主のプレイヤー ID。自分の ID と違うと「もらった妖怪」扱いになります"));
    y.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, 0, 0xFFFF)));
    y.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));

    // ---- 一覧 ----
    auto list = [&](const char* name, uint32_t sec, uint32_t size, uint32_t count, uint16_t base, const DataTable* t) {
        EntrySpec e;
        e.name = name; e.section = sec; e.start = 0; e.size = size; e.count = count;
        e.isEmpty = idIsZero;
        e.fields.push_back(table("id", "種類", 0x04, 4, t));
        e.fields.push_back(advanced(num("num1", "番号1", 0x00, 2, base, 0xFFFF)));
        e.fields.push_back(advanced(num("num2", "番号2", 0x02, 2, 0, 0xFFFF)));
        return e;
    };
    auto withCount = [](EntrySpec e) {
        e.fields.insert(e.fields.begin() + 1, num("count", "個数", 0x08, 1, 0, 99));
        return e;
    };
    auto equipList = [&](const char* name, uint32_t sec) {
        EntrySpec e = withCount(list(name, sec, 0x0C, 110, 0x1000, &d.equipment));
        e.fields.insert(e.fields.begin() + 2,
                        num("count2", "個数2", 0x09, 1, 0, 99, "意味は未確認 (装備中の数の可能性)。ふつうは 0"));
        return e;
    };
    auto bustersList = [&](const char* name, uint32_t sec, uint32_t count, uint16_t base, const DataTable* t) {
        EntrySpec e = list(name, sec, 0x0C, count, base, t);
        e.fields.insert(e.fields.begin() + 1, num("slot", "位置", 0x08, 1, 0, 255, "並んでいる位置"));
        e.fields.insert(e.fields.begin() + 2, num("enchant", "強化値", 0x09, 1, 0, 99, "強化した回数"));
        return e;
    };
    // 魂: +8 u16 経験値、+0x0A u8 レベル (+0x0B は残す)
    EntrySpec soul = list("魂", 0x13, 0x0C, 100, 0x3000, &d.soul);
    soul.fields.insert(soul.fields.begin() + 1, num("level", "レベル", 0x0A, 1, 0, 10));
    soul.fields.insert(soul.fields.begin() + 2, num("exp", "経験値", 0x08, 2, 0, 0xFFFF));

    struct L { EntrySpec spec; uint16_t base; const char* group; };
    std::vector<L> all = {
        // どうぐはセクションが 620 個分あり、実セーブでも 620 個使われている (Editor 3 は 618 個しか出さない)
        {withCount(list("どうぐ", 0x04, 0x0C, 620, 0x0000, &d.item)), 0x0000, ""},
        {equipList("そうび", 0x05), 0x1000, ""},
        {list("だいじなもの", 0x06, 0x08, 240, 0x2000, &d.important), 0x2000, ""},
        {soul, 0x3000, ""},
        {withCount(list("どうぐ (イナホ)", 0x19, 0x0C, 620, 0x0000, &d.item)), 0x0000, "イナホの持ち物"},
        {equipList("そうび (イナホ)", 0x1A), 0x1000, "イナホの持ち物"},
        {list("だいじなもの (イナホ)", 0x1B, 0x08, 240, 0x2000, &d.important), 0x2000, "イナホの持ち物"},
        {bustersList("武器", 0x26, 4, 0x2000, &d.bustersEquipment), 0x2000, "バスターズT・ゾンビナイト"},
        {bustersList("防具", 0x30, 4, 0x3000, &d.bustersEquipment), 0x3000, "バスターズT・ゾンビナイト"},
        {bustersList("アイテムボックス", 0x24, 48, 0x0000, &d.bustersItem), 0x0000, "バスターズT・ゾンビナイト"},
        {bustersList("ポーチ", 0x25, 9, 0x1000, &d.bustersItem), 0x1000, "バスターズT・ゾンビナイト"},
        {withCount(list("秘宝殿", 0x32, 0x0C, 16, 0x4000, &d.bustersTreasure)), 0x4000, "バスターズT・ゾンビナイト"},
        {withCount(list("ゾンビナイトの持ち物", 0x27, 0x0C, 48, 0x4000, &d.hackslash)), 0x4000, "バスターズT・ゾンビナイト"},
    };
    for (auto& l : all) {
        s.lists.push_back(l.spec);
        s.listBase.push_back(l.base);
        s.listGroup.push_back(l.group);
    }
    // どうぐ (ケータ・イナホ) に「いきもの全部」(Editor 3 のどうぐタブのボタン)
    auto allCreatures = [self, data](size_t k) {
        return ListTool{"いきもの全部",
                        "いきもの (虫・魚) のうち、まだ持っていない種類を すべて どうぐに 1 つずつ加えます (Editor 3 の「いきもの全部」)。",
                        [self, data, k](SaveBody& b) {
                            int n = addAllMissing(b, self->lists[k], data->creature, 0x0000);
                            return std::to_string(n) + " 種類のいきものを加えました。";
                        }};
    };
    s.listTools.resize(s.lists.size());
    s.listTools[0].push_back(allCreatures(0));
    s.listTools[4].push_back(allCreatures(4));

    // ---- プレイヤー ----
    EntrySpec info;
    info.name = "ケータの情報"; info.section = SEC_MONEY; info.start = 0; info.size = 0x0C; info.count = 1;
    info.fields.push_back(num("money", "お金", 0x00, 4, 0, 999999, "所持金 (最大 999999)"));
    info.fields.push_back(num("jungle", "ジャングルポイント", 0x04, 4, 0, 999999));
    info.fields.push_back(num("guts", "ガッツポイント", 0x08, 4, 0, 999999));
    // イナホの お金・ポイント (セクション 0x1E。Editor 3 は 0x09 と同じ情報タブで開く)
    EntrySpec infoF = info;
    infoF.name = "イナホの情報"; infoF.section = SEC_MONEY_F;
    infoF.fields.clear();
    infoF.fields.push_back(num("moneyF", "イナホのお金", 0x00, 4, 0, 999999, "イナホの所持金 (最大 999999)"));
    infoF.fields.push_back(num("jungleF", "イナホのジャングルポイント", 0x04, 4, 0, 999999));
    infoF.fields.push_back(num("gutsF", "イナホのガッツポイント", 0x08, 4, 0, 999999));
    EntrySpec info1;
    info1.name = "情報1"; info1.section = SEC_INFO1; info1.start = 0; info1.size = 0x289; info1.count = 1;
    info1.fields.push_back(num("gasha", "今日の残りガシャ回数", 0x284, 1, 0, 255, "その日にまわせる残りの回数"));
    info1.fields.push_back(num("reserved", "予約された大辞典の枠", 0x288, 1, 0, 255,
                               "Editor 3 の「予約された大辞典の枠の数」。実セーブでは 47。ふつうは変えないでください"));
    info1.fields.push_back(flag("noDeath", "死なない", 0x005, 1,
                                "Editor 3 の「死なない」。ON にすると戦闘で負けなくなると見られます (セクション 1 の +5 のビット 1)"));
    EntrySpec info2;
    info2.name = "情報2"; info2.section = SEC_INFO242; info2.start = 0x54; info2.size = 4; info2.count = 1;
    info2.fields.push_back(num("wanted", "ウォンテッドポイント", 0, 4, 0, 999999));
    EntrySpec where;
    where.name = "いる場所"; where.section = SEC_INFO242; where.start = 0x128; where.size = 0x64; where.count = 1;
    where.fields.push_back(table("map", "ケータのいる場所", 0, 4, &d.map,
                                 "次に始めたときのマップ。座標は変えないので、別のマップにすると変な場所に出ることがあります"));
    where.fields.push_back(table("mapF", "イナホのいる場所", 0x60, 4, &d.map,
                                 "イナホで次に始めたときのマップ。座標は変えないので、別のマップにすると変な場所に出ることがあります"));
    // フラグ (Editor 3 の情報1 の一覧。flags.xml の id k = セクション 1 の +0x974 からビット k−1)
    EntrySpec flags;
    flags.name = "フラグ"; flags.section = SEC_INFO1; flags.start = 0x974; flags.size = 26; flags.count = 1;
    for (auto& f : d.flags.entries()) {
        if (f.id < 1 || f.id > 26 * 8) continue;
        char head[16];
        std::snprintf(head, sizeof head, "フラグ%03u ", static_cast<unsigned>(f.id));
        FieldDef fd = flag("", "", (f.id - 1) / 8, static_cast<int>((f.id - 1) % 8),
                           "Editor 3 の「フラグ」一覧の項目 (名前は地名)。意味はゲームで確かめていません");
        fd.key = "flag" + std::to_string(f.id);
        fd.label = head + f.name;
        flags.fields.push_back(fd);
    }
    s.player = info;
    s.playerExtra = {infoF, info1, info2, where};
    if (!flags.fields.empty()) s.playerExtra.push_back(flags);

    // ---- プレイヤーのツール (Editor 3 の情報1 のボタン) ----
    s.playerTools.push_back({"一日一回イベントリセット",
        "1 日に 1 回だけのイベントを、もう一度できるようにします (セクション 1 の +0xA94〜0xAB3 を 0 にする。Editor 3 と同じ)。",
        [](SaveBody& b) {
            for (uint32_t o = 0xA94; o < 0xAB4; o += 4) b.write(SEC_INFO1, o, 4, 0);
            return std::string("一日一回イベントをリセットしました。");
        }});
    s.playerTools.push_back({"レジェンド再解放",
        "レジェンド妖怪の封印をもう一度解けるようにします (セクション 1 の +0xA8C と +0xA8D を 0 にする。Editor 3 と同じ)。"
        "妖怪ウォッチ3 で本当にこの意味かは、ゲームで確かめていません。",
        [](SaveBody& b) {
            b.write(SEC_INFO1, 0xA8C, 1, 0);
            b.write(SEC_INFO1, 0xA8D, 1, 0);
            return std::string("レジェンドの解放の状態を戻しました。");
        }});

    // ---- 妖怪大辞典 (ケータ) ----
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
        if (idx < 0) { err = "妖怪の枠 (656) がいっぱいです。"; return false; }
        uint16_t maxN1 = 0, maxN2 = 0;
        std::vector<bool> n1used(0x10000, false);
        for (uint32_t i = 0; i < ys.count; ++i) {
            Bytes e = readEntry(b, ys, i);
            if (idIsZero(e)) continue;
            n1used[rd16(e, 0)] = true;
            maxN1 = std::max(maxN1, rd16(e, 0));
            maxN2 = std::max(maxN2, rd16(e, 2));
        }
        // ほかの妖怪を写さず 0 から作る (意味の分からない部分まで写ると、ゲームの一覧に出ないことがあるため)
        Bytes e(ys.size, 0);
        wr32(e, 4, id);
        e[Y_LEVEL] = 1;
        e[Y_ATK] = e[Y_INSP] = e[Y_SOUL] = 1;                // 技レベル 1
        e[Y_IV] = 16; e[Y_IV + 1] = e[Y_IV + 2] = e[Y_IV + 3] = e[Y_IV + 4] = 8;
        e[Y_LOAF_AI] = static_cast<uint8_t>(2 << 4 | 7);
        e[Y_WINPOSE] |= 0xA8;
        wr32(e, Y_OWNER, static_cast<uint32_t>(b.read(SEC_MYID, 0, 4)));
        if (const DataEntry* de = data->youkai.byId(id))
            if (de->index > 0 && self->setMedallium) self->setMedallium(b, de->index, true, true);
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
    s.youkaiOwnBytes = {{0, 4}};                      // 番号1・番号2 (番号2 が入手の順)
    s.onClearYoukai = [self](SaveBody& b, uint32_t index) {
        Bytes e = readEntry(b, self->youkai, index);
        if (!idIsZero(e)) orderRemove(b, rd16(e, 0) | static_cast<uint32_t>(rd16(e, 2)) << 16);
    };

    // ---- 一覧のツール (Editor 3 の機能) ----
    s.youkaiTools.push_back({"IVを修正",
        "IV の合計が正しくない妖怪の IV を、40 点を無作為に配り直して直します。特別な妖怪は HP16・他 8 にそろえます。",
        [self, data](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int fixed = 0;
            uint32_t seed = static_cast<uint32_t>(std::time(nullptr)) | 1;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e) || !data->youkai.byId(rd32(e, 4))) continue;
                int pts[5] = {8, 8, 8, 8, 8};
                if (!(e[Y_FLAGS] & YF_SPECIAL)) {
                    uint8_t* iv = &e[Y_IV];
                    if (!(iv[0] & 1) && iv[0] / 2 + iv[1] + iv[2] + iv[3] + iv[4] == 40) continue;
                    std::fill(pts, pts + 5, 0);
                    for (int k = 0; k < 40; ++k) {
                        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                        ++pts[seed % 5];
                    }
                } else if (e[Y_IV] == 16 && e[Y_IV + 1] == 8 && e[Y_IV + 2] == 8 && e[Y_IV + 3] == 8 && e[Y_IV + 4] == 8) {
                    continue;
                }
                e[Y_IV] = static_cast<uint8_t>(pts[0] * 2);
                for (int k = 1; k < 5; ++k) e[Y_IV + k] = static_cast<uint8_t>(pts[k]);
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
                wr32(e, Y_OWNER, my);
                writeEntry(b, ys, i, e);
                ++n;
            }
            return std::to_string(n) + " 体の持ち主 ID を自分にしました。";
        }});
    s.youkaiTools.push_back({"勝利ポーズ全部",
        "すべての妖怪の勝利ポーズを全部使えるようにします。",
        [self, data](SaveBody& b) {
            const EntrySpec& ys = self->youkai;
            int n = 0;
            for (uint32_t i = 0; i < ys.count; ++i) {
                Bytes e = readEntry(b, ys, i);
                if (idIsZero(e) || !data->youkai.byId(rd32(e, 4))) continue;
                if ((e[Y_WINPOSE] & 0xA8) == 0xA8) continue;
                e[Y_WINPOSE] |= 0xA8;
                writeEntry(b, ys, i, e);
                ++n;
            }
            return std::to_string(n) + " 体の勝利ポーズを増やしました。";
        }});
    s.youkaiTools.push_back({"自動付番",
        "使っている枠に、番号1・番号2 を前から順に振り直します。あわせてケータの妖怪の並び (セクション 0x0a) も枠の順に作り直します。"
        "イナホとの妖怪が合流する前のセーブでは使わないでください。",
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
