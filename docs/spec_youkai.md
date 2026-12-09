# Yo-kai Editor 2 の妖怪・大辞典・魂の読み書き仕様

対象は Yo-kai Editor 2 (yke2.exe, Qt5/MSVC, image base 0x400000)。逆コンパイル結果
(`yke2/decomp/functions/0x*.c`) と objdump (`yke2/yke2.objdump.txt`) を読んで確かめた。
`(0x423320)` のような表記は根拠にした関数のアドレス。

- **確認済み**: コード (擬似コードと逆アセンブル) で確かめた。
- **実データ確認**: 手元の真打 (JP) セーブ 24 個を復号して照らし合わせ、矛盾がなかった (§6)。
- **未確認**: コードからも実データからも決められなかった。

数値はすべて 16 進。セクション ID は Editor 2 の画面 (セクションツリー) では 10 進で出る
(例: 「セクション10」は ID 0x0a、「セクション19」は 0x13)。

---

## 0. 共通の読み書き (Tab / SaveManager)

### 0.1 オフセットの基準
- 各タブは `(セクション ID, セクション本体内のオフセット)` で読み書きする。
  セクションの本体開始位置 = ヘッダ 8 バイトの直後 (0x41f240 で `Section::offset = ヘッダ位置 + 8`、0x42fe10 が +0x28 に保存)。
- 実際のアドレスは `本体全体の先頭 + Section::offset (0x42ff10) + オフセット`。
- **範囲チェックはない**。セクションの長さを超えるオフセットでも、そのまま後ろのバイトを読み書きする
  (0x41def0 / 0x41e160 は `QDataStream::skipRawData(section_off + off)` するだけ)。再実装では範囲チェックを入れること。
- セクションが見つからない場合 (0x41eaa0 が 0 を返す) は、読みは 0、書きは何もしない。
- すべてリトルエンディアン (`QDataStream::setByteOrder(LittleEndian)`)。

| 処理 | 関数 (SaveManager) | Tab 側の薄いラッパー |
|---|---|---|
| u8 を読む | 0x41def0 | 0x421db0 |
| u16 を読む | 0x41dfc0 | 0x421dd0 |
| u32 を読む | 0x41e090 | 0x421df0 |
| u8 を書く | 0x41e160 | 0x421e10 |
| u16 を書く | 0x41e210 | 0x421e30 |
| u32 を書く | 0x41e2c0 | 0x421e50 |
| 文字列を読む | 0x41f8f0 | 0x421ed0 |
| 文字列を書く | 0x420850 | 0x421f20 |
| ビット列を読む | 0x41f7b0 | (直接呼ぶ) |
| ビット列を書く | 0x420280 | (直接呼ぶ) |
| セクション本体を丸ごと取得 | 0x41eb70 (長さ = ヘッダの size。引数 true ならヘッダ 8 + フッタ 4 込み) | — |

Tab のメンバ: +0x18 = セクション ID (u8)、+0x1c = SaveManager* (0x421e70。引数は `(mgr, parent, sectionId)`)。
ListTab のメンバ: +0x20 = 項目数、+0x24 = 番号1 の開始値 (num1Offset)、+0x28 = 1 項目のバイト数 (0x421fa0, 0x4223a0, 0x4223b0, 0x422390)。

### 0.2 文字列 (ニックネーム) の読み書き
```cpp
// 読み (0x41f8f0): maxBytes は呼び出し側が渡す (妖怪のニックネームは 0x17)
// 先頭から maxBytes バイトまでで最初の 0x00 の手前までを取り出し、文字コードで変換する
codec = (mgr->flags & 1) ? "Shift_JIS" : "UTF-8";
n = 0; while (n < maxBytes && buf[off + n] != 0) n++;
str = codec.toUnicode(buf + off, n);

// 書き (0x420850)
// 先頭から 1 文字ずつ増やして変換し、maxBytes バイトに収まる最長のものを採用する
best = "";
for (i = 1; i <= maxBytes; i++) {
    b = codec.fromUnicode(str.left(i));
    if (b.size() > maxBytes) break;
    best = b;
}
best.append('\0');
// best の長さ (最大 maxBytes+1 バイト) だけを上書きする。終端の後ろの古いバイトは消さない
replace(off, best.size(), best);
```
- 文字コードは SaveManager の flags (+0x1c) の bit0 で決まる (§1)。日本語版は Shift_JIS、海外版は UTF-8。
- **実データ確認**: 真打 JP セーブのニックネームは Shift_JIS (例: `83 75 83 93 …` = 「ブンプンまる」)。

