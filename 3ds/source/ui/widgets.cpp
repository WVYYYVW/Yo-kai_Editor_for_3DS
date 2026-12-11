#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ui {

Input& input() {
    static Input i;
    return i;
}

void Input::poll() {
    hidScanInput();
    down = hidKeysDown();
    held = hidKeysHeld();
    repeat = hidKeysDownRepeat();
    touchPosition tp;
    hidTouchRead(&tp);
    bool now = held & KEY_TOUCH;
    touchDown = now && !touching;
    touchUp = !now && touching;
    if (touchDown) {
        startX = tx = tp.px; startY = ty = tp.py;
        dragged = false;
    }
    if (now) {
        lastY = ty;
        tx = tp.px; ty = tp.py;
        if (std::abs(tx - startX) > 6 || std::abs(ty - startY) > 6) dragged = true;
    }
    touching = now;
}

bool Input::tapped(float x, float y, float w, float h) const {
    return touchUp && !dragged && tx >= x && tx < x + w && ty >= y && ty < y + h;
}

// HOME メニューから「閉じる」合図を受けたか。受けたあとは画面を描かない
// (GPU は HOME メニューやほかのソフトに渡っているので、描こうとすると待ち続けて「ソフトを終了しています」で止まる)
static bool g_closing = false;
bool closing() { return g_closing; }

bool frame() {
    if (g_closing) return false;
    if (!aptMainLoop()) {
        g_closing = true;
        return false;
    }
    input().poll();
    return true;
}

bool Button::pressed() const {
    const Input& in = input();
    return enabled && in.touching && !in.dragged && in.tx >= x && in.tx < x + w && in.ty >= y && in.ty < y + h;
}

void Button::draw(bool focused, u32 fill) const {
    Gfx& g = gfx();
    bool down = pressed();
    u32 f = !enabled ? color::stripe : down ? color::gold : focused ? color::select : fill;
    // 押している間は少し沈め、差し色で塗る
    float dy = down ? 1.0f : 0.0f;
    g.roundRect(x, y + dy, w, h, 4, f, f == fill && fill != color::paper ? f : color::edge, 1);
    float size = h < 28 ? 0.5f : sz::button;
    g.text(label, x + w / 2, midY(y + dy, h, size), size, enabled ? color::textOn(f) : color::inkSoft, Center, w - 10);
}

// ---- 知らせ ----------------------------------------------------------------------------

namespace {
std::string g_toast;
int g_toastT = -1;
}  // namespace

void toast(const std::string& text) {
    g_toast = text;
    g_toastT = 0;
}

void drawToast() {
    if (g_toastT < 0) return;
    constexpr int kLife = 90;
    Gfx& g = gfx();
    g.resetView();
    float in = easeOut(g_toastT / 10.0f), out = g_toastT > kLife - 12 ? easeOut((g_toastT - (kLife - 12)) / 12.0f) : 0;
    float y = -34 + 40 * in - 40 * out;
    g.roundRect(60, y, 280, 30, 4, color::paper, color::edge, 1);
    g.rect(60, y, 3, 30, color::header);
    g.text(g_toast, 200, midY(y, 30, 0.52f), 0.52f, color::ink, Center, 264);
    if (++g_toastT > kLife) g_toastT = -1;
}

// ---- タッチの効果 ----------------------------------------------------------------------

namespace {
struct Ripple { float x, y; int t; };
std::vector<Ripple> g_ripples;
}  // namespace

void touchFx() {
    const Input& in = input();
    if (in.touchDown) g_ripples.push_back({static_cast<float>(in.tx), static_cast<float>(in.ty), 0});
    Gfx& g = gfx();
    g.resetView();
    for (auto& r : g_ripples) {
        float k = easeOut(r.t / 16.0f);
        g.circle(r.x, r.y, 6 + 20 * k, withAlpha(color::white, static_cast<int>(60 * (1 - k))));
        ++r.t;
    }
    g_ripples.erase(std::remove_if(g_ripples.begin(), g_ripples.end(), [](const Ripple& r) { return r.t > 16; }),
                    g_ripples.end());
    if (in.touching && !in.dragged) g.circle(in.tx, in.ty, 4, withAlpha(color::white, 90));
}

