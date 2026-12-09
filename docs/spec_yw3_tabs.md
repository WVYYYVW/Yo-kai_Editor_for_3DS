# Yo-kai Editor 3 の編集タブ仕様 (妖怪ウォッチ3 スキヤキ)

対象は Yo-kai Editor 3 0.7.1 (`Yo-kai Editor 3.exe`、sha256 `e6bfe9a7…2ba32`、Qt5/MSVC、image base 0x400000)。
セーブの暗号・セクション木は `spec_yw3_save.md` に書いた。この文書は **どのタブがどのセクションのどのバイトを読み書きするか** をまとめる。

根拠:
- Ghidra 逆コンパイル `yke3/decomp/functions/0x*.c` と objdump `yke3/yke3.objdump.txt`。`(0x427160)` は根拠にした関数のアドレス。
  Ghidra は thiscall の引数を落とすことがあるので、コンストラクタの引数は逆アセンブルの push で確かめた (§2)。
- 画面部品の名前 (objectName) と範囲 (setMinimum/setMaximum) は exe の .rdata の QStaticString を読んで setupUi から取り出した。
  ラベル (翻訳キー) は retranslateUi から。日本語は `yke3/ui_ja.tsv`。
- 実データ: JP スキヤキのセーブ 3 個 (`scratchpad/yw3_dec/{1,2,3}.bin`) を `tools/yw3save.py` で解析して照合した (§16)。
- クラス構成は Yo-kai Editor B2 (MIT, `yke2/ref/Yo-kai_Editor_B2/src`) とほぼ同じ。**数値はすべて Editor 3 の exe から取った**。

表記: 数値は 16 進。「セクション 0x07」の id は `spec_yw3_save.md` §5.2 の木の id。オフセットはセクション本体 (ヘッダ 8 バイトの直後) からの位置。
すべてリトルエンディアン。

- **確認済み** = コードで確かめた。**実データ確認** = 実セーブ 3 個で矛盾なし。**未確認** = どちらでも決められない。

---

## 0. 結論 (一覧)

| 画面のグループ | タブ (表示) | クラス (ctor) | セクション | 1 項目 × 個数 | 番号1 の基点 | 種類の表 |
|---|---|---|---|---|---|---|
| 共通 | 妖怪 | YoukaiTab (0x427160) | 0x07 | 0x54 × 656 (0x290) | 0x0000 | youkai.xml |
| 共通 | 情報1 | Section1Tab (0x434bd0) | 0x01 | — | — | flags.xml, trophy.json |
| 共通 | 情報2 | Section242Tab (0x438fe0) | 0xF2 (+ 0x02) | — | — | map.xml |
| 共通 | ガシャ | GashaTab (0x43bc50) | 0x0E | 16 × 72 (乱数の状態) | — | gashaData.json |
| 男主人公 | どうぐ | ItemTab (0x433290) | 0x04 | 0x0C × **618** (0x26A。セクションは 620 個分) | 0x0000 | creature.xml + consume.xml |
| 男主人公 | そうび | EquipmentTab (0x433e20) | 0x05 | 0x0C × 110 (0x6E) | 0x1000 | equipment.xml |
| 男主人公 | 魂 | SoulTab (0x437150) | 0x13 | 0x0C × 100 | 0x3000 | soul.xml |
| 男主人公 | だいじなもの | ImportantTab (0x434670) | 0x06 | 0x08 × 240 (0xF0) | 0x2000 | important.xml |
| 男主人公 | 妖怪大辞典 | MedaliumTab (0x4377d0) | 0x01 (0x774 / 0x7F4) | ビット列 | — | youkaiNum.xml |
| 男主人公 | ゾンビナイト | HackSlashTab (0x43b580) | 0x27 | 0x0C × 48 (0x30) | 0x4000 | hackslash.xml |
| 男主人公 | 情報 | Section9Tab (0x436570) | 0x09 | — | — | — |
| 女主人公 | どうぐ | ItemTab | 0x19 | 0x0C × 618 | 0x0000 | creature + consume |
| 女主人公 | そうび | EquipmentTab | 0x1A | 0x0C × 110 | 0x1000 | equipment.xml |
| 女主人公 | だいじなもの | ImportantTab | 0x1B | 0x08 × 240 | 0x2000 | important.xml |
| 女主人公 | 妖怪大辞典 | MedaliumTab | 0x01 (0xB24 / 0xBA4) | ビット列 | — | youkaiNum.xml |
| 女主人公 | 情報 | Section9Tab | 0x1E | — | — | — |
| バスターズT | 武器 | BustersEquipmentTab (0x445340) | 0x26 | 0x0C × 4 | 0x2000 | busters_equipment.xml |
| バスターズT | 防具 | BustersEquipmentTab | 0x30 | 0x0C × 4 | 0x3000 | busters_equipment.xml |
| バスターズT | アイテムボックス | BustersItemTab (0x4459c0) | 0x24 | 0x0C × 48 | 0x0000 | hackslash.xml + busters_equipment.xml |
| バスターズT | ポーチ | BustersItemTab | 0x25 | 0x0C × 9 | 0x1000 | hackslash.xml + busters_equipment.xml |
| バスターズT | 秘宝殿 | BustersHiddenTreasureTab (0x4463c0) | 0x32 | 0x0C × 16 | 0x4000 | busters_hidden_treasure.xml |

- 女主人公には魂タブとゾンビナイトタブがない (セクション 0x1C (0x4B0 = 0xC × 100) と 0x28 はあるが Editor 3 は触らない)。
- セクション長 = 1 項目 × 個数 は、どうぐ以外の全部で一致 (§16)。

---

## 1. 共通の仕組み

### 1.1 Tab (基底, ctor 0x425e70)
- メンバ: +0x18 = セクション id (**u8**)、+0x1C = SaveManager*。
- 読み: u8 0x425d60、u16 0x425d80、u32 0x425da0、float 0x425dc0。書き: u8 0x425de0、u16 0x425e00、u32 0x425e20、float 0x425e40。
  中身は SaveManager の 0x4216f0 / 0x421c90 系: `QDataStream` (LittleEndian、float は SinglePrecision) で `セクション本体の先頭 + off` に skip して読み書き。
- 範囲チェックは **off < 0 で何もしない (読みは 0)** だけ。セクションの長さを超えても後ろのセクションを読み書きする (Editor 2 と同じ)。
  セクションが見つからない (0x4227a0 が 0) と、読みは 0、書きは何もしない。
- 他のセクションを読むときは SaveManager を直接呼ぶ: u32 読み 0x4218b0(off, id)、u32 書き 0x421e10(val, off, id)、u8 書き 0x421c90(val, off, id)。

### 1.2 文字列 (ニックネーム)
- 読み 0x423600: 本体から `QByteArray::mid` で切り出し、先頭から最大 maxBytes バイトのうち最初の 0x00 の手前までを **Shift_JIS** で変換。
- 書き 0x4244b0: `str.left(i)` (i = 1..maxBytes) を Shift_JIS にして maxBytes 以下に収まる最長のものを採り、`\0` を 1 つ付けてその長さだけ上書き。
  終端の後ろの古いバイトは消さない。
- **文字コードは常に Shift_JIS**。Editor 2 にあった言語判定 (flags) は Editor 3 にない (文字列 `"Shift_JIS"` を使うのはこの 2 関数だけ)。

