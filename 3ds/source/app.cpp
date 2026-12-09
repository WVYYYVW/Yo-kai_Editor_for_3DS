#include "app.hpp"

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <sstream>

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
    std::string dir = g == yw::Game::YW2 ? "romfs:/data/yw2/" : "romfs:/data/yw3/";
    d = GameData{};
    if (!yw::hasSjisTable()) {
        std::string t = readRomfs("romfs:/data/sjis.bin");
        yw::setSjisTable(yw::Bytes(t.begin(), t.end()));
    }
    return d.load([&](const std::string& name) { return readRomfs(dir + name + "." + lang + ".tsv"); });
}

bool App::openSlot(int slotNo, std::string& err) {
    // 開いた時点で、セーブ領域の全ファイルを SD にバックアップする
    setLoadingStep("バックアップ中");
    if (!store.backup(title, "open", lastBackup, err)) {
        err = "バックアップに失敗したため開くのを中止しました: " + err;
        return false;
    }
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
    else yw::setupYw2Specs(save.body, data, specs);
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
        if (the().quit) break;
        if (s->done) {
            // update の中で次の画面を積んだ場合は、その下にある done の画面を取り除く
            for (auto it = stack.begin(); it != stack.end(); ++it)
                if (it->get() == s) { stack.erase(it); break; }
            continue;
        }
        if (stack.back().get() != s) continue;     // 新しい画面が積まれた
        Gfx& g = gfx();
        g.beginFrame();
        g.top();
        s->drawTop();
        g.bottom();
        s->drawBottom();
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
    int i = 0;
    for (auto& e : table.entries()) {
        yw::ListRow r;
        r.saveIndex = i++;
        r.id = e.id;
        r.name = e.name;
        r.sortKey = e.sortKey;
        r.number = e.index;
        (void)numberTable;
        rows.push_back(r);
    }
    yw::ListQuery q;
    std::vector<int> view = yw::applyQuery(rows, q);
    ListView lv;
    lv.y = 32; lv.h = 186; lv.count = static_cast<int>(view.size());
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
            g.text(n, x + 6, midY(y, h, sz::rowSub), sz::rowSub, color::inkSoft);
        }
        g.text(r.name, x + 46, midY(y, h, sz::row), sz::row, r.id == id ? color::changed : color::ink, Left, w - 54);
    };
    while (frame()) {
        bool picked = lv.update();
        u32 d = input().down;
        if (d & KEY_B) return false;
        if ((d & KEY_A) || picked) {
            if (lv.count == 0) continue;
            id = rows[view[lv.cursor]].id;
            return true;
        }
        if (d & (KEY_Y | KEY_X)) {
            if (d & KEY_X) inputText("名前の一部", q.text, 20);
            else sortMenu(q, {yw::SortKey::SaveOrder, yw::SortKey::Number, yw::SortKey::Name, yw::SortKey::Id}, false, "");
            view = yw::applyQuery(rows, q);
            lv.count = static_cast<int>(view.size());
            lv.cursor = 0;
            lv.clamp();
        }
        Gfx& g = gfx();
        g.beginFrame();
        g.top();
        g.background(true);
        g.headerBar(title, std::to_string(lv.count) + "件");
        g.panel(10, 40, 380, 120);
        if (lv.count) {
            const yw::ListRow& r = rows[view[lv.cursor]];
            g.text(r.name, 200, 60, 0.9f, color::ink, Center, 360);
            char info[64];
            if (r.number >= 0) std::snprintf(info, sizeof info, "No.%03d   ID %u", r.number, static_cast<unsigned>(r.id));
            else std::snprintf(info, sizeof info, "ID %u", static_cast<unsigned>(r.id));
            g.text(info, 200, 110, 0.5f, color::inkSoft, Center);
        }
        std::string cond = std::string("並び: ") + yw::sortKeyLabel(q.key) + (q.descending ? " (逆)" : "");
        if (!q.text.empty()) cond += "   検索: " + q.text;
        g.text(cond, 14, 170, 0.48f, color::ink, Left, 372);
        g.footerHint("A:決定 B:やめる X:名前で探す Y:並べ替え L/R:ページ", true);
        g.bottom();
        g.background(false);
        g.headerBar("選ぶ", "", false);
        lv.draw();
        g.footerHint("2回タップで決定", false);
        g.endFrame();
    }
    return false;
}

// ---- タイトル選択 ----------------------------------------------------------------------