### 0.3 ビット列 (大辞典で使う)
```cpp
// 読み (0x41f7b0): count 個以上のビットを、(count+7)/8 バイト読んで返す。各バイトは LSB が先
for (byte i = 0; i < (count + 7) / 8; i++)
    for (bit j = 0; j < 8; j++) v.push_back(buf[off + i] & (1 << j));

// 書き (0x420280): v の要素数を n として (n+7)/8 バイトを書く。
// n を超える位置のビットは 0 になる (元の値は残らない)
for (i = 0; i < (n + 7) / 8; i++) {
    d = 0;
    for (j = 0; j < 8; j++) if (i*8+j < n && v[i*8+j]) d |= 1 << j;
    write_u8(off + i, d);
}
```

### 0.4 XML データ表の読み込み (0x4243c0)
- 読む表: `youkaiNum, youkai, soul, important, equipment, consume, creature, ai`。
  パスは `:/data/data/%1.xml` (Qt リソース。言語別の `.ja.xml` 等は Qt のロケール付きリソースで切り替わる、と推測。**未確認**)。
- 各 `<item>` について `id` 属性を `toUInt(10)` した値をキー、それ以外の属性 (`index`, `name`) を文字列の表として持つ。
  `id` がない表 (youkaiNum) はキーが 0 になる。
- 項目は XML の並び順のまま一覧 (QList) に追加される (Editor 1 の GameData と同じ作り)。
- 日本語表と英語表で id と index の並びは同じ (youkai.xml と youkai.ja.xml の (id, index) 列が一致することを確認した)。

---

## 1. ゲームの種類・言語の判定 (0x420220)

ファイルを開いて復号・解析に成功した直後に呼ばれる (0x41b9e0 内、0x41bc08)。

```cpp
// SaveManager::flags (+0x1c)。bit0 = 日本語版 (Shift_JIS)、bit1 = 真打
void detectGame() {
    flags = 0;
    if (read_u8(section 0xf2, offset 0) == 4) {  // セクション 0xf2 がなければ 0 が読まれる
        flags = 3;                               // 真打 (日本語版扱い)
        return;
    }
    if (sectionBody(0x0b).size() == 0x1394)       // セクション 0x0b の本体長
        flags = 1;                               // 日本語版 (元祖・本家)
    // それ以外は 0 = 海外版 (UTF-8)
}
```
- 画面下の表示 (0x41b9e0): bit1 が立っていれば「真打 JP」、そうでなく bit0 なら「JP」、どちらもなければ「Non-JP」。
- **元祖と本家は区別しない**。flags が使われるのは文字コード (§0.2) と大辞典の位置 (§3) だけ
  (FUN_00421ec0 = flags 取得の呼び出し元は 0x41b9e0, 0x432d90 と SaveManager 内の文字列処理だけ)。
- **実データ確認**: 真打 JP セーブ 24 個はすべて `0xf2[0] == 4`、セクション 0x0b 長 0x1394 で flags = 3。
- **未確認**: 元祖・本家 (JP) のセーブでセクション 0x0b が本当に 0x1394 か、海外版でそれ以外になるか。
  海外版の真打相当 (Psychic Specters) で `0xf2[0] == 4` になると日本語版扱い (Shift_JIS) になってしまうかも未確認。

---

## 2. 妖怪タブ (YoukaiTab)

### 2.1 基本
| 項目 | 値 | 根拠 |
|---|---|---|
| セクション ID | **0x07** | MainWindow が `YoukaiTab(mgr, this, 7)` を作る (0x41a968–0x41a970) |
| 1 項目のバイト数 | **0x5c** | 0x422660 (`FUN_00422390(this, 0x5c)`) |
| 項目数 | **0x196 = 406** | 0x422660 (`FUN_004223a0(this, 0x196)`) |
| 先頭オフセット | **0x0** (項目 i は `0x5c * i`) | 0x423320, 0x423e00 |
| 番号1 の開始値 | **0** | 0x422660 (`FUN_004223b0(this, 0)`) |

- 406 × 0x5c = 0x91e8 で、真打セーブのセクション 7 の長さと一致する (**実データ確認**)。

### 2.2 項目の中身 (1 項目 0x5c バイト)
読み込み 0x423320、書き込み 0x423e00 (逆アセンブルで順序と幅を確認)。
画面の部品と範囲は YoukaiTabForm::setupUi 0x417d60、ラベルは retranslateUi 0x4151f0。