// ---- 一覧 ---------------------------------------------------------------------------

void ListView::clamp() {
    if (count <= 0) { cursor = 0; scroll = 0; return; }
    cursor = std::clamp(cursor, 0, count - 1);
    int vis = visibleRows();
    if (cursor < scroll) scroll = cursor;
    if (cursor >= scroll + vis) scroll = cursor - vis + 1;
    scroll = std::clamp(scroll, 0, std::max(0, count - vis));
}

void ListView::page(int dir) {
    cursor += dir * visibleRows();
    clamp();
}

bool ListView::update() {
    Input& in = input();
    int vis = visibleRows();
    if (in.down & KEY_A) flash();
    if (in.repeat & KEY_DOWN) cursor = (cursor + 1 >= count) ? 0 : cursor + 1;
    if (in.repeat & KEY_UP) cursor = (cursor - 1 < 0) ? count - 1 : cursor - 1;
    u32 pgDown = lrPages ? (KEY_R | KEY_RIGHT) : 0, pgUp = lrPages ? (KEY_L | KEY_LEFT) : 0;
    if (in.repeat & pgDown) cursor += vis;
    if (in.repeat & pgUp) cursor -= vis;
    // 指でなぞってスクロール
    static float acc = 0;
    if (onTop) {
        // 上画面の一覧: 下画面の pad をなぞると、カーソルが 1 行ずつ動く
        if (in.touching && in.dragged && in.startX >= padX && in.startX < padX + padW && in.startY >= padY &&
            in.startY < padY + padH) {
            acc += in.lastY - in.ty;
            int step = static_cast<int>(acc / 18);
            if (step) {
                cursor = std::clamp(cursor + step, 0, std::max(0, count - 1));
                acc -= step * 18;
            }
        } else {
            acc = 0;
        }
        clamp();
        return false;
    }
    if (in.touching && in.startX >= x && in.startX < x + w && in.startY >= y && in.startY < y + h && in.dragged) {
        acc += in.lastY - in.ty;
        int step = static_cast<int>(acc / rowH);
        if (step) {
            scroll = std::clamp(scroll + step, 0, std::max(0, count - vis));
            acc -= step * rowH;
            cursor = std::clamp(cursor, scroll, scroll + vis - 1);
        }
    } else {
        acc = 0;
    }
    clamp();
    if (in.touchUp && !in.dragged && in.tx >= x && in.tx < x + w - 10 && in.ty >= y && in.ty < y + h) {
        int row = scroll + static_cast<int>((in.ty - y) / rowH);
        if (row < count) {
            bool same = row == cursor;
            cursor = row;
            if (same) flash();
            return same;              // 1 回目のタップで選び、同じ行をもう一度で決定
        }
    }
    return false;
}

void ListView::draw() {
    Gfx& g = gfx();
    int vis = visibleRows();
    for (int i = 0; i < vis && scroll + i < count; ++i) {
        float ry = y + i * rowH;
        if (drawRow) drawRow(scroll + i, x, ry, w - 8, rowH, scroll + i == cursor);
    }
    if (count > 0 && cursor >= scroll && cursor < scroll + vis) {
        float target = y + (cursor - scroll) * rowH;
        // 妖怪・どうぐを選ぶ一覧では、選んだ行へ赤い枠がすっと動く
        if (cursorFrame) {
            if (animY_ < 0 || std::fabs(animY_ - target) > h) animY_ = target;
            animY_ += (target - animY_) * 0.4f;
            if (std::fabs(animY_ - target) < 0.5f) animY_ = target;
            g.outline(x, animY_, w - 8, rowH - 1, 2, color::header);
        }
        // 決定したときは、選んでいる行が白く光る
        if (flash_ > 0) {
            g.rect(x, target, w - 8, rowH - 1, withAlpha(color::white, flash_ * 20));
            --flash_;
        }
    }
    if (count > vis) {                                  // スクロールバー
        float barH = std::max(16.0f, h * vis / count);
        float barY = y + (h - barH) * scroll / std::max(1, count - vis);
        g.rect(x + w - 4, y, 3, h, color::stripe);
        g.rect(x + w - 4, barY, 3, barH, color::inkSoft);
    }
}

