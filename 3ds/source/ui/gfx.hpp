// 描画の薄い包み (citro2d)。文字は本体の内蔵フォント (日本語を含む) を使う。
//
// 見た目の方針: 妖怪ウォッチの画面の雰囲気 (赤い見出し帯、クリーム色の地、太い縁取り、
// 丸みのある枠、金色の強調) に寄せつつ、ゲームの絵や素材は使わず図形だけで描く。
// 配置は PKSM を参考に、上画面 = 詳しい情報、下画面 = 一覧とタッチ操作。
#pragma once
#include <3ds.h>
#include <citro2d.h>

#include <string>

namespace ui {

constexpr int TOP_W = 400, BOTTOM_W = 320, SCREEN_H = 240;

namespace color {
constexpr u32 rgba(u8 r, u8 g, u8 b, u8 a = 255) { return C2D_Color32(r, g, b, a); }
// 妖怪ウォッチ風の配色
constexpr u32 header = rgba(0xD9, 0x3A, 0x26);      // 見出し帯の赤
constexpr u32 headerDark = rgba(0x8E, 0x1E, 0x12);
constexpr u32 gold = rgba(0xF2, 0xB1, 0x1B);        // 強調の金
constexpr u32 cream = rgba(0xFF, 0xF4, 0xDC);       // 地
constexpr u32 paper = rgba(0xFF, 0xFB, 0xF0);       // 枠の中
constexpr u32 ink = rgba(0x3B, 0x24, 0x18);         // 文字・縁取り
constexpr u32 inkSoft = rgba(0x7A, 0x5E, 0x4C);
constexpr u32 white = rgba(0xFF, 0xFF, 0xFF);
constexpr u32 select = rgba(0xFF, 0xD9, 0x6A);      // 選択中の行
constexpr u32 changed = rgba(0x2E, 0x86, 0xDE);     // 未適用の変更 (青)
constexpr u32 changedBg = rgba(0xD6, 0xEA, 0xFF);
constexpr u32 marked = rgba(0x3C, 0xB0, 0x5A);      // 複数選択の印 (緑)
constexpr u32 danger = rgba(0xC8, 0x2A, 0x2A);
constexpr u32 shade = rgba(0, 0, 0, 0x90);
constexpr u32 stripe = rgba(0xF7, 0xE6, 0xC4);      // 一覧の縞
}  // namespace color

enum Align { Left = 0, Center = 1, Right = 2 };

class Gfx {
public:
    bool init();
    void exit();
    void beginFrame();
    void top();
    void bottom();
    void endFrame();

    void rect(float x, float y, float w, float h, u32 c);
    void roundRect(float x, float y, float w, float h, float r, u32 fill, u32 border = 0, float bw = 2);
    void circle(float x, float y, float r, u32 c);
    void line(float x0, float y0, float x1, float y1, float w, u32 c);
    // 文字。maxW > 0 なら幅に収まるよう縮める。戻り値は描いた幅
    float text(const std::string& s, float x, float y, float size, u32 c, Align a = Left, float maxW = 0);
    float textWidth(const std::string& s, float size);

    // よく使う部品
    void background(bool topScreen);
    void headerBar(const std::string& title, const std::string& right = "", bool topScreen = true);
    void footerHint(const std::string& hint, bool topScreen);
    void panel(float x, float y, float w, float h, u32 fill = color::paper);
    void emblem(float cx, float cy, float r);   // 時計の文字盤を思わせる丸い印 (オリジナルの図形)

private:
    C3D_RenderTarget* top_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;
    C2D_TextBuf buf_ = nullptr;
};

Gfx& gfx();

}  // namespace ui
