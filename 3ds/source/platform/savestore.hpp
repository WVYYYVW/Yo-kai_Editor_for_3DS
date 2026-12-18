// 3DS 上のゲームのセーブ領域へのアクセスと、SD カードへの自動バックアップ。
//
// - ゲームカードと SD にインストール済みのタイトルから、妖怪ウォッチのセーブ (head.yw と game*.yw) を持つものを探す
// - セーブ領域 (ARCHIVE_USER_SAVEDATA) を直接開いて読み書きする
// - 書き込む直前・復元の直前に (開くだけでは取らない)、セーブ領域の全ファイルを SD の
//   sdmc:/3ds/YokaiEditor/backups/<タイトルID>/<日時>_<理由>/ に丸ごとコピーする
#pragma once
#include <3ds.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ywcore/save.hpp"

namespace app {

struct GameTitle {
    uint64_t titleId = 0;
    FS_MediaType media = MEDIATYPE_SD;
    std::string name;            // SMDH の名前 (取れなければ既知の名前かタイトル ID)
    yw::Game game = yw::Game::YW2;
    std::vector<int> slots;      // game1.yw … が存在する番号
    // 追加データ (extdata) の中のセーブ (バスターズ 月兎組)。dir はその中のフォルダ ("/yw-b_ca" など)
    bool extdata = false;
    uint32_t extdataId = 0;
    std::string dir;
};

// 既知のタイトル ID (確認済みのもののみ)。それ以外も、セーブの中身から妖怪ウォッチと判断できれば一覧に出す
struct KnownTitle { uint64_t id; const char* name; yw::Game game; };
const std::vector<KnownTitle>& knownTitles();

class SaveStore {
public:
    bool init();                 // fs・am の準備 (main で 1 回)
    void exit();

    std::vector<GameTitle> scan(std::string& log);

    // セーブ領域のファイル 1 つを読む / 書く ("/game1.yw" など)
    bool readFile(const GameTitle& t, const std::string& path, yw::Bytes& out);
    // 複数のファイルをまとめて書き、最後にコミットする。書き込みの前に必ずバックアップを取る
    bool writeFiles(const GameTitle& t, const std::vector<std::pair<std::string, yw::Bytes>>& files, std::string& err);

    // セーブ領域の全ファイルを SD にコピーする。成功すればバックアップのフォルダを返す
    bool backup(const GameTitle& t, const char* reason, std::string& outDir, std::string& err);
    std::vector<std::string> listBackups(const GameTitle& t);
    // バックアップから戻す (戻す前に今の状態もバックアップする)
    bool restore(const GameTitle& t, const std::string& backupDir, std::string& err);
    // バックアップを 1 つ消す (listBackups が返したフォルダ。このゲームのバックアップの中にある物だけ消せる)
    bool deleteBackup(const GameTitle& t, const std::string& backupDir, std::string& err);

    static std::string backupRoot(const GameTitle& t);
    // 最後に成功したバックアップのフォルダ (SD の中のパス。例: /3ds/YokaiEditor/backups/<タイトル ID>/<日時>_before-write)
    std::string lastBackupDir;
    // 進み具合の知らせ (ロード画面に出す)。設定しなければ何もしない
    std::function<void(const std::string&)> onProgress;

private:
    Result openSave(const GameTitle& t, FS_Archive& arch);
    FS_Archive sdmc_ = 0;
    bool amReady_ = false;
};

}  // namespace app