void placeOnTop(ListView& lv, float padW, float padH) {
    lv.onTop = true;
    lv.x = 0;
    lv.y = 32;
    lv.w = TOP_W;
    lv.rowH = layout::topRowH;
    lv.h = layout::topRows * layout::topRowH;
    lv.padX = layout::cardX;
    lv.padY = layout::cardY;
    lv.padW = padW;
    lv.padH = padH;
    lv.clamp();
}

void statusLine(const std::string& s, u32 c) {
    if (s.empty()) return;
    gfx().text(s, TOP_W / 2.0f, layout::statusY, 0.46f, c, Center, 384);
}

static bool cardPressed(float w, float h) {
    const Input& in = input();
    return in.touching && !in.dragged && in.tx >= layout::cardX && in.tx < layout::cardX + w && in.ty >= layout::cardY &&
           in.ty < layout::cardY + h;
}

void card(float w, float h) {
    Gfx& g = gfx();
    bool down = cardPressed(w, h);
    g.panel(layout::cardX, layout::cardY, w, h, down ? color::select : color::paper);
}

bool cardTapped(float w, float h) { return input().tapped(layout::cardX, layout::cardY, w, h); }

bool PageButtons::update(ListView& lv) const {
    Button up{x, y, w, h, "▲"}, down{x, y + h + 4, w, h, "▼"};
    if (up.hit()) { lv.page(-1); return true; }
    if (down.hit()) { lv.page(1); return true; }
    return false;
}

void PageButtons::draw() const {
    Button{x, y, w, h, "▲"}.draw();
    Button{x, y + h + 4, w, h, "▼"}.draw();
}

void fieldRow(float x, float y, float w, float h, const std::string& label, const std::string& value, bool selected,
              bool changed, bool marked) {
    Gfx& g = gfx();
    u32 bg = selected ? color::select : changed ? color::changedBg : color::paper;
    g.rect(x, y, w, h - 1, bg);
    g.rect(x, y + h - 1, w, 1, color::stripe);
    if (marked) g.rect(x, y, 4, h - 1, color::marked);
    if (changed) g.rect(x + w - 4, y, 4, h - 1, color::changed);
    float lw = g.text(label, x + 8, midY(y, h, sz::label), sz::label, color::inkSoft, Left, w * 0.5f);
    g.text(value, x + w - 10, midY(y, h, sz::row), sz::row, changed ? color::changed : color::ink, Right, w - lw - 30);
}

// ---- ダイアログ ------------------------------------------------------------------------

std::vector<std::string> wrap(const std::string& s, float w, float size) {
    std::vector<std::string> lines;
    Gfx& g = gfx();
    std::string cur;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '\n') { lines.push_back(cur); cur.clear(); ++i; continue; }
        unsigned char c = s[i];
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        std::string ch = s.substr(i, len);
        if (!cur.empty() && g.textWidth(cur + ch, size) > w) { lines.push_back(cur); cur.clear(); }
        cur += ch;
        i += len;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

static constexpr int kDialogLines = 6;     // ダイアログに一度に出す行数

// ダイアログが開くときの動き: t フレーム目の 影の濃さ と 箱の大きさ
static int shadeAlpha(int t) { return static_cast<int>(0x90 * easeOut(t / 8.0f)); }
static void popIn(int t) { gfx().setView(0, 0, 0.88f + 0.12f * easeOut(t / 8.0f), 160, 120); }