| オフセット | 幅 | 符号 | 内容 (UI ラベル) | 画面の部品と範囲 | 備考 |
|---|---|---|---|---|---|
| 0x00 | u16 | なし | 番号1 (NUM1) | num1SB 0–0xffff | |
| 0x02 | u16 | なし | 番号2 (NUM2) | num2SB 0–0xffff | |
| 0x04 | u32 | なし | 妖怪の種類 (TYPE_OF_YOKAI) | youkaiCB (youkai.xml) | `youkai.xml` の `id` 属性。コンボで未選択 (index < 0) なら書かない |
| 0x08 | 文字列 | — | ニックネーム (NICKNAME) | nicknameEdit (長さ制限なし) | 読み書きとも最大 0x17 バイト + 終端 0x00。§0.2 |
| 0x20 | u32 | — | 持ち物: 持たせた そうび か 魂 の枠のキー (番号1 \| 番号2 << 16)。0 = なし | — | 実機で確かめた (2026-12-09): ヨミテングに彗星のうでわ → +0x20 = そうびのキー、そうびの +0x0C (持たせている数) が 1 増える。ワンダーニャンにボー坊の魂 → +0x20 = 魂のキー、魂の +0x0B が 1。エディタで同じ操作をした結果が、ゲームのセーブと中身のセクションで一致 |
| 0x24 | u32 | — | 一部の妖怪で魂のキーが入る (+0x20 と同じ魂のことが多い) | — | **未確認** |
| 0x28 / 0x2c / 0x30 | 4 × 3 | — | 技の記録: こうげき / ようじゅつ / ひっさつわざ (順は推定) | — | +0 u8 次のレベルまでの残り (レベル 10 では 0)、+1 0、+2 u8 レベル 1–10、+3 ふつうは 8。実セーブ 24 個・約 5,000 体で確かめた。Editor 2 で加えた妖怪は 4 バイトとも 0 |
| 0x34 | u32 | なし | 現在のレベルでの経験値 (EXP_AT_THIS_LEVEL) | expSB 0–999999 | |
| 0x38–0x3b | — | — | (未使用) | — | **未確認** |
| 0x3c | u32 | なし | ID (ID) = 持ち主の ID | IDEdit (16 進 8 桁、入力マスク `HHHHHHHH`) | 表示は `QString::number(v, 16)` (小文字、ゼロ埋めなし)、書きは `toUInt(16)` |
| 0x40 | u8 | なし | IV: HP | IV_HPSB 0–0x50 (80) | IV の HP は「点数 × 2」で入る (§2.6) |
| 0x41 | u8 | なし | IV: ちから (STR) | IV_StrSB 0–0x28 (40) | |
| 0x42 | u8 | なし | IV: ようりょく (SPR) | IV_SprSB 0–0x28 | |
| 0x43 | u8 | なし | IV: まもり (DEF) | IV_DefSB 0–0x28 | |
| 0x44 | u8 | なし | IV: すばやさ (SPD) | IV_SpdSB 0–0x28 | |
| 0x45 | u8 | なし | EV: HP | CB_HPSB 0–0x7f (127) | 部品名は CB_、グループの見出しは「EV」 |
| 0x46 | u8 | なし | EV: STR | CB_StrSB 0–0x7f | |
| 0x47 | u8 | なし | EV: SPR | CB_SprSB 0–0x7f | |
| 0x48 | u8 | なし | EV: DEF | CB_DefSB 0–0x7f | |
| 0x49 | u8 | なし | EV: SPD | CB_SpdSB 0–0x7f | |
| 0x4a | s8 | **あり** | スポーツクラブ: HP | SC_HPSB −10–25 | 下の注意を参照 |
| 0x4b | s8 | あり | スポーツクラブ: STR | SC_StrSB −10–25 | |
| 0x4c | s8 | あり | スポーツクラブ: SPR | SC_SprSB −10–25 | |
| 0x4d | s8 | あり | スポーツクラブ: DEF | SC_DefSB −10–25 | |
| 0x4e | s8 | あり | スポーツクラブ: SPD | SC_SpdSB −10–25 | |
| 0x4f | u8 | なし | レベル (LEVEL) | levelSB 0–99 | setMinimum(0) だけで最大は QSpinBox 既定の 99 |
| 0x50–0x51 | — | — | (未使用) | — | **未確認** |
| 0x52 | u16 | — | 入手の通し番号 (大きいほど新しい) | — | 最後に配った番号はセクション 9 の +0x12 (u16)。実セーブ 20 個で、どの妖怪もこれ以下 (逃がした分だけ飛ぶ)。妖怪を加えるときは、ここを 1 進めて新しい妖怪に入れる |
| 0x54 | u8 | — | 上位 4 ビット = さぼり度 (LOAF)、下位 4 ビット = せいかく (AI) | loafSB 0–0xf / AICB (ai.xml) | せいかくは `ai.xml` の `id` (1–12) |
| 0x55–0x5b | — | — | (未使用) | — | **未確認** |