### 1.3 ビット列 (大辞典・フラグ・トロフィー)
- 読み 0x4234c0(off, n, id): `(n+7)/8` バイト読み、各バイト LSB から n 個の bool。
- 書き 0x423f70(v, off, id): `(len(v)+7)/8` バイトを u8 で書く。v の外のビット (最後のバイトの余り) は **0 になる**。Editor 2 §0.3 と同じ。

### 1.4 ListTab (ctor 0x4261c0)
| メンバ | 意味 | setter |
|---|---|---|
| +0x20 | 項目数 | 0x426ab0 |
| +0x24 | 番号1 の基点 (num1Offset) | 0x426ac0 |
| +0x28 | 1 項目のバイト数 | 0x426aa0 |
| +0x2C | 主エディタ (一覧の文字に使う ListEditor) | 0x426ad0 |
| +0x34 | エディタの一覧 (QList<DataEditor*>) | — |

項目 i の位置 = `itemSize * i` (先頭オフセット 0)。

ボタンとスロット (0x4261c0 の connect):
| ボタン | スロット | 動作 |
|---|---|---|
| 一覧の行変更 / リセット | loadCurrentItem (0x4268c0) | 全エディタで load(row) → 「変更なし」に戻す |
| 適用 | writeSelectedItem (0x426df0) | 選択中の行ごとに全エディタの apply(row)。**変更したエディタだけ書く** (§1.5) |
| 自動付番 | automaticNumbering (0x426450, 仮想) | §1.6 |
| 削除 | clearData (0x426570) | 確認 (CLEAR_ENTRY_WARNING) のあと、選択行の `itemSize` バイトを全部 0 |
| 検索 | updateFilter | 一覧の文字列に含むものだけ表示 (データは変えない) |

一覧の文字 (0x426b10 → 0x447b30): 主エディタ (種類のコンボ) で `findData(id)`、見つかればコンボの文字、なければ「(不明)」(`ListEditor/UNKNOWN`)。
コンボの文字は妖怪だけ `"%1 %2"` (= index を 10 進 3 桁ゼロ埋め + 空白 + name)、他は `name` だけ。コンボのデータは XML の `id` (u32)。

### 1.5 データエディタ (B2 の dataeditor/ と同じ作り)
| クラス | ctor | load / apply | 引数 | 読み書き |
|---|---|---|---|---|
| IntegerEditor | 0x446c80 | 0x446f30 / 0x446d50 | (pos, bits, signed, lower) | bits = 4/8/16/32。4 のとき lower=0 で上位 4 ビット、1 で下位 4 ビット (残りのビットは保つ)。signed=1 なら s8/s16/s32 |
| ListEditor | 0x447660 | 0x447aa0 / 0x447740 | (pos, bits, lower) | コンボ。load は `findData(値)` (なければ未選択)、apply は未選択なら書かない |
| StringEditor | 0x447370 | 0x4474a0 / 0x447410 | (pos, len) | §1.2 を maxBytes = **len − 1** で |
| HexIntegerEditor | 0x447c20 | 0x447de0 / 0x447cd0 | (pos, bits) | 表示 `QString::number(v,16)`、書き `toUInt(16)` |
| BitEditor | 0x447170 | 0x447290 / 0x447210 | (pos, bit) | 1 ビットだけ立てる/落とす |

- **apply は「変更あり (dirty)」のときだけ書く** (0x446ad0 = dirty を返す)。load 直後に dirty を消す (0x446ae0)。
  → Editor 2 と違い、表示時に丸められた値 (例: レベル 255 → 99) を触らなければ書き戻さない。
- QSpinBox は範囲外を丸めて表示する。その欄を編集すると丸めた値から変えることになる。

### 1.6 自動付番 (ListTab::automaticNumbering 0x426450)
確認 (AUTOMATIC_NUMBERING_WARNING) のあと、まず現在の行を適用し、
```cpp
k = 0;
for (i = 0; i < itemsCount; i++)
    if (u32(itemSize*i + 4) != 0) {                // 種類 id が 0 でない
        w16(itemSize*i + 0, num1Offset + k);
        w16(itemSize*i + 2, k + 1);
        k++;
    }
```
バスターズのアイテム (§13.2) だけは上書きされていて、+8 (位置) も `k` にする。

### 1.7 「空き」の規則
- 自動付番: 種類 id (+4) が **0** なら空き。
- 一覧の表示・「いきもの全部」・妖怪の「ID更新」「個体値修正」「勝利ポーズ全部」: 種類 id が **XML の表 (コンボ) にない** ものを空き / 対象外と扱う (0 も含む)。
- 再実装では「id == 0 なら空き」を正とし、表にない 0 以外の id は「不明」として残す (消さない) のがよい。

### 1.8 XML 表の読み込み (0x4295b0)
`:/data/data/%1.xml` (`busters_hidden_treasure, busters_equipment, hackslash, map, flags, youkaiNum, ai, youkai, soul, important, equipment, consume, creature`) と
`:/data/data/%1.json` (`trophy, gashaData`)。`<item>` の `id` を `toUInt(10)` したものがキー、XML の並び順のまま持つ。

---

## 2. MainWindow (0x41d530) が作るタブ

逆アセンブルの push 列 (呼び出し位置 → ctor(引数)):
```
0x41da1d YoukaiTab(mgr, this, 0x07)            0x41d960 Section1Tab(mgr, this, 0x01)
0x41d9a0 Section242Tab(mgr, this, 0xF2)        0x41d9dd GashaTab(mgr, this, 0x0E)
0x41da5a ItemTab(.., 0x04)   0x41da97 EquipmentTab(.., 0x05)   0x41dad4 SoulTab(.., 0x13)
0x41db11 ImportantTab(.., 0x06)   0x41db4e Section9Tab(.., 0x09)
0x41db90 MedaliumTab(.., 0x01, 0x774)   0x41dbcd HackSlashTab(.., 0x27)
0x41dc0a ItemTab(.., 0x19)   0x41dc47 EquipmentTab(.., 0x1A)   0x41dc84 ImportantTab(.., 0x1B)
0x41dcc1 Section9Tab(.., 0x1E)   0x41dd03 MedaliumTab(.., 0x01, 0xB24)
0x41dd45 BustersEquipmentTab(mgr, 0x2000, this, 0x26)   0x41dd87 BustersEquipmentTab(mgr, 0x3000, this, 0x30)
0x41ddc6 BustersItemTab(mgr, this, 0x24, true)          0x41de05 BustersItemTab(mgr, this, 0x25, false)
0x41de42 BustersHiddenTreasureTab(.., 0x32)
```
外側のタブ: 共通 (COMMON_TABS) / 男主人公 (MALE_TABS) / 女主人公 (FEMALE_TABS) / バスターズT (BUSTERS_TABS)。
ファイルを開くと全タブの update() を呼ぶ (B2 と同じ)。

---

## 3. 妖怪タブ (YoukaiTab, セクション 0x07)

### 3.1 基本
| 項目 | 値 | 根拠 |
|---|---|---|
| セクション | 0x07 (本体 0xD740) | 0x41da1d |
| 1 項目 | **0x54** バイト | 0x427160: `0x426aa0(this, 0x54)` |
| 個数 | **656** (0x290) | `0x426ab0(this, 0x290)` |
| 番号1 の基点 | 0 | `0x426ac0(this, 0)` |

