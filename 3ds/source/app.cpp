#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "platform/updater.hpp"
#include "ui/widgets.hpp"
#include "ywcore/cheatcode.hpp"
#include "ywcore/textcodec.hpp"

using namespace ui;

namespace app {

App& the() {
    static App a;
    return a;
}

std::string backupWhere(const std::string& dir) {
    size_t cut = dir.rfind('/');
    if (cut == std::string::npos) return "SD:" + dir;
    return "SD:" + dir.substr(0, cut + 1) + "\n" + dir.substr(cut + 1);
}

static std::string readRomfs(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static bool loadGameData(GameData& d, yw::Game g, const std::string& lang) {
    std::string dir = g == yw::Game::YW2 ? "romfs:/data/yw2/" : g == yw::Game::YWB ? "romfs:/data/ywb/" : "romfs:/data/yw3/";
    d = GameData{};
    if (!yw::hasSjisTable()) {
        std::string t = readRomfs("romfs:/data/sjis.bin");
        yw::setSjisTable(yw::Bytes(t.begin(), t.end()));
    }
    return d.load([&](const std::string& name) { return readRomfs(dir + name + "." + lang + ".tsv"); });
}

// ---- 妖怪のランク・種族 ---------------------------------------------------------------

static void loadYoukaiInfo(App& a) {
    a.infoById.clear();
    a.infoByNumber.clear();
    const char* dir = a.save.body.game == yw::Game::YW2 ? "romfs:/data/yw2/" : a.save.body.game == yw::Game::YW3 ? "romfs:/data/yw3/" : nullptr;
    if (!dir) return;
    std::istringstream in(readRomfs(std::string(dir) + "youkai_info.tsv"));
    std::string line;
    static const char kRanks[] = "SABCDE";
    while (std::getline(in, line)) {          // "妖怪 ID<TAB>ランク<TAB>種族の番号"
        size_t t1 = line.find('\t');
        size_t t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        uint32_t id = static_cast<uint32_t>(std::strtoul(line.c_str(), nullptr, 10));
        YoukaiInfo i;
        if (t2 == t1 + 2)
            if (const char* p = std::strchr(kRanks, line[t1 + 1])) i.rank = static_cast<int>(p - kRanks) + 1;
        i.tribe = std::atoi(line.c_str() + t2 + 1);
        a.infoById[id] = i;
        if (const yw::DataEntry* e = a.data.youkai.byId(id))
            if (e->index >= 0) a.infoByNumber.emplace(e->index, i);
    }
}

YoukaiInfo youkaiInfo(const yw::ListRow& r) {
    const App& a = the();
    if (r.id) {
        auto it = a.infoById.find(r.id);
        if (it != a.infoById.end()) return it->second;
        // 魂などは、行の番号 (元の妖怪の図鑑番号) から探す
    }
    auto it = a.infoByNumber.find(r.number);
    return it != a.infoByNumber.end() ? it->second : YoukaiInfo{};
}

static const char* const kTribes[] = {"", "イサマシ族", "フシギ族", "ゴーケツ族", "プリチー族", "ポカポカ族", "ブキミー族",
                                          "ウスラカゲ族", "ニョロロン族", "怪魔", "エンマ族", "ボス"};

std::string rankTribeText(const YoukaiInfo& i) {
    std::string s;
    if (i.rank >= 1 && i.rank <= 6) s = std::string("ランク ") + "SABCDE"[i.rank - 1];
    if (i.tribe >= 1 && i.tribe <= 11) s += (s.empty() ? "" : "・") + std::string(kTribes[i.tribe]);
    return s;
}

std::vector<int> sortRows(const std::vector<yw::ListRow>& rows, const yw::ListQuery& q) {
    bool extra = q.key == kSortRank || q.key == kSortTribe;
    if (!extra) return yw::applyQuery(rows, q);
    // まず図鑑番号の順に並べ、そのあとランク・種族で並べ直す (同じランク・種族の中は図鑑番号の順になる)
    yw::ListQuery base = q;
    base.key = yw::SortKey::Number;
    base.descending = false;
    std::vector<int> v = yw::applyQuery(rows, base);
    std::vector<int> val(rows.size(), 0);
    for (int i : v) {
        YoukaiInfo inf = youkaiInfo(rows[i]);
        val[i] = q.key == kSortRank ? inf.rank : inf.tribe;
    }
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) {
        if (rows[a].empty != rows[b].empty) return !rows[a].empty;     // 空きの枠は最後
        int x = val[a], y = val[b];
        if ((x == 0) != (y == 0)) return y == 0;                     // 分からないものも最後
        if (x == y) return false;
        return q.descending ? x > y : x < y;
    });
    return v;
}

bool App::openSlot(int slotNo, std::string& err) {
    // 開くだけではバックアップしない (開くたびに増えすぎるため)。セーブに書き込む直前にだけ取る (SaveStore::writeFiles)
    lastBackup.clear();
    yw::Bytes head, game;
    char path[16];
    std::snprintf(path, sizeof path, "/game%d.yw", slotNo);
    setLoadingStep("セーブを読み込み中");
    if (!store.readFile(title, "/head.yw", head) || !store.readFile(title, path, game)) {
        err = "セーブを読めません";
        return false;
    }
    setLoadingStep("暗号を解いています");
    auto e = save.load(game, head, title.game);
    if (e != yw::LoadError::None) {
        err = yw::describe(e);
        return false;
    }
#ifdef YW2_ONLY
    if (save.body.game != yw::Game::YW2) {
        err = "妖怪ウォッチ2 のセーブではありません。\n妖怪ウォッチ3・バスターズは、ふつうの版 (YokaiEditor.cia) で編集してください。";
        return false;
    }
#endif
    slot = slotNo;
    originalGame = game;
    dirty = false;
    setLoadingStep("妖怪とアイテムの表を読み込み中");
    data = GameData{};
    if (!loadGameData(data, save.body.game, "ja")) {
        err = "データ表 (romfs) を読めません";
        return false;
    }
    if (save.body.game == yw::Game::YW3) yw::setupYw3Specs(save.body, data, specs);
    else if (save.body.game == yw::Game::YWB) yw::setupYwbSpecs(save.body, data, specs);
    else yw::setupYw2Specs(save.body, data, specs);
    loadYoukaiInfo(*this);
    return true;
}

bool App::writeBack(std::string& err) {
    setLoadingStep("暗号化しています");
    yw::Bytes out = save.save();
    // 書き込む前に、作ったファイルをもう一度開けるか確かめる。
    // 保存するとゲームと同じくセクションの並びが変わる (セクション 1・7 の中身で決まる) ので、
    // 並びではなく「ゲームと同じ並びに直したもの」どうしで中身を比べ、暗号化し直しても同じになることも確かめる
    setLoadingStep("書き込む内容を確かめています");
    yw::SaveFile check;
    yw::Bytes head;
    store.readFile(title, "/head.yw", head);
    if (check.load(out, head, save.body.game) != yw::LoadError::None) {
        err = "暗号化したセーブを開き直せませんでした。書き込みを中止します";
        return false;
    }
    if (check.body.serialize(true) != save.body.serialize(true) || check.save() != out) {
        err = "暗号化したセーブを開き直すと中身が一致しませんでした。書き込みを中止します";
        return false;
    }
    char path[16];
    std::snprintf(path, sizeof path, "/game%d.yw", slot);
    setLoadingStep("書き込み前のバックアップ・書き込み中");
    if (!store.writeFiles(title, {{path, out}}, err)) return false;
    setLoadingStep("書き込んだ内容を確かめています");
    // 書いたものを読み直して一致するか確かめる
    yw::Bytes again;
    if (!store.readFile(title, path, again) || again != out) {
        err = "書き込んだ内容を読み直すと一致しません。バックアップから戻してください";
        return false;
    }
    originalGame = out;
    dirty = false;
    lastBackup = store.lastBackupDir;    // 書き込む直前に取ったバックアップ
    return true;
}

