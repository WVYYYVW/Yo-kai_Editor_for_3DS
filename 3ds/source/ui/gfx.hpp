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
// 暗い無彩色の地に、赤を 1 色だけ差し色に使う配色 (ミニマル・ダーク)
constexpr u32 header = rgba(0xE5, 0x48, 0x4D);      // 差し色 (選択の枠・見出しの印・大事なボタン)
constexpr u32 headerDark = rgba(0x0B, 0x0D, 0x10);
constexpr u32 gold = header;                          // 大事なボタン・目印 (差し色と同じ)
constexpr u32 cream = rgba(0x11, 0x13, 0x17);       // 地
constexpr u32 paper = rgba(0x1A, 0x1D, 0x23);       // 枠の中
constexpr u32 ink = rgba(0xE6, 0xE8, 0xEB);         // 文字
constexpr u32 inkSoft = rgba(0x8A, 0x90, 0x9A);
constexpr u32 edge = rgba(0x2B, 0x2F, 0x37);        // 枠・ボタンの細い線
constexpr u32 dark = rgba(0x11, 0x13, 0x17);        // 明るい色の上の文字
constexpr u32 footer = rgba(0x0B, 0x0D, 0x10);      // 見出しと案内の帯
constexpr u32 white = rgba(0xFF, 0xFF, 0xFF);
constexpr u32 select = rgba(0x25, 0x2A, 0x32);      // 選択中の行
constexpr u32 changed = rgba(0x6E, 0xA8, 0xFE);     // 未適用の変更 (青)
constexpr u32 changedBg = rgba(0x18, 0x26, 0x3A);
constexpr u32 marked = rgba(0x3D, 0xBE, 0x7B);      // 複数選択の印 (緑)
constexpr u32 danger = rgba(0xFF, 0x63, 0x69);
constexpr u32 dangerBg = rgba(0x3A, 0x1D, 0x21);    // 消す・戻すボタン
constexpr u32 shade = rgba(0, 0, 0, 0xB8);
constexpr u32 stripe = rgba(0x15, 0x18, 0x1D);      // 一覧の縞

// 明るい色か (その上の文字を暗くするため)。C2D_Color32 は r | g<<8 | b<<16 | a<<24
constexpr bool isLight(u32 c) {
    return (299 * (c & 0xFF) + 587 * ((c >> 8) & 0xFF) + 114 * ((c >> 16) & 0xFF)) / 1000 > 150;
}
constexpr u32 textOn(u32 fill) { return isLight(fill) ? dark : ink; }
}  // namespace color

enum Align { Left = 0, Center = 1, Right = 2 };

// 文字と行の大きさ。LL でない 3DS (画面が小さい) でも読みやすく、指で押しやすい大きさにしてある
namespace sz {
constexpr float rowH = 30;        // 一覧の 1 行の高さ
constexpr float row = 0.58f;      // 一覧の行の文字
constexpr float rowSub = 0.5f;    // 一覧の行の番号・右側の数字
constexpr float label = 0.52f;    // 項目名
constexpr float button = 0.6f;    // ボタンの文字
constexpr float body = 0.56f;     // ダイアログ・説明の本文
constexpr float bodyLine = 21;    // 本文の行の間隔
constexpr float hint = 0.5f;      // 画面下の操作の案内
}  // namespace sz

// 高さ h の枠の中で、大きさ size の文字を縦の真ん中に置くときの y (内蔵フォントの 1 行は size × 30 ピクセル)
inline float midY(float y, float h, float size) { return y + (h - size * 30.0f) / 2.0f; }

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

    // 線の枠 (中は塗らない)
    void outline(float x, float y, float w, float h, float t, u32 c);

    // 動き: 画面全体をずらす・(cx, cy) を中心に拡大縮小する。resetView で元に戻す
    void setView(float dx, float dy, float scale = 1.0f, float cx = 0, float cy = 0);
    void resetView();
    // 描いた回数 (アニメーションの時計。1 秒に 60)
    u32 frameCount() const { return frames_; }
    // 字の間を空けて描く (英字の題字など)。中心 x に揃える
    void spacedText(const std::string& str, float cx, float y, float size, u32 c, float spacing);

    // よく使う部品
    void background(bool topScreen);
    void headerBar(const std::string& title, const std::string& right = "", bool topScreen = true);
    void footerHint(const std::string& hint, bool topScreen);
    void panel(float x, float y, float w, float h, u32 fill = color::paper);

private:
    C3D_RenderTarget* top_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;
    C2D_TextBuf buf_ = nullptr;
    u32 frames_ = 0;
    bool off_ = false;          // 閉じる合図のあと (フレームを始めていない)
};

// アニメーション用: 0〜1 を なめらかに (始めは速く、終わりはゆっくり)
inline float easeOut(float t) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    float u = 1 - t;
    return 1 - u * u * u;
}
// 色の透明度を変える (a: 0〜255)
inline u32 withAlpha(u32 c, int a) { return (c & 0x00FFFFFFu) | (static_cast<u32>(a < 0 ? 0 : a > 255 ? 255 : a) << 24); }

Gfx& gfx();

// 本体のフォントに無い文字を、似た文字に置き換える (text / textWidth は自動でこれを通す)
std::string fontSafe(const std::string& s);

}  // namespace ui