656 × 0x54 = 0xD740 = セクション長 (**実データ確認**)。form は YoukaiTabForm (setupUi 0x41ac50、retranslateUi 0x416160)。

### 3.2 項目の中身 (Editor 3 が編集する欄)
エディタはコンストラクタ 0x427160 で作る順に並べた。

| オフセット | 幅 | 符号 | UI ラベル (キー) | 部品 / 範囲 | エディタ |
|---|---|---|---|---|---|
| 0x00 | u16 | なし | 番号1 (NUM1) | num1SB 0–0xFFFF | Int(0,16) |
| 0x02 | u16 | なし | 番号2 (NUM2) | num2SB 0–0xFFFF | Int(2,16) |
| 0x04 | u32 | — | 妖怪の種類 (TYPE_OF_YOKAI) | youkaiCB (youkai.xml、表示 `index name`) | List(4,32)。主エディタ |
| 0x08 | 文字列 | — | ニックネーム (NICKNAME) | nicknameEdit (長さ制限なし) | Str(8, len 0x18) → **最大 0x17 バイト + 終端** (0x08–0x1F) |
| 0x30 | u32 | — | ID (ID、表示は空文字) | IDEdit 16 進 8 桁 (maxLength 8, inputMask) | Hex(0x30,32)。持ち主のプレイヤー ID |
| 0x34 | u8 | なし | 個体値 HP (IV/HP) | IV_HPSB 0–80 (0x50) | Int(0x34,8)。HP は 2 倍で入る |
| 0x35 | u8 | なし | 個体値 ちから (STR) | IV_StrSB 0–40 | Int(0x35,8) |
| 0x36 | u8 | なし | 個体値 ようりょく (SPR) | IV_SprSB 0–40 | Int(0x36,8) |
| 0x37 | u8 | なし | 個体値 まもり (DEF) | IV_DefSB 0–40 | Int(0x37,8) |
| 0x38 | u8 | なし | 個体値 すばやさ (SPD) | IV_SpdSB 0–40 | Int(0x38,8) |
| 0x39 | s8 | **あり** | スポーツクラブ HP (SPORTS_CLUB/HP) | SC_HPSB −10–25 | Int(0x39,8,signed) |
| 0x3A | s8 | あり | スポーツクラブ STR | SC_StrSB −10–25 | Int(0x3A,8,signed) |
| 0x3B | s8 | あり | スポーツクラブ SPR | SC_SprSB −10–25 | Int(0x3B,8,signed) |
| 0x3C | s8 | あり | スポーツクラブ DEF | SC_DefSB −10–25 | Int(0x3C,8,signed) |
| 0x3D | s8 | あり | スポーツクラブ SPD | SC_SpdSB −10–25 | Int(0x3D,8,signed) |
| 0x46 | u8 | なし | こうげきレベル (ATK_LEVEL) | atkLVSB 1–10 | Int(0x46,8) |
| 0x47 | u8 | なし | ようじゅつレベル (INSPR_LEVEL) | inspiritLVSB 1–10 | Int(0x47,8) |
| 0x48 | u8 | なし | ひっさつレベル (SOULTIMATE_LEVEL) | soultimateLVSB 1–10 | Int(0x48,8) |
| 0x49 | u8 | なし | レベル (LEVEL) | levelSB 0–99 (最小だけ設定。最大は既定の 99) | Int(0x49,8) |
| 0x4C 上位 4 ビット | u4 | なし | さぼり度 (PERSONAL_LOAF) | loafSB 0–15 | Int(0x4C,4,lower=0) |
| 0x4C 下位 4 ビット | u4 | — | せいかく (PERSONAL_AI) | AICB (ai.xml、id 1–12) | List(0x4C,4,lower=1) |
| 0x4D bit4 | 1 | — | 特別 (IS_SPECIAL) | flag4CB | Bit(0x4D,4) |
| 0x4D bit5 | 1 | — | NEW! (IS_NEW) | flag5CB | Bit(0x4D,5) |
| 0x4D bit6 | 1 | — | (ラベルなし。setupUi で文字 "6" が入るだけ) | flag6CB | Bit(0x4D,6) |
| 0x4D bit7 | 1 | — | 改造 (IS_CHEATED) | flag7CB | Bit(0x4D,7) |

- ラベルと部品の対応は retranslateUi 0x416160 で確認 (flag4CB→IS_SPECIAL、flag5CB→IS_NEW、flag7CB→IS_CHEATED。flag6CB には翻訳がない)。
- **トレーニング回数 (TRAINING_COUNT)**: 画面に trainingSB (0–5, form+0x74) とラベルはあるが、**エディタが作られていない**
  (0x427160 にも他の関数にも form+0x74 の参照がない)。読みも書きもしない飾り。セーブ上の位置は **未確認** (§16.2 の 0x4A が候補)。
- Editor 2 にあった EV・経験値の欄は Editor 3 にない。

### 3.3 Editor 3 が触らない領域 (実データの観察。意味は未確認)
| オフセット | 観察 |
|---|---|
| 0x20–0x2B | ほぼ 0 (0x28 に 0x07 / 0x60 が入る項目あり) |
| 0x2C, 0x2E | u16 × 2 (ゲームが作った項目で 0x01D7, 0x00FA。エディタで足した項目は 0) |
| 0x3E, 0x40, 0x42, 0x44 | u16 × 4 (ゲームが作った項目で例 205/27/24/20。エディタで足した項目は 0)。能力値や経験値かもしれない |
| 0x4A | u8。ゲームが作った項目は 4、エディタで足した項目は 0。トレーニング回数の候補 (最大 5) |
| 0x4B | u8。勝利ポーズのビット (§3.4.4)。ゲームが作った項目 0xAB、足した項目 0xA8 |
| 0x4E–0x53 | u8 + u8 + u16 + u16。項目ごとに違う |

### 3.4 妖怪タブのボタン (form+0x10C..0x118、connect は 0x427160)

#### 3.4.1 妖怪一覧更新 (UPDATE_INDEX → updateYoukaiCount 0x4292e0)
確認 (UPDATE_INDEX_WARNING: 「セクション10にある妖怪リストを更新」「2主人公の妖怪メダルが統合される前には使用しないで」) のあと:
```cpp
writeSelectedItem();
for (i = 0; i < 656; i++)
    mgr->writeU32(u32(sec7, 0x54*i + 0), /*off*/ 4*i, /*sec*/ 0x0A);   // = 番号1 | 番号2 << 16
update();
```
- セクション 0x0A (0x08 の子、本体 0xA40 = 656 × 4) を全部書き換える。空きは 0。**女主人公側の 0x1F (同じ 0xA40) は触らない**。
- **実データ確認**: セーブ 3 では 0x0A の 0 でない値がスロット順に `num1|num2<<16` と完全一致 (この操作をした結果と見られる)。
  セーブ 1, 2 は 7 にいない番号の組が 0x0A に残っている (117 個 / 128 個。7 で使用中は 12 / 11 個) — ゲームは古い組が残っていても読めている。