- IV_A / IV_B_1 / IV_B_2 という分け方 (Editor 1 の 0x45–0x49 を 4 ビットずつに割る形) は **Editor 2 にはない**。
  Editor 2 では 0x45–0x49 はそのまま 1 バイトずつの EV として扱う。
- 技 (こうげき・ようじゅつ・ひっさつわざ) のレベル、現在 HP などの欄は Editor 2 にない。
  セーブ上の位置は **未確認** (下の §6.3 に生データの観察だけ記す)。

#### 読み込み (0x423320) の手順
```cpp
e = 0x5c * row;
num1 = u16(e+0x00); num2 = u16(e+0x02); id = u32(e+0x04);
nick = readString(e+0x08, 0x17);
exp = u32(e+0x34); ownerId = u32(e+0x3c);
iv[5] = u8(e+0x40..0x44); ev[5] = u8(e+0x45..0x49); sc[5] = u8(e+0x4a..0x4e);  // ★符号なしで読む
level = u8(e+0x4f);
loaf = u8(e+0x54) >> 4; ai = u8(e+0x54) & 0xf;
youkaiCB = findData(id);   // 見つからなければ未選択 (-1)
AICB = findData(ai);       // 1–12 以外なら未選択
```
- **注意 (Editor 2 の不具合)**: スポーツクラブの値は `movzbl` で符号なしとして読み、
  そのまま −10–25 のスピンボックスに入れる。QSpinBox は範囲外を最大値に丸めるので、
  負の値 (0xf6 = −10 など) は「25」と表示され、そのまま「適用」すると 0x19 で上書きされてしまう。
  書き込みは `(char)value` なので負の値は 2 の補数で正しく書ける。
  **実データ確認**: 実セーブには 0xf6 (−10) などが入っている (例: 0x4a–0x4e = `00 00 00 19 f6`)。
  → 再実装では **s8 として読む** こと。
- 同様に、経験値 > 999999、レベル > 99 の値も表示時に丸められ、適用でその値が書き戻される。

#### 書き込み (0x423e00) の手順
「適用」ボタンは現在の行に writeItemAt を呼ぶ (vtable +0xc0 = 0x42eab0 → +0xc4 = 0x423e00)。
画面の全項目をまとめて書く (変更していない項目も書く)。
```cpp
e = 0x5c * row;
w16(e+0x00, num1SB); w16(e+0x02, num2SB);
if (youkaiCB.currentIndex() >= 0) w32(e+0x04, youkaiCB.currentData());
b = u8(e+0x54);
if (AICB.currentIndex() >= 0) b = (b & 0xf0) | (AICB.currentData() & 0xf);
w8(e+0x54, (loafSB << 4) | (b & 0x0f));
writeString(e+0x08, nicknameEdit.text(), 0x17);
w32(e+0x34, expSB);
w32(e+0x3c, IDEdit.text().toUInt(nullptr, 16));
w8(e+0x40..0x44, IV); w8(e+0x45..0x49, EV); w8(e+0x4a..0x4e, (char)SC); w8(e+0x4f, levelSB);
loadItemAt(row);                 // 読み直し
// 一覧の文字を更新 (未知の id なら "(UNKNOWN)")
```

### 2.3 一覧の表示と「空き」の判定
- 一覧 (0x423920): 項目ごとに `u32(0x5c*i + 4)` を youkaiCB で探し、
  見つからなければ「(不明)」(`(UNKNOWN)`)、見つかればコンボの文字列から先頭 4 文字を除いたもの (= 名前) を出す。
- youkaiCB の文字列は `"%1 %2"` = `youkai.xml` の `index` を 10 進 3 桁ゼロ埋め + 空白 + `name` (0x422660)。
  コンボのデータ (findData のキー) は `id` (u32)。
- 「空き」の扱い:
  - 自動付番 (§2.4) は **id (0x04) が 0 なら空き** として飛ばす。
  - IDを修正・IVを修正 (§2.5, §2.6) は **id が youkai.xml にあるもの** だけを対象にする。
  - 「妖怪一覧更新」(§2.7) は空きも含めて全 406 項目を対象にする。

