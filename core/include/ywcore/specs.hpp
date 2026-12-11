// ゲームごとのデータ表と編集項目の定義 (画面に依存しない)。
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ywcore/editor.hpp"
#include "ywcore/gamedata.hpp"
#include "ywcore/save.hpp"

namespace yw {

// ゲームごとのデータ表 (romfs/data/<game>/<name>.<lang>.tsv)
struct GameData {
    DataTable youkai, youkaiNum, soul, consume, equipment, important, creature, ai;
    DataTable item;          // どうぐ一覧で選べるもの = いきもの (creature) + どうぐ (consume)
    // 妖怪ウォッチ3 だけの表 (無いゲームでは空のまま)
    DataTable hackslash, bustersEquipment, bustersTreasure, map;
    DataTable flags;         // 妖怪ウォッチ3 の情報1 のフラグ一覧 (Editor 3 の flags.xml。id k = ビット k−1)
    DataTable bustersItem;   // バスターズのアイテムボックス・ポーチで選べるもの = hackslash + busters_equipment
    // 妖怪ウォッチバスターズだけの表 (data/ywb。無いゲームでは空のまま)
    DataTable technic, aura;
    DataTable battleEquip;   // バトル・そうびの一覧で選べるもの = battle + equipment
    DataTable techDefault;   // 妖怪 ID → わざの初期値 (name に "わざ1 わざ2 わざ3" の ID)
    bool busters = false;    // バスターズの表を読んだ
    // name → TSV の中身 を返す関数で読み込む (3DS では romfs、PC ではファイル)
    bool load(const std::function<std::string(const std::string& name)>& readTsv);
};

// 一覧に付けるツール (自動付番・IVを修正 など)
struct ListTool {
    std::string label;
    std::string description;                         // 実行前の確認に出す説明
    std::function<std::string(SaveBody&)> run;       // 戻り値: 結果のメッセージ
};

// 妖怪の持ち物 (妖怪の枠の offset に、持たせた物の枠のキー 番号1 | 番号2 << 16 が入る)
struct HeldSource {
    size_t list = 0;          // GameSpecs::lists の何番目の一覧から選ぶか
    uint32_t mark = 0;        // その一覧の枠で「持たせている」を表す 1 バイトの位置
    bool flag = false;        // true: 0/1 の印 (魂)。false: 持たせている数 (そうび。空き = 個数 − 持たせている数)
    uint32_t countAt = 0x08;  // 個数の位置 (flag でないとき)
    const DataTable* only = nullptr;  // あれば、この表にある種類だけを選べる (バスターズのバトル・そうびから そうびだけ)
};
struct HeldSlot {
    uint32_t offset = 0;      // 妖怪の枠の中の位置 (4 バイト)
    std::vector<HeldSource> sources;
};
struct HeldChoice {
    uint32_t key = 0;
    std::string label;        // 「彗星のうでわ (残り 4)」「ボー坊の魂 Lv10」など
    bool available = true;    // 持たせられるか (そうびが残っている / 魂をまだだれにも持たせていない)
};

struct GameSpecs {
    EntrySpec youkai;                    // ともだち妖怪
    std::vector<EntrySpec> lists;        // どうぐ・そうび・だいじなもの・魂 (メニューに並ぶ順)
    std::vector<uint16_t> listBase;      // lists ごとの番号1 の基準値 (自動付番用)
    std::vector<std::string> listGroup;  // lists ごとのメニューのまとまり (空ならメニューに直接出す)
    EntrySpec player;                    // プレイヤーの情報 (1 枠だけの一覧として扱う)
    std::vector<EntrySpec> playerExtra;
    // 図鑑 (妖怪大辞典): 図鑑番号 n (1〜) の 見た / ともだちになった
    std::function<bool(const SaveBody&, int number)> seen, befriended;
    std::function<void(SaveBody&, int number, bool seen, bool befriended)> setMedallium;
    // 新しい妖怪の枠を作る (ID を入れ、通し番号・並びを決める)
    std::function<bool(SaveBody&, uint32_t youkaiId, int& newIndex, std::string& err)> addYoukai;
    // 妖怪の枠を消す前に呼ぶ (並びのセクションから外す)
    std::function<void(SaveBody&, uint32_t index)> onClearYoukai;
    std::vector<ListTool> youkaiTools;
    // lists ごとのツール (自動付番のあとに並ぶ。足りない分は無し)
    std::vector<std::vector<ListTool>> listTools;
    // プレイヤーの画面のツール (一日一回イベントリセット など)
    std::vector<ListTool> playerTools;
    // 妖怪の枠の中で、そうび・魂の枠のキー (番号1 | 番号2 << 16) が入る位置すべて (持ち物の +0x20、
    // 妖怪ウォッチ2 では意味の分からない +0x24 も)。新しい枠の番号をこれらと重ねないため、複製で外すために使う
    std::vector<uint32_t> youkaiRefOffsets;
    // 妖怪の持ち物の場所 (FieldKind::Held の項目の offset ごと)
    std::vector<HeldSlot> heldSlots;
    // 妖怪を複製するとき、元の妖怪から写さない部分 (位置, 長さ)。番号1・番号2・入手番号など、1 体ごとに違うべき値
    std::vector<std::pair<uint32_t, uint32_t>> youkaiOwnBytes;
    bool japanese = true, shinuchi = true;
};

// 妖怪ウォッチ2 の定義を作る。d と s は呼び出し後も同じ場所にあること (関数が指し続ける)
void setupYw2Specs(const SaveBody& body, const GameData& d, GameSpecs& s);
// 妖怪ウォッチ3 の定義を作る (docs/spec_yw3_tabs.md)。条件は setupYw2Specs と同じ
void setupYw3Specs(const SaveBody& body, const GameData& d, GameSpecs& s);
// 妖怪ウォッチバスターズ (赤猫団・白犬隊・月兎組) の定義を作る (Yo-kai Editor Getto の解析と実セーブで確認)。
// 月兎組のアップデートの前と後で一覧の大きさが違うので、枠の数はセーブのセクションの大きさから決める
void setupYwbSpecs(const SaveBody& body, const GameData& d, GameSpecs& s);
// 一覧の自動付番 (ID が 0 でない枠に、番号1 = base + k、番号2 = k + 1)。振り直した数を返す
int autoNumber(SaveBody& b, const EntrySpec& s, uint16_t base);
// 表にあって一覧にまだ無い種類を、空きの枠に個数 1 で全部加える (いきもの全部)。加えた数を返す。
// 番号1 = 基準値 + 枠の位置 (重なるときは いちばん大きい番号1 + 1)、番号2 = いちばん大きい番号2 + 1 (画面の追加と同じ)
int addAllMissing(SaveBody& b, const EntrySpec& s, const DataTable& t, uint16_t base);
// 妖怪の持ち物 (FieldKind::Held)。offset は項目の位置
const HeldSlot* findHeldSlot(const GameSpecs& s, uint32_t offset);
// 持たせられる物の一覧 (持っている そうび・魂。持たせられない物も available = false で入れる)
std::vector<HeldChoice> heldChoices(const SaveBody& b, const GameSpecs& s, uint32_t offset);
// 一覧の index の枠に新しく加える物の 番号1・番号2 を e に書く (その項目が無い一覧では何もしない)。
// 番号1 = 基準値 + 枠の位置。ただし、同じ一覧の枠か妖怪の参照 (youkaiRefOffsets) が使っている番号1 なら、
// それらのいちばん大きい番号1 + 1。番号2 = 同じ一覧の枠と妖怪の参照の いちばん大きい番号2 + 1。
// (ゲームは番号1 を「枠の位置 + 1」にすることがあり、「基準値 + 空きの位置」だけでは前の枠と重なる。
//  重なった物を妖怪が持っていると、持ち物がどちらを指すか決まらず、ゲーム内でおかしくなっていた)
void assignNewKey(const SaveBody& b, const GameSpecs& s, const EntrySpec& list, uint32_t index, Bytes& e);
// 妖怪を複製する: addYoukai で同じ種類の新しい枠を作り (番号・入手番号・並びはそこで決まる)、
// youkaiOwnBytes を除いた中身を元の枠から写す。持ち物 (youkaiRefOffsets) は外す (同じ物を 2 体に持たせないため)
bool duplicateYoukai(SaveBody& b, const GameSpecs& s, uint32_t srcIndex, int& newIndex, std::string& err);
// 一覧の枠 (魂など) を複製する: 空きの枠に中身を写し、番号1・番号2 を assignNewKey で新しくし、
// 「妖怪に持たせている」印や数 (heldSlots の mark) は 0 にする
bool duplicateListEntry(SaveBody& b, const GameSpecs& s, const EntrySpec& list, uint32_t srcIndex, int& newIndex,
                        std::string& err);
// キーから名前 (見つからなければ「番号 n1-n2」)
std::string heldName(const SaveBody& b, const GameSpecs& s, uint32_t offset, uint32_t key);
// 妖怪 youkaiIndex に key の物を持たせる (0 なら外す)。前の物の「持たせている数 / 印」を戻し、新しい物に付ける
bool setHeld(SaveBody& b, const GameSpecs& s, uint32_t youkaiIndex, uint32_t offset, uint32_t key, std::string& err);

}  // namespace yw