#### 3.4.2 ID更新 (UPDATE_ID → updateID 0x429180)
```cpp
writeSelectedItem();
myId = mgr->readU32(/*off*/ 0, /*sec*/ 0x14);
for (i = 0; i < 656; i++)
    if (youkaiCB.findData(u32(sec7, 0x54*i + 4)) >= 0) w32(sec7, 0x54*i + 0x30, myId);
update();
```
**実データ確認**: 3 セーブの使用中 82 項目すべてで +0x30 = セクション 0x14 の先頭 u32 (0xC63DFB2C)。

#### 3.4.3 個体値修正 (FIX_IV → fixIVs 0x428c50)
```cpp
writeSelectedItem();
qsrand(QTime::currentTime().msec());
for (i = 0; i < 656; i++) {
    e = 0x54*i;
    if (youkaiCB.findData(u32(e+4)) < 0) continue;
    hp=u8(e+0x34); s=u8(e+0x35); p=u8(e+0x36); d=u8(e+0x37); v=u8(e+0x38);
    if (u8(e+0x4D) & 0x10) {              // 特別 (bit4) の妖怪は全部 8 に固定
        pt = {8,8,8,8,8};
    } else {
        if ((hp & 1) == 0 && (uint8_t)((hp>>1)+s+p+d+v) == 40) continue;   // 正しい
        pt = {0}; for (n = 0; n < 40; n++) pt[qrand() % 5]++;
    }
    w8(e+0x34, pt[0]*2); w8(e+0x35, pt[1]); w8(e+0x36, pt[2]); w8(e+0x37, pt[3]); w8(e+0x38, pt[4]);
}
update();
```
- 特別の妖怪は条件を見ずに毎回 16/8/8/8/8 に書き換える。
- **実データ確認**: 82 項目すべてで `HP 偶数 && HP/2+他 = 40`。特別フラグの立った項目は `10 08 08 08 08`。

#### 3.4.4 勝利ポーズ全部 (ALL_WINPOSES → allWinPoses 0x4289f0)
```cpp
writeSelectedItem();
for (i = 0; i < 656; i++)
    if (youkaiCB.findData(u32(sec7, 0x54*i + 4)) >= 0)
        w8(0x54*i + 0x4B, (uint8_t)u16(0x54*i + 0x4B) | 0xA8);   // bit3, bit5, bit7 を立てる
update();
```
- u16 で読んで下位バイトに OR し、u8 で書く (結果は `u8 |= 0xA8` と同じ)。
- **実データ確認**: 使用中の全項目で 0x4B の 0xA8 のビットが立っている (ゲームが作った項目は 0xAB)。

---

## 4. 妖怪大辞典 (MedaliumTab, セクション 0x01)

| 項目 | 値 | 根拠 |
|---|---|---|
| セクション | 0x01 (本体 0xCD4) | 0x41db90 / 0x41dd03 |
| 男主人公 | 見つけた (SEEN) **0x774**、ともだちになった (BEFRIENDED) **0x7F4** | ctor 0x4377d0: 2 つ目は `lea 0x80(%ebp)` (0x4378d5) |
| 女主人公 | 見つけた **0xB24**、ともだちになった **0xBA4** | 同上 |
| 一覧 | youkaiNum.xml の全 954 項目を XML 順 (id 1–954 の連番) | YoukaiCheckList ctor 0x438960 |

- 読み (0x438ed0): `readBoolVector(off, 954 + 1)` → 0x78 (120) バイト。一覧の i 番目 (0 始まり) = **ビット i+1**。ビット 0 は使わない。
- 書き (0x438cf0): 先頭に false を入れて 955 要素を書く → **120 バイト (off .. off+0x77) を丸ごと書き、ビット 0 とビット 955–959 は 0 になる**。
- 適用は 2 つの一覧を書くだけ。「全てチェック」「全てのチェックを外す」は画面だけ。
- ビット番号 = youkaiNum.xml の id = youkai.xml の `index` (1–954)。
  ```cpp
  byte_off = base + index / 8;  bit = index % 8;   // base = 0x774 / 0x7F4 / 0xB24 / 0xBA4
  ```
- Editor 2 にあった「妖怪レンズ」「元祖/本家」の一覧はない。
- **実データ確認**: 男主人公の 2 か所は 3 セーブとも 954 ビット全部 1・ビット 0 と 955 以降 0 (= この画面で全部チェックした形)。
  女主人公は 128 / 52 ビット (ビット 2–926 の範囲) が立っていて、ビット 0 は 0。

---

## 5. どうぐ (ItemTab, セクション 0x04 / 0x19)

| 項目 | 値 |
|---|---|
| 1 項目 | 0x0C |
| 個数 | **618 (0x26A)** (0x433290)。セクション本体は 0x1D10 = **620** 個分 |
| 番号1 の基点 | 0 |
| 種類 | creature.xml (242) を先に、consume.xml (365) を後に同じコンボへ (表示は name) |

| オフセット | 幅 | UI (キー) | 部品 / 範囲 |
|---|---|---|---|
| 0x00 | u16 | 番号1 | num1SB 0–0xFFFF |
| 0x02 | u16 | 番号2 | num2SB 0–0xFFFF |
| 0x04 | u32 | 種類 (TYPE) | itemCB |
| 0x08 | u8 | 個数 (QTY) | countSB 0–99 (最小だけ設定) |
| 0x09–0x0B | — | (触らない) | 実データでは 0 |

- **不具合**: 最後の 2 項目 (618, 619) が画面に出ない。**実データ確認**: 男主人公のどうぐは 3 セーブとも 620 個全部が使用中 (619 番 = みがわり人形)。
  → 再実装は 620 個 (= セクション長 / 0xC) を扱う。
- **実データ確認**: 番号1 = i、番号2 = i+1。個数は 1–99 (90 が多い)。

### 5.1 いきもの全部 (ALL_CREATURES → 0x433a80)
確認 (ALL_CREATURES_WARNING「すべての生き物をアイテムに追加。番号1と番号2は設定されません」) のあと:
```cpp
i = 0;
foreach (c in creature.xml) {                      // XML の順
    while (i < 618 && itemCB.findData(u32(0xC*i + 4)) >= 0) i++;   // 表にある id の項目は飛ばす
    if (i >= 618) continue;                         // 空きがない (ループは最後まで回る)
    if (listWidget.findItems(c.name, MatchExactly).isEmpty())       // 一覧に同じ名前がまだない
        w32(0xC*i + 4, c.id);                       // 種類 id だけ書く
}
update();                                           // (writeSelectedItem は呼ばない)
```
- 書くのは **+4 の u32 だけ**。番号1・番号2・個数 (+8) は空き項目に元からあった値のまま (普通は 0 → 個数 0 のいきものになる)。
- 「空き」は「id が表にない」項目 (0 を含む)。表にない 0 以外の id の項目も上書きされる。
- 重複判定は一覧の表示文字列との完全一致。名前が同じ別 id (例: 「ミンミンゼミ」と「ミンミンゼミ★」は別名なので別扱い) は名前で判定される。
  一覧は書き込みのたびに更新されないので、同じ実行中に XML 内で同名のいきものが 2 つあると両方入る。
- 再実装の推奨: 空き = id 0、追加した項目に 番号1/番号2 (§1.6 と同じ規則) と 個数 1 以上を入れ、
  そのあと自動付番を促す (ゲームが番号 0/0 の項目を受け付けるかは **未確認**)。

---