// ダイアログの後ろの画面 (上は今の画面、下は地) を暗くして描く
static void dialogBack(DrawFn drawTop, int t) {
    Gfx& g = gfx();
    g.top();
    if (drawTop) drawTop();
    else g.background(true);
    g.resetView();
    g.rect(0, 0, TOP_W, SCREEN_H, withAlpha(color::shade, shadeAlpha(t)));
    g.bottom();
    g.background(false);
    g.rect(0, 0, BOTTOM_W, SCREEN_H, withAlpha(color::shade, shadeAlpha(t)));
    popIn(t);
}

static void dialogFrame(const std::string& title, const std::vector<std::string>& lines, int scroll, DrawFn drawTop,
                        const std::vector<Button>& buttons, int focus, bool dangerous, int t) {
    Gfx& g = gfx();
    g.beginFrame();
    dialogBack(drawTop, t);
    g.roundRect(6, 6, 308, 228, 6, color::paper, color::edge, 1);
    g.rect(7, 7, 306, 30, color::footer);
    g.rect(7, 7, 3, 30, dangerous ? color::danger : color::header);
    g.text(title, 160, midY(7, 30, 0.56f), 0.56f, color::ink, Center, 290);
    float y = 44;
    for (int i = 0; i < kDialogLines && scroll + i < static_cast<int>(lines.size()); ++i) {
        g.text(lines[scroll + i], 18, y, sz::body, color::ink, Left, 284);
        y += sz::bodyLine;
    }
    if (scroll > 0) g.text("▲", 304, 40, 0.5f, color::inkSoft, Right);
    if (scroll + kDialogLines < static_cast<int>(lines.size())) g.text("▼", 304, 160, 0.5f, color::inkSoft, Right);
    for (size_t i = 0; i < buttons.size(); ++i) buttons[i].draw(static_cast<int>(i) == focus);
    touchFx();
    g.endFrame();
}

// ↑↓ で本文を動かす
static void scrollLines(int& scroll, size_t n) {
    int maxScroll = std::max(0, static_cast<int>(n) - kDialogLines);
    if (input().repeat & KEY_DOWN) scroll = std::min(scroll + 1, maxScroll);
    if (input().repeat & KEY_UP) scroll = std::max(scroll - 1, 0);
}

void message(const std::string& title, const std::string& body, DrawFn drawTop) {
    auto lines = wrap(body, 284, sz::body);
    int scroll = 0;
    std::vector<Button> b{{100, 184, 120, 40, "OK"}};
    int t = 0;
    while (frame()) {
        if ((input().down & (KEY_A | KEY_B)) || b[0].hit()) return;
        scrollLines(scroll, lines.size());
        dialogFrame(title, lines, scroll, drawTop, b, 0, false, t++);
    }
}

bool confirm(const std::string& title, const std::string& body, DrawFn drawTop, bool dangerous) {
    auto lines = wrap(body, 284, sz::body);
    int scroll = 0;
    std::vector<Button> b{{18, 184, 136, 40, "はい (A)"}, {166, 184, 136, 40, "いいえ (B)"}};
    int focus = 1;                                     // 誤操作を防ぐため「いいえ」を選んだ状態で始める
    int t = 0;
    while (frame()) {
        u32 d = input().down;
        if (d & (KEY_LEFT | KEY_RIGHT)) focus ^= 1;
        if (b[0].hit()) return true;
        if (b[1].hit() || (d & KEY_B)) return false;
        if (d & KEY_A) return focus == 0;
        scrollLines(scroll, lines.size());
        dialogFrame(title, lines, scroll, drawTop, b, focus, dangerous, t++);
    }
    return false;
}

