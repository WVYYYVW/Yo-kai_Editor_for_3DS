#include "ui/gfx.hpp"

#include <cmath>
#include <unordered_map>
#include <vector>

namespace ui {

Gfx& gfx() {
    static Gfx g;
    return g;
}

bool Gfx::init() {
    gfxInitDefault();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2)) return false;
    C2D_Prepare();
    top_ = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    bottom_ = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    buf_ = C2D_TextBufNew(8192);
    logo_ = C2D_SpriteSheetLoad("romfs:/gfx/title.t3x");   // 無くても動く (文字で出す)
    return top_ && bottom_ && buf_;
}

void Gfx::exit() {
    if (buf_) C2D_TextBufDelete(buf_);
    if (logo_) C2D_SpriteSheetFree(logo_);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

bool Gfx::titleLogo(float cx, float y) {
    if (!logo_) return false;
    C2D_Image img = C2D_SpriteSheetGetImage(logo_, 0);
    C2D_DrawImageAt(img, cx - img.subtex->width / 2.0f, y, 0.5f);
    return true;
}

void Gfx::beginFrame() {
    ++frames_;
    C2D_TextBufClear(buf_);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void Gfx::top() {
    C2D_TargetClear(top_, color::cream);
    C2D_SceneBegin(top_);
    C2D_ViewReset();
}

void Gfx::bottom() {
    C2D_TargetClear(bottom_, color::cream);
    C2D_SceneBegin(bottom_);
    C2D_ViewReset();
}

void Gfx::setView(float dx, float dy, float scale, float cx, float cy) {
    C2D_ViewReset();
    C2D_ViewTranslate(cx + dx, cy + dy);
    if (scale != 1.0f) C2D_ViewScale(scale, scale);
    C2D_ViewTranslate(-cx, -cy);
}

void Gfx::resetView() { C2D_ViewReset(); }

void Gfx::outline(float x, float y, float w, float h, float t, u32 c) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y + t, t, h - 2 * t, c);
    rect(x + w - t, y + t, t, h - 2 * t, c);
}

void Gfx::endFrame() { C3D_FrameEnd(0); }

void Gfx::rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0.5f, w, h, c); }

void Gfx::roundRect(float x, float y, float w, float h, float r, u32 fill, u32 border, float bw) {
    auto body = [&](float X, float Y, float W, float H, float R, u32 c) {
        R = std::fmin(R, std::fmin(W, H) / 2);
        C2D_DrawRectSolid(X + R, Y, 0.5f, W - 2 * R, H, c);
        C2D_DrawRectSolid(X, Y + R, 0.5f, R, H - 2 * R, c);
        C2D_DrawRectSolid(X + W - R, Y + R, 0.5f, R, H - 2 * R, c);
        C2D_DrawCircleSolid(X + R, Y + R, 0.5f, R, c);
        C2D_DrawCircleSolid(X + W - R, Y + R, 0.5f, R, c);
        C2D_DrawCircleSolid(X + R, Y + H - R, 0.5f, R, c);
        C2D_DrawCircleSolid(X + W - R, Y + H - R, 0.5f, R, c);
    };
    if (border) {
        body(x, y, w, h, r, border);
        body(x + bw, y + bw, w - 2 * bw, h - 2 * bw, r - bw, fill);
    } else {
        body(x, y, w, h, r, fill);
    }
}

void Gfx::circle(float x, float y, float r, u32 c) { C2D_DrawCircleSolid(x, y, 0.5f, r, c); }

void Gfx::line(float x0, float y0, float x1, float y1, float w, u32 c) { C2D_DrawLine(x0, y0, c, x1, y1, c, w, 0.5f); }

// ---- 本体のフォントに無い文字の置き換え ----
// 本体の共有フォントに無い文字は「?」などで表示されて文字化けする。
// フォントに字形があるかを実際に調べ、無いものは似た文字 (候補を前から順に試す) に置き換える。
namespace {

bool hasGlyph(u32 cp) {
    static std::unordered_map<u32, bool> cache;
    auto it = cache.find(cp);
    if (it != cache.end()) return it->second;
    bool ok = cp < 0x80 || C2D_FontGlyphIndexFromCodePoint(nullptr, cp) != C2D_FontGetInfo(nullptr)->alterCharIndex;
    cache.emplace(cp, ok);
    return ok;
}

void putUtf8(std::string& out, u32 cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | cp >> 6); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | cp >> 12);
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | cp >> 18);
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// 無い文字の代わり (前から順に、フォントにあるものを使う。最後の ASCII は必ずある)
struct Subst { u32 cp; std::vector<u32> alt; const char* ascii; };
const std::vector<Subst>& substTable() {
    static const std::vector<Subst> t = {
        {0x2212, {0xFF0D, 0x30FC}, "-"},       // − (マイナス)
        {0x2010, {0x2212, 0xFF0D}, "-"},       // ‐
        {0x2013, {0x2212, 0xFF0D}, "-"},       // –
        {0x2014, {0x2015, 0x30FC}, "-"},       // —
        {0x2015, {0x2014, 0x30FC}, "-"},       // ―
        {0xFF0D, {0x2212, 0x30FC}, "-"},       // －
        {0x301C, {0xFF5E}, "~"},               // 〜
        {0xFF5E, {0x301C}, "~"},               // ～
        {0x2026, {}, "..."},                   // …
        {0x25B6, {0x25BA, 0x25B7, 0x2192}, ">"},   // ▶
        {0x25C0, {0x25C4, 0x25C1, 0x2190}, "<"},   // ◀
        {0x2661, {0x2665}, "<3"},              // ♡
        {0x2665, {0x2661}, "<3"},              // ♥
        {0x00F1, {}, "n"},                     // ñ
        {0x30FB, {0x00B7}, "/"},               // ・
    };
    return t;
}

}  // namespace