### 2.4 自動付番 (ListTab::automaticNumbering, 0x422160)
確認ダイアログ (AUTOMATIC_NUMBERING_WARNING) で OK のとき:
```cpp
writeCurrentItem();              // 先に現在の行を適用
k = 0;
for (i = 0; i < itemsCount; i++) {                    // 406
    if (u32(itemSize*i + 4) != 0) {                   // id が 0 でない
        w16(itemSize*i + 0, num1Offset + k);           // 妖怪は num1Offset = 0 → 番号1 = k
        w16(itemSize*i + 2, k + 1);                    // 番号2 = k + 1
        k++;
    }
}
update();
```
- 空き項目の番号は変えない。セクション 7 だけが変わる。
- **実データ確認**: ゲームが作った項目も 番号1 = i、番号2 = i+1 の並び (例: 先頭 `00 00 01 00`, 次 `01 00 02 00`)。

### 2.5 「IDを修正」(FIX_ID → スロット updateID, 0x423ae0)
確認ダイアログ (FIX_ID_WARNING) で OK のとき:
```cpp
writeCurrentItem();
myId = read_u32(section 0x14, offset 0x0);            // 自分の ID
for (i = 0; i < 406; i++) {
    id = u32(sec7, 0x5c*i + 0x04);
    if (youkaiCB.findData(id) >= 0)                     // youkai.xml にある妖怪だけ
        w32(sec7, 0x5c*i + 0x3c, myId);
}
update();
```
- 変わるのはセクション 7 の各項目 +0x3c の u32 だけ。
- 引数の順 (オフセット 0、セクション 0x14) は逆アセンブルの `push $0x14; push $0x0` で確認。
- **実データ確認**: 真打セーブのほとんどで、全項目の +0x3c がセクション 0x14 の先頭 u32 と一致
  (他人から来た妖怪がいるセーブでは一致しない項目がある)。

### 2.6 「IVを修正」(FIX_IV → スロット fixIVs, 0x423080)
確認ダイアログ (FIX_IV_WARNING) で OK のとき:
```cpp
writeCurrentItem();
qsrand(QTime::currentTime().msec());
for (i = 0; i < 406; i++) {
    e = 0x5c*i;
    if (youkaiCB.findData(u32(e+4)) < 0) continue;     // 未知の妖怪は飛ばす
    hp = u8(e+0x40); s = u8(e+0x41); p = u8(e+0x42); d = u8(e+0x43); v = u8(e+0x44);
    bool ok = (hp & 1) == 0 && (uint8_t)((hp >> 1) + s + p + d + v) == 40;   // 8 ビットで加算
    if (ok) continue;
    int pt[5] = {0};
    for (n = 0; n < 40; n++) pt[qrand() % 5]++;        // 40 点を 5 つに無作為に配る
    w8(e+0x40, pt[0] * 2);   // HP は 2 倍で入れる
    w8(e+0x41, pt[1]); w8(e+0x42, pt[2]); w8(e+0x43, pt[3]); w8(e+0x44, pt[4]);
}
update();
```
- 正しい IV の条件: HP バイトが偶数で、`HP/2 + STR + SPR + DEF + SPD == 40`。
- **実データ確認**: 真打セーブの登録済み妖怪のほぼ全部がこの条件を満たす (反する項目は数個のみ)。

### 2.7 「妖怪一覧更新」(UPDATE_INDEX → スロット updateYoukaiCount, 0x423c40)
確認ダイアログ (UPDATE_YO-KAI_INDEX_WARNING。文中の「セクション10」= ID 0x0a) で OK のとき:
```cpp
writeCurrentItem();
for (i = 0; i < 406; i++) {
    v = read_u32(sec7, 0x5c*i + 0);                    // = 番号1 | (番号2 << 16)
    write_u32(section 0x0a, 4*i, v);
}
update();
```
- セクション 0x0a の本体 0x658 = 406 × 4 バイトを全部書き換える。空き項目 (番号が 0) は 0 になる。
- 引数の順 (値、オフセット 4*i、セクション 0x0a) は逆アセンブルの `push $0xa; push ecx(=4*i); push eax(=値)` で確認。
- **実データ確認 (参考)**: ゲームが書いたセクション 0x0a は、0 でない値の集合 = 使用中の項目の (番号1 | 番号2<<16) の集合だが、
  並びはスロット順ではない (例: 先頭が 0x70006、その後に 0 が並ぶ)。
  ゲームでの並び順の意味は **未確認**。この操作はゲーム側の並びをスロット順に置き換える。