## 6. そうび (EquipmentTab, セクション 0x05 / 0x1A)

| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | 0x0C × 110 (0x6E) = 0x528 = セクション長 |
| 番号1 の基点 | 0x1000 |
| 種類 | equipment.xml (83) |

| オフセット | 幅 | UI (キー) | 範囲 |
|---|---|---|---|
| 0x00 / 0x02 | u16 | 番号1 / 番号2 | 0–0xFFFF |
| 0x04 | u32 | 種類 (キーが `" TYPE"` で先頭に空白があり、翻訳されない) | equipment.xml |
| 0x08 | u8 | 個数1 (QTY1) | 0–99 |
| 0x09 | u8 | 個数2 (QTY2) | 0–99 (範囲設定なし = 既定) |
| 0x0A–0x0B | — | (触らない) | 実データでは 0 |

**実データ確認**: 番号1 = 0x1000 + i、番号2 = i+1。(個数1, 個数2) は (90, 0) か (99, 99)。個数2 の意味は **未確認** (装備中の数?)。

---

## 7. だいじなもの (ImportantTab, セクション 0x06 / 0x1B)

| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | **0x08** × 240 (0xF0) = 0x780 = セクション長 |
| 番号1 の基点 | 0x2000 |
| 欄 | +0 u16 番号1、+2 u16 番号2、+4 u32 種類 (important.xml)。個数やフラグはない |

**実データ確認**: 番号1 = 0x2000 + i。番号2 はゲームが付けたもので連番とは限らない (1, 3, 4, 5, 5, 6, …)。
女主人公 (0x1B) はセーブ 1, 2 で空、セーブ 3 で 6 項目。

---

## 8. 魂 (SoulTab, セクション 0x13)

| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | 0x0C × 100 = 0x4B0 = セクション長 |
| 番号1 の基点 | 0x3000 |
| 欄 | +0 番号1、+2 番号2、+4 u32 種類 (soul.xml)、+8 **u16** 経験値 (EXP_POINT, 0–0xFFFF)、+0x0A **u16** レベル (LEVEL, 0–10) |

- Editor 2 と同じ形。Editor 2 で見つかった「+0x0B に別の値が入る」問題は、このスキヤキのセーブでは +0x0B は全部 0 だった。
  ただし u16 で 0–10 のスピンボックスなので、+0x0B が 0 でないと編集時に消える。再実装は +0x0A を u8、+0x0B を保持を推奨。
- 女主人公の 0x1C (同じ形) は Editor 3 では編集できない。
- **実データ確認**: 番号1 = 0x3000 + i、レベル 0/1/10、経験値は全部 0。

---

## 9. ゾンビナイト (HackSlashTab, セクション 0x27)

| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | 0x0C × 48 (0x30) = 0x240 = セクション長 |
| 番号1 の基点 | 0x4000 |
| 欄 | +0 番号1、+2 番号2、+4 u32 種類 (hackslash.xml)、+8 u8 個数 (QTY, 0–99) |

- セクション 0x27 は 0x23 の子。**実データ**: 3 セーブとも 0x27 は空。
  同じ親の 0x28 (0xC × 9) には hackslash.xml の id が 3 個入っていて、番号1 = 0x5000 + i、+8 = 0, 1, 2 (位置らしい)。
  0x28 はゾンビナイトのポーチと見られるが Editor 3 は触らない (**未確認**)。

---

## 10. 情報 (Section9Tab, セクション 0x09 / 0x1E)

update 0x4370e0、apply 0x436820。form 0x4369e0、ラベル 0x436870。

| オフセット | 幅 | UI (キー) | 範囲 |
|---|---|---|---|
| 0x00 | u32 | お金 (MONEY) | moneyCB 0–999999 |
| 0x04 | u32 | ジャングルポイント (JUNGLE_POINT) | JPCB 0–999999 |
| 0x08 | u32 | ガッツポイント (GUTS_POINT) | GPCB 0–999999 |

- 適用は 3 つとも毎回書く (dirty を見ない)。999999 を超える値は表示で丸められ、適用で 999999 になる。
- **実データ確認**: 男主人公 (0x09) はお金 999999 / JP 181 / GP 0 など。女主人公 (0x1E) は 3 セーブとも先頭 0x24 バイトが 0
  (0x1E は 0x09 と中身の並びが違って見える。女主人公の所持金がここで正しいかは **未確認**)。

---

## 11. 情報1 (Section1Tab, セクション 0x01)

update 0x436370、apply 0x435160、form 0x435640、ラベル 0x435380。

| オフセット | 幅 | UI (キー) | 範囲 / 備考 |
|---|---|---|---|
| 0x005 bit1 | 1 | 死なない (NO_DEATH) | noDeathCB。他のビットは保つ |
| 0x284 | u8 | ガシャ残り回数 (REMAIN_CRANK_A_KAI) | gashaRemainingCB 0–255 |
| 0x288 | u8 | 予約された大辞典の枠の数 (RESERVED_YOKAI_SLOTS) | yokaislotsSB 0–255 |
| 0x974 | ビット列 | (フラグ一覧) flags.xml | §11.1 |
| 0xA54 | ビット列 | (トロフィー一覧) trophy.json | §11.2 |

適用 (0x435160) は 5 番地の bit1、0x284、0x288、フラグ、トロフィーを **毎回全部** 書く。

### 11.1 フラグ (FlagCheckList ctor 0x4419d0、読み 0x441900、書き 0x441710)
- 一覧は flags.xml の 204 項目 (id 1–204、XML 順)。表示 `"%1 %2"` = id 3 桁 + name (地名が並ぶ)。
- 一覧の i 番目 (0 始まり) = **ビット i** (隠し項目はない) → flags.xml の id k はビット k−1。
- 書きは 204 ビット = 26 バイト (0x974–0x98D)。**ビット 204–207 (0x98D の上位 4 ビット) は 0 になる**。
- **実データ確認**: セーブ 3 は 0x974 から `FF × 25, 0F` (= 全部チェックして適用した形)。
  セーブ 1, 2 ではビット 1708 まで (0x974–0xA53 の範囲) 立っているビットがあり、ゲームのフラグ領域は flags.xml の 204 個より広い。
  0xA14 (0x974 + 0xA0) に 0x974 と同じ先頭 3 バイト `F5 BB 07` があり、女主人公側のコピーかもしれない (**未確認**。Editor 3 は触らない)。

### 11.2 トロフィー (TrophyCheckList ctor 0x441d70、書き 0x4421b0)
- 一覧の先頭に隠し項目 1 個 + trophy.json の 75 項目。→ trophy.json の j 番目 (0 始まり) = **ビット j+1**、ビット 0 は使わない。
- 書きは 76 ビット = 10 バイト (0xA54–0xA5D)。ビット 0 は隠し項目の状態 (読んだ値のまま、普通 0)、ビット 76–79 は 0 になる。
- 続けて、チェックした数を種類別に **セクション 0x14** に u8 で書く: +0x38 = 銅 (type 0)、+0x39 = 銀 (type 1)、+0x3A = 金 (type 2)。
  (B2 は 0x48–0x4A。Editor 3 は 0x38–0x3A)