int choose(const std::string& title, const std::vector<std::string>& options, int initial, DrawFn drawTop) {
    ListView lv;
    lv.x = 14; lv.y = 44; lv.w = 292; lv.h = 6 * sz::rowH;
    lv.count = static_cast<int>(options.size());
    lv.cursor = initial;
    lv.clamp();
    lv.drawRow = [&](int i, float x, float y, float w, float h, bool sel) {
        Gfx& g = gfx();
        g.rect(x, y, w, h - 1, sel ? color::select : (i % 2 ? color::paper : color::cream));
        g.text(options[i], x + 8, midY(y, h, sz::row), sz::row, color::ink, Left, w - 16);
    };
    int t = 0;
    while (frame()) {
        bool picked = lv.update();
        u32 d = input().down;
        if (d & KEY_B) return -1;
        if ((d & KEY_A) || picked) return lv.cursor;
        Gfx& g = gfx();
        g.beginFrame();
        dialogBack(drawTop, t++);
        g.roundRect(8, 8, 304, 224, 6, color::paper, color::edge, 1);
        g.rect(9, 9, 302, 30, color::footer);
        g.rect(9, 9, 3, 30, color::header);
        g.text(title, 160, midY(9, 30, 0.55f), 0.55f, color::ink, Center, 280);
        lv.draw();
        touchFx();
        g.endFrame();
    }
    return -1;
}

bool inputText(const std::string& hint, std::string& value, int maxChars, bool multiline, bool kanji) {
    SwkbdState kb;
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, maxChars);
    swkbdSetHintText(&kb, hint.c_str());
    swkbdSetInitialText(&kb, value.c_str());
    u32 features = 0;
    if (multiline) features |= SWKBD_MULTILINE;
    if (kanji) features |= SWKBD_PREDICTIVE_INPUT;
    if (features) swkbdSetFeatures(&kb, features);
    std::vector<char> out(maxChars * 4 + 1);
    SwkbdButton b = swkbdInputText(&kb, out.data(), out.size());
    if (b != SWKBD_BUTTON_CONFIRM) return false;
    value = out.data();
    return true;
}

bool inputNumber(const std::string& hint, long long& value, long long min, long long max) {
    SwkbdState kb;
    int digits = std::max(std::to_string(max).size(), std::to_string(min).size());
    swkbdInit(&kb, SWKBD_TYPE_NUMPAD, 2, digits);
    std::string h = hint + " (" + std::to_string(min) + "〜" + std::to_string(max) + ")";
    swkbdSetHintText(&kb, h.c_str());
    if (min < 0) swkbdSetNumpadKeys(&kb, '-', 0);
    std::string init = std::to_string(value);
    swkbdSetInitialText(&kb, init.c_str());
    char out[24] = {};
    if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM || !out[0]) return false;
    long long v = std::strtoll(out, nullptr, 10);
    value = std::clamp(v, min, max);                   // 範囲外は端の値にそろえる
    return true;
}

const char* sortLabel(yw::SortKey k) {
    if (k == kSortRank) return "ランク順";
    if (k == kSortTribe) return "種族順";
    return yw::sortKeyLabel(k);
}

