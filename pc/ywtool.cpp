// 動作確認用のコマンドラインツール (PC 用)。
//   ywtool roundtrip <game.yw> <head.yw>          開いて、何も変えずに保存し、元ファイルと一致するか
//   ywtool decrypt   <game.yw> <head.yw> <out.ywd> 復号済みファイル (Editor 2 と同じ形式) を書き出す
//   ywtool encrypt   <in.ywd> <out.yw>              復号済みファイルを暗号化する
//   ywtool tree      <game.yw> <head.yw>            セクションの一覧
//   ywtool show      <game.yw> <head.yw> <romfs>    編集項目の定義で読んだ内容を表示する
//   ywtool selftest  <game.yw> <head.yw> <romfs> <out.yw>
//                    編集項目の定義で値を書き換えて保存し、読み直して確かめる
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include "ywcore/save.hpp"
#include "ywcore/specs.hpp"
#include "ywcore/textcodec.hpp"

using yw::Bytes;

static Bytes readFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}

static bool writeFile(const char* path, const Bytes& b) {
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), b.size());
    return bool(f);
}

static std::string readText(const std::string& path) {
    Bytes b = readFile(path.c_str());
    return std::string(b.begin(), b.end());
}

static bool setup(const yw::SaveFile& sf, const std::string& romfs, yw::GameData& d, yw::GameSpecs& s) {
    Bytes t = readFile((romfs + "/data/sjis.bin").c_str());
    if (!yw::setSjisTable(t)) { std::fprintf(stderr, "sjis.bin を読めません\n"); return false; }
    bool yw3 = sf.body.game == yw::Game::YW3, ywb = sf.body.game == yw::Game::YWB;
    std::string dir = romfs + (yw3 ? "/data/yw3/" : ywb ? "/data/ywb/" : "/data/yw2/");
    if (!d.load([&](const std::string& n) { return readText(dir + n + ".ja.tsv"); })) {
        std::fprintf(stderr, "データ表を読めません\n");
        return false;
    }
    if (yw3) yw::setupYw3Specs(sf.body, d, s);
    else if (ywb) yw::setupYwbSpecs(sf.body, d, s);
    else yw::setupYw2Specs(sf.body, d, s);
    return true;
}

static const yw::FieldDef* field(const yw::EntrySpec& s, const std::string& key) {
    for (auto& f : s.fields)
        if (f.key == key) return &f;
    return nullptr;
}

static int used(const yw::SaveBody& b, const yw::EntrySpec& s) {
    int n = 0;
    for (uint32_t i = 0; i < s.count; ++i) n += !yw::entryIsEmpty(s, yw::readEntry(b, s, i));
    return n;
}

static void showEntry(const yw::SaveBody& b, const yw::EntrySpec& s, uint32_t i) {
    Bytes e = yw::readEntry(b, s, i);
    std::printf("  [%u]", i);
    for (auto& f : s.fields) std::printf(" %s=%s", f.label.c_str(), yw::formatField(e, f).c_str());
    std::printf("\n");
}