// ---- 画面の切り替え --------------------------------------------------------------------

static std::vector<std::unique_ptr<Scene>> stack;

void push(std::unique_ptr<Scene> s) { stack.push_back(std::move(s)); }

void run() {
    while (!stack.empty() && !the().quit && frame()) {
        Scene* s = stack.back().get();
        s->update();
        if (the().quit || closing()) break;    // 中で開いた画面 (確認など) の間に閉じる合図を受けた
        if (s->done) {
            // update の中で次の画面を積んだ場合は、その下にある done の画面を取り除く
            for (auto it = stack.begin(); it != stack.end(); ++it)
                if (it->get() == s) { stack.erase(it); break; }
            continue;
        }
        if (stack.back().get() != s) continue;     // 新しい画面が積まれた
        // 画面が変わったら、少し横から すべり込みながら浮かび上がる (進むときは右から、戻るときは左から)
        static Scene* shown = nullptr;
        static size_t shownDepth = 0;
        static int transT = 99, transDir = 1;
        if (s != shown) {
            transDir = stack.size() >= shownDepth ? 1 : -1;
            transT = 0;
            shown = s;
            shownDepth = stack.size();
        }
        float k = easeOut(transT / 10.0f);
        float dx = transDir * 28.0f * (1 - k);
        int fade = static_cast<int>(220 * (1 - k));
        if (transT < 99) ++transT;
        Gfx& g = gfx();
        g.beginFrame();
        g.top();
        g.setView(dx, 0);
        s->drawTop();
        g.resetView();
        if (fade > 0) g.rect(0, 0, TOP_W, SCREEN_H, withAlpha(color::cream, fade));
        drawToast();
        g.bottom();
        g.setView(dx, 0);
        s->drawBottom();
        g.resetView();
        if (fade > 0) g.rect(0, 0, BOTTOM_W, SCREEN_H, withAlpha(color::cream, fade));
        touchFx();
        g.endFrame();
    }
}

// ---- 表から選ぶ ------------------------------------------------------------------------