class TitleSelect : public Scene {
public:
    TitleSelect() { rescan(); }
    void rescan() {
        std::string log;
        the().titles = the().store.scan(log);
        lv.count = static_cast<int>(the().titles.size());
        lv.y = 34; lv.h = 3 * 58; lv.rowH = 58;
        lv.drawRow = [](int i, float x, float y, float w, float h, bool sel) {
            const GameTitle& t = the().titles[i];
            Gfx& g = gfx();
            g.roundRect(x + 4, y + 2, w - 8, h - 4, 8, sel ? color::select : color::paper, color::ink, 2);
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
        if (((d & KEY_A) || picked) && lv.count) {
            the().title = the().titles[lv.cursor];
            push(makeSlotSelect());
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("妖怪ウォッチ セーブエディタ", "v1.0");
        g.text("妖怪ウォッチ", 200, 68, 1.1f, color::ink, Center);
        g.text("セーブエディタ", 200, 112, 1.1f, color::header, Center);
        g.text("by WVYYYVW", 200, 154, 0.5f, color::inkSoft, Center);
        g.text("編集するゲームを選んでください", 200, 196, 0.55f, color::ink, Center);
        g.footerHint("A:決定 Y:探し直す START:終了", true);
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
        g.footerHint("2回タップでも決定できます", false);
    }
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
            message("セーブを開きました", "開く前のセーブを SD カードにバックアップしました。\n\nバックアップ先:\n" + backupWhere(the().lastBackup));
            push(makeMainMenu());
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar(the().title.name);
        g.panel(20, 178, 360, 36);
        g.text("開くと自動で SD カードにバックアップします", 200, 188, 0.48f, color::ink, Center, 340);
        g.footerHint("A:開く B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("セーブデータを選ぶ", "", false);
        auto& slots = the().title.slots;
        for (size_t i = 0; i < slots.size(); ++i) {
            char label[32];
            std::snprintf(label, sizeof label, "セーブデータ %d  (game%d.yw)", slots[i], slots[i]);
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
        if (!confirm("保存", "変更をゲームのセーブに書き込みます。\n書き込む前に SD カードへ自動でバックアップします。")) return;
        std::string err;
        if (runWithLoading("保存しています", [&] { return the().writeBack(err); }, true))
            message("保存しました", "ゲームのセーブに書き込みました。\n\n書き込む前のバックアップ:\n" + backupWhere(the().lastBackup));
        else message("保存できませんでした", err, nullptr);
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
            if (the().dirty && !confirm("戻る", "保存していない変更があります。\n捨てて戻りますか?", nullptr, true)) return;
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
        g.panel(8, 44, 384, 120);
        int owned = 0;
        for (uint32_t i = 0; i < a.specs.youkai.count; ++i)
            if (!yw::entryIsEmpty(a.specs.youkai, yw::readEntry(a.save.body, a.specs.youkai, i))) ++owned;
        g.text("ともだち妖怪", 20, 54, 0.5f, color::inkSoft);
        g.text(std::to_string(owned) + " 体", 380, 54, 0.6f, color::ink, Right);
        g.text("状態", 20, 84, 0.5f, color::inkSoft);
        g.text(a.dirty ? "保存していない変更あり" : "変更なし", 380, 84, 0.5f, a.dirty ? color::danger : color::ink, Right);
        g.text("最新のバックアップ (SD カード)", 20, 104, 0.5f, color::inkSoft, Left, 360);
        size_t cut = a.lastBackup.rfind('/');
        if (cut != std::string::npos) {
            g.text("SD:" + a.lastBackup.substr(0, cut + 1), 20, 124, 0.42f, color::ink, Left, 364);
            g.text(a.lastBackup.substr(cut + 1), 20, 142, 0.42f, color::ink, Left, 364);
        }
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

class Backups : public Scene {
public:
    Backups() { reload(); }
    void reload() {
        list = the().store.listBackups(the().title);
        lv.count = static_cast<int>(list.size());
        lv.clamp();
        lv.drawRow = [this](int i, float x, float y, float w, float h, bool sel) {
            Gfx& g = gfx();
            g.rect(x, y, w, h - 1, sel ? color::select : (i % 2 ? color::paper : color::cream));
            g.text(list[i].substr(list[i].rfind('/') + 1), x + 8, midY(y, h, sz::label), sz::label, color::ink, Left, w - 16);
        };
    }
    void update() override {
        bool picked = lv.update();
        u32 d = input().down;
        if (d & KEY_B) { done = true; return; }
        if (d & KEY_X) {
            std::string dir, err;
            if (runWithLoading("バックアップしています", [&] { return the().store.backup(the().title, "manual", dir, err); }))
                message("バックアップ", "バックアップしました。\n\nバックアップ先:\n" + backupWhere(dir));
            else message("バックアップできませんでした", err);
            reload();
        }
        if (((d & KEY_A) || picked) && lv.count) {
            std::string dir = list[lv.cursor];
            if (!confirm("復元", "このバックアップをゲームのセーブに書き戻しますか?\n今のセーブも自動でバックアップします。\n" + dir,
                         nullptr, true))
                return;
            std::string err;
            if (runWithLoading("復元しています", [&] { return the().store.restore(the().title, dir, err); }, true)) {
                std::string before = the().store.lastBackupDir;   // 復元する直前の状態のバックアップ
                std::string where = "\n\n復元する前のセーブのバックアップ:\n" + backupWhere(before);
                // 戻したセーブを開き直す (開き直す時にもう一度バックアップを取る)
                std::string err2;
                if (runWithLoading("セーブを開き直しています", [&] { return the().openSlot(the().slot, err2); }))
                    message("復元しました", "バックアップから戻し、セーブを開き直しました。" + where);
                else message("復元しました", "書き戻しましたが、開き直せませんでした: " + err2 + where);
            } else {
                message("復元できませんでした", err);
            }
            reload();
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("バックアップ", std::to_string(lv.count) + "件");
        g.panel(8, 40, 384, 150);
        auto lines = wrap("保存場所: SD カードの " + SaveStore::backupRoot(the().title) +
                              "\n\nセーブを開いたとき (open)、書き込む直前 (before-write)、復元の直前 (before-restore) に、"
                              "セーブ領域のすべてのファイルを自動でコピーしています。",
                          368, 0.46f);
        for (int i = 0; i < static_cast<int>(lines.size()) && i < 8; ++i) g.text(lines[i], 16, 48 + i * 17, 0.46f, color::ink);
        g.footerHint("A:このバックアップから復元 X:今すぐバックアップ B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("新しい順", "", false);
        lv.draw();
    }
private:
    std::vector<std::string> list;
    ListView lv;
};

std::unique_ptr<Scene> makeBackups() { return std::make_unique<Backups>(); }

}  // namespace app