static int check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "OK  " : "NG  ", what);
    return ok ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: ywtool roundtrip|decrypt|encrypt|tree ...\n");
        return 2;
    }
    const char* cmd = argv[1];
    yw::SaveFile sf;
    if (!std::strcmp(cmd, "encrypt") && argc >= 4) {
        auto e = sf.loadDecrypted(readFile(argv[2]));
        if (e != yw::LoadError::None) { std::fprintf(stderr, "%s\n", yw::describe(e)); return 1; }
        return writeFile(argv[3], sf.save()) ? 0 : 1;
    }
    if (argc < 4) return 2;
    Bytes game = readFile(argv[2]), head = readFile(argv[3]);
    auto e = sf.load(game, head);
    if (e != yw::LoadError::None) { std::fprintf(stderr, "%s\n", yw::describe(e)); return 1; }

    if (!std::strcmp(cmd, "roundtrip")) {
        Bytes again = sf.save();
        bool same = again == game;
        // 復号済み形式でも往復できるか
        yw::SaveFile sf2;
        bool ywd = sf2.loadDecrypted(sf.saveDecrypted(), sf.body.game) == yw::LoadError::None && sf2.save() == game;
        std::printf("%s %s key=%s\n", same ? "MATCH" : "DIFF", ywd ? "ywd-ok" : "ywd-NG", sf.usedFixedKey ? "fixed" : "head");
        return same && ywd ? 0 : 1;
    }
    if (!std::strcmp(cmd, "decrypt") && argc >= 5) return writeFile(argv[4], sf.saveDecrypted()) ? 0 : 1;
    if (!std::strcmp(cmd, "tree")) {
        for (const yw::Section* s : sf.body.all()) {
            int depth = 0;
            for (auto p = s->parent; p; p = p->parent) ++depth;
            std::printf("%*s%02x size=0x%x off=0x%x\n", depth * 2, "", s->id, s->size, s->offset);
        }
        return 0;
    }
    // 持ち物を変える: held game head romfs 妖怪の枠 項目の位置 キー(16進) 出力(.ywd)
    if (!std::strcmp(cmd, "held") && argc >= 9) {
        static yw::GameData d;
        static yw::GameSpecs sp;
        if (!setup(sf, argv[4], d, sp)) return 1;
        std::string err;
        uint32_t idx = static_cast<uint32_t>(std::strtoul(argv[5], nullptr, 0));
        uint32_t off = static_cast<uint32_t>(std::strtoul(argv[6], nullptr, 0));
        uint32_t key = static_cast<uint32_t>(std::strtoul(argv[7], nullptr, 16));
        std::printf("前: %s\n", yw::heldName(sf.body, sp, off, static_cast<uint32_t>(sf.body.read(sp.youkai.section, idx * sp.youkai.size + off, 4))).c_str());
        if (!yw::setHeld(sf.body, sp, idx, off, key, err)) { std::printf("NG %s\n", err.c_str()); return 1; }
        std::printf("後: %s\n", yw::heldName(sf.body, sp, off, key).c_str());
        return writeFile(argv[8], sf.saveDecrypted()) ? 0 : 1;
    }
    if ((!std::strcmp(cmd, "show") || !std::strcmp(cmd, "selftest")) && argc >= 5) {
        static yw::GameData d;
        static yw::GameSpecs sp;
        if (!setup(sf, argv[4], d, sp)) return 1;
        yw::SaveBody& b = sf.body;
        if (!std::strcmp(cmd, "show")) {
            std::printf("日本語=%d 真打=%d\n", sp.japanese, sp.shinuchi);
            showEntry(b, sp.player, 0);
            for (auto& x : sp.playerExtra) showEntry(b, x, 0);
            std::printf("%s %d/%u\n", sp.youkai.name.c_str(), used(b, sp.youkai), sp.youkai.count);
            int shown = 0;
            for (uint32_t i = 0; i < sp.youkai.count && shown < 6; ++i) {
                Bytes e = yw::readEntry(b, sp.youkai, i);
                if (yw::entryIsEmpty(sp.youkai, e)) continue;
                // ニックネームのあるものを優先して見せる
                if (shown < 3 && yw::readText(e, *field(sp.youkai, "nickname")).empty()) continue;
                showEntry(b, sp.youkai, i);
                ++shown;
            }
            for (auto& l : sp.lists) {
                std::printf("%s %d/%u\n", l.name.c_str(), used(b, l), l.count);
                for (uint32_t i = 0; i < 3; ++i) showEntry(b, l, i);
            }
            int seen = 0, fr = 0;
            for (auto& ent : d.youkaiNum.entries()) { seen += sp.seen(b, ent.index); fr += sp.befriended(b, ent.index); }
            std::printf("大辞典 見た=%d ともだち=%d\n", seen, fr);
            return 0;
        }
        // ---- selftest ----
        if (argc < 6) return 2;
        int ng = 0;
        // 持ち物を付けたまま、そうび・魂の一覧に加える (写しの上で試す)。
        // 新しい枠の番号1 は、同じ一覧の枠とも妖怪の参照とも重ならず、番号2 はいちばん大きい。
        // 妖怪の参照は、加える前と同じ枠を、番号1 だけで探しても 1 つに決まる
        for (auto& slot : sp.heldSlots)
            for (auto& src : slot.sources) {
                yw::SaveBody c;
                c.parse(b.raw());
                c.game = b.game;
                const yw::EntrySpec& L = sp.lists[src.list];
                int at = yw::firstEmpty(c, L);
                if (at < 0) { std::printf("     %s: 空きがない\n", L.name.c_str()); continue; }
                auto refs = [&](const yw::SaveBody& body) {
                    std::vector<uint32_t> r;
                    for (uint32_t i = 0; i < sp.youkai.count; ++i) {
                        Bytes y = yw::readEntry(body, sp.youkai, i);
                        if (yw::entryIsEmpty(sp.youkai, y)) continue;
                        for (uint32_t off : sp.youkaiRefOffsets) {
                            uint32_t k = y[off] | y[off + 1] << 8 | y[off + 2] << 16 | static_cast<uint32_t>(y[off + 3]) << 24;
                            if (k) r.push_back(k);
                        }
                    }
                    return r;
                };
                // 番号1 だけで探した枠 (見つからない / 2 つ以上なら -1)
                auto byN1 = [&](const yw::SaveBody& body, uint32_t n1) {
                    int hit = -1, n = 0;
                    for (uint32_t i = 0; i < L.count; ++i) {
                        Bytes e = yw::readEntry(body, L, i);
                        if (!yw::entryIsEmpty(L, e) && (e[0] | e[1] << 8) == static_cast<int>(n1)) { hit = static_cast<int>(i); ++n; }
                    }
                    return n == 1 ? hit : -1;
                };
                std::vector<uint32_t> before = refs(c);
                std::vector<int> whereBefore;
                for (uint32_t k : before) whereBefore.push_back(byN1(c, k & 0xFFFF));
                Bytes e(L.size, 0);
                yw::assignNewKey(c, sp, L, static_cast<uint32_t>(at), e);
                yw::writeField(e, *field(L, "id"), 1);
                yw::writeEntry(c, L, at, e);
                uint32_t n1 = e[0] | e[1] << 8, n2 = e[2] | e[3] << 8;
                bool n1Unique = byN1(c, n1) == at, n2Newest = true, refsSame = true;
                for (uint32_t i = 0; i < L.count; ++i) {
                    Bytes o = yw::readEntry(c, L, i);
                    if (static_cast<int>(i) != at && !yw::entryIsEmpty(L, o) && (o[2] | o[3] << 8) >= static_cast<int>(n2)) n2Newest = false;
                }
                for (size_t r = 0; r < before.size(); ++r) {
                    if ((before[r] & 0xFFFF) == n1) n1Unique = false;
                    if (byN1(c, before[r] & 0xFFFF) != whereBefore[r]) refsSame = false;
                }
                std::printf("     %s に加える: 枠 %d、番号1 0x%04X、番号2 %u (妖怪の参照 %zu 個)\n", L.name.c_str(), at, n1, n2,
                            before.size());
                ng += check(n1Unique, "加えた枠の番号1 は、ほかの枠とも妖怪の持ち物とも重ならない");
                ng += check(n2Newest, "加えた枠の番号2 がいちばん大きい");
                ng += check(refsSame, "妖怪の持ち物は、加える前と同じ枠を指したまま");
            }
        // 魂 (レベルのある一覧) の複製 (写しの上で試す): 妖怪に持たせている物があればそれを複製する
        for (auto& L : sp.lists) {
            if (!field(L, "level")) continue;
            yw::SaveBody c;
            c.parse(b.raw());
            c.game = b.game;
            uint32_t mark = 0;
            for (auto& h : sp.heldSlots)
                for (auto& s2 : h.sources)
                    if (&sp.lists[s2.list] == &L) mark = s2.mark;
            int src = -1;
            for (uint32_t i = 0; i < L.count; ++i) {
                Bytes e = yw::readEntry(c, L, i);
                if (yw::entryIsEmpty(L, e)) continue;
                if (src < 0 || (mark && e[mark])) src = static_cast<int>(i);
                if (mark && e[mark]) break;
            }
            if (src < 0) { std::printf("     %s: 複製する物がない\n", L.name.c_str()); continue; }
            Bytes before = yw::readEntry(c, L, src);
            int usedBefore = used(c, L), ni = -1;
            std::string derr;
            bool ok = yw::duplicateListEntry(c, sp, L, static_cast<uint32_t>(src), ni, derr);
            ng += check(ok, (L.name + "を複製する " + derr).c_str());
            if (!ok) continue;
            Bytes made = yw::readEntry(c, L, ni);
            bool same = true;
            for (size_t k = 4; k < made.size(); ++k)
                if (k != mark && made[k] != before[k]) same = false;
            int n1 = made[0] | made[1] << 8, n2 = made[2] | made[3] << 8;
            bool n1Unique = true, n2Newest = true;
            for (uint32_t i = 0; i < L.count; ++i) {
                Bytes o = yw::readEntry(c, L, i);
                if (static_cast<int>(i) == ni || yw::entryIsEmpty(L, o)) continue;
                if ((o[0] | o[1] << 8) == n1) n1Unique = false;
                if ((o[2] | o[3] << 8) >= n2) n2Newest = false;
            }
            std::printf("     %s の複製: 枠 %d (印 %d) → 枠 %d、番号1 0x%04X、番号2 %d\n", L.name.c_str(), src,
                        mark ? before[mark] : -1, ni, n1, n2);
            ng += check(used(c, L) == usedBefore + 1, "複製で 1 つ増える");
            ng += check(same, "複製は番号と持たせている印のほかは元と同じ");
            ng += check(!mark || made[mark] == 0, "複製は妖怪に持たせていない");
            ng += check(n1Unique && n2Newest, "複製の番号1 は重ならず、番号2 はいちばん大きい");
            ng += check(yw::readEntry(c, L, src) == before, "複製の元は変わらない");
        }
        // 妖怪の複製 (写しの上で試す): 持ち物のある妖怪があればそれを、無ければ最初の妖怪を複製する
        {
            yw::SaveBody c;
            c.parse(b.raw());
            c.game = b.game;
            int src = -1;
            for (uint32_t i = 0; i < sp.youkai.count && src < 0; ++i) {
                Bytes e = yw::readEntry(c, sp.youkai, i);
                if (yw::entryIsEmpty(sp.youkai, e)) continue;
                for (auto& h : sp.heldSlots)
                    if (e[h.offset] | e[h.offset + 1] | e[h.offset + 2] | e[h.offset + 3]) src = static_cast<int>(i);
            }
            for (uint32_t i = 0; i < sp.youkai.count && src < 0; ++i)
                if (!yw::entryIsEmpty(sp.youkai, yw::readEntry(c, sp.youkai, i))) src = static_cast<int>(i);
            Bytes srcBefore = yw::readEntry(c, sp.youkai, src);
            int usedBefore = used(c, sp.youkai), ni = -1;
            std::string derr;
            bool ok = yw::duplicateYoukai(c, sp, static_cast<uint32_t>(src), ni, derr);
            ng += check(ok, ("妖怪を複製する " + derr).c_str());
            if (ok) {
                Bytes made = yw::readEntry(c, sp.youkai, ni);
                std::vector<bool> own(made.size(), false);
                for (auto& [off, len] : sp.youkaiOwnBytes)
                    for (uint32_t k = off; k < off + len; ++k) own[k] = true;
                for (auto& h : sp.heldSlots)
                    for (uint32_t k = h.offset; k < h.offset + 4; ++k) own[k] = true;
                bool same = true, heldOff = true;
                for (size_t k = 0; k < made.size(); ++k)
                    if (!own[k] && made[k] != srcBefore[k]) same = false;
                for (auto& h : sp.heldSlots)
                    if (made[h.offset] | made[h.offset + 1] | made[h.offset + 2] | made[h.offset + 3]) heldOff = false;
                // 番号 (番号1 | 番号2) と、写さない部分 (入手番号など) が、ほかのどの妖怪とも重ならない
                bool uniqueKey = true, newest = true;
                for (uint32_t i = 0; i < sp.youkai.count; ++i) {
                    if (static_cast<int>(i) == ni) continue;
                    Bytes o = yw::readEntry(c, sp.youkai, i);
                    if (yw::entryIsEmpty(sp.youkai, o)) continue;
                    if (std::equal(o.begin(), o.begin() + 4, made.begin())) uniqueKey = false;
                    for (auto& [off, len] : sp.youkaiOwnBytes) {
                        if (off == 0) continue;
                        uint32_t a = 0, m = 0;
                        for (uint32_t k = 0; k < len; ++k) { a |= o[off + k] << (8 * k); m |= made[off + k] << (8 * k); }
                        if (a >= m) newest = false;
                    }
                }
                std::printf("     複製: 枠 %d → 枠 %d\n", src, ni);
                ng += check(used(c, sp.youkai) == usedBefore + 1, "複製で妖怪が 1 体増える");
                ng += check(same, "複製は 番号・入手番号・持ち物 のほかは元と同じ");
                ng += check(heldOff, "複製は持ち物を持っていない");
                ng += check(uniqueKey, "複製の番号はほかと重ならない");
                ng += check(newest, "複製の入手番号がいちばん新しい");
                ng += check(yw::readEntry(c, sp.youkai, src) == srcBefore, "複製の元は変わらない");
            }
        }
        auto setPlayer = [&](yw::EntrySpec& s, const std::string& key, long long v) {
            Bytes e = yw::readEntry(b, s, 0);
            yw::writeField(e, *field(s, key), v);
            yw::writeEntry(b, s, 0, e);
        };
        // プレイヤーの最初の項目 (お金 / 鬼玉) と、その次の情報の最初の項目 (ガシャ) を変える
        const std::string pKey = sp.player.fields[0].key, xKey = sp.playerExtra[0].fields[0].key;
        setPlayer(sp.player, pKey, 123456);
        setPlayer(sp.playerExtra[0], xKey, 7);
        int beforeYoukai = used(b, sp.youkai);
        uint32_t newId = d.youkai.entries()[10].id;
        int idx = -1;
        std::string err;
        ng += check(sp.addYoukai(b, newId, idx, err), "妖怪を追加");
        Bytes e = yw::readEntry(b, sp.youkai, idx);
        // ゲームに無い項目 (バスターズのさぼり度など) は飛ばす
        auto has = [&](const char* key) { return field(sp.youkai, key) != nullptr; };
        yw::writeText(e, *field(sp.youkai, "nickname"), "テストまる");
        if (has("loaf")) yw::writeField(e, *field(sp.youkai, "loaf"), 0);
        if (has("ai")) yw::writeField(e, *field(sp.youkai, "ai"), 3);
        if (has("sc0")) yw::writeField(e, *field(sp.youkai, "sc0"), -5);
        yw::writeField(e, *field(sp.youkai, "level"), 42);
        if (has("atkLv")) yw::writeField(e, *field(sp.youkai, "atkLv"), 7);
        yw::writeEntry(b, sp.youkai, idx, e);
        // 空きのある、個数のある一覧 (妖怪ウォッチ3 の実セーブはどうぐが 620 個全部うまっている)
        size_t li = 0;
        while (li + 1 < sp.lists.size() && (!field(sp.lists[li], "count") || yw::firstEmpty(b, sp.lists[li]) < 0)) ++li;
        yw::EntrySpec& items = sp.lists[li];
        int it = yw::firstEmpty(b, items);
        std::printf("     追加を試す一覧: %s [%d]\n", items.name.c_str(), it);
        Bytes ie(items.size, 0);
        yw::writeField(ie, *field(items, "id"), d.consume.entries()[0].id);
        yw::writeField(ie, *field(items, "count"), 55);
        yw::writeEntry(b, items, it, ie);
        sp.setMedallium(b, 1, true, true);
        sp.setMedallium(b, 2, false, false);
        // 持ち物: 加えた妖怪に、持たせられる最初の物を持たせ、外して元に戻ることを確かめる
        for (auto& slot : sp.heldSlots) {
            auto ch = yw::heldChoices(b, sp, slot.offset);
            auto it = std::find_if(ch.begin(), ch.end(), [](const yw::HeldChoice& c) { return c.available; });
            if (it == ch.end()) { std::printf("     持ち物 +0x%x: 持たせられる物がない\n", slot.offset); continue; }
            Bytes before = b.serialize(true);
            std::string herr;
            bool on = yw::setHeld(b, sp, static_cast<uint32_t>(idx), slot.offset, it->key, herr) &&
                      static_cast<uint32_t>(b.read(sp.youkai.section, idx * sp.youkai.size + slot.offset, 4)) == it->key;
            auto ch2 = yw::heldChoices(b, sp, slot.offset);
            bool marked = std::any_of(ch2.begin(), ch2.end(), [&](const yw::HeldChoice& c) { return c.key == it->key; }) &&
                          yw::heldName(b, sp, slot.offset, it->key).find("見つからない") == std::string::npos;
            bool off = yw::setHeld(b, sp, static_cast<uint32_t>(idx), slot.offset, 0, herr) && b.serialize(true) == before;
            std::printf("     持ち物 +0x%x: %s\n", slot.offset, it->label.c_str());
            ng += check(on && marked && off, "持ち物を持たせて外すと元に戻る");
        }
        // 一覧とプレイヤーのツール (いきもの全部・一日一回イベントリセット など) を一度ずつ動かす
        for (size_t k = 0; k < sp.listTools.size(); ++k)
            for (auto& t : sp.listTools[k]) {
                int before = used(b, sp.lists[k]);
                std::string msg = t.run(b);
                std::printf("     %s / %s: %s (%d → %d)\n", sp.lists[k].name.c_str(), t.label.c_str(), msg.c_str(), before,
                            used(b, sp.lists[k]));
            }
        for (auto& t : sp.playerTools) std::printf("     %s: %s\n", t.label.c_str(), t.run(b).c_str());
        // プレイヤーの画面の項目 (フラグなど) がすべて読めること
        int pf = 0;
        for (auto& x : sp.playerExtra) {
            Bytes pe = yw::readEntry(b, x, 0);
            for (auto& f : x.fields) { yw::formatField(pe, f); ++pf; }
        }
        std::printf("     プレイヤーの項目: %d\n", pf);
        Bytes out = sf.save();
        // 読み直して確かめる
        yw::SaveFile r;
        ng += check(r.load(out, head) == yw::LoadError::None, "暗号化したファイルを読み直せる");
        // 3DS アプリの書き込み前の確認 (App::writeBack) と同じ比べ方
        std::printf("     旧方式 (並び順で比べる): %s\n",
                    r.body.serialize(false) == sf.body.serialize(false) ? "一致" : "不一致 (← 3DS で出たエラー)");
        ng += check(r.body.serialize(true) == sf.body.serialize(true) && r.save() == out,
                    "書き込み前の確認 (新方式: ゲームと同じ並びで比べる / 暗号化し直しても同じ)");
        yw::SaveBody& rb = r.body;
        auto getPlayer = [&](const yw::EntrySpec& s, const std::string& key) { return yw::readField(yw::readEntry(rb, s, 0), *field(s, key)); };
        ng += check(getPlayer(sp.player, pKey) == 123456, (sp.player.fields[0].label + " = 123456").c_str());
        ng += check(getPlayer(sp.playerExtra[0], xKey) == 7, (sp.playerExtra[0].fields[0].label + " = 7").c_str());
        ng += check(used(rb, sp.youkai) == beforeYoukai + 1, "妖怪が 1 体増えた");
        Bytes re = yw::readEntry(rb, sp.youkai, idx);
        ng += check(yw::readText(re, *field(sp.youkai, "nickname")) == "テストまる", "ニックネーム (Shift_JIS) が読み戻せる");
        if (has("loaf")) ng += check(yw::formatField(re, *field(sp.youkai, "loaf")) == "超まじめ", "さぼり度 = 超まじめ");
        if (has("atkLv")) ng += check(yw::readField(re, *field(sp.youkai, "atkLv")) == 7, "こうげきレベル = 7");
        if (has("ai")) ng += check(yw::readField(re, *field(sp.youkai, "ai")) == 3, "せいかく = 3");
        if (has("sc0")) ng += check(yw::readField(re, *field(sp.youkai, "sc0")) == -5, "スポーツクラブ HP = -5 (符号つき)");
        ng += check(yw::readField(re, *field(sp.youkai, "level")) == 42, "レベル = 42");
        ng += check(yw::readField(re, *field(sp.youkai, "id")) == newId, "妖怪の種類");
        uint32_t ord = static_cast<uint32_t>(yw::readField(re, *field(sp.youkai, "num1")) |
                                             yw::readField(re, *field(sp.youkai, "num2")) << 16);
        bool inOrder = false;
        for (uint32_t o = 0; rb.find(0x0a) && o + 4 <= rb.find(0x0a)->size; o += 4)
            inOrder |= static_cast<uint32_t>(rb.read(0x0a, o, 4)) == ord;
        ng += check(inOrder, "妖怪の並び (0x0a) に新しい妖怪が入った");
        ng += check(yw::readField(yw::readEntry(rb, items, it), *field(items, "count")) == 55, "どうぐ 追加 ×55");
        ng += check(sp.seen(rb, 1) && sp.befriended(rb, 1) && !sp.seen(rb, 2) && !sp.befriended(rb, 2), "大辞典 1=ともだち 2=なし");
        // 変えたセクション以外は 1 バイトも変わっていないこと
        bool othersSame = true;
        yw::SaveFile orig;
        orig.load(game, head);
        for (const yw::Section* sec : rb.all()) {
            if (!sec->children.empty()) continue;
            if (sec->id == 0x01 || sec->id == items.section || sec->id == 0x07 || sec->id == 0x09 || sec->id == 0x0a ||
                sec->id == sp.player.section || sec->id == sp.playerExtra[0].section) continue;
            if (orig.body.readBytes(sec->id, 0, sec->size) != rb.readBytes(sec->id, 0, sec->size)) {
                std::printf("     変わったセクション: %02x\n", sec->id);
                othersSame = false;
            }
        }
        ng += check(othersSame, "ほかのセクションは変わっていない");
        // ツール
        std::printf("     %s\n", sp.youkaiTools[0].run(rb).c_str());
        bool ivOk = true;
        for (uint32_t i = 0; i < sp.youkai.count; ++i) {
            Bytes x = yw::readEntry(rb, sp.youkai, i);
            if (yw::entryIsEmpty(sp.youkai, x)) continue;
            if (!d.youkai.byId(static_cast<uint32_t>(yw::readField(x, *field(sp.youkai, "id"))))) continue;
            const uint8_t* iv = &x[field(sp.youkai, "iv0")->offset];
            int sum = iv[0] / 2 + iv[1] + iv[2] + iv[3] + (field(sp.youkai, "iv4") ? iv[4] : 0);   // バスターズは IV が 4 つ
            if ((iv[0] & 1) || sum != 40) ivOk = false;
        }
        ng += check(ivOk, "IVを修正 のあと全員の IV が条件を満たす");
        writeFile(argv[5], out);
        std::printf("%s\n", ng ? "失敗あり" : "すべて OK");
        return ng ? 1 : 0;
    }
    return 2;
}
