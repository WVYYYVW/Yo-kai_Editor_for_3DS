// 復号済みセーブの本体 (セクションの木) と、game*.yw の読み書き。
//
// 本体の形: 各セクション = 見出し 8 バイト {u32 0x????FFFE, u32 (サイズ << 8) | ID}、中身、末尾 4 バイト。
// 中身がさらにセクションを含むこともある (入れ子)。編集は (セクション ID, 中身の中での位置) で行う。
// セクションの長さは変えない (元のエディタと同じ制約)。
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ywcore/crypto.hpp"

namespace yw {

// YWB = 妖怪ウォッチバスターズ (赤猫団・白犬隊。月兎組のアップデート後は追加データの中のセーブ)
enum class Game { YW2, YW3, YWB };

struct Section {
    uint32_t id = 0;
    uint32_t size = 0;      // 中身のバイト数
    uint32_t offset = 0;    // 本体の中で中身が始まる位置 (見出しの直後)
    Section* parent = nullptr;
    std::vector<std::unique_ptr<Section>> children;
};

enum class LoadError { None, HeadDecrypt, Decrypt, YWLayer, Parse };
const char* describe(LoadError e);

class SaveBody {
public:
    // 復号済みの本体 (末尾の {CRC, 鍵} を除いたもの) を区切る
    bool parse(const Bytes& body);
    // 本体を書き出す。shuffle = true なら、ゲームと同じ並べ替えをしてから書き出す
    Bytes serialize(bool shuffle) const;

    const Section* find(uint32_t id) const;
    std::vector<const Section*> all() const;        // 木の順 (深さ優先)
    const Section* root() const { return root_.get(); }

    // 中身の読み書き。範囲外は 0 を返す / 書き込まない
    uint32_t read(uint32_t id, uint32_t off, int width) const;
    bool write(uint32_t id, uint32_t off, int width, uint32_t value);
    Bytes readBytes(uint32_t id, uint32_t off, uint32_t len) const;
    bool writeBytes(uint32_t id, uint32_t off, const Bytes& data);
    // 見出し・末尾を含むセクション全体 (並べ替えの種に使う)
    Bytes withHeaderFooter(uint32_t id) const;

    Bytes& raw() { return data_; }
    const Bytes& raw() const { return data_; }

    Game game = Game::YW2;

private:
    void reorder(std::vector<Section*>& order) const;
    Bytes data_;
    std::unique_ptr<Section> root_;
};

// game*.yw 1 つ分。暗号の情報 (鍵・nonce・YW 鍵・CRC) を保持し、同じ形で書き戻す
class SaveFile {
public:
    // game*.yw と head.yw (無ければ空) から開く。g の鍵を先に試し、合わなければもう一方のゲームの鍵も試す。
    // 開けたゲームの種類は body.game に入る (妖怪ウォッチ2・3・バスターズ)
    LoadError load(const Bytes& game, const Bytes& head, Game g = Game::YW2);
    // Yo-kai Editor 2 の「復号済みファイル」(.ywd) から開く
    LoadError loadDecrypted(const Bytes& ywd, Game g = Game::YW2);

    Bytes save() const;              // 暗号化した game*.yw
    Bytes saveDecrypted() const;     // .ywd 形式

    SaveBody body;
    bool usedFixedKey = false;

private:
    uint8_t key_[16] = {};
    uint8_t nonce_[12] = {};
    uint8_t ywTail_[8] = {};         // {CRC32, YW 鍵} (CRC は書き出し時に作り直す)
};

}  // namespace yw
