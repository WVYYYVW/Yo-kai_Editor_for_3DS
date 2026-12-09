// 妖怪・アイテムなどのデータ表と、一覧の並べ替え・検索。
// 表は tools/convert_data.py が Editor 2 の XML から作る TSV ("id<TAB>index<TAB>name")。
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace yw {

struct DataEntry {
    uint32_t id = 0;        // セーブに書かれる値 (妖怪 ID・アイテム ID など)
    int index = -1;         // 図鑑番号など (表に無ければ -1)
    std::string name;
    std::string sortKey;    // 並べ替え用 (カタカナをひらがなに、全角英数を半角に、小書きを並字に)
};

class DataTable {
public:
    bool loadTsv(const std::string& text);
    const DataEntry* byId(uint32_t id) const;
    const DataEntry* byIndex(int index) const;
    const std::vector<DataEntry>& entries() const { return rows_; }
    std::string nameOf(uint32_t id) const;      // 表に無い ID は "(不明 0x…)"
private:
    std::vector<DataEntry> rows_;
    std::map<uint32_t, size_t> byId_;
    std::map<int, size_t> byIndex_;
};

// 検索・並べ替えのための文字列の正規化 (UTF-8)
std::string normalizeForSort(const std::string& utf8);
// 部分一致検索 (正規化してから比べるので、ひらがな/カタカナ・全角/半角を区別しない)
bool matchesQuery(const std::string& name, const std::string& query);

// ---- 一覧の並べ替え -----------------------------------------------------------
// 画面の一覧は「行」の集まり。行ごとに並べ替えに使える値を持たせ、どのキーでも並べ替えられるようにする

enum class SortKey {
    SaveOrder,      // セーブに入っている順 (ゲーム内の順)
    Number,         // 図鑑番号・表の番号
    Name,           // 名前 (五十音順。漢字は読みが無いため、かなの後ろに文字コード順)
    Id,             // ID の値
    Count,          // 所持数
    Level,          // レベル
    Value,          // その他の数値 (画面ごとに意味を決める。例: 攻撃力)
};
const char* sortKeyLabel(SortKey k);

struct ListRow {
    int saveIndex = 0;      // セーブ内での位置 (行の識別にも使う)
    int number = -1;
    uint32_t id = 0;
    std::string name;
    std::string sortKey;
    long long count = 0, level = 0, value = 0;
    bool empty = false;     // 空きの枠
    bool flagged = false;   // 画面ごとの目印 (例: 持っている・図鑑で見た)
};

struct ListQuery {
    SortKey key = SortKey::SaveOrder;
    bool descending = false;
    std::string text;           // 名前の部分一致
    bool hideEmpty = false;     // 空きの枠を隠す
    int flaggedOnly = 0;        // 0: すべて, 1: 目印ありのみ, -1: 目印なしのみ
};

// 条件に合う行の添字を、並べ替えた順で返す。同じ値どうしは元の順を保つ (安定ソート)
std::vector<int> applyQuery(const std::vector<ListRow>& rows, const ListQuery& q);

}  // namespace yw