### 2.8 その他のボタンと接続
- 一覧の行が変わる → loadItemAt (0x423320)。「リセット」→ loadCurrentItem (0x42e7e0)。「適用」→ writeCurrentItem (0x42eab0)。
- 妖怪タブ独自のボタン: ui+0x118 youkaiNumApplyB「妖怪一覧更新」→ updateYoukaiCount、
  ui+0x11c updateIDButton「IDを修正」→ updateID、ui+0x120 fixIVButton「IVを修正」→ fixIVs (0x422660 の connect、moc 0x433460)。

---

## 3. 妖怪大辞典 (MedalliumTab)

### 3.1 基本
- セクション ID **0x01** (MainWindow が `MedalliumTab(mgr, this, 1)` を作る。0x41aae1–0x41aae9)。セクション 1 の本体長は 0x650。
- 3 つのチェック一覧 (YoukaiCheckList) を持つ。それぞれ (セクション 1, 開始オフセット) のビット列。
- 一覧の項目は `youkaiNum.xml` の全項目 (448 個) を XML の順に並べたもの (0x4310a0)。
  表示は `"%1 %2"` = `index` を 3 桁ゼロ埋め + `name`。

### 3.2 開始オフセット (update, 0x432d90)
コンストラクタ (0x431760) では仮に 0x408 / 0x448 / 0x5e8 を入れるが、
ファイルを読むたびに呼ばれる update() が flags (§1) を見て次の値に上書きする (0x431680 = オフセット設定)。

| flags の bit1 | 1 つ目の一覧 | 2 つ目の一覧 | 3 つ目の一覧 |
|---|---|---|---|
| 0 (元祖・本家・海外版) | 0x400「見つけた」(SEEN) | 0x440「ともだちになった (元祖)」(BEFRIENDED_BS) | 0x5ec「ともだちになった (本家)」(BEFRIENDED_FS) |
| 1 (真打) | 0x408「見つけた」(SEEN) | 0x448「ともだちになった」(BEFRIENDED) | 0x4c8「妖怪レンズ」(YO-KAI_CAM) |

- 「適用」(apply, 0x431d80) は 3 つの一覧を、直前の update() で決まったオフセットに書く。
- **実データ確認 (真打のみ)**: 完全クリアに近い真打セーブでは 0x408 / 0x448 / 0x4c8 の 3 か所とも 448 ビットすべてが 1、
  ビット 0 と 449 以降は 0。元祖・本家の位置 (0x400 / 0x440 / 0x5ec) は手元にセーブがなく **未確認** (コード上はこの値)。

### 3.3 ビット番号の決め方
- 読み (0x431690): `readBoolVector(offset, 項目数 + 1)` = 449 ビット → (449+7)/8 = **0x39 (57) バイト** を読む。
  一覧の i 番目 (0 始まり) のチェック = ビット **i+1** (ビット 0 は使わない)。
- 書き (0x4314a0): 先頭に false を 1 つ入れ、続けて 448 項目のチェック状態を並べた 449 要素を writeBoolVector で書く。
  → 57 バイトを丸ごと書き、**ビット 0 と、ビット 449–455 (57 バイト目の bit1–7) は常に 0 になる**。
- youkaiNum.xml の `index` は 1–448 の連番で、並び順と一致する。したがって
  ```cpp
  // index = youkaiNum.xml の index 属性 (1–448)
  byte_off = start + index / 8;
  bit      = index % 8;          // LSB が先
  ```
- 「全てチェック」「全て外す」は画面の状態を変えるだけで、「適用」で初めて書かれる (0x431590, 0x431640)。

---

## 4. 魂タブ (SoulTab)

### 4.1 基本
| 項目 | 値 | 根拠 |
|---|---|---|
| セクション ID | **0x13** | MainWindow が `SoulTab(mgr, this, 0x13)` を作る (0x41aab2–0x41aaba) |
| 1 項目のバイト数 | **0x0c** | 0x4307c0 (`FUN_00422390(this, 0xc)`) |
| 項目数 | **100** | 0x4307c0 (`FUN_004223a0(this, 100)`) |
| 先頭オフセット | **0x0** (項目 i は `0xc * i`) | 0x430bb0, 0x430e60 |
| 番号1 の開始値 | **0x3000** | 0x4307c0 (`FUN_004223b0(this, 0x3000)`) |

- 100 × 0xc = 0x4b0 で、真打セーブのセクション 0x13 (セクション 3 の子) の長さと一致する (**実データ確認**)。

### 4.2 項目の中身 (1 項目 0x0c バイト)
読み込み 0x430bb0 (逆アセンブルで確認)、書き込み 0x430e60、画面は SoulTabForm::setupUi 0x417570 / retranslateUi 0x415050。