bool sortMenu(yw::ListQuery& q, const std::vector<yw::SortKey>& keys, bool hasFlag, const std::string& flagLabel,
              DrawFn drawTop) {
    yw::ListQuery work = q;
    int row = 0;
    int btn = 0;                                       // 一番下の行で選んでいるボタン (0: 決定, 1: 初期状態に戻す)
    constexpr float top = 40, rh = 30;
    int t = 0;
    while (frame()) {
        std::vector<std::pair<std::string, std::string>> rows;
        rows.push_back({"並べ方", sortLabel(work.key)});
        rows.push_back({"向き", work.descending ? "大きい順・逆順" : "小さい順・正順"});
        rows.push_back({"名前で探す", work.text.empty() ? "(なし)" : work.text});
        rows.push_back({"空きの枠", work.hideEmpty ? "隠す" : "表示する"});
        if (hasFlag)
            rows.push_back({flagLabel, work.flaggedOnly > 0 ? "ありのみ" : work.flaggedOnly < 0 ? "なしのみ" : "すべて"});
        int nv = static_cast<int>(rows.size());
        int n = nv + 1;                                // 最後の行はボタンの行
        float by = top + nv * rh + 1;
        Button okBtn{18, by, 136, 30, "決定"};
        Button resetBtn{166, by, 136, 30, "初期状態に戻す"};
        u32 d = input().down;
        if (input().repeat & KEY_DOWN) row = (row + 1) % n;
        if (input().repeat & KEY_UP) row = (row + n - 1) % n;
        if (d & KEY_B) return false;
        if ((d & KEY_START) || okBtn.hit()) { q = work; return true; }
        bool left = input().repeat & KEY_LEFT, right = input().repeat & KEY_RIGHT;
        if (resetBtn.hit()) {
            work = yw::ListQuery{};
            row = nv;
            btn = 1;
        } else if (row == nv) {
            if (left || right) btn ^= 1;
            if (d & KEY_A) {
                if (btn == 0) { q = work; return true; }
                work = yw::ListQuery{};
            }
        } else {
            int tappedRow = -1;
            for (int i = 0; i < nv; ++i)
                if (input().tapped(14, top + i * rh, 292, rh - 3)) tappedRow = i;
            if (tappedRow >= 0) row = tappedRow;
            bool act = (d & KEY_A) || tappedRow >= 0;
            std::string label = rows[row].first;
            if (act || left || right) {
                int dir = left ? -1 : 1;
                if (label == "並べ方") {
                    auto it = std::find(keys.begin(), keys.end(), work.key);
                    int k = it == keys.end() ? 0 : static_cast<int>(it - keys.begin());
                    k = (k + dir + static_cast<int>(keys.size())) % static_cast<int>(keys.size());
                    work.key = keys[k];
                } else if (label == "向き") {
                    work.descending = !work.descending;
                } else if (label == "名前で探す" && act) {
                    inputText("名前の一部 (漢字・ひらがな・カタカナ)", work.text, 20, false, true);
                } else if (label == "空きの枠") {
                    work.hideEmpty = !work.hideEmpty;
                } else if (label == flagLabel && hasFlag) {
                    work.flaggedOnly = ((work.flaggedOnly + 1 + dir) % 3 + 3) % 3 - 1;
                }
            }
        }
        Gfx& g = gfx();
        g.beginFrame();
        dialogBack(drawTop, t++);
        g.roundRect(6, 4, 308, 214, 6, color::paper, color::edge, 1);
        g.rect(7, 5, 306, 30, color::footer);
        g.rect(7, 5, 3, 30, color::header);
        g.text("並べ替え・絞り込み", 160, midY(5, 30, 0.56f), 0.56f, color::ink, Center, 290);
        for (int i = 0; i < nv; ++i) {
            float y = top + i * rh;
            float h = rh - 3;
            g.roundRect(14, y, 292, h, 4, i == row ? color::select : color::cream, i == row ? color::header : color::edge, 1);
            float lw = g.text(rows[i].first, 22, midY(y, h, sz::label), sz::label, color::inkSoft, Left, 120);
            g.text("◀ " + rows[i].second + " ▶", 298, midY(y, h, sz::row), sz::row, color::ink, Right, 292 - lw - 20);
        }
        okBtn.draw(row == nv && btn == 0, color::gold);
        resetBtn.draw(row == nv && btn == 1);
        g.resetView();
        g.footerHint("↑↓:選ぶ ←→/A:変える START:決定 B:やめる", false);
        touchFx();
        g.endFrame();
    }
    return false;
}

