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
    void draw(bool focused = false, u32 fill = color::paper) const;
};

// 縦の一覧。十字キー・L/R (ページ送り)・タッチ (スクロールとタップ) で動かす
class ListView {
public:
    float x = 0, y = 32, w = BOTTOM_W, h = 186, rowH = sz::rowH;
    int count = 0;
    int cursor = 0;
    int scroll = 0;
    // 行を描く関数 (行の添字, 枠, 選択中か)
    std::function<void(int, float, float, float, float, bool)> drawRow;
    // 戻り値: タップで行が選ばれたら true (cursor がその行になる)
    bool update();
    void draw();
    void clamp();
    int visibleRows() const { return static_cast<int>(h / rowH); }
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
bool inputText(const std::string& hint, std::string& value, int maxChars, bool multiline = false);
bool inputNumber(const std::string& hint, long long& value, long long min, long long max);
// 並べ替え・絞り込みの設定画面
bool sortMenu(yw::ListQuery& q, const std::vector<yw::SortKey>& keys, bool hasFlag, const std::string& flagLabel,
              DrawFn drawTop = nullptr);
// 長い説明文 (IV・EV の説明など) を折り返して表示する
void helpText(const std::string& title, const std::string& body);

// 文字列を折り返す (幅 w、大きさ size)
std::vector<std::string> wrap(const std::string& s, float w, float size);

// 1 フレーム分のメインループ (false ならアプリを終える)
bool frame();

// 時間のかかる処理 (バックアップ・復号・書き込み) を別のスレッドで動かし、終わるまでロード画面を出す。
// 戻り値は work の戻り値。writing = true なら「電源を切らないで」と出す
bool runWithLoading(const std::string& title, const std::function<bool()>& work, bool writing = false);
// 処理の途中で、今していることを画面に出す (work の中から呼ぶ)
void setLoadingStep(const std::string& step);

}  // namespace ui