bool pickFromTable(const std::string& title, const yw::DataTable& table, uint32_t& id, bool allowNone,
                   const yw::DataTable* numberTable) {
    std::vector<yw::ListRow> rows;
    if (allowNone) {
        yw::ListRow r;
        r.saveIndex = -1;
        r.name = "(なし)";
        rows.push_back(r);
    }
    // 魂は、名前 (「○○」「○○の魂」「○○のＢ魂」) から元の妖怪を探し、その図鑑番号を行の番号にする
    // (図鑑番号・ランク・種族で並べたり絞り込んだりできるように)
    const bool soulTable = &table == &the().data.soul;
    std::map<std::string, int> youkaiNumber;
    if (soulTable)
        for (auto& e : the().data.youkai.entries())
            if (e.index > 0) youkaiNumber.emplace(e.name, e.index);
    auto soulOwner = [&](const std::string& name) {
        for (const char* suffix : {"のＢ魂", "のB魂", "の魂", ""}) {
            size_t n = std::strlen(suffix);
            if (name.size() < n || name.compare(name.size() - n, n, suffix) != 0) continue;
            auto it = youkaiNumber.find(name.substr(0, name.size() - n));
            if (it != youkaiNumber.end()) return it->second;
        }
        return -1;
    };
    int i = 0;
    for (auto& e : table.entries()) {
        yw::ListRow r;
        r.saveIndex = i++;
        r.id = e.id;
        r.name = e.name;
        r.sortKey = e.sortKey;
        r.number = e.index;
        if (soulTable && r.number < 0) r.number = soulOwner(e.name);
        (void)numberTable;
        rows.push_back(r);
    }
    yw::ListQuery q;
    const bool youkaiTable = (&table == &the().data.youkai || soulTable) && !the().infoById.empty();
    // 種族・ランクの絞り込み (0 = すべて)。どちらも YoukaiInfo の番号
    int onlyTribe = 0, onlyRank = 0;
    auto makeView = [&] {
        std::vector<int> v = sortRows(rows, q);
        if (!onlyTribe && !onlyRank) return v;
        std::vector<int> out;
        for (int k : v) {
            if (rows[k].saveIndex < 0) continue;                 // (なし)
            YoukaiInfo inf = youkaiInfo(rows[k]);
            if ((onlyTribe && inf.tribe != onlyTribe) || (onlyRank && inf.rank != onlyRank)) continue;
            out.push_back(k);
        }
        return out;
    };
    std::vector<int> view = makeView();
    // 上画面に一覧、下画面に選んでいるもの・決定・検索・並べ替え
    ListView lv;
    placeOnTop(lv);
    lv.cursorFrame = true;
    lv.count = static_cast<int>(view.size());
    for (int k = 0; k < lv.count; ++k)
        if (rows[view[k]].id == id) lv.cursor = k;
    lv.clamp();
    lv.drawRow = [&](int k, float x, float y, float w, float h, bool sel) {
        const yw::ListRow& r = rows[view[k]];
        Gfx& g = gfx();
        g.rect(x, y, w, h - 1, sel ? color::select : (k % 2 ? color::paper : color::cream));
        if (r.number >= 0) {
            char n[8];
            std::snprintf(n, sizeof n, "%03d", r.number);
            g.text(n, x + 8, midY(y, h, sz::rowSub), sz::rowSub, color::inkSoft);
        }
        g.text(r.name, x + 50, midY(y, h, sz::row), sz::row, r.id == id ? color::changed : color::ink, Left, w - 60);
    };
    PageButtons pages{layout::pageX, layout::cardY, layout::pageW, layout::pageH};
    // 種族・ランクが分かる一覧 (妖怪・魂) は、ボタンを 4 つにして「絞り込み」を足す
    const float bw = youkaiTable ? 77 : 102, bstep = youkaiTable ? 79 : 106;
    Button bOk{3, layout::buttonsY, bw, layout::buttonsH, "決定"}, bSearch{3 + bstep, layout::buttonsY, bw, layout::buttonsH, "検索"},
        bSort{3 + 2 * bstep, layout::buttonsY, bw, layout::buttonsH, "並べ替え"},
        bFilter{3 + 3 * bstep, layout::buttonsY, bw, layout::buttonsH, "絞り込み", youkaiTable};
    auto drawTopScreen = [&] {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar(title, std::to_string(lv.count) + "件");
        if (lv.count) lv.draw();
        else {
            g.panel(8, 44, 384, 60);
            g.text("見つかりません", 200, 64, 0.5f, color::ink, Center, 370);
        }
        std::string cond = std::string("並び: ") + sortLabel(q.key) + (q.descending ? "・逆順" : "");
        if (!q.text.empty()) cond += "   検索「" + q.text + "」";
        if (onlyTribe) cond += std::string("   ") + kTribes[onlyTribe];
        if (onlyRank) cond += std::string("   ランク ") + "SABCDE"[onlyRank - 1];
        statusLine(cond);
        g.footerHint(youkaiTable ? "A:決定 B:やめる X:名前 Y:並べ替え SELECT:種族・ランク L/R:ページ"
                                 : "A:決定 B:やめる X:名前で探す Y:並べ替え L/R:ページ", true);
    };
    while (frame()) {
        lv.update();
        bool pagedNow = pages.update(lv);
        u32 d = input().down;
        if (d & KEY_B) return false;
        bool decide = (d & KEY_A) || (!pagedNow && (bOk.hit() || cardTapped()));
        if (decide && lv.count) {
            lv.flash();
            id = rows[view[lv.cursor]].id;
            return true;
        }
        bool search = (d & KEY_X) || bSearch.hit(), sort = (d & KEY_Y) || bSort.hit();
        bool filter = youkaiTable && ((d & KEY_SELECT) || bFilter.hit());
        if (search || sort || filter) {
            if (search) inputText("名前の一部 (漢字・ひらがな・カタカナ)", q.text, 20, false, true);
            else if (filter) {
                // この一覧にある種族・ランクだけを選択肢に出す
                std::vector<int> tribes, ranks;
                for (auto& r : rows) {
                    YoukaiInfo inf = youkaiInfo(r);
                    if (inf.tribe >= 1 && inf.tribe <= 11 && std::find(tribes.begin(), tribes.end(), inf.tribe) == tribes.end())
                        tribes.push_back(inf.tribe);
                    if (inf.rank >= 1 && inf.rank <= 6 && std::find(ranks.begin(), ranks.end(), inf.rank) == ranks.end())
                        ranks.push_back(inf.rank);
                }
                std::sort(tribes.begin(), tribes.end());
                std::sort(ranks.begin(), ranks.end());
                std::vector<std::string> opts{"すべて表示 (絞り込みを外す)"};
                for (int t : tribes) opts.push_back(std::string("種族: ") + kTribes[t] + (t == onlyTribe ? "  (選択中)" : ""));
                for (int r : ranks) opts.push_back(std::string("ランク: ") + "SABCDE"[r - 1] + (r == onlyRank ? "  (選択中)" : ""));
                int c = choose("種族・ランクで絞り込む (種族とランクは両方指定できます)", opts, 0, drawTopScreen);
                if (c == 0) onlyTribe = onlyRank = 0;
                else if (c > 0 && c <= static_cast<int>(tribes.size())) {
                    int t = tribes[c - 1];
                    onlyTribe = onlyTribe == t ? 0 : t;               // 同じものを選ぶと外す
                } else if (c > static_cast<int>(tribes.size())) {
                    int r = ranks[c - 1 - tribes.size()];
                    onlyRank = onlyRank == r ? 0 : r;
                }
            } else {
                std::vector<yw::SortKey> keys{yw::SortKey::SaveOrder, yw::SortKey::Number, yw::SortKey::Name};
                if (youkaiTable) { keys.push_back(kSortRank); keys.push_back(kSortTribe); }
                keys.push_back(yw::SortKey::Id);
                sortMenu(q, keys, false, "", drawTopScreen);
            }
            view = makeView();
            lv.count = static_cast<int>(view.size());
            lv.cursor = 0;
            lv.clamp();
        }
        Gfx& g = gfx();
        g.beginFrame();
        g.top();
        drawTopScreen();
        drawToast();
        g.bottom();
        g.background(false);
        g.headerBar("選んでいるもの", lv.count ? std::to_string(lv.cursor + 1) + " / " + std::to_string(lv.count) : "", false);
        card();
        float cx = layout::cardX + layout::cardW / 2;
        if (lv.count) {
            const yw::ListRow& r = rows[view[lv.cursor]];
            g.text(r.name, cx, 62, 0.75f, color::ink, Center, layout::cardW - 16);
            char info[64];
            if (r.number >= 0) std::snprintf(info, sizeof info, "No.%03d   ID %u", r.number, static_cast<unsigned>(r.id));
            else std::snprintf(info, sizeof info, "ID %u", static_cast<unsigned>(r.id));
            if (r.saveIndex >= 0) g.text(info, cx, 104, 0.46f, color::inkSoft, Center, layout::cardW - 16);
            if (youkaiTable && r.saveIndex >= 0) {
                std::string rt = rankTribeText(youkaiInfo(r));
                if (!rt.empty()) g.text(rt, cx, 124, 0.5f, color::ink, Center, layout::cardW - 16);
            }
            g.text("タップ または A で決定", cx, 150, 0.44f, color::inkSoft, Center, layout::cardW - 16);
        }
        pages.draw();
        bOk.draw(false, color::gold);
        bSearch.draw(!q.text.empty());
        bSort.draw();
        if (youkaiTable) bFilter.draw(onlyTribe || onlyRank);
        touchFx();
        g.endFrame();
    }
    return false;
}

// ---- 使い方 (初めて起動したときに出す。タイトル画面の「使い方」からも開ける) ----------------

