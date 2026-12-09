// 項目の編集のしくみ (画面に依存しない部分)。
//
// セーブの中の「一覧」(妖怪・どうぐ・そうび …) は、あるセクションの決まった位置から同じ大きさの
// 枠 (エントリ) が並んだもの。各枠の中の値を「フィールド」として定義し、画面はこの定義を見て
// 表示・入力を作る。Yo-kai Editor 3 の次の機能もここで扱う:
//   - 適用していない変更の強調表示 … PendingEdit が元の値と編集中の値を持つ
//   - 複数選択と一括編集          … 変更したフィールドだけを、選んだすべての枠に書き込む
//   - 項目の削除 (00 で埋める)     … clearEntry
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "ywcore/gamedata.hpp"
#include "ywcore/save.hpp"

namespace yw {

enum class FieldKind {
    Number,     // 数値 (min..max)
    Choice,     // 決まった選択肢 (choices)
    Table,      // データ表の ID (table)。妖怪・アイテムの種類など
    Flag,       // オン/オフ (1 ビット)
    Held,       // 妖怪の持ち物: 持たせた物の枠のキー (番号1 | 番号2 << 16)。画面では GameSpecs::heldSlots で選ぶ
    Text,       // 文字列 (textBytes バイト、末尾 0 埋め。sjis なら Shift_JIS、でなければ UTF-8)
};

struct Choice { long long value; std::string label; };

struct FieldDef {
    std::string key;            // プログラム内の名前
    std::string label;          // 画面に出す名前
    std::string help;           // 説明 (IV・EV など)
    FieldKind kind = FieldKind::Number;
    uint32_t offset = 0;        // 枠の先頭からの位置
    int width = 1;              // バイト数 (1/2/4)
    int shift = 0;              // ビットフィールドの位置
    int bits = 0;               // ビット数 (0 なら width いっぱい)
    bool isSigned = false;
    long long min = 0, max = 0;
    std::vector<Choice> choices;
    const DataTable* table = nullptr;
    int textBytes = 0;          // 終端の 0 を含めた最大バイト数
    bool sjis = false;          // 日本語版のセーブの文字列は Shift_JIS
    bool readOnly = false;
};

struct EntrySpec {
    std::string name;           // 「ともだち妖怪」など
    uint32_t section = 0;
    uint32_t start = 0;         // セクションの中で最初の枠が始まる位置
    uint32_t size = 0;          // 枠 1 つの大きさ
    uint32_t count = 0;         // 枠の数
    std::vector<FieldDef> fields;
    // 空きの枠か (既定: 枠全体が 0)
    std::function<bool(const Bytes&)> isEmpty;
};

// 1 つのフィールドの値を枠のバイト列から読む / 書く
long long readField(const Bytes& entry, const FieldDef& f);
void writeField(Bytes& entry, const FieldDef& f, long long value);
std::string readText(const Bytes& entry, const FieldDef& f);
void writeText(Bytes& entry, const FieldDef& f, const std::string& utf8);
// 画面に出す文字 (選択肢の名前や表の名前に直したもの)
std::string formatField(const Bytes& entry, const FieldDef& f);

// 枠の読み書き
Bytes readEntry(const SaveBody& body, const EntrySpec& spec, uint32_t index);
bool writeEntry(SaveBody& body, const EntrySpec& spec, uint32_t index, const Bytes& entry);
bool entryIsEmpty(const EntrySpec& spec, const Bytes& entry);
bool clearEntry(SaveBody& body, const EntrySpec& spec, uint32_t index);      // 00 で埋める
int firstEmpty(const SaveBody& body, const EntrySpec& spec);                 // 空きが無ければ -1

// 編集中の内容。元の値を覚えておき、どのフィールドを変えたかがわかる
class PendingEdit {
public:
    PendingEdit() = default;
    PendingEdit(const EntrySpec* spec, Bytes original);
    const Bytes& original() const { return original_; }
    const Bytes& current() const { return current_; }
    Bytes& current() { return current_; }
    void set(const FieldDef& f, long long v) { writeField(current_, f, v); }
    void setText(const FieldDef& f, const std::string& s) { writeText(current_, f, s); }
    bool changed(const FieldDef& f) const;       // このフィールドを変えたか (画面で強調する)
    bool anyChanged() const { return original_ != current_; }
    void revert() { current_ = original_; }
    // 変えたフィールドだけを、別の枠のバイト列に重ねる (一括編集)
    void applyChangedTo(Bytes& other) const;
private:
    const EntrySpec* spec_ = nullptr;
    Bytes original_, current_;
};

// 選んだ枠すべてに、変更したフィールドだけを書き込む。書き込んだ枠の数を返す
int applyToMany(SaveBody& body, const EntrySpec& spec, const PendingEdit& edit, const std::vector<uint32_t>& indices);

}  // namespace yw