| オフセット | 幅 | 内容 (UI ラベル) | 画面の部品と範囲 | 備考 |
|---|---|---|---|---|
| 0x00 | u16 | 番号1 (NUM1) | num1SB 0–0xffff | |
| 0x02 | u16 | 番号2 (NUM2) | num2SB 0–0xffff | |
| 0x04 | u32 | 種類 (TYPE) | itemCB (soul.xml) | `soul.xml` の `id`。表示は `name` だけ。未選択なら書かない |
| 0x08 | u16 | 経験値 (EXP_POINT) | expSB 0–0xffff | |
| 0x0a | u16 | レベル (LEVEL) | levelSB 0–10 | 下の注意を参照 |

```cpp
// 読み (0x430bb0)
e = 0xc*row; num1 = u16(e); num2 = u16(e+2); id = u32(e+4); exp = u16(e+8); level = u16(e+0xa);
// 書き (0x430e60)
w16(e, num1SB); w16(e+2, num2SB);
if (itemCB.currentIndex() >= 0) w32(e+4, itemCB.currentData());
w16(e+8, expSB); w16(e+0xa, levelSB);
```
- **注意 (Editor 2 の不具合の可能性)**: 実セーブの +0x0a の u16 は 0x0001, 0x000a, 0x0101, 0x010a の 4 種類だけだった。
  下位バイトがレベル (1–10)、上位バイトが別の 0/1 の値 (意味は **未確認**) と考えられる。
  Editor 2 は u16 として読み、最大 10 のスピンボックスに入れるので、0x0101 は 10 と表示され、
  「適用」すると 0x000a が書かれて上位バイトが消える (レベルも 10 に変わる)。
  → 再実装では **+0x0a を u8 のレベル、+0x0b を別の値として保つ** ことを推奨 (+0x0b の意味は未確認)。
- 実セーブの +0x08 (経験値) はすべて 0 だった (意味は未確認)。

### 4.3 一覧・空き・自動付番
- 一覧 (0x430d10): `u32(0xc*i + 4)` を itemCB で探し、なければ「(不明)」、あれば名前。
  妖怪タブと違い、毎回 1 行目を選び直す。
- 自動付番は ListTab 共通の 0x422160 (§2.4) で、id (0x04) が 0 でない項目に
  **番号1 = 0x3000 + k、番号2 = k + 1** を付ける。
- **実データ確認**: ゲームが作った魂も 番号1 = 0x3000 + i、番号2 = i + 1 の並び
  (途中で欠番があるセーブもある)。

---

## 5. 定数のまとめ (再実装用)

```cpp
// 妖怪 (セクション 0x07)
constexpr uint8_t  YOUKAI_SECTION   = 0x07;
constexpr int      YOUKAI_SIZE      = 0x5c;
constexpr int      YOUKAI_COUNT     = 406;      // 0x196
constexpr int      YOUKAI_NICK_MAX  = 0x17;     // 終端 0x00 を除く最大バイト数
// 妖怪一覧 (セクション 0x0a) : u32 × 406 = 番号1 | 番号2 << 16
constexpr uint8_t  YOUKAI_INDEX_SECTION = 0x0a;
// 自分の ID (セクション 0x14 の先頭 u32)
constexpr uint8_t  PLAYER_ID_SECTION = 0x14;
constexpr int      PLAYER_ID_OFFSET  = 0x0;
// 大辞典 (セクション 0x01)
constexpr uint8_t  MEDAL_SECTION    = 0x01;
constexpr int      MEDAL_BYTES      = 0x39;     // 57 バイト (ビット 1–448)
constexpr int      MEDAL_SHINUCHI[3] = {0x408, 0x448, 0x4c8};  // 見つけた / ともだち / 妖怪レンズ
constexpr int      MEDAL_OTHER[3]    = {0x400, 0x440, 0x5ec};  // 見つけた / ともだち(元祖) / ともだち(本家)
// 魂 (セクション 0x13)
constexpr uint8_t  SOUL_SECTION     = 0x13;
constexpr int      SOUL_SIZE        = 0x0c;
constexpr int      SOUL_COUNT       = 100;
constexpr uint16_t SOUL_NUM1_BASE   = 0x3000;
// 判定
// flags = (u8(0xf2,0)==4) ? 3 : (len(0x0b)==0x1394 ? 1 : 0); bit0 = Shift_JIS, bit1 = 真打
```