namespace {
const char* const kGuideFlag = "sdmc:/3ds/YokaiEditor/config/seen_intro";

struct GuidePage { const char* title; const char* body; };
const GuidePage kGuidePages[] = {
    {"ようこそ",
     "妖怪ウォッチのセーブを、3DS の上で直接編集するアプリです。\n"
#ifdef YW2_ONLY
     "この版は 妖怪ウォッチ2 (元祖・本家・真打) 専用です。\n\n"
#else
     "妖怪ウォッチ2 (元祖・本家・真打)・妖怪ウォッチ3・\n"
     "妖怪ウォッチバスターズ (赤猫団・白犬隊・月兎組) に対応しています。\n\n"
#endif
     "はじめに、使い方を簡単に説明します。\n"
     "あとから タイトル画面の「使い方」(X) で、いつでも見られます。\n"
     "画面が見にくいときは、タイトル画面のボタンで明るい色と暗い色を切り替えられます。"},
    {"ゲームとセーブデータを選ぶ",
     "まずタイトル画面で、編集するゲームを選びます。\n"
     "次に、セーブデータ (1〜3) を選ぶと、メニューが出ます。\n\n"
     "ゲームが見つからないときは、一度ゲームを起動してセーブしてから、Y で探し直してください。"},
    {"一覧の動かし方",
     "一覧は上画面に、選んでいるものの中身は下画面の枠に出ます。\n"
     "・十字キー、または下画面の枠を上下になぞると動きます\n"
     "・▲▼ や L/R で、1 ページずつ動きます (妖怪・どうぐの一覧では L はツール)\n"
     "・枠をタップ、または A で開きます\n"
     "・Y で並べ替え・絞り込み、X で追加します\n"
     "・L でツール (全部を最大にする など)、SELECT で何体か選んで一括編集できます"},
    {"値を変える",
     "編集画面では、上画面で項目を選び、下画面で値を変えます。\n"
     "・−10 / −1 / +1 / +10 のボタン (十字キーの ←→ でも変えられます)\n"
     "・枠のタップや A で、数字の入力や種類の選択\n"
     "・持ち物 (そうび・魂) は、持っている物の一覧から選びます (選ぶとすぐ反映)\n"
     "・X で、その項目の説明が出ます\n"
     "・「適用」(START) で、その妖怪やどうぐに変更を書き込みます"},
    {"プレイヤーの情報",
     "メニューの「プレイヤー」で、お金やガシャの回数などを変えられます。\n"
     "X のツールで、日替わりのイベントを戻すなどの操作もできます (ゲームによって違います)。\n\n"
     "「コード適用」では、決まった形のコードでまとめて書き換えられます。"},
    {"ゲームに保存する",
     "「適用」しただけでは、まだゲームには反映されません。\n"
     "メニューの「保存する」(START) で、ゲームのセーブに書き込みます。\n\n"
     "書き込む前に、今のセーブを SD カードへ自動でバックアップします (3ds/YokaiEditor/backups/)。"
     "メニューの「バックアップ」から、いつでもその時点に戻せます (要らないものは そこで消せます)。"},
    {"気をつけること",
     "・IV は「HP÷2 + ちから + ようりょく + まもり + すばやさ = 40」が正しい形です。合わないと改造と判定されることがあります\n"
     "・分からない値は、変えないのがおすすめです\n"
     "・保存の途中で HOME メニューから閉じても、書き込みが終わるのを待ってから終わります"},
    {"アップデート",
     "タイトル画面の「更新」(SELECT) で、GitHub に新しい版があるか調べて、そのまま入れ替えられます"
     " (インターネットにつながっている必要があります)。\n\n"
     "入れ替えたあとは、アプリが一度終わります。HOME メニューから起動し直してください。"},
    {"3gx の切り替え",
     "タイトル画面の「3gx」(R) で、ゲームごとに使う 3gx プラグインを 1 つ選べます (Luma のプラグインローダー用)。\n"
     "・luma/plugins/<タイトル ID>/ にある 3gx から 1 つを選び、ほかは名前の後ろに .off を付けて止めます\n"
     "・SD の 3ds/YokaiEditor/plugins/ に 3gx を入れておくと、X でそこから写して加えられます\n"
     "・次にゲームを起動したときから変わります"},
};
constexpr int kGuideCount = static_cast<int>(sizeof kGuidePages / sizeof kGuidePages[0]);

void markGuideSeen() {
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/YokaiEditor", 0777);
    mkdir("sdmc:/3ds/YokaiEditor/config", 0777);
    if (FILE* f = std::fopen(kGuideFlag, "w")) {
        std::fputs("1\n", f);
        std::fclose(f);
    }
}
}  // namespace

bool guideSeen() {
    FILE* f = std::fopen(kGuideFlag, "r");
    if (!f) return false;
    std::fclose(f);
    return true;
}

class Guide : public Scene {
public:
    Button backButton() const { return {8, 96, 148, 56, "戻る", page_ > 0}; }
    Button nextButton() const { return {164, 96, 148, 56, page_ + 1 < kGuideCount ? "次へ" : "はじめる"}; }
    Button closeButton() const { return {8, 176, 304, 44, "閉じる"}; }

    void go(int dir) {
        int p = std::clamp(page_ + dir, 0, kGuideCount - 1);
        if (p == page_) return;
        page_ = p;
        slideDir_ = dir;
        slideT_ = 0;
    }
    void close() {
        markGuideSeen();
        done = true;
    }

    void update() override {
        Input& in = input();
        u32 d = in.down;
        bool last = page_ + 1 >= kGuideCount;
        if ((d & (KEY_B | KEY_START)) || closeButton().hit()) { close(); return; }
        if ((d & (KEY_LEFT | KEY_L)) || backButton().hit()) { go(-1); return; }
        if ((d & (KEY_RIGHT | KEY_R | KEY_A)) || nextButton().hit()) {
            if (last) close();
            else go(1);
        }
    }

    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("使い方", std::to_string(page_ + 1) + " / " + std::to_string(kGuideCount));
        // ページが変わると、横からすべり込む
        float k = easeOut(slideT_ / 10.0f);
        if (slideT_ < 99) ++slideT_;
        g.setView(slideDir_ * 40.0f * (1 - k), 0);
        const GuidePage& p = kGuidePages[page_];
        g.panel(8, 36, 384, 180);
        g.text(p.title, 200, 42, 0.72f, color::header, Center, 360);
        g.rect(20, 70, 360, 1, color::edge);
        // 入りきらなければ文字を小さくする (7 行 → 8 行 → 9 行)
        float size = 0.48f, step = 19;
        auto lines = wrap(p.body, 360, size);
        if (lines.size() > 7) { size = 0.44f; step = 17; lines = wrap(p.body, 360, size); }
        if (lines.size() > 8) { size = 0.4f; step = 15; lines = wrap(p.body, 360, size); }
        for (size_t i = 0; i < lines.size() && i < 9; ++i) g.text(lines[i], 20, 78 + i * step, size, color::ink, Left, 360);
        g.resetView();
        g.footerHint("A/→:次へ ←:戻る B:閉じる", true);
    }

    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("使い方", "", false);
        // ページの印: 今のページは差し色の長い線、ほかは短い線
        float gap = 26, x0 = 160 - gap * (kGuideCount - 1) / 2;
        for (int i = 0; i < kGuideCount; ++i) {
            if (i == page_) g.rect(x0 + i * gap - 9, 61, 18, 3, color::header);
            else g.rect(x0 + i * gap - 5, 61, 10, 3, color::edge);
        }
        backButton().draw();
        nextButton().draw(true, color::gold);
        closeButton().draw();
    }

private:
    int page_ = 0;
    int slideDir_ = 1, slideT_ = 99;
};

std::unique_ptr<Scene> makeGuide() { return std::make_unique<Guide>(); }

// ---- クレジット (タイトル画面の L) -------------------------------------------------------

namespace {
struct CreditRow { const char* label; const char* value; };
const CreditRow kCredits[] = {
    {"作者", "WVYYYVW"},
    {"元にしたエディタ", "Yo-kai Editor シリーズ (togenyan)"},
    {"ランク・種族の表", "Emerick2/yo-kai-API、jimmyhillis/yokai-watch"},
    {"使った道具", "devkitPro (libctru・citro2d・citro3d)、curl、Mbed TLS、zlib"},
    {"配布", "github.com/WVYYYVW/Yo-kai_Editor_for_3DS"},
};
}  // namespace

