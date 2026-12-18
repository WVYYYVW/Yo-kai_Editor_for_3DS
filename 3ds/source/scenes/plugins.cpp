// 3gx プラグインの切り替え (Luma3DS のプラグインローダー用)。
//
// Luma は /luma/plugins/<タイトル ID 16 桁>/ の中で、名前が小文字の「.3gx」で終わるファイルを
// 最初に見つけた 1 つだけ読み込む (Luma3DS の sysmodules/rosalina/source/plugin/file_loader.c)。
// そこで、使わないものは「.3gx.off」に名前を変えて止め、選んだ 1 つだけを「.3gx」にする。
// SD の 3ds/YokaiEditor/plugins/ に置いた 3gx は、そこから各ゲームのフォルダへ写せる (パソコンを使わずに入れ替えるため)。
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

#include "app.hpp"
#include "platform/pluginfs.hpp"
#include "ui/widgets.hpp"

using namespace ui;

namespace app {

namespace {

using plg::baseName;
using plg::isActive;

const std::string kRoot = "sdmc:";

class Plugins : public Scene {
public:
    Plugins(uint64_t titleId, std::string titleName) : titleName_(std::move(titleName)) {
        dir_ = plg::titleDir(kRoot, titleId);
        placeOnTop(lv_);
        lv_.drawRow = [this](int i, float x, float y, float w, float h, bool sel) {
            Gfx& g = gfx();
            g.rect(x, y, w, h - 1, sel ? color::select : (i % 2 ? color::paper : color::cream));
            if (i == 0) {
                g.text("使わない (プラグインを止める)", x + 30, midY(y, h, sz::row), sz::row, color::ink, Left, w - 40);
                if (activeCount() == 0) g.circle(x + 15, y + h / 2, 6, color::marked);
                return;
            }
            const std::string& n = files_[i - 1];
            bool on = isActive(n);
            if (on) g.circle(x + 15, y + h / 2, 6, color::marked);
            g.text(baseName(n), x + 30, midY(y, h, sz::row), sz::row, on ? color::ink : color::inkSoft, Left, w - 110);
            g.text(on ? "使う" : "止めている", x + w - 12, midY(y, h, sz::rowSub), sz::rowSub, on ? color::marked : color::inkSoft,
                   Right, 80);
        };
        reload();
    }

    void reload() {
        files_ = plg::list(dir_);
        lv_.count = static_cast<int>(files_.size()) + 1;
        lv_.clamp();
    }
    int activeCount() const {
        return static_cast<int>(std::count_if(files_.begin(), files_.end(), [](const std::string& n) { return isActive(n); }));
    }

    // index 番目 (-1 = なし) だけを .3gx にし、ほかは .3gx.off にする
    bool select(int index, std::string& err) {
        return plg::select(dir_, index >= 0 ? files_[index] : std::string(), err);
    }

    void choose(int row) {
        int index = row - 1;
        std::string err;
        if (!select(index, err)) {
            message("切り替えられませんでした", err, [this] { drawTop(); });
        } else {
            toast(index < 0 ? "プラグインを止めました" : baseName(files_[index]) + " を使います");
        }
        reload();
    }

    // SD の 3ds/YokaiEditor/plugins/ から、このゲームのフォルダへ写す (止めた状態で写す)
    void importFromLibrary() {
        const std::string library = plg::libraryDir(kRoot);
        std::vector<std::string> lib = plg::list(library);
        if (lib.empty()) {
            plg::mkdirs(library);
            message("写せる 3gx がありません",
                    "SD カードの 3ds/YokaiEditor/plugins/ に 3gx を入れておくと、ここから各ゲームへ写せます。\n"
                    "(このフォルダを作りました)",
                    [this] { drawTop(); });
            return;
        }
        std::vector<std::string> names;
        for (auto& n : lib) names.push_back(baseName(n));
        int c = ui::choose("3ds/YokaiEditor/plugins から写す", names, 0, [this] { drawTop(); });
        if (c < 0) return;
        plg::mkdirs(dir_);
        std::string to = plg::freeName(dir_, baseName(lib[c]), ".3gx.off");
        std::string err;
        if (!runWithLoading("3gx を写しています",
                            [&] { return plg::copyFile(library + "/" + lib[c], dir_ + "/" + to, err); }, true)) {
            message("写せませんでした", err, [this] { drawTop(); });
            return;
        }
        reload();
        // 写したものを選んでおく (A で、そのまま使うものにできる)
        for (int k = 0; k < static_cast<int>(files_.size()); ++k)
            if (files_[k] == to) lv_.cursor = k + 1;
        lv_.clamp();
        toast("写しました (A で使うものにできます)");
    }

