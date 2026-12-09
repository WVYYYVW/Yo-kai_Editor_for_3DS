// 妖怪ウォッチ セーブエディタ (3DS)
#include <3ds.h>

#include "app.hpp"
#include "ui/gfx.hpp"
#include "ui/widgets.hpp"

int main() {
    romfsInit();
    cfguInit();
    if (!ui::gfx().init()) return 1;
    // 十字キーを押し続けた時の繰り返し (一覧を速く動かせるように)
    hidSetRepeatParameters(18, 4);

    app::showSplash();
    app::App& a = app::the();
    a.store.onProgress = ui::setLoadingStep;   // バックアップ中のファイル名をロード画面に出す
    if (!a.store.init()) {
        ui::message("エラー", "SD カードを開けません。");
    } else {
        app::push(app::makeTitleSelect());
        if (!app::guideSeen()) app::push(app::makeGuide());   // 初めて起動したときは、使い方を先に出す
        app::run();
    }
    a.store.exit();
    ui::gfx().exit();
    cfguExit();
    romfsExit();
    return 0;
}
