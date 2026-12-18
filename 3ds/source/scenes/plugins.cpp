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
#include "ui/widgets.hpp"

using namespace ui;

namespace app {

namespace {

const char* const kLibrary = "sdmc:/3ds/YokaiEditor/plugins";

bool endsWith(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool endsWithNoCase(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        char a = s[s.size() - n + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

// 3gx のファイルか。止めてあるもの (.3gx.off) と、Luma が読まない大文字の .3GX も数える
bool isPluginName(const std::string& n) { return endsWithNoCase(n, ".3gx") || endsWithNoCase(n, ".3gx.off"); }

// 拡張子を除いた名前 (表示と名前の付け替えに使う)
std::string baseName(const std::string& n) {
    if (endsWithNoCase(n, ".3gx.off")) return n.substr(0, n.size() - 8);
    if (endsWithNoCase(n, ".3gx")) return n.substr(0, n.size() - 4);
    return n;
}

// Luma が読み込むのは、小文字の「.3gx」で終わる名前だけ
bool isActive(const std::string& n) { return endsWith(n, ".3gx"); }

bool exists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

std::vector<std::string> listPlugins(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.' || e->d_type == DT_DIR || !isPluginName(n)) continue;
            out.push_back(n);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        return baseName(a) < baseName(b);
    });
    return out;
}

void mkdirs(const std::string& path) {
    // "sdmc:/" の後ろを 1 段ずつ作る
    for (size_t i = std::strlen("sdmc:/"); i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0777);
}

bool copyFile(const std::string& from, const std::string& to, std::string& err) {
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) { err = "読めません: " + from; return false; }
    FILE* out = std::fopen(to.c_str(), "wb");
    if (!out) { std::fclose(in); err = "書き込めません: " + to; return false; }
    std::vector<char> buf(64 * 1024);
    bool ok = true;
    size_t n;
    while ((n = std::fread(buf.data(), 1, buf.size(), in)) > 0)
        if (std::fwrite(buf.data(), 1, n, out) != n) { ok = false; break; }
    if (std::ferror(in)) ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    if (!ok) { std::remove(to.c_str()); err = "写している途中で失敗しました (SD の空きを確かめてください)"; }
    return ok;
}

// 同じ名前があれば「名前 (2)」のようにずらす
std::string freeName(const std::string& dir, const std::string& base, const char* ext) {
    std::string n = base + ext;
    for (int k = 2; exists(dir + "/" + n) && k < 100; ++k) n = base + " (" + std::to_string(k) + ")" + ext;
    return n;
}

class Plugins : public Scene {
public:
    Plugins(uint64_t titleId, std::string titleName) : titleName_(std::move(titleName)) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "sdmc:/luma/plugins/%016llX", static_cast<unsigned long long>(titleId));
        dir_ = buf;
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
        files_ = listPlugins(dir_);
        lv_.count = static_cast<int>(files_.size()) + 1;
        lv_.clamp();
    }
    int activeCount() const {
        return static_cast<int>(std::count_if(files_.begin(), files_.end(), [](const std::string& n) { return isActive(n); }));
    }

    // index 番目 (-1 = なし) だけを .3gx にし、ほかは .3gx.off にする
    bool select(int index, std::string& err) {
        for (int k = 0; k < static_cast<int>(files_.size()); ++k) {
            const std::string& n = files_[k];
            if (k == index) continue;
            if (!isActive(n)) continue;
            std::string to = freeName(dir_, baseName(n), ".3gx.off");
            if (std::rename((dir_ + "/" + n).c_str(), (dir_ + "/" + to).c_str()) != 0) {
                err = "名前を変えられません: " + n;
                return false;
            }
        }
        if (index >= 0) {
            const std::string& n = files_[index];
            if (!isActive(n)) {
                std::string to = freeName(dir_, baseName(n), ".3gx");
                if (std::rename((dir_ + "/" + n).c_str(), (dir_ + "/" + to).c_str()) != 0) {
                    err = "名前を変えられません: " + n;
                    return false;
                }
            }
        }
        return true;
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
        std::vector<std::string> lib = listPlugins(kLibrary);
        if (lib.empty()) {
            mkdirs(kLibrary);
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
        mkdirs(dir_);
        std::string to = freeName(dir_, baseName(lib[c]), ".3gx.off");
        std::string err;
        if (!runWithLoading("3gx を写しています",
                            [&] { return copyFile(std::string(kLibrary) + "/" + lib[c], dir_ + "/" + to, err); }, true)) {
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

void openPluginSwitcher() {
    // 見つかっているゲームから選ぶ (追加データの行は本体と同じタイトル ID なのでまとめる)
    std::vector<std::pair<uint64_t, std::string>> titles;
    for (auto& t : the().titles) {
        if (t.extdata) continue;
        if (std::none_of(titles.begin(), titles.end(), [&](auto& p) { return p.first == t.titleId; }))
            titles.emplace_back(t.titleId, t.name);
    }
    if (titles.empty()) {
        message("ゲームが見つかりません", "3gx を切り替えるゲームが見つかりません。\nゲームを一度起動してセーブしてから、Y で探し直してください。");
        return;
    }
    int c = 0;
    if (titles.size() > 1) {
        std::vector<std::string> names;
        for (auto& p : titles) names.push_back(p.second);
        c = choose("3gx を切り替えるゲーム", names);
        if (c < 0) return;
    }
    push(std::make_unique<Plugins>(titles[c].first, titles[c].second));
}

}  // namespace app
