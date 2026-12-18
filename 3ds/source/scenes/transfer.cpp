// パソコンと Wi-Fi で 3gx をやり取りする画面。開いている間だけ HTTP サーバーを動かす (platform/xferserver.hpp)。
// SD カードを抜いてパソコンに挿さなくても、ブラウザから 3gx を送ったり、使うものを切り替えたりできる。
#include <3ds.h>
#include <malloc.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

#include "app.hpp"
#include "platform/xferserver.hpp"
#include "ui/widgets.hpp"

using namespace ui;

namespace app {

namespace {

constexpr int kPort = 8080;
constexpr u32 kSocSize = 0x100000;

bool wifiOn() {
    u32 status = 0;
    if (R_SUCCEEDED(acInit())) {
        ACU_GetWifiStatus(&status);
        acExit();
    }
    return status != 0;
}

std::string sizeText(uint64_t n) {
    char b[32];
    if (n < 1024) std::snprintf(b, sizeof b, "%u B", static_cast<unsigned>(n));
    else if (n < 1024 * 1024) std::snprintf(b, sizeof b, "%.1f KB", n / 1024.0);
    else std::snprintf(b, sizeof b, "%.2f MB", n / (1024.0 * 1024.0));
    return b;
}

class Transfer : public Scene {
public:
    Transfer() {
        if (!wifiOn()) {
            err_ = "Wi-Fi につながっていません。\n3DS の Wi-Fi をオンにして、パソコンと同じ Wi-Fi につないでください。";
            return;
        }
        buf_ = static_cast<u32*>(memalign(0x1000, kSocSize));
        if (!buf_ || R_FAILED(socInit(buf_, kSocSize))) {
            free(buf_);
            buf_ = nullptr;
            err_ = "通信の準備ができませんでした。";
            return;
        }
        soc_ = true;
        // やり取りしてよいゲーム (見つかっているもの。追加データの行は本体と同じタイトル ID なのでまとめる)
        for (auto& t : the().titles) {
            if (t.extdata) continue;
            if (std::none_of(server_.titles.begin(), server_.titles.end(), [&](auto& x) { return x.id == t.titleId; }))
                server_.titles.push_back({t.titleId, t.name});
        }
        std::string e;
        if (!server_.start(kPort, e)) {
            err_ = e;
            return;
        }
        // 3DS の IP (ネットワークの並び)
        u32 ip = static_cast<u32>(gethostid());
        char url[64];
        std::snprintf(url, sizeof url, "http://%lu.%lu.%lu.%lu:%d/", static_cast<unsigned long>(ip & 0xFF),
                      static_cast<unsigned long>((ip >> 8) & 0xFF), static_cast<unsigned long>((ip >> 16) & 0xFF),
                      static_cast<unsigned long>(ip >> 24), kPort);
        url_ = url;
        // 画面を開いている間は、本体のスリープでつながりが切れないようにする
        aptSetSleepAllowed(false);
    }
    ~Transfer() override {
        server_.stop();
        if (soc_) socExit();
        free(buf_);
        aptSetSleepAllowed(true);
    }

    void update() override {
        if (!err_.empty()) {
            message("やり取りを始められません", err_);
            done = true;
            return;
        }
        if (closing()) { done = true; return; }
        server_.poll();
        if (server_.changes != changes_) {
            changes_ = server_.changes;
            toast("SD の 3gx が変わりました");
        }
        if ((input().down & KEY_B) || endButton().hit()) {
            if (server_.status.busy &&
                !confirm("やり取りを終わる", "まだ送り受けの途中です。終わると、途中のファイルは捨てます。\n\n終わりますか?",
                         [this] { drawTop(); }))
                return;
            done = true;
        }
    }

    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("パソコンと Wi-Fi でやり取り (3gx)");
        if (url_.empty()) {
            g.footerHint("B:戻る", true);
            return;
        }
        g.text("パソコンのブラウザで、次のアドレスを開いてください", 200, 40, 0.48f, color::ink, Center, 380);
        g.panel(16, 62, 368, 50, color::paper);
        g.text(url_, 200, 72, 0.9f, color::header, Center, 356);
        g.text("・パソコンと 3DS を同じ Wi-Fi につないでおく", 20, 122, 0.44f, color::ink, Left, 370);
        g.text("・この画面を開いている間だけ受け付けます", 20, 140, 0.44f, color::ink, Left, 370);
        // 送り受けの様子
        const xfer::Status& s = server_.status;
        if (s.busy) {
            std::string what = (s.upload ? "受け取り中: " : "送り出し中: ") + s.name;
            g.text(what, 20, 162, 0.44f, color::ink, Left, 250);
            g.text(sizeText(s.done) + " / " + sizeText(s.total), 380, 162, 0.44f, color::inkSoft, Right, 120);
            float k = s.total ? static_cast<float>(s.done) / static_cast<float>(s.total) : 0;
            g.rect(20, 182, 360, 8, color::stripe);
            g.rect(20, 182, 360 * k, 8, color::header);
        } else {
            // 最近の出来事 (新しいものを上に 2 つ)
            const auto& ev = server_.events;
            for (int i = 0; i < 2 && i < static_cast<int>(ev.size()); ++i)
                g.text(ev[ev.size() - 1 - i], 20, 162 + i * 18, 0.44f, i ? color::inkSoft : color::ink, Left, 360);
        }
        g.footerHint("B:終わる", true);
    }

    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("できること", "", false);
        card();
        float x = layout::cardX + 10, w = layout::cardW - 20;
        static const char* const kLines[] = {
            "・3gx を 3DS へ送る (送り先のゲームで、",
            "  そのまま使うものにできます)",
            "・3DS の 3gx をパソコンへダウンロード",
            "・ゲームで使う 3gx を選ぶ / 止める / 消す",
            "",
            "同じ Wi-Fi の機器なら、だれでも開けます。",
            "終わったら B で閉じてください。",
        };
        for (int i = 0; i < 7; ++i) g.text(kLines[i], x, 40 + i * 19, 0.44f, i >= 5 ? color::inkSoft : color::ink, Left, w);
        endButton().draw(false, color::gold);
    }

private:
    Button endButton() const { return {3, layout::buttonsY, 314, layout::buttonsH, "終わる (B)"}; }

    xfer::Server server_;
    u32* buf_ = nullptr;
    bool soc_ = false;
    std::string err_, url_;
    int changes_ = 0;
};

}  // namespace

std::unique_ptr<Scene> makeTransfer() { return std::make_unique<Transfer>(); }

}  // namespace app
