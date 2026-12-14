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
// 色はテーマ (明るい / 暗い) で入れ替わる。3DS の画面は暗めなので、既定は明るいテーマ (白地に黒い文字)。
// 差し色は赤を 1 色だけ使う。値は gfx.cpp の setTheme で決める
extern u32 header;      // 差し色 (選択の枠・見出しの印・大事なボタン)
extern u32 gold;        // 大事なボタン・目印 (差し色と同じ)
extern u32 cream;       // 地
extern u32 paper;       // 枠の中
extern u32 ink;         // 文字
extern u32 inkSoft;     // 薄い文字
extern u32 edge;        // 枠・ボタンの細い線
extern u32 footer;      // 見出しと案内の帯
extern u32 select;      // 選択中の行
extern u32 changed;     // 未適用の変更 (青)
extern u32 changedBg;
extern u32 marked;      // 複数選択の印 (緑)
extern u32 danger;
extern u32 dangerBg;    // 消す・戻すボタン
extern u32 shade;       // ダイアログの後ろを暗くする
extern u32 stripe;      // 一覧の縞・押せないボタン
extern u32 fx;          // タッチの波紋・決定の光 (地と逆の明るさ。透明度を付けて使う)
constexpr u32 white = rgba(0xFF, 0xFF, 0xFF);

void setTheme(bool light);
bool lightTheme();

// 明るい色か (その上の文字を暗くするため)。C2D_Color32 は r | g<<8 | b<<16 | a<<24
constexpr bool isLight(u32 c) {
    return (299 * (c & 0xFF) + 587 * ((c >> 8) & 0xFF) + 114 * ((c >> 16) & 0xFF)) / 1000 > 150;
}
// 塗りの上の文字の色 (明るい塗りには黒、暗い塗りには白)
constexpr u32 textOn(u32 fill) { return isLight(fill) ? rgba(0x10, 0x12, 0x15) : rgba(0xFF, 0xFF, 0xFF); }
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
