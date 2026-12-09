// コード適用 (Yo-kai Editor 3 の「コードを適用」と同じ書式。仕様は Editor 3 付属の code_types.txt)。
// 処理は Yo-kai Editor B2 (MIT, (c) togenyan) の cybercode/ を Qt なしで移植したもの。
//
// 対応するコード:
//   0XYYYYYY 000000ZZ / 1XYYYYYY 0000ZZZZ / 2XYYYYYY ZZZZZZZZ   単純書き込み (X=8 でオフセット加算)
//   @0XXYYYYY … / @1 … / @2 …                                   セクション XX の中への書き込み
//   4XYYYYYY UZZZWWWW + SSSSSSSS TTTTTTTT                         ループ書き込み
//   70XYYYYY / 71 / 72                                            論理和
//   8XXXYYYY ZZZZZZZZ (+ 続きの行)                                検索してオフセットを設定
//   93000000 XXXXXXXX                                             オフセット減算
//   @section N                                                    オフセットをセクション N の先頭に
//   # で始まる行はコメント
#pragma once
#include <string>
#include <vector>

#include "ywcore/save.hpp"

namespace yw {

struct CheatResult {
    bool ok = true;
    int line = 0;               // エラーのあった行 (1 から)
    std::string message;        // 日本語のエラー文
    int applied = 0;            // 実行したコードの数
};

// 構文を確かめてから、全体を実行する (途中でエラーなら何も書き込まない)
CheatResult applyCheatCode(SaveBody& body, const std::string& text);

}  // namespace yw