std::string fontSafe(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    const unsigned char* p = reinterpret_cast<const unsigned char*>(s.c_str());
    size_t n = s.size(), i = 0;
    bool changed = false;
    while (i < n) {
        u32 cp = p[i];
        int len = cp < 0x80 ? 1 : (cp >> 5) == 6 ? 2 : (cp >> 4) == 14 ? 3 : (cp >> 3) == 30 ? 4 : 1;
        if (len > 1 && i + len <= n) {
            cp &= 0xFF >> (len + 1);
            for (int k = 1; k < len; ++k) cp = cp << 6 | (p[i + k] & 0x3F);
        } else if (len > 1) {
            len = 1;
        }
        if (hasGlyph(cp)) {
            out.append(s, i, len);
        } else {
            changed = true;
            bool done = false;
            for (const Subst& su : substTable()) {
                if (su.cp != cp) continue;
                for (u32 a : su.alt)
                    if (hasGlyph(a)) { putUtf8(out, a); done = true; break; }
                if (!done) { out += su.ascii; done = true; }
                break;
            }
            // 全角英数字・記号は半角に
            if (!done && cp >= 0xFF01 && cp <= 0xFF5E) { out += static_cast<char>(cp - 0xFEE0); done = true; }
            if (!done) out += '?';
        }
        i += len;
    }
    return changed ? out : s;
}

float Gfx::textWidth(const std::string& str, float size) {
    if (str.empty()) return 0;
    std::string s = fontSafe(str);
    C2D_Text t;
    C2D_TextParse(&t, buf_, s.c_str());
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, size, size, &w, &h);
    return w;
}

// UTF-8 の最後の 1 文字を取り除く
static void popChar(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    s.erase(i);
}

float Gfx::text(const std::string& str, float x, float y, float size, u32 c, Align a, float maxW) {
    if (str.empty()) return 0;
    std::string s = fontSafe(str);
    C2D_Text t;
    C2D_TextParse(&t, buf_, s.c_str());
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, size, size, &w, &h);
    float sx = size;
    if (maxW > 0 && w > maxW) {
        // 少しだけなら横に縮めて収める (読める範囲の 85% まで)
        constexpr float kMinSquash = 0.85f;
        if (w * kMinSquash <= maxW) {
            sx = size * maxW / w;
            w = maxW;
        } else {
            // それでも入らなければ、末尾を削って「…」を付ける
            sx = size * kMinSquash;
            while (!s.empty()) {
                popChar(s);
                C2D_TextParse(&t, buf_, fontSafe(s + "…").c_str());
                C2D_TextGetDimensions(&t, sx, size, &w, &h);
                if (w <= maxW) break;
            }
        }
    }
    C2D_TextOptimize(&t);
    float dx = a == Center ? x - w / 2 : a == Right ? x - w : x;
    C2D_DrawText(&t, C2D_WithColor, dx, y, 0.5f, sx, size, c);
    return w;
}

void Gfx::background(bool topScreen) {
    int w = topScreen ? TOP_W : BOTTOM_W;
    rect(0, 0, w, SCREEN_H, color::cream);
    // 斜めの薄い縞で地に動きを出す
    for (int i = -SCREEN_H; i < w; i += 24) line(i, SCREEN_H, i + SCREEN_H, 0, 6, color::stripe);
}

void Gfx::headerBar(const std::string& title, const std::string& right, bool topScreen) {
    int w = topScreen ? TOP_W : BOTTOM_W;
    rect(0, 0, w, 26, color::header);
    rect(0, 26, w, 3, color::headerDark);
    rect(0, 29, w, 2, color::gold);
    float rw = 0;
    if (!right.empty()) rw = text(right, w - 8, 6, 0.5f, color::white, Right, w * 0.45f);
    text(title, 10, 4, 0.62f, color::white, Left, w - 18 - (rw > 0 ? rw + 12 : 0));
}

void Gfx::footerHint(const std::string& hint, bool topScreen) {
    int w = topScreen ? TOP_W : BOTTOM_W;
    rect(0, SCREEN_H - 20, w, 20, color::footer);
    rect(0, SCREEN_H - 20, w, 1, color::edge);
    text(hint, w / 2.0f, midY(SCREEN_H - 20, 20, sz::hint), sz::hint, color::inkSoft, Center, w - 10);
}

void Gfx::panel(float x, float y, float w, float h, u32 fill) { roundRect(x, y, w, h, 8, fill, color::edge, 2); }


}  // namespace ui
