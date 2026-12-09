// 起動したときのクレジット (アプリの名前・作者・使った道具)。少し出して消える。ボタンかタッチで飛ばせる
#include <algorithm>

#include "app.hpp"
#include "ui/gfx.hpp"
#include "ui/widgets.hpp"

namespace app {

using namespace ui;

namespace {
constexpr int kFadeIn = 30, kHold = 100, kFadeOut = 24;   // フレーム (1 秒 = 60)
constexpr int kTotal = kFadeIn + kHold + kFadeOut;

// 0 (見えない) 〜 1 (見える)
float visibility(int t) {
    if (t < kFadeIn) return easeOut(t / static_cast<float>(kFadeIn));
    if (t < kFadeIn + kHold) return 1;
    return 1 - std::min(1.0f, (t - kFadeIn - kHold) / static_cast<float>(kFadeOut));
}

void drawSplash(int t) {
    Gfx& g = gfx();
    float v = visibility(t);
    int cover = static_cast<int>(255 * (1 - v));
    float grow = 0.94f + 0.06f * easeOut(std::min(1.0f, t / 50.0f));   // 少しずつ大きくなる

    g.beginFrame();
    g.top();
    g.background(true);
    g.setView(0, 0, grow, TOP_W / 2.0f, SCREEN_H / 2.0f);
    g.spacedText("YO-KAI WATCH  SAVE EDITOR", TOP_W / 2.0f, 70, 0.42f, color::inkSoft, 1.5f);
    g.text("妖怪ウォッチ セーブエディタ", TOP_W / 2.0f, 92, 0.9f, color::ink, Center, 380);
    // 赤い線が、真ん中から左右へ伸びる
    float lw = 160 * easeOut(std::min(1.0f, t / 40.0f));
    g.rect(TOP_W / 2.0f - lw, 128, lw * 2, 2, color::header);
    g.text(std::string("Version ") + APP_VERSION_STR + "    by " + APP_AUTHOR_STR, TOP_W / 2.0f, 140, 0.48f,
           color::inkSoft, Center);
    g.resetView();
    if (cover > 0) g.rect(0, 0, TOP_W, SCREEN_H, withAlpha(color::cream, cover));

    g.bottom();
    g.background(false);
    g.text("Made with", BOTTOM_W / 2.0f, 40, 0.44f, color::inkSoft, Center);
    g.text("devkitPro ・ libctru ・ citro2d ・ citro3d", BOTTOM_W / 2.0f, 60, 0.5f, color::ink, Center, 300);
    g.rect(BOTTOM_W / 2.0f - 40, 96, 80, 1, color::edge);
    g.text("非公式のファンメイドのツールです。", BOTTOM_W / 2.0f, 112, 0.46f, color::inkSoft, Center, 300);
    g.text("株式会社レベルファイブとは関係ありません。", BOTTOM_W / 2.0f, 132, 0.46f, color::inkSoft, Center, 300);
    g.text("「妖怪ウォッチ」はレベルファイブの商標です。", BOTTOM_W / 2.0f, 152, 0.46f, color::inkSoft, Center, 300);
    g.text("A / タッチ: とばす", BOTTOM_W / 2.0f, 208, 0.4f, color::edge, Center);
    if (cover > 0) g.rect(0, 0, BOTTOM_W, SCREEN_H, withAlpha(color::cream, cover));
    g.endFrame();
}
}  // namespace

void showSplash() {
    int t = 0;
    while (t < kTotal && frame()) {
        const Input& in = input();
        // 何か押されたら、すぐ消え始める
        if ((in.down & (KEY_A | KEY_B | KEY_START | KEY_X | KEY_Y)) || in.touchDown)
            t = std::max(t, kFadeIn + kHold + static_cast<int>(kFadeOut * (1 - visibility(t))));
        drawSplash(t);
        ++t;
    }
}

}  // namespace app