- **実データ確認**: 3 セーブとも、ビットから数えた種類別の数がセクション 0x14 の +0x38/0x39/0x3A と一致
  (ゲームが書いたセーブ 1, 2 でも [14,3,0] と [14,4,1])。セーブ 3 は全部チェック [33,28,14] = trophy.json の種類別の数。

### 11.3 一日一回イベントリセット (RESET_DAILYEVENTS → 0x4351e0)
確認のあと **すぐに** (適用ボタンなしで) セクション 0x01 の 0xA94–0xAB3 を u32 × 8 で 0 にする。画面は更新しない。
実データ: 3 セーブとも元々 0。

### 11.4 レジェンド再解放 (RESET_LEGENDARY → 0x4352b0)
確認のあと **すぐに** セクション 0x01 の 0xA8C と 0xA8D を u8 で 0 にする。実データ: 3 セーブとも `00 02`。
(オフセットは B2 と同じ値。スキヤキで本当にこの意味かは実機で **未確認**)

---

## 12. 情報2 (Section242Tab, セクション 0xF2 と 0x02)

update 0x43b2c0、apply 0x439920、form 0x439f40、ラベル 0x439bd0。B2 の section242tab.cpp と同じ処理。

| セクション | オフセット | 幅 | UI (キー) | 部品 / 範囲 |
|---|---|---|---|---|
| 0xF2 | 0x054 | u32 | ウォンテッドポイント (WANTED_POINT) | WPCB 0–999999 |
| 0xF2 | 0x128 | u32 | 男主人公 マップ (MAP) | mapCB (map.xml の id、表示 name) |
| 0xF2 | 0x118 | f32 | 男主人公 X座標 | posXSB −20000–20000 |
| 0xF2 | 0x11C | f32 | 男主人公 「Z座標」 | posZSB (同) |
| 0xF2 | 0x120 | f32 | 男主人公 「Y座標」 | posYSB (同) |
| 0xF2 | 0x188 | u32 | 女主人公 マップ | mapFCB |
| 0xF2 | 0x178 / 0x17C / 0x180 | f32 | 女主人公 X / 「Z」 / 「Y」 | posXFSB / posZFSB / posYFSB |
| 0x02 | 0x008 | u32 | 時計の針の位置 (日本) (POS_OF_CLOCKHAND_JAPON) | timeSB 0–11.99 (QDoubleSpinBox) |

- 座標はファイル上 (x, y, z) の順で、真ん中 (0x11C / 0x17C) が高さ。Editor 3 は高さを「Z」、3 つ目を「Y」と呼んでいる (地図の縦横を X/Y にした呼び方)。
- 時計: フレーム数 (60 fps) を「針の位置」(時) に変換する。定数は .rdata 0x45F088 = 6.0, 0x45F090 = 9.0, 0x45F0A0 = 12.0, 0x45F0B0 = 60.0, 0x45F0A8 = 3.0f。
  ```cpp
  pos   = fmod((double)frame / 60 / 60 / 6 + 9, 12);          // 読み (u32 は符号なしで double に)
  frame = (uint32_t)(fmod((float)pos + 3, 12) * 6 * 60 * 60);   // 書き (fmod(pos+3) = pos-9 を 0..12 に)
  ```
- 適用はマップ (コンボ未選択なら書かない) 以外の全部を毎回書き、最後に update。
- **実データ確認**: ウォンテッドポイント 13400、マップ id は 3 セーブとも map.xml にある (男: ヨロズマート さんかく通り店 / たぞの駅 駅前、女: そよ風ヒルズ)、
  座標は (−57.2, 0.001, 27.1) のように真ん中が高さらしい値。セクション 0x02 +8 = 0x33796 など (位置 6.76)。

---

## 13. バスターズT

### 13.1 武器 / 防具 (BustersEquipmentTab ctor 0x445340、セクション 0x26 / 0x30)
| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | 0x0C × 4 = 0x30 = セクション長 (0x26 も 0x30 も 0x23 の子) |
| 番号1 の基点 | 武器 0x2000、防具 0x3000 (ctor の第 2 引数) |
| 種類 | busters_equipment.xml (45、武器と防具が混ざった 1 つの表) |

| オフセット | 幅 | UI (キー) | 範囲 |
|---|---|---|---|
| 0x00 / 0x02 | u16 | 番号1 / 番号2 | 0–0xFFFF |
| 0x04 | u32 | 種類 (TYPE) | busters_equipment.xml |
| 0x08 | u8 | 位置 (INDEX) | countSB 0–99 |
| 0x09 | u8 | 強化値 (ENCHANTMENT) | count2SB 0–99 |
| 0x0A–0x0B | — | (触らない) | |

ラベルの対応は retranslateUi 0x4153b0 (form+0x28 = INDEX、+0x30 = ENCHANTMENT)。部品名は B2 の名残で countSB / count2SB。
自動付番は ListTab 共通 (§1.6。位置は変えない)。

### 13.2 アイテムボックス / ポーチ (BustersItemTab ctor 0x4459c0、セクション 0x24 / 0x25)
| 項目 | アイテムボックス | ポーチ |
|---|---|---|
| セクション | 0x24 (0x240) | 0x25 (0x6C) |
| 第 4 引数 | true | false |
| 個数 | 48 (0x30) | 9 |
| 番号1 の基点 | 0x0000 | 0x1000 |

分岐は `cmpb $0, 0x64(%esp)` (0x445a80) = 第 4 引数。種類のコンボは hackslash.xml (59) の後に busters_equipment.xml (45)。

| オフセット | 幅 | UI (キー) | 範囲 |
|---|---|---|---|
| 0x00 / 0x02 | u16 | 番号1 / 番号2 | 0–0xFFFF |
| 0x04 | u32 | 種類 | hackslash + busters_equipment |
| 0x08 | u8 | 位置 (INDEX) | countSB 0–255 |
| 0x09 | u8 | 強化値 (ENCHANTMENT) | enchantmentSB 0–99 |

自動付番 (BustersItemTab::automaticNumbering 0x446230、確認文「番号1，番号2と位置を自動的に設定」):
```cpp
k = 0;
for (i = 0; i < count; i++)
    if (u32(0xC*i + 4) != 0) { w16(0xC*i, num1Offset + k); w16(0xC*i + 2, k + 1); w8(0xC*i + 8, k); k++; }
```

### 13.3 秘宝殿 (BustersHiddenTreasureTab ctor 0x4463c0、セクション 0x32)
| 項目 | 値 |
|---|---|
| 1 項目 × 個数 | 0x0C × 16 = 0xC0 = セクション長 (0x32 は 0x03 の子) |
| 番号1 の基点 | 0x4000 |
| 欄 | +0 番号1、+2 番号2、+4 u32 種類 (busters_hidden_treasure.xml, 4 個)、+8 u8 個数 (QTY, 0–99) |

**実データ**: バスターズのセクション (0x24, 0x25, 0x26, 0x30, 0x32) は 3 セーブとも空 (全部 0)。中身の照合はできていない。

---

## 14. ガシャ (GashaTab ctor 0x43bc50、セクション 0x0E)

- セクション 0x0E (本体 0x480) = **Xorshift128 の状態 72 個** (各 16 バイト = u32 s0, s1, s2, s3、LE)。
  読み (GashaState::setState 0x4485b0) は `長さ / 16` 個、書きは全部をこの形で戻す。