class Credits : public Scene {
public:
    Button closeButton() const { return {8, 176, 304, 44, "閉じる"}; }
    void update() override {
        if ((input().down & (KEY_A | KEY_B | KEY_L | KEY_START)) || closeButton().hit()) done = true;
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("クレジット", "v" APP_VERSION_STR);
        g.panel(8, 36, 384, 180);
        // 左に項目 (差し色)、右に中身。入りきらない中身は折り返す
        float y = 46;
        for (auto& r : kCredits) {
            g.text(r.label, 20, y, 0.44f, color::header, Left, 110);
            auto lines = wrap(r.value, 246, 0.48f);
            for (size_t i = 0; i < lines.size(); ++i) g.text(lines[i], 136, y + i * 17, 0.48f, color::ink, Left, 246);
            y += 17 * std::max<size_t>(1, lines.size()) + 10;
            if (&r != &kCredits[sizeof kCredits / sizeof kCredits[0] - 1]) g.rect(20, y - 6, 360, 1, color::edge);
        }
        g.footerHint("A/B:閉じる", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("このアプリについて", "", false);
        g.panel(8, 40, 304, 124);
        auto lines = wrap("非公式のファンメイドのツールです。株式会社レベルファイブ・任天堂とは関係ありません。\n"
                          "「妖怪ウォッチ」は株式会社レベルファイブの商標です。\n"
                          "セーブを書き換える前に、自動でバックアップを取ります。",
                          284, 0.46f);
        for (size_t i = 0; i < lines.size() && i < 6; ++i) g.text(lines[i], 18, 50 + i * 18, 0.46f, color::ink, Left, 284);
        closeButton().draw(true, color::gold);
    }
};

std::unique_ptr<Scene> makeCredits() { return std::make_unique<Credits>(); }

// ---- 色のテーマ ---------------------------------------------------------------------------

namespace {
const char* const kThemeFile = "sdmc:/3ds/YokaiEditor/config/theme";
}

void loadTheme() {
    bool light = true;
    if (FILE* f = std::fopen(kThemeFile, "r")) {
        char buf[16] = {};
        if (std::fgets(buf, sizeof buf, f)) light = std::strncmp(buf, "dark", 4) != 0;
        std::fclose(f);
    }
    ui::color::setTheme(light);
}

void toggleTheme() {
    bool light = !ui::color::lightTheme();
    ui::color::setTheme(light);
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/YokaiEditor", 0777);
    mkdir("sdmc:/3ds/YokaiEditor/config", 0777);
    if (FILE* f = std::fopen(kThemeFile, "w")) {
        std::fputs(light ? "light\n" : "dark\n", f);
        std::fclose(f);
    }
}

// ---- アップデート (GitHub の最新のリリースを調べて、CIA を入れ替える) -------------------

namespace {
std::string sizeText(long long bytes) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", bytes / (1024.0 * 1024.0));
    return b;
}

void checkUpdate() {
    upd::Release r;
    std::string err;
    bool ok = runWithLoading("アップデートを確認", [&] {
        setLoadingStep("GitHub に新しい版を問い合わせています");
        return upd::fetchLatest(r, err);
    });
    if (closing()) return;
    if (!ok) { message("アップデート", "調べられませんでした。\n" + err); return; }
    if (!upd::isNewer(r.tag, APP_VERSION_STR)) {
        message("アップデート", std::string("今の版 (") + APP_VERSION_STR + ") が最新です。");
        return;
    }
    if (r.ciaUrl.empty()) {
        message("アップデート", "新しい版 " + r.tag + " がありますが、CIA が付いていません。\nGitHub のページから入れてください。");
        return;
    }
    std::string body = "新しい版 " + r.tag + " があります (今は " + APP_VERSION_STR + ")。\n";
    if (r.size > 0) body += "大きさ: " + sizeText(r.size) + "\n";
    if (envIsHomebrew()) body += "※ いまは 3dsx で動いています。入れるのは CIA 版です。\n";
    if (!r.notes.empty()) body += "\n" + r.notes + "\n";
    body += "\n入れますか？ 入れたあと、アプリは終わります。";
    if (!confirm("アップデート", body)) return;
    long long total = r.size;
    ok = runWithLoading("アップデート", [&] {
        setLoadingStep("ダウンロードしながら入れています");
        return upd::installCia(r, [total](long long got, long long all) {
            char b[96];
            long long t = all > 0 ? all : total;
            if (t > 0) std::snprintf(b, sizeof b, "ダウンロード中 %d%%  (%s / %s)", static_cast<int>(got * 100 / t),
                                     sizeText(got).c_str(), sizeText(t).c_str());
            else std::snprintf(b, sizeof b, "ダウンロード中 %s", sizeText(got).c_str());
            setLoadingStep(b);
        }, err);
    }, true);
    if (closing()) return;
    if (!ok) { message("アップデート", "入れられませんでした。\n" + err); return; }
    message("アップデート", "新しい版 " + r.tag + " を入れました。\nアプリを終えます。HOME メニューから起動し直してください。");
    the().quit = true;
}
}  // namespace

// ---- タイトル選択 ----------------------------------------------------------------------

