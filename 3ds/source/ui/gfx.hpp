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
// 暗い地に、妖怪ウォッチ風の赤と金を差す配色 (ダークモード)
constexpr u32 header = rgba(0xD9, 0x3A, 0x26);      // 見出し帯の赤
constexpr u32 headerDark = rgba(0x7A, 0x1A, 0x10);
constexpr u32 gold = rgba(0xF2, 0xB1, 0x1B);        // 強調の金
constexpr u32 cream = rgba(0x15, 0x17, 0x1E);       // 地
constexpr u32 paper = rgba(0x24, 0x28, 0x33);       // 枠の中
constexpr u32 ink = rgba(0xEC, 0xE8, 0xE1);         // 文字
constexpr u32 inkSoft = rgba(0x9A, 0xA0, 0xAE);
constexpr u32 edge = rgba(0x52, 0x59, 0x6C);        // 枠・ボタンの縁取り
constexpr u32 dark = rgba(0x1A, 0x14, 0x10);        // 明るい色 (金など) の上の文字
constexpr u32 footer = rgba(0x0B, 0x0C, 0x10);      // 画面下の案内の帯
constexpr u32 white = rgba(0xFF, 0xFF, 0xFF);
constexpr u32 select = rgba(0x5A, 0x47, 0x1A);      // 選択中の行
constexpr u32 changed = rgba(0x5A, 0xAE, 0xF5);     // 未適用の変更 (青)
constexpr u32 changedBg = rgba(0x1C, 0x33, 0x4E);
constexpr u32 marked = rgba(0x4C, 0xC4, 0x6C);      // 複数選択の印 (緑)
constexpr u32 danger = rgba(0xFF, 0x6B, 0x5E);
constexpr u32 dangerBg = rgba(0x4E, 0x22, 0x26);    // 消す・戻すボタン
constexpr u32 shade = rgba(0, 0, 0, 0xB0);
constexpr u32 stripe = rgba(0x1B, 0x1E, 0x27);      // 一覧の縞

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
    // タイトル画面の題字の絵 (romfs:/gfx/title.t3x、384×94)。中心 x・上端 y に描く。絵が無ければ false
    bool titleLogo(float cx, float y);

    // よく使う部品
    void background(bool topScreen);
    void headerBar(const std::string& title, const std::string& right = "", bool topScreen = true);
    void footerHint(const std::string& hint, bool topScreen);
    void panel(float x, float y, float w, float h, u32 fill = color::paper);

private:
    C3D_RenderTarget* top_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;
    C2D_TextBuf buf_ = nullptr;
    C2D_SpriteSheet logo_ = nullptr;
    u32 frames_ = 0;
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