- 画面は gashaData.json の 74 行。各行の乱数は `states[seed]` (seed 1–56)、景品の並べ替え用 (menu) は `states[0x3A]` (GashaLot ctor 0x43d690)。
- 「進める」(ADVANCE): その行の乱数 `states[seed]` を `next()` 2 回 (メモリ上だけ)。「適用」で 72 個を全部書き戻す。「リセット」は読み直し。
- 表示 (次の景品 日本 / USA) は B2 の gashalot.cpp と同じ処理 (Editor 3 の 0x43de40 に同じ定数: LOT1–4、鬼ガシャの id 0x284516CA = 675617994、menu 0x3A)。
  行ごとの詳しい比較はしていない (**未確認**)。行の名前: id 0 = 鬼ガシャ (TERROR_TIME)、id 10 = ゲームコイン (GAMECOIN)、それ以外は consume.xml の name。
- Xorshift (B2 xorshift.cpp): `next(): t = s0 ^ (s0 << 11); s0=s1; s1=s2; s2=s3; s3 = s3 ^ (s3 >> 19) ^ t ^ (t >> 8)`、`current(n)` は今の s3 % n を返してから next。
- コインの枚数を編集する欄はない (ゲームコインは景品の行の名前としてだけ出る)。ガシャの残り回数は情報1 (§11, 0x01+0x284)。

---

## 15. その他の機能 (タブ以外)

| 機能 | 内容 | YW3 固有か |
|---|---|---|
| コードを適用 (CheatCodeDialog 0x4423a0, CyberCodeParser) | 1 行 `[@]AAAAAAAA VVVVVVVV` か `@section N`。正規表現は exe 0x45E6B8 (= B2 と同一)。0/1/2 = 1/2/4 バイト書き、4 = ループ、7 = 加算、8 = 検索、`@` 付きは「セクション id + オフセット」指定。仕様は B2 `src/cybercode/` を参照 | 汎用 |
| バイナリエディタで編集 (ManualEditDialog 0x42b150) | セクション単位の 16 進編集。長さを変えないよう警告 | 汎用 |
| 復号済みファイル (.ywd) の読み書き、ドラッグ&ドロップ (暗号化 → 失敗したら復号済みとして開き直し、エラー `%1-%2`) | `spec_yw3_save.md` §4.4 | 汎用 |

---

## 16. 実データでの照合

セーブ 3 個 (同じプレイヤー ID 0xC63DFB2C。エディタで編集した跡がある: レベル 255、全部チェックした大辞典など)。

### 16.1 一致したこと
- セクション長 = 1 項目 × 個数: 0x07 (0x54×656)、0x05/0x1A (0xC×110)、0x06/0x1B (8×240)、0x13/0x1C (0xC×100)、0x27/0x24 (0xC×48)、
  0x25/0x28 (0xC×9)、0x26/0x30 (0xC×4)、0x32 (0xC×16)、0x0A/0x1F (4×656)、0x0E (16×72)。どうぐ 0x04/0x19 だけ 620 個分で Editor 3 の 618 と合わない。
- 使用中の全項目の種類 id が対応する XML 表にある。セーブごとの使用数: 妖怪 12/11/59、どうぐ 男 620 ×3・女 607 ×3、
  そうび 男 110・女 83、だいじなもの 男 71・女 0/0/6、魂 100/100/34。表にない id は 0 個。
- 番号1 = 基点 + i、番号2 = i + 1 (妖怪 0、どうぐ 0、そうび 0x1000、だいじなもの 0x2000 (番号2 は不規則)、魂 0x3000)。
- 妖怪: +0x30 = 自分の ID (全項目)、IV 条件 (全項目)、せいかく 1–12 (エディタで足した 1 項目だけ 0)、技レベル 1–10、特別フラグの項目は IV 16/8/8/8/8、
  スポーツクラブに 0x19 (25) が入った項目あり、勝利ポーズ 0xA8 のビット。
- ニックネーム: Shift_JIS、終端 0x00。10 バイトの漢字かなの名前が Shift_JIS で正しく読めた (UTF-8 では読めない)。半角空白 1 文字の名前もある。
- 大辞典 (男) 0x774 / 0x7F4: ビット 1–954 が 1、ビット 0 と 955 以降が 0 (Editor 3 の書き方と一致)。
- フラグ 0x974: セーブ 3 で 204 ビット + 余り 0 (Editor 3 の書き方と一致)。
- トロフィー: ビットとセクション 0x14 +0x38..0x3A の数が 3 セーブとも一致。
- 情報2: マップ id が map.xml にある、座標が妥当な float。
- 妖怪一覧 (0x0A): セーブ 3 で `num1 | num2<<16` がスロット順に一致。

### 16.2 照合できなかったもの
- バスターズの 5 セクション、ゾンビナイト 0x27 は 3 セーブとも空。
- 女主人公の情報 (0x1E) は 0。魂 (0x1C) は空。
- 一日一回イベント (0xA94–) とレジェンド (0xA8C) は値の意味を確かめていない。

---

## 17. Editor 2 → 3 の UI の違い (`ui_diff_editor2_vs_3.txt`) の分類

| 項目 | 分類 | 備考 |
|---|---|---|
| バスターズT (武器/防具/アイテムボックス/ポーチ/秘宝殿、強化値、位置、BustersItemTab の自動付番) | **YW3 固有** | §13 |
| ゾンビナイト (HACKSLASH_BATTLE) | **YW3 固有** | §9 |
| 共通 / 男主人公 / 女主人公 のグループ | **YW3 固有** (主人公 2 人) | §2 |
| 情報 (Section9Tab: お金, ジャングルポイント, ガッツポイント) | **YW3 固有** | §10 |
| 情報2 (Section242Tab: ウォンテッドポイント, 女主人公の位置・マップ, 時計) | **YW3 固有** (B2 にはコメントアウトで残っている) | §12 |
| 情報1: 死なない, 一日一回イベントリセット, 予約された大辞典の枠の数, ガシャ残り回数 (名前変更), レジェンド再解放 | **YW3 固有** (レジェンド再解放は B2 にもある) | §11 |
| 妖怪: こうげき/ようじゅつ/ひっさつレベル, フラグ (改造/NEW!/特別), 勝利ポーズ全部, トレーニング回数 (飾り), せいかく/さぼり度 (名前変更), ID更新 (名前変更) | **YW3 固有** | §3 |
| 妖怪一覧更新の警告に「2主人公の妖怪メダルが統合される前には使用しない」 | **YW3 固有** | §3.4.1 |
| どうぐ: いきもの全部 | **YW3 固有** (creature.xml) | §5.1 |
| ガシャ (次の景品 日本/USA、進める、鬼ガシャ、ゲームコイン、粗品〜大当たり) | 仕組みは B2 と共通、データ (gashaData.json, セクション 0x0E) が YW3 | §14 |
| コードを適用 (CheatCodeDialog / CyberCodeParser) | 汎用 | §15 |
| 削除 (ListTab CLEAR), (不明) の文言を ListEditor に集約 | 汎用 | §1.4 |
| 復号済みの保存、`*.ywd *.yw`、ショートカット、エラー `%1-%2`、バージョン表示 | 汎用 | §15 |
| Editor 2 だけ: 大辞典の 元祖/本家/妖怪レンズ、EV、現在のレベルでの経験値、IDを修正 | YW2 固有 (Editor 3 では削除) | |

