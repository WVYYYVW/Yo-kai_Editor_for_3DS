#include "ui/gfx.hpp"

#include <cmath>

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
    return top_ && bottom_ && buf_;
}

void Gfx::exit() {
    if (buf_) C2D_TextBufDelete(buf_);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void Gfx::beginFrame() {
    C2D_TextBufClear(buf_);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void Gfx::top() {
    C2D_TargetClear(top_, color::cream);
    C2D_SceneBegin(top_);
}

void Gfx::bottom() {
    C2D_TargetClear(bottom_, color::cream);
    C2D_SceneBegin(bottom_);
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

float Gfx::textWidth(const std::string& s, float size) {
    if (s.empty()) return 0;
    C2D_Text t;
    C2D_TextParse(&t, buf_, s.c_str());
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, size, size, &w, &h);
    return w;
}

float Gfx::text(const std::string& s, float x, float y, float size, u32 c, Align a, float maxW) {
    if (s.empty()) return 0;
    C2D_Text t;
    C2D_TextParse(&t, buf_, s.c_str());
    C2D_TextOptimize(&t);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, size, size, &w, &h);
    float sx = size;
    if (maxW > 0 && w > maxW) {                       // 入りきらない時は横だけ縮める
        sx = size * maxW / w;
        w = maxW;
    }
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
    text(title, 10, 4, 0.62f, color::white, Left, w - 120);
    if (!right.empty()) text(right, w - 8, 6, 0.5f, color::white, Right, 140);
}

void Gfx::footerHint(const std::string& hint, bool topScreen) {
    int w = topScreen ? TOP_W : BOTTOM_W;
    rect(0, SCREEN_H - 20, w, 20, color::ink);
    text(hint, w / 2.0f, SCREEN_H - 17, 0.45f, color::cream, Center, w - 10);
}

void Gfx::panel(float x, float y, float w, float h, u32 fill) { roundRect(x, y, w, h, 8, fill, color::ink, 2); }

void Gfx::emblem(float cx, float cy, float r) {
    circle(cx, cy, r, color::ink);
    circle(cx, cy, r - 3, color::gold);
    circle(cx, cy, r - 7, color::paper);
    for (int i = 0; i < 12; ++i) {                    // 文字盤の目盛り
        float a = i * 3.14159265f / 6;
        float r0 = r - 12, r1 = r - 8;
        line(cx + std::cos(a) * r0, cy + std::sin(a) * r0, cx + std::cos(a) * r1, cy + std::sin(a) * r1, 2, color::ink);
    }
    circle(cx, cy, r * 0.32f, color::header);
    circle(cx, cy, r * 0.32f - 2, color::white);
    circle(cx, cy, r * 0.16f, color::header);
}

}  // namespace ui