void helpText(const std::string& title, const std::string& body) {
    auto lines = wrap(body, 370, sz::body);
    int scroll = 0;
    int vis = 9;
    int t = 0;
    while (frame()) {
        u32 d = input().down;
        if (d & (KEY_A | KEY_B)) return;
        if (input().repeat & KEY_DOWN) scroll = std::min(scroll + 1, std::max(0, static_cast<int>(lines.size()) - vis));
        if (input().repeat & KEY_UP) scroll = std::max(scroll - 1, 0);
        Button ok{110, 196, 100, 30, "閉じる"};
        if (ok.hit()) return;
        Gfx& g = gfx();
        g.beginFrame();
        g.top();
        g.background(true);
        g.headerBar(title);
        g.setView(0, 12 * (1 - easeOut(t++ / 8.0f)));         // 下から少し浮き上がって出る
        g.panel(8, 36, 384, 196);
        for (int i = 0; i < vis && scroll + i < static_cast<int>(lines.size()); ++i)
            g.text(lines[scroll + i], 16, 42 + i * sz::bodyLine, sz::body, color::ink);
        if (scroll > 0) g.text("▲", 384, 38, 0.5f, color::inkSoft, Right);
        if (scroll + vis < static_cast<int>(lines.size())) g.text("▼ (↓で続き)", 384, 214, 0.5f, color::inkSoft, Right);
        g.bottom();
        g.background(false);
        ok.draw(true);
        touchFx();
        g.endFrame();
    }
}

// ---- ロード画面 --------------------------------------------------------------------------

namespace {
LightLock g_stepLock;
std::string g_step;
struct LoadingJob {
    const std::function<bool()>* work;
    bool result = false;
    volatile bool finished = false;
};
void loadingEntry(void* arg) {
    auto* job = static_cast<LoadingJob*>(arg);
    job->result = (*job->work)();
    job->finished = true;
}
}  // namespace

void setLoadingStep(const std::string& step) {
    LightLock_Lock(&g_stepLock);
    g_step = step;
    LightLock_Unlock(&g_stepLock);
}

bool runWithLoading(const std::string& title, const std::function<bool()>& work, bool writing) {
    static bool lockReady = false;
    if (!lockReady) { LightLock_Init(&g_stepLock); lockReady = true; }
    setLoadingStep("");
    LoadingJob job;
    job.work = &work;
    // 画面を描くこのスレッドより優先度を 1 つ下げ、同じコアで動かす (描画が待つ間に進む)
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    Thread th = threadCreate(loadingEntry, &job, 64 * 1024, prio + 1, -2, false);
    if (!th) return work();          // スレッドを作れなければ、その場で実行する (画面は止まる)

    Gfx& g = gfx();
    u32 frameNo = 0;
    while (!job.finished) {
        // HOME ボタンを受け付ける。閉じる合図を受けたら、もう描かずに書き込みが終わるのを待つ
        // (書き込みの途中で終えるとセーブが壊れるため、待ってから終わる)
        if (!frame()) {                          // HOME メニューの間はこの中で待つ。閉じる合図なら false
            svcSleepThread(10 * 1000 * 1000);
            continue;
        }
        LightLock_Lock(&g_stepLock);
        std::string step = g_step;
        LightLock_Unlock(&g_stepLock);
        ++frameNo;
        g.beginFrame();
        g.top();
        g.background(true);
        g.headerBar(title);
        g.panel(40, 70, 320, 110);
        g.text(title + "…", 200, 88, 0.7f, color::ink, Center, 300);
        g.text(step, 200, 120, 0.5f, color::inkSoft, Center, 300);
        // 動いていることが分かるように、5 つの丸が順に大きくなる
        for (int k = 0; k < 5; ++k) {
            int phase = static_cast<int>((frameNo / 6 + 5 - k) % 5);
            float r = phase == 0 ? 7.0f : phase == 1 ? 5.0f : 3.5f;
            g.circle(200 - 48 + k * 24, 156, r, phase == 0 ? color::header : color::gold);
        }
        g.bottom();
        g.background(false);
        g.panel(20, 80, 280, 80);
        g.text("しばらくお待ちください", 160, 96, 0.6f, color::ink, Center, 260);
        if (writing) g.text("電源を切ったり、SD カードを抜いたりしないでください", 160, 128, 0.45f, color::danger, Center, 260);
        g.endFrame();
    }
    threadJoin(th, U64_MAX);
    threadFree(th);
    input().poll();                  // 待っている間に押されたボタンを、次の画面に持ち越さない
    return job.result;
}

}  // namespace ui