参考: MainWindow が作る他のタブのセクション ID (0x41a970–0x41aae9): どうぐ 0x04 (0x42d790)、そうび 0x05 (0x42e210)、
だいじなもの 0x06 (0x42ed10)、Section1Tab 0x01 (0x42f590)、Section9Tab 0x09 (0x42ff40)。

---

## 6. 実セーブでの照合

手元の真打 (JP) セーブ 24 個 (`scratchpad/saves/*/game*.yw`) を `tools/yw2save.py` で復号し、
Editor 2 の 0x41f240 と同じ手順でセクションに分けて確かめた。

### 6.1 一致したこと
- 全セーブで flags = 3 (セクション 0xf2 の先頭が 4)、セクション 0x0b 長 0x1394、セクション 7 長 0x91e8、0x0a 長 0x658、0x13 長 0x4b0。
- 妖怪の +0x04 は、0 以外すべて youkai.xml の id にある。
- 妖怪の +0x54 の下位 4 ビットは 1–12 (ai.xml の id と一致)。
- 妖怪のレベル (+0x4f) の最大は 99 (0x63)。
- スポーツクラブ (+0x4a–0x4e) には 0xf6 (−10)〜0x19 (25) が入っている → 符号付き。
- IV の条件 (§2.6) は登録済み妖怪のほぼ全部で成立。
- 妖怪の +0x3c は多くのセーブで全項目がセクション 0x14 の先頭 u32 と一致。
- ニックネームは Shift_JIS、終端 0x00。名前の付いた 55 項目で最長 16 バイト、+0x1f は常に 0。
- 魂の +0x04 は 0 以外すべて soul.xml の id にある。
- 大辞典の 3 か所 (0x408 / 0x448 / 0x4c8) はビット 0 と 449 以降が常に 0。

### 6.2 コードどおりでないもの・注意
- セクション 0x0a の並びはスロット順ではない (§2.7)。
- 魂の +0x0a の上位バイト (§4.2)。

### 6.3 Editor 2 が触らない領域の観察 (参考。すべて未確認)
真打セーブの登録済み妖怪では次のような値が入っていた。意味は決めていない。
- +0x28, +0x2c, +0x30: 3 つとも `00 00 0a 08` → 技 3 つの記録 (§2 の表。0x0a = レベル 10)
- +0x38: u16 (0x0228, 0x0216 など。値は項目ごとに違う) と u16 (0x00a2 など)
- +0x50–0x53, +0x55–0x5b: 項目ごとに違う値

---

## 7. 未確認の事項
1. 元祖・本家 (JP) と海外版で、§1 の判定どおりの flags になるか (手元に真打以外のセーブがない)。
2. 元祖・本家の大辞典の位置 0x400 / 0x440 / 0x5ec が正しいか (コード上の値のみ)。
3. 元祖・本家・海外版でも妖怪セクション 7 が 406 × 0x5c、魂セクション 0x13 が 100 × 0xc か。
   Editor 2 はゲームの種類で変えていない (flags を見るのは大辞典と文字コードだけ) が、実データでは未確認。
4. 妖怪の項目の 0x20–0x27, 0x38–0x3b, 0x50–0x51, 0x55–0x5b の意味 (現在 HP など)。技の記録 (0x28–0x33) の 3 つの順 (こうげき・ようじゅつ・ひっさつわざ) はゲームの画面で未確認。
5. セクション 0x0a の並び順の意味と、「妖怪一覧更新」がゲーム側の並びを崩してよいか。
6. 魂の +0x08 (経験値とされる) と +0x0b (上位バイト) の意味。
7. ニックネームのゲーム側の最大文字数 (Editor 2 は 23 バイトまで許す)。
8. XML の言語別ファイル (.ja.xml など) の切り替え方法 (id と index は言語によらず同じなので、再実装には影響しない)。

## 8. 再実装での推奨
- 範囲チェックを入れる (Editor 2 にはない)。
- スポーツクラブは s8 で読み書きする。
- 魂のレベルは +0x0a の 1 バイトだけを書き、+0x0b は元の値を保つ。
- 画面で変えた項目だけを書く (Editor 2 は全項目を書くので、範囲外の値が丸められて書き戻される)。
- ニックネームを書くときは、終端より後ろを 0 で埋めるかどうかを決める (Editor 2 は埋めない)。
  3DS 側では Shift_JIS ⇔ UTF-16 の変換表が必要 (日本語版のとき)。
- 大辞典はビット 0 と 449 以降を 0 にする Editor 2 の動きに合わせるか、元の値を保つかを決める
  (実セーブでは元々 0 なので結果は同じ)。