class TitleSelect : public Scene {
public:
    TitleSelect() { rescan(); }
    void rescan() {
        std::string log;
        the().titles = the().store.scan(log);
        lv.count = static_cast<int>(the().titles.size());
        lv.y = 34; lv.h = 3 * 58; lv.rowH = 58;
        lv.lrPages = false;     // R は 3gx の切り替えに使う
        lv.drawRow = [](int i, float x, float y, float w, float h, bool sel) {
            const GameTitle& t = the().titles[i];
            Gfx& g = gfx();
            g.roundRect(x + 4, y + 2, w - 8, h - 4, 4, sel ? color::select : color::paper, sel ? color::header : color::edge, 1);
            g.text(t.name, x + 14, y + 8, 0.62f, color::ink, Left, w - 30);
            char id[64];
            std::snprintf(id, sizeof id, "%016llX  スロット %d 個", static_cast<unsigned long long>(t.titleId),
                          static_cast<int>(t.slots.size()));
            g.text(id, x + 14, y + 32, 0.46f, color::inkSoft, Left, w - 30);
        };
    }
    void update() override {
        bool picked = lv.update();
        u32 d = input().down;
        if (d & KEY_START) { the().quit = true; return; }
        if (d & KEY_Y) rescan();
        if ((d & KEY_X) || guideButton().hit()) { push(makeGuide()); return; }
        if ((d & KEY_SELECT) || updateButton().hit()) { checkUpdate(); return; }
        if (themeButton().hit()) { toggleTheme(); return; }
        if ((d & KEY_R) || pluginButton().hit()) { openPluginSwitcher(); return; }
        if (d & KEY_L) { push(makeCredits()); return; }
        if (((d & KEY_A) || picked) && lv.count) {
            the().title = the().titles[lv.cursor];
            push(makeSlotSelect());
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("Yo-kai Editor", "v" APP_VERSION_STR);
        // 題字: 字の間を空けた英字と、差し色の細い線
        g.spacedText("YO-KAI EDITOR", 200, 50, 0.95f, color::ink, 4);
        g.rect(184, 88, 32, 2, color::header);
        g.text(APP_SUBTITLE, 200, 98, 0.46f, color::inkSoft, Center);
        // 作者ははっきり出す。くわしいクレジットは L で開く
        g.text("作者  WVYYYVW", 200, 114, 0.56f, color::ink, Center);
        // 選んでいるゲーム
        g.panel(16, 140, 368, 74);
        if (lv.count) {
            const GameTitle& t = the().titles[lv.cursor];
            g.text(t.name, 200, 146, 0.62f, color::ink, Center, 350);
            char info[96];
            std::snprintf(info, sizeof info, "%016llX   %s   セーブデータ %d 個", static_cast<unsigned long long>(t.titleId),
                          t.media == MEDIATYPE_GAME_CARD ? "ゲームカード" : "ダウンロード版", static_cast<int>(t.slots.size()));
            g.text(info, 200, 172, 0.44f, color::inkSoft, Center, 350);
            g.text("A で このゲームのセーブを選ぶ", 200, 192, 0.44f, color::ink, Center, 350);
        } else {
            g.text("編集するゲームが見つかりません", 200, 166, 0.55f, color::ink, Center, 350);
        }
        g.footerHint("A:決定 X:使い方 Y:探し直す L:クレジット R:3gx SELECT:更新", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("ゲーム", "", false);
        if (!lv.count) {
            g.panel(10, 50, 300, 120);
            for (auto& [i, l] : std::vector<std::pair<int, std::string>>{
                     {0, "妖怪ウォッチのセーブが見つかりません。"},
                     {1, "ゲームを一度起動してセーブしてから、"},
                     {2, "Y で探し直してください。"}})
                g.text(l, 160, 66 + i * 22, 0.48f, color::ink, Center, 280);
        }
        lv.draw();
        guideButton().draw();
        themeButton().draw();
        pluginButton().draw();
        updateButton().draw();
    }
    Button guideButton() const { return {3, 208, 77, 28, "使い方 (X)"}; }
    // 押すたびに明るい / 暗いを切り替える (今と逆の方を書いておく)
    Button themeButton() const { return {82, 208, 77, 28, ui::color::lightTheme() ? "暗い色" : "明るい色"}; }
    Button pluginButton() const { return {161, 208, 77, 28, "3gx (R)"}; }
    Button updateButton() const { return {240, 208, 77, 28, "更新 (SELECT)"}; }
private:
    ListView lv;
};

std::unique_ptr<Scene> makeTitleSelect() { return std::make_unique<TitleSelect>(); }

// ---- スロット選択 -----------------------------------------------------------------------

class SlotSelect : public Scene {
public:
    void update() override {
        auto& slots = the().title.slots;
        u32 d = input().down;
        if (d & KEY_B) { done = true; return; }
        if (input().repeat & KEY_DOWN) cursor = (cursor + 1) % static_cast<int>(slots.size());
        if (input().repeat & KEY_UP) cursor = (cursor + static_cast<int>(slots.size()) - 1) % static_cast<int>(slots.size());
        int tapped = -1;
        for (size_t i = 0; i < slots.size(); ++i)
            if (input().tapped(30, 50 + i * 54, 260, 46)) tapped = static_cast<int>(i);
        if (tapped >= 0) cursor = tapped;
        if ((d & KEY_A) || tapped >= 0) {
            std::string err;
            int slotNo = slots[cursor];
            if (!runWithLoading("セーブを開いています", [&] { return the().openSlot(slotNo, err); })) {
                message("開けませんでした", err);
                return;
            }
            push(makeMainMenu());
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar(the().title.name);
        // 選んでいるセーブデータを大きく
        auto& slots = the().title.slots;
        g.panel(20, 44, 360, 120);
        if (!slots.empty()) {
            g.text("セーブデータ " + std::to_string(slots[cursor]), 200, 70, 1.0f, color::ink, Center, 340);
            g.text("A または タップ で開きます", 200, 124, 0.5f, color::ink, Center, 340);
        }
        g.panel(20, 178, 360, 36);
        g.text("保存するときに自動で SD カードにバックアップします", 200, 188, 0.48f, color::ink, Center, 340);
        g.footerHint("A:開く B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("セーブデータを選ぶ", "", false);
        auto& slots = the().title.slots;
        for (size_t i = 0; i < slots.size(); ++i) {
            char label[48];
            std::snprintf(label, sizeof label, "セーブデータ %d", slots[i]);
            Button{30, 50.0f + i * 54, 260, 46, label}.draw(static_cast<int>(i) == cursor);
        }
    }
private:
    int cursor = 0;
};

std::unique_ptr<Scene> makeSlotSelect() { return std::make_unique<SlotSelect>(); }

// ---- メインメニュー ---------------------------------------------------------------------

class MainMenu : public Scene {
public:
    MainMenu() {
        // 下画面のボタン (PKSM のような大きなボタンの格子)
        items.push_back({"妖怪大辞典", [] { push(makeMedallium()); }});
        items.push_back({"ともだち妖怪", [] { push(makeEntryList(&the().specs.youkai, true)); }});
        // 一覧。まとまり (イナホの持ち物 など) があるものは、ボタン 1 つから選ぶ
        const auto& sp = the().specs;
        std::vector<std::string> groups;
        for (size_t k = 0; k < sp.lists.size(); ++k) {
            std::string grp = k < sp.listGroup.size() ? sp.listGroup[k] : "";
            const yw::EntrySpec* p = &sp.lists[k];
            if (grp.empty()) {
                items.push_back({p->name, [p] { push(makeEntryList(p, false)); }});
            } else if (std::find(groups.begin(), groups.end(), grp) == groups.end()) {
                groups.push_back(grp);
                items.push_back({grp, [grp] {
                    const auto& s = the().specs;
                    std::vector<const yw::EntrySpec*> member;
                    std::vector<std::string> names;
                    for (size_t j = 0; j < s.lists.size(); ++j)
                        if (j < s.listGroup.size() && s.listGroup[j] == grp) {
                            member.push_back(&s.lists[j]);
                            names.push_back(s.lists[j].name);
                        }
                    int c = choose(grp, names);
                    if (c >= 0) push(makeEntryList(member[c], false));
                }});
            }
        }
        items.push_back({"プレイヤー", [] { push(makePlayer()); }});
        items.push_back({"コード適用", [] { push(makeCheatCode()); }});
        items.push_back({"バックアップ", [] { push(makeBackups()); }});
        items.push_back({"保存する", [this] { saveNow(); }});
    }
    void saveNow() {
        if (!confirm("保存", "変更をゲームのセーブに書き込みます。\n書き込む前に SD カードへ自動でバックアップします。", [this] { drawTop(); })) return;
        std::string err;
        if (runWithLoading("保存しています", [&] { return the().writeBack(err); }, true))
            message("保存しました", "ゲームのセーブに書き込みました。\n\n書き込む前のバックアップ:\n" + backupWhere(the().lastBackup), [this] { drawTop(); });
        else message("保存できませんでした", err, [this] { drawTop(); });
    }
    void update() override {
        u32 d = input().down;
        int n = static_cast<int>(items.size());
        if (input().repeat & KEY_RIGHT) cursor = (cursor + 1) % n;
        if (input().repeat & KEY_LEFT) cursor = (cursor + n - 1) % n;
        if (input().repeat & KEY_DOWN) cursor = std::min(cursor + 2, n - 1);
        if (input().repeat & KEY_UP) cursor = std::max(cursor - 2, 0);
        int tapped = -1;
        for (int i = 0; i < n; ++i) {
            Button b = buttonAt(i);
            if (b.hit()) tapped = i;
        }
        if (tapped >= 0) cursor = tapped;
        if ((d & KEY_A) || tapped >= 0) items[cursor].second();
        if (d & KEY_START) saveNow();
        if (d & KEY_B) {
            if (the().dirty && !confirm("戻る", "保存していない変更があります。\n捨てて戻りますか?", [this] { drawTop(); }, true)) return;
            done = true;
        }
    }
    Button buttonAt(int i) const {
        int col = i % 2, row = i / 2;
        int rows = (static_cast<int>(items.size()) + 1) / 2;
        float h = std::min(48.0f, 198.0f / rows - 6);
        return Button{8.0f + col * 156, 36.0f + row * (h + 6), 148, h, items[i].first};
    }
    void drawTop() override {
        Gfx& g = gfx();
        App& a = the();
        g.background(true);
        g.headerBar(a.title.name, "セーブデータ " + std::to_string(a.slot));
        // 選んでいる項目を大きく出し、何ができるかを説明する
        const float s = 0.78f;
        g.panel(8, 36, 384, 100);
        const std::string& name = items[cursor].first;
        g.text(name, 20, midY(40, 30, s), s, name == "保存する" ? color::header : color::ink, Left, 360);
        auto lines = wrap(describe(name), 360, 0.46f);
        for (size_t i = 0; i < lines.size() && i < 3; ++i) g.text(lines[i], 20, 74 + i * 19, 0.46f, color::ink, Left, 360);
        // セーブの状態
        g.panel(8, 140, 384, 76, color::cream);
        int owned = 0;
        for (uint32_t i = 0; i < a.specs.youkai.count; ++i)
            if (!yw::entryIsEmpty(a.specs.youkai, yw::readEntry(a.save.body, a.specs.youkai, i))) ++owned;
        g.text("ともだち妖怪", 20, 146, 0.46f, color::inkSoft);
        g.text(std::to_string(owned) + " 体", 190, 146, 0.5f, color::ink, Right);
        g.text("状態", 208, 146, 0.46f, color::inkSoft);
        g.text(a.dirty ? "保存していない変更あり" : "変更なし", 380, 146, 0.48f, a.dirty ? color::danger : color::ink, Right, 130);
        g.text("最新のバックアップ", 20, 170, 0.44f, color::inkSoft);
        size_t cut = a.lastBackup.rfind('/');
        g.text(cut != std::string::npos ? a.lastBackup.substr(cut + 1) : "まだありません (保存するときに自動で取ります)", 20, 190,
               0.44f, color::ink, Left, 360);
        g.footerHint("A:開く START:保存 B:タイトルへ", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("メニュー", "", false);
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            bool isSave = items[i].first == "保存する";
            buttonAt(i).draw(i == cursor, isSave ? color::gold : color::paper);
        }
    }
private:
    // メニューの項目の説明 (上画面に出す)
    std::string describe(const std::string& name) const {
        if (name == "妖怪大辞典") return "図鑑番号の順に、見た・ともだちになった を確かめたり変えたりできます。妖怪を選ぶと、その妖怪の一覧へ進みます。";
        if (name == "ともだち妖怪") return "持っている妖怪の一覧です。レベル・IV・EV・さぼり度・ニックネームなどを変えたり、新しく加えたりできます。";
        if (name == "プレイヤー") return "お金・ガシャの回数など、プレイヤーの情報を変えます。";
        if (name == "コード適用") return "コード (8桁 8桁) をセーブに直接書き込みます。SD の 3ds/YokaiEditor/codes/ のコード集も使えます。";
        if (name == "バックアップ") return "SD カードに取ったバックアップの一覧です。選ぶと、その時点のセーブに戻せます。";
        if (name == "保存する") return "変更をゲームのセーブに書き込みます。書き込む前に、今のセーブを SD カードへ自動でバックアップします。";
        const auto& sp = the().specs;
        for (size_t k = 0; k < sp.listGroup.size(); ++k)
            if (sp.listGroup[k] == name) return name + " の一覧をまとめています。選ぶと、どの一覧を開くかを選べます。";
        return name + " の一覧です。個数などを変えたり、新しく加えたりできます。";
    }

    std::vector<std::pair<std::string, std::function<void()>>> items;
    int cursor = 0;
};

std::unique_ptr<Scene> makeMainMenu() { return std::make_unique<MainMenu>(); }

// ---- コード適用 ------------------------------------------------------------------------

class CheatCode : public Scene {
public:
    CheatCode() {
        // sdmc:/3ds/YokaiEditor/codes/*.txt をコード集として読み込めるようにする
        files = {"(直接入力する)"};
        if (DIR* dir = opendir("sdmc:/3ds/YokaiEditor/codes")) {
            while (dirent* e = readdir(dir))
                if (e->d_name[0] != '.') files.push_back(e->d_name);
            closedir(dir);
        }
    }
    void update() override {
        u32 d = input().down;
        if (d & KEY_B) { done = true; return; }
        Button inputBtn{20, 60, 280, 40, "コードを入力・選ぶ"}, apply{20, 120, 280, 40, "適用する"};
        if ((d & KEY_X) || inputBtn.hit()) {
            int f = choose("コード", files);
            if (f == 0) inputText("コード (8桁 8桁 を改行で区切る)", code, 2000, true);
            else if (f > 0) {
                std::ifstream in("sdmc:/3ds/YokaiEditor/codes/" + files[f]);
                std::stringstream ss;
                ss << in.rdbuf();
                code = ss.str();
            }
        }
        if ((d & KEY_A) || apply.hit()) {
            if (code.empty()) return;
            yw::CheatResult r = yw::applyCheatCode(the().save.body, code);
            if (r.ok) {
                the().dirty = true;
                message("適用しました", std::to_string(r.applied) + " 個のコードを適用しました。\nメニューの「保存する」でゲームに書き込まれます。");
            } else {
                message("コードエラー", r.message + "\n(何も書き込んでいません)");
            }
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("コード適用");
        g.panel(8, 36, 384, 176);
        auto lines = wrap(code.empty() ? "(コードが入力されていません)" : code, 368, 0.45f);
        for (int i = 0; i < 10 && i < static_cast<int>(lines.size()); ++i)
            g.text(lines[i], 16, 44 + i * 16, 0.45f, color::ink);
        g.footerHint("X:入力・選ぶ A:適用 B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("コード", "", false);
        Button{20, 60, 280, 40, "コードを入力・選ぶ"}.draw();
        Button{20, 120, 280, 40, "適用する"}.draw(false, color::gold);
        g.text("書式は code_types.txt と同じ", 160, 176, 0.42f, color::inkSoft, Center);
        g.text("コード集: SD の 3ds/YokaiEditor/codes/", 160, 194, 0.42f, color::inkSoft, Center);
    }
private:
    std::string code;
    std::vector<std::string> files;
};

std::unique_ptr<Scene> makeCheatCode() { return std::make_unique<CheatCode>(); }

// ---- バックアップ ------------------------------------------------------------------------

// バックアップのフォルダ名 ("20261209-153012_before-write") を、日時と理由の表示に分ける
static std::pair<std::string, std::string> backupLabel(const std::string& dir) {
    std::string name = dir.substr(dir.rfind('/') + 1);
    size_t us = name.find('_');
    std::string when = name.substr(0, us), why = us == std::string::npos ? "" : name.substr(us + 1);
    if (when.size() == 15 && when[8] == '-')
        when = when.substr(0, 4) + "/" + when.substr(4, 2) + "/" + when.substr(6, 2) + " " + when.substr(9, 2) + ":" +
               when.substr(11, 2) + ":" + when.substr(13, 2);
    if (why == "before-write") why = "保存する前";
    else if (why == "before-restore") why = "復元する前";
    else if (why == "manual") why = "手動";
    else if (why == "open") why = "開いたとき";
    return {when, why};
}

class Backups : public Scene {
public:
    Backups() {
        placeOnTop(lv);
        lv.drawRow = [this](int i, float x, float y, float w, float h, bool sel) {
            Gfx& g = gfx();
            g.rect(x, y, w, h - 1, sel ? color::select : (i % 2 ? color::paper : color::cream));
            auto [when, why] = backupLabel(list[i]);
            g.text(when, x + 10, midY(y, h, sz::label), sz::label, color::ink, Left, 240);
            g.text(why, x + w - 10, midY(y, h, sz::rowSub), sz::rowSub, color::inkSoft, Right, 130);
        };
        reload();
    }
    void reload() {
        list = the().store.listBackups(the().title);
        lv.count = static_cast<int>(list.size());
        lv.clamp();
    }
    PageButtons pageButtons() const { return {layout::pageX, layout::cardY, layout::pageW, layout::pageH}; }
    Button restoreButton() const { return {3, layout::buttonsY, 102, layout::buttonsH, "これに戻す", lv.count > 0}; }
    Button deleteButton() const { return {109, layout::buttonsY, 102, layout::buttonsH, "消す", lv.count > 0}; }
    Button backupButton() const { return {215, layout::buttonsY, 102, layout::buttonsH, "今すぐバックアップ"}; }

    // バックアップを消す: 選んでいるもの / 新しい 5 個を残して古いもの / すべて
    void deleteMenu() {
        if (!lv.count) return;
        constexpr int kKeep = 5;
        int c = choose("バックアップを消す",
                       {"選んでいるものを消す", "新しい " + std::to_string(kKeep) + " 個を残して、古いものを消す", "すべて消す"}, 0,
                       [this] { drawTop(); });
        if (c < 0) return;
        std::vector<std::string> targets;
        std::string what;
        if (c == 0) {
            targets.push_back(list[lv.cursor]);
            auto [when, why] = backupLabel(list[lv.cursor]);
            what = "このバックアップを消します。\n\n" + when + " (" + why + ")";
        } else if (c == 1) {
            // list は新しい順なので、先頭の kKeep 個を残す
            for (size_t i = kKeep; i < list.size(); ++i) targets.push_back(list[i]);
            if (targets.empty()) {
                message("バックアップを消す", "バックアップは " + std::to_string(list.size()) + " 個なので、消すものはありません。",
                        [this] { drawTop(); });
                return;
            }
            what = "古いバックアップを " + std::to_string(targets.size()) + " 個消します (新しい " + std::to_string(kKeep) +
                   " 個は残します)。";
        } else {
            targets = list;
            what = "このゲームのバックアップを、すべて (" + std::to_string(targets.size()) + " 個) 消します。";
        }
        if (!confirm("バックアップを消す", what + "\n\n消したバックアップは元に戻せません。消しますか?", [this] { drawTop(); }, true))
            return;
        int deleted = 0;
        std::string err;
        runWithLoading("バックアップを消しています", [&] {
            for (auto& dir : targets) {
                if (!the().store.deleteBackup(the().title, dir, err)) return false;
                ++deleted;
            }
            return true;
        });
        reload();
        if (deleted == static_cast<int>(targets.size())) toast(std::to_string(deleted) + " 個のバックアップを消しました");
        else message("消せませんでした", std::to_string(deleted) + " 個消したところで止まりました。\n" + err, [this] { drawTop(); });
    }

    void backupNow() {
        std::string dir, err;
        if (runWithLoading("バックアップしています", [&] { return the().store.backup(the().title, "manual", dir, err); }))
            message("バックアップ", "バックアップしました。\n\nバックアップ先:\n" + backupWhere(dir), [this] { drawTop(); });
        else message("バックアップできませんでした", err, [this] { drawTop(); });
        reload();
    }

    void restore() {
        std::string dir = list[lv.cursor];
        auto [when, why] = backupLabel(dir);
        if (!confirm("復元", "このバックアップをゲームのセーブに書き戻しますか?\n今のセーブも自動でバックアップします。\n\n" + when + " (" + why + ")",
                     [this] { drawTop(); }, true))
            return;
        std::string err;
        if (runWithLoading("復元しています", [&] { return the().store.restore(the().title, dir, err); }, true)) {
            std::string before = the().store.lastBackupDir;   // 復元する直前の状態のバックアップ
            std::string where = "\n\n復元する前のセーブのバックアップ:\n" + backupWhere(before);
            // 戻したセーブを開き直す
            std::string err2;
            if (runWithLoading("セーブを開き直しています", [&] { return the().openSlot(the().slot, err2); }))
                message("復元しました", "バックアップから戻し、セーブを開き直しました。" + where);
            else message("復元しました", "書き戻しましたが、開き直せませんでした: " + err2 + where);
        } else {
            message("復元できませんでした", err);
        }
        reload();
    }

    void update() override {
        lv.update();
        if (pageButtons().update(lv)) return;
        u32 d = input().down;
        if (d & KEY_B) { done = true; return; }
        if ((d & KEY_X) || backupButton().hit()) { backupNow(); return; }
        if (lv.count && ((d & KEY_Y) || deleteButton().hit())) { deleteMenu(); return; }
        if (lv.count && ((d & KEY_A) || restoreButton().hit() || cardTapped())) {
            lv.flash();
            restore();
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("バックアップ (新しい順)", std::to_string(lv.count) + "件");
        if (lv.count) {
            lv.draw();
        } else {
            g.panel(8, 44, 384, 60);
            g.text("まだバックアップはありません", 200, 64, 0.5f, color::ink, Center, 370);
        }
        statusLine("保存場所: SD:" + SaveStore::backupRoot(the().title), color::inkSoft);
        g.footerHint("A:これに戻す Y:消す X:今すぐバックアップ B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("選んでいるバックアップ", lv.count ? std::to_string(lv.cursor + 1) + " / " + std::to_string(lv.count) : "",
                    false);
        card();
        float cx = layout::cardX + layout::cardW / 2;
        if (lv.count) {
            auto [when, why] = backupLabel(list[lv.cursor]);
            g.text(when, cx, 44, 0.6f, color::ink, Center, layout::cardW - 16);
            g.text(why, cx, 70, 0.5f, color::inkSoft, Center, layout::cardW - 16);
            g.rect(layout::cardX + 8, 94, layout::cardW - 16, 1, color::stripe);
            auto lines = wrap("選ぶと、ゲームのセーブをこの時点に戻せます。戻す前に、今のセーブも自動でバックアップします。"
                              "要らなくなったものは「消す」(Y) で消せます。",
                              layout::cardW - 20, 0.44f);
            for (size_t i = 0; i < lines.size() && i < 5; ++i)
                g.text(lines[i], layout::cardX + 10, 100 + i * 16, 0.44f, color::ink, Left, layout::cardW - 20);
        } else {
            g.text("「今すぐバックアップ」で作れます", cx, 100, 0.48f, color::inkSoft, Center, layout::cardW - 16);
        }
        pageButtons().draw();
        restoreButton().draw(false, color::dangerBg);
        deleteButton().draw(false, color::dangerBg);
        backupButton().draw(false, color::gold);
    }
private:
    std::vector<std::string> list;
    ListView lv;
};

std::unique_ptr<Scene> makeBackups() { return std::make_unique<Backups>(); }

}  // namespace app