    void remove() {
        if (lv_.cursor == 0) return;
        const std::string n = files_[lv_.cursor - 1];
        if (!confirm("3gx を消す", baseName(n) + " を SD カードから消します。\n元に戻せません。\n\n消しますか?", [this] { drawTop(); },
                     true))
            return;
        if (std::remove((dir_ + "/" + n).c_str()) != 0) message("消せませんでした", n, [this] { drawTop(); });
        else toast("消しました");
        reload();
    }

    Button useButton() const { return {3, layout::buttonsY, 102, layout::buttonsH, "これを使う"}; }
    Button importButton() const { return {109, layout::buttonsY, 102, layout::buttonsH, "写して加える"}; }
    Button removeButton() const { return {215, layout::buttonsY, 102, layout::buttonsH, "消す", lv_.cursor > 0}; }
    PageButtons pageButtons() const { return {layout::pageX, layout::cardY, layout::pageW, layout::pageH}; }

    void update() override {
        lv_.update();
        if (pageButtons().update(lv_)) return;
        u32 d = input().down;
        if (d & KEY_B) { done = true; return; }
        if ((d & KEY_X) || importButton().hit()) { importFromLibrary(); return; }
        if (((d & KEY_Y) || removeButton().hit()) && lv_.cursor > 0) { remove(); return; }
        if ((d & KEY_A) || useButton().hit() || cardTapped()) {
            lv_.flash();
            choose(lv_.cursor);
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("3gx の切り替え: " + titleName_, std::to_string(files_.size()) + "個");
        lv_.draw();
        if (activeCount() > 1) statusLine("使うものが " + std::to_string(activeCount()) + " 個あります。A で 1 つに決めてください", color::danger);
        else statusLine("場所: SD:" + dir_.substr(std::strlen("sdmc:")), color::inkSoft);
        g.footerHint("A:これを使う X:写して加える Y:消す B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("選んでいるもの", std::to_string(lv_.cursor + 1) + " / " + std::to_string(lv_.count), false);
        card();
        float cx = layout::cardX + layout::cardW / 2;
        std::string name = lv_.cursor == 0 ? "使わない" : baseName(files_[lv_.cursor - 1]);
        g.text(name, cx, 44, 0.6f, color::ink, Center, layout::cardW - 16);
        g.rect(layout::cardX + 8, 72, layout::cardW - 16, 1, color::stripe);
        auto lines = wrap("選んだ 1 つだけを使い、ほかは名前の後ろに .off を付けて止めます。次にゲームを起動したときから変わります"
                          " (Rosalina メニューでプラグインローダーを有効にしておいてください)。",
                          layout::cardW - 20, 0.42f);
        for (size_t i = 0; i < lines.size() && i < 5; ++i)
            g.text(lines[i], layout::cardX + 10, 80 + i * 17, 0.42f, color::ink, Left, layout::cardW - 20);
        pageButtons().draw();
        useButton().draw(false, color::gold);
        importButton().draw();
        removeButton().draw(false, color::dangerBg);
    }

private:
    std::string titleName_, dir_;
    std::vector<std::string> files_;
    ListView lv_;
};

}  // namespace

std::unique_ptr<Scene> makeTransfer();   // scenes/transfer.cpp (パソコンと Wi-Fi でやり取り)

void openPluginSwitcher() {
    // 見つかっているゲーム (追加データの行は本体と同じタイトル ID なのでまとめる)
    std::vector<std::pair<uint64_t, std::string>> titles;
    for (auto& t : the().titles) {
        if (t.extdata) continue;
        if (std::none_of(titles.begin(), titles.end(), [&](auto& p) { return p.first == t.titleId; }))
            titles.emplace_back(t.titleId, t.name);
    }
    // 先頭は「パソコンと Wi-Fi でやり取りする」。そのあとにゲームを並べる
    std::vector<std::string> names{"パソコンと Wi-Fi でやり取りする"};
    for (auto& p : titles) names.push_back("切り替える: " + p.second);
    int c = choose(titles.empty() ? "3gx (ゲームが見つかりません)" : "3gx", names);
    if (c < 0) return;
    if (c == 0) { push(makeTransfer()); return; }
    push(std::make_unique<Plugins>(titles[c - 1].first, titles[c - 1].second));
}

}  // namespace app
