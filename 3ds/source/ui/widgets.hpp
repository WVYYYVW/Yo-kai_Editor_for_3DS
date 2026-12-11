// 入力と、画面で使い回す部品 (一覧、ボタン、確認、文字・数値入力、並べ替えメニュー)。
#pragma once
#include <3ds.h>

#include <functional>
#include <string>
#include <vector>

#include "ui/gfx.hpp"
#include "ywcore/gamedata.hpp"

namespace ui {

struct Input {
    u32 down = 0, held = 0, repeat = 0;
    bool touchDown = false, touching = false, touchUp = false;
    int tx = 0, ty = 0;          // 触れている位置
    int startX = 0, startY = 0;  // 触れ始めた位置
    int lastY = 0;
    bool dragged = false;        // 指を動かした (タップではない)
    void poll();
    bool tapped(float x, float y, float w, float h) const;  // 指を離した位置が範囲内で、動かしていない
};
Input& input();

struct Button {
    float x, y, w, h;
    std::string label;
    bool enabled = true;
    bool hit() const { return enabled && input().tapped(x, y, w, h); }
    bool pressed() const;          // 指で押している最中
    void draw(bool focused = false, u32 fill = color::paper) const;
};

// 下画面のタッチの効果 (触れた所から広がる輪)。下画面を描き終える直前に呼ぶ
void touchFx();
// 上画面の上から すべり降りて、少しして消える短い知らせ (「適用しました」など)
void toast(const std::string& text);
void drawToast();                  // 上画面を描き終える直前に呼ぶ

// 縦の一覧。十字キー・L/R (ページ送り)・タッチ (スクロールとタップ) で動かす
// onTop = true なら上画面に置く一覧: タッチは下画面の pad の範囲をなぞって動かす (行のタップは無し)
class ListView {
public:
    float x = 0, y = 32, w = BOTTOM_W, h = 186, rowH = sz::rowH;
    bool onTop = false;
    bool lrPages = true;           // ←→ でもページを送る (←→ で値を変える画面では false)
    bool cursorFrame = false;      // 選んでいる行に赤い枠を出す (妖怪・どうぐを選ぶ一覧だけ)
    float padX = 0, padY = 32, padW = BOTTOM_W, padH = 150;   // onTop のとき、なぞって動かす下画面の範囲
    int count = 0;
    int cursor = 0;
    int scroll = 0;
    // 行を描く関数 (行の添字, 枠, 選択中か)
    std::function<void(int, float, float, float, float, bool)> drawRow;
    // 戻り値: タップで行が選ばれたら true (cursor がその行になる)
    bool update();
    void draw();
    void clamp();
    void page(int dir);            // 1 ページ分動かす (-1: 上, 1: 下)
    void flash() { flash_ = 10; }  // 決定したときに選んでいる行を光らせる
    int visibleRows() const { return static_cast<int>(h / rowH); }
private:
    int flash_ = 0;
    float animY_ = -1;             // 赤い枠の位置 (なめらかに動かす)
};

// ---- 上画面に一覧、下画面に「選んでいるもの」と操作ボタン、の画面の配置 ----
// 上画面: 見出し (0〜31)、一覧 6 行 (32〜188)、状態の行 (192〜218)、操作の案内 (220〜)
// 下画面: 見出し、選んでいるものの枠 (card)、▲▼ (page)、いちばん下にボタンの行 (188〜)
namespace layout {
constexpr float topRowH = 26;
constexpr int topRows = 6;
constexpr float statusY = 194;
constexpr float cardX = 6, cardY = 36, cardW = 270, cardH = 146;     // ▲▼ がある画面の枠
constexpr float wideCardW = 308;                                      // ▲▼ が無い画面の枠
constexpr float pageX = 280, pageW = 34, pageH = 71;
constexpr float buttonsY = 188, buttonsH = 46;
}  // namespace layout
// 一覧を上画面に置く (下画面の card の範囲をなぞると動く)
void placeOnTop(ListView& lv, float padW = layout::cardW, float padH = layout::cardH);
// 上画面の状態の行 (並べ方・検索 など)
void statusLine(const std::string& s, u32 c = color::ink);
// 下画面の card を描く (中身は呼び出し側で描く)。押している間は少し沈む
void card(float w = layout::cardW, float h = layout::cardH);
// card がタップされた (決定と同じに扱う)
bool cardTapped(float w = layout::cardW, float h = layout::cardH);

// 上画面の一覧を、下画面から動かすための ▲▼ ボタン (x, y から縦に並べる。高さ h ずつ)
struct PageButtons {
    float x, y, w, h;
    // 押されたら一覧を動かす。戻り値: どちらかが押された
    bool update(ListView& lv) const;
    void draw() const;
};

// 1 行の項目欄 (ラベル: 値)。changed なら未適用の変更として青く強調する
void fieldRow(float x, float y, float w, float h, const std::string& label, const std::string& value, bool selected,
              bool changed, bool marked = false);

// ---- その場で答えを待つダイアログ (内部で自前の描画ループを回す) ---------------------
// drawTop は上画面に今の画面を描く関数 (ダイアログの後ろに見せる)
using DrawFn = std::function<void()>;

void message(const std::string& title, const std::string& body, DrawFn drawTop = nullptr);
bool confirm(const std::string& title, const std::string& body, DrawFn drawTop = nullptr, bool dangerous = false);
// 選択肢から 1 つ選ぶ。キャンセルなら -1
int choose(const std::string& title, const std::vector<std::string>& options, int initial = 0, DrawFn drawTop = nullptr);
// ソフトウェアキーボード。キャンセルなら false
// kanji = true なら、かな漢字変換 (予測変換) を使える (検索用。日本の 3DS で漢字を打つのに要る)
bool inputText(const std::string& hint, std::string& value, int maxChars, bool multiline = false, bool kanji = false);
bool inputNumber(const std::string& hint, long long& value, long long min, long long max);
// 3DS 側だけで足した並べ方 (core の SortKey の後ろの番号を使う。並べ替えは app::sortRows が行う)
constexpr yw::SortKey kSortRank = static_cast<yw::SortKey>(100);    // ランク順 (S → E)
constexpr yw::SortKey kSortTribe = static_cast<yw::SortKey>(101);   // 種族順 (図鑑の並び)
const char* sortLabel(yw::SortKey k);
// 並べ替え・絞り込みの設定画面
bool sortMenu(yw::ListQuery& q, const std::vector<yw::SortKey>& keys, bool hasFlag, const std::string& flagLabel,
              DrawFn drawTop = nullptr);
// 長い説明文 (IV・EV の説明など) を折り返して表示する
void helpText(const std::string& title, const std::string& body);

// 文字列を折り返す (幅 w、大きさ size)
std::vector<std::string> wrap(const std::string& s, float w, float size);

// 1 フレーム分のメインループ (false ならアプリを終える)
bool frame();
// HOME メニューから閉じる合図を受けたか (受けたら、もう画面を描かずに後片付けして終わる)
bool closing();

// 時間のかかる処理 (バックアップ・復号・書き込み) を別のスレッドで動かし、終わるまでロード画面を出す。
// 戻り値は work の戻り値。writing = true なら「電源を切らないで」と出す
bool runWithLoading(const std::string& title, const std::function<bool()>& work, bool writing = false);
// 処理の途中で、今していることを画面に出す (work の中から呼ぶ)
void setLoadingStep(const std::string& step);

}  // namespace ui
