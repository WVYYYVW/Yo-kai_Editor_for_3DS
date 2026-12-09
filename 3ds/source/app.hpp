// アプリ全体の状態と、画面 (シーン) の切り替え。
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "platform/savestore.hpp"
#include "ywcore/editor.hpp"
#include "ywcore/gamedata.hpp"
#include "ywcore/save.hpp"
#include "ywcore/specs.hpp"

namespace app {

using yw::GameData;
using yw::GameSpecs;

struct App {
    SaveStore store;
    std::vector<GameTitle> titles;
    GameTitle title;
    int slot = 0;
    yw::SaveFile save;
    yw::Bytes originalGame;           // 開いた時点の game*.yw (変更の有無を比べる)
    GameData data;
    GameSpecs specs;
    bool dirty = false;               // 保存していない変更がある
    std::string lastBackup;
    bool quit = false;

    bool openSlot(int slotNo, std::string& err);
    bool writeBack(std::string& err);  // 暗号化してゲームのセーブに書き戻す (直前に自動バックアップ)
};

App& the();

// バックアップのフォルダを画面に出す形にする ("SD:/3ds/…/<タイトル ID>/" と "<日時>_<理由>" の 2 行)
std::string backupWhere(const std::string& dir);

class Scene {
public:
    virtual ~Scene() = default;
    virtual void update() = 0;        // 入力を処理する
    virtual void drawTop() = 0;
    virtual void drawBottom() = 0;
    bool done = false;                // true になると前の画面に戻る
};

void push(std::unique_ptr<Scene> s);
void run();

// 各画面を作る関数
std::unique_ptr<Scene> makeTitleSelect();
std::unique_ptr<Scene> makeSlotSelect();
std::unique_ptr<Scene> makeMainMenu();
std::unique_ptr<Scene> makeMedallium();
std::unique_ptr<Scene> makeEntryList(const yw::EntrySpec* spec, bool isYoukai, uint32_t filterYoukaiId = 0,
                                     const std::string& title = "");
std::unique_ptr<Scene> makeEntryEditor(const yw::EntrySpec* spec, std::vector<uint32_t> indices, bool isYoukai);
std::unique_ptr<Scene> makePlayer();
std::unique_ptr<Scene> makeCheatCode();
std::unique_ptr<Scene> makeBackups();
std::unique_ptr<Scene> makeGuide();     // 使い方 (閉じると、初めての起動では出さない印を SD に残す)
bool guideSeen();                       // 使い方を一度見たか

// 表から 1 つ選ぶ (並べ替え・検索つき)。選ばなければ false
bool pickFromTable(const std::string& title, const yw::DataTable& table, uint32_t& id, bool allowNone,
                   const yw::DataTable* numberTable = nullptr);

}  // namespace app