---

## 18. Editor 3 の不具合・注意と再実装での推奨

1. **どうぐは 620 個** を扱う (Editor 3 は 618 で、最後の 2 個が見えない)。
2. 範囲チェックを入れる (Editor 3 はセクションの末尾を超えても書く)。
3. 欄は「変更したものだけ書く」(リスト系は Editor 3 もそうしている。情報系タブは毎回全部書くので丸めた値が書き戻される:
   お金/JP/GP/ウォンテッドポイント > 999999、座標 |v| > 20000)。
4. レベルの最大 99 (QSpinBox 既定)。実セーブには 255 が入っている。表示で丸めない UI にするか、範囲外は書かない。
5. トレーニング回数は Editor 3 では読み書きしていない。位置が分かるまで UI に出さない (候補 +0x4A)。
6. いきもの全部: §5.1 の推奨 (空き = id 0、番号と個数も入れる)。
7. 魂のレベルは +0x0A の u8 だけを書き、+0x0B を保つ。
8. 妖怪一覧更新 (0x0A) は男主人公の一覧だけ。女主人公 (0x1F) の扱いは決めていない。
9. フラグ一覧は flags.xml の 204 ビットだけ。それ以降のビット (同じ 26 バイト目の上位 4 ビット) を 0 にしないよう、書くときは対象ビットだけ変える方がよい。
   大辞典 (ビット 0, 955–959) とトロフィー (ビット 76–79) も同じ。
10. 文字列は Shift_JIS 固定 (JP スキヤキ前提)。3DS 側に Shift_JIS ⇔ UTF-16 の表が必要。終端の後ろを 0 で埋めるかは選べる (Editor 3 は埋めない)。

---

## 19. 未確認の事項

1. どうぐの 619/620 個目をゲームがどう扱うか (Editor 3 の 618 との差。実データは 620 個全部使用)。
2. トレーニング回数のセーブ上の位置 (候補 +0x4A。ゲームが作った妖怪で 4)。
3. 妖怪 +0x4D bit6 (ラベルなし)、+0x4B のビットの意味 (0xA8 = 勝利ポーズ、0x03 は?)、+0x2C/+0x2E/+0x3E–0x45/+0x4E–0x53 の意味。
4. そうびの個数2 (+9) の意味。
5. 女主人公の情報 (0x1E) が本当にお金/JP/GP か (実データは 0)、女主人公の魂 (0x1C)・ゾンビナイト (0x28?) の扱い。
6. セクション 0x28 (ゾンビナイトのポーチ?) と 0x31 (0xEC) の中身。0x24/0x25/0x26/0x30/0x32 はデータがなく照合していない。
7. 0x974 からのフラグ領域全体の大きさと 0xA14 の意味。
8. 一日一回イベント (0x01+0xA94..0xAB3) とレジェンド (0x01+0xA8C/0xA8D) の意味。
9. 予約された大辞典の枠の数 (0x288、実データ 47) の意味。
10. ガシャの予測表示が B2 と 1 行ずつ同じか (定数が同じことだけ確認)。
11. 番号2 = 0 (いきもの全部で足した項目) や、0x0A に古い組が残った状態をゲームがどう扱うか。

---

## 20. 定数のまとめ (再実装用)

```cpp
// 共通: 項目 i の位置 = size * i。+0 u16 num1, +2 u16 num2, +4 u32 種類 id (0 = 空き)
struct ListDef { uint8_t sec; uint16_t size, count, num1Base; };
constexpr ListDef YOUKAI      {0x07, 0x54, 656, 0x0000};
constexpr ListDef ITEM_M      {0x04, 0x0C, 620, 0x0000};   // Editor 3 は 618
constexpr ListDef ITEM_F      {0x19, 0x0C, 620, 0x0000};
constexpr ListDef EQUIP_M     {0x05, 0x0C, 110, 0x1000};
constexpr ListDef EQUIP_F     {0x1A, 0x0C, 110, 0x1000};
constexpr ListDef IMPORTANT_M {0x06, 0x08, 240, 0x2000};
constexpr ListDef IMPORTANT_F {0x1B, 0x08, 240, 0x2000};
constexpr ListDef SOUL_M      {0x13, 0x0C, 100, 0x3000};
constexpr ListDef ZOMBIE_BOX  {0x27, 0x0C,  48, 0x4000};
constexpr ListDef B_WEAPON    {0x26, 0x0C,   4, 0x2000};
constexpr ListDef B_ARMOR     {0x30, 0x0C,   4, 0x3000};
constexpr ListDef B_ITEMBOX   {0x24, 0x0C,  48, 0x0000};
constexpr ListDef B_POUCH     {0x25, 0x0C,   9, 0x1000};
constexpr ListDef B_TREASURE  {0x32, 0x0C,  16, 0x4000};

// 妖怪 (0x54)
enum : uint8_t { Y_NICK = 0x08, Y_NICK_MAX = 0x17, Y_OWNER = 0x30, Y_IV = 0x34 /*5: HP*2,STR,SPR,DEF,SPD*/,
                 Y_SC = 0x39 /*5 x s8 -10..25*/, Y_ATK_LV = 0x46, Y_INSP_LV = 0x47, Y_SOUL_LV = 0x48, Y_LEVEL = 0x49,
                 Y_WINPOSE = 0x4B /*|= 0xA8*/, Y_LOAF_AI = 0x4C /*hi=loaf 0..15, lo=ai 1..12*/, Y_FLAGS = 0x4D };
enum : uint8_t { YF_SPECIAL = 1 << 4, YF_NEW = 1 << 5, YF_BIT6 = 1 << 6, YF_CHEATED = 1 << 7 };
// どうぐ +8 u8 個数 / そうび +8 u8 個数1, +9 u8 個数2 / 魂 +8 u16 経験値, +0xA u8 レベル (+0xB 保持)
// ゾンビナイト・秘宝殿 +8 u8 個数 / バスターズ武器・防具・アイテム +8 u8 位置, +9 u8 強化値

// 妖怪一覧: sec 0x0A, u32[656] = num1 | num2 << 16 (女主人公 0x1F)
// 自分の ID: sec 0x14 +0 u32。トロフィー数: sec 0x14 +0x38 銅, +0x39 銀, +0x3A 金
// sec 0x01: +0x005 bit1 死なない, +0x284 u8 ガシャ残り, +0x288 u8 予約枠,
//           大辞典 男 0x774/0x7F4, 女 0xB24/0xBA4 (ビット = index 1..954, 120 バイト),
//           フラグ 0x974 (flags.xml id k → ビット k-1, 204 個), トロフィー 0xA54 (trophy.json j → ビット j+1, 75 個),
//           一日一回 0xA94..0xAB3 = 0, レジェンド 0xA8C, 0xA8D = 0
// sec 0x09 / 0x1E: +0 お金, +4 ジャングルP, +8 ガッツP (u32, 0..999999)
// sec 0xF2: +0x54 ウォンテッドP, 男 map +0x128 pos +0x118/+0x11C/+0x120, 女 map +0x188 pos +0x178/+0x17C/+0x180
// sec 0x02: +8 u32 フレーム (時計の針 = fmod(f/21600 + 9, 12))
// sec 0x0E: Xorshift128 x 72 (16 バイトずつ)
```
