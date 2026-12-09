# Yo-kai Editor 2 (v0.4.5) 仕様: どうぐ・そうび・だいじなもの・情報1/情報2・リスト共通処理・XML 表

Editor 2 の逆コンパイル (`yke2/decomp/functions/0x*.c`) と objdump、exe の .rdata を読んで確かめた内容。
括弧内の `0x……` は根拠にした関数のアドレス (Editor 2 の exe 上)。
「確認済み」は逆コンパイルと逆アセンブルの両方で数値を確かめたもの、
「実データ確認」は手元の真打セーブ 22 個 (`scratchpad/saves/*/game1.yw` を `tools/yw2save.py decrypt` で復号) で値の並びが
仕様どおりであることを見たもの。推測は **未確認** と書く。

---

## 0. 前提: セーブの読み書きの共通処理

### 0.1 Tab の土台 (Tab クラス)

| 項目 | 内容 | 根拠 |
|---|---|---|
| コンストラクタ | `Tab(SaveManager* mgr, QWidget* parent, int sectionId)`。`this+0x18` に sectionId (下位 8 ビットだけ使う)、`this+0x1c` に mgr | 0x421e70 (逆アセンブルで引数の順を確認) |
| read u8 / u16 / u32 | `mgr` が NULL なら 0。そうでなければ SaveManager の読み出しへ | 0x421db0 / 0x421dd0 / 0x421df0 |
| write u8 / u16 / u32 | `mgr` が NULL なら何もしない | 0x421e10 / 0x421e30 / 0x421e50 |

SaveManager 側の実体 (すべて **リトルエンディアン**。`QDataStream::setByteOrder(1)` = LittleEndian):

| 関数 | 幅 | 処理 |
|---|---|---|
| 0x41def0 | u8 読み | セクションを探し (0x41eaa0)、なければ 0。あれば `body[セクション本体の先頭 + offset]` を読む |
| 0x41dfc0 | u16 読み | 同上 (`operator>>(short&)`) |
| 0x41e090 | u32 読み | 同上 (`operator>>(int&)`) |
| 0x41e160 | u8 書き | セクションがなければ何もしない。あれば `本体先頭 + offset` に書く |
| 0x41e210 | u16 書き | 同上 |
| 0x41e2c0 | u32 書き | 同上 |

- 「セクション本体の先頭」= Section オブジェクトの `+0x28` (0x42ff10)。セクションの長さは `+0x24` (0x42afc0)、ID は `+0x20`。
  Section は 0x41f240 (セーブ解析) が 8 バイトの見出しの直後の位置を本体先頭として作る (0x42fe10)。
- **範囲チェックはない。** offset がセクションの長さを超えても、そのまま次のセクションへ読み書きしてしまう。
  各タブは「件数 × 1 件の大きさ = 真打のセクションの長さ」になる固定値を使っているので、真打では範囲内に収まる (下表)。
  3DS 版では書き込み前に `offset + 幅 <= セクションの長さ` を必ず確かめること (Editor 2 にはない安全策)。

### 0.2 セクションの探し方 (0x41eaa0)

```
// mgr の QTreeWidget を、文字列 QString::number(id & 0xff, 10) で
// findItems(text, Qt::MatchRecursive(0x40) | MatchExactly, column 0) し、
// 先頭の結果が type 0x3e9 (Section) ならそれを返す。なければ NULL。
```

- 木を **深さ優先で全部たどり、ID が最初に一致したセクション** を使う (子セクション 4/5/6/0x13 も見つかる)。
- 根拠: 0x41eaa0 の逆アセンブル `push $0x0; push $0x40; ... call findItems`。

### 0.3 各タブに渡すセクション ID (MainWindow コンストラクタ 0x41a710)

逆アセンブルで `push $id; push %edi(parent); push 0x1c(%edi)(mgr); call <ctor>` を確認済み。

| タブ (表示名) | クラス / コンストラクタ | セクション ID | 真打でのセクション長 |
|---|---|---|---|
| 妖怪 | YoukaiTab 0x422660 | 7 | 0x91e8 (= 0x196 件 × 0x5c) |
| どうぐ (ITEM) | ItemTab 0x42d790 | **4** | 0x1428 (= 0x1ae 件 × 0x0c) |
| そうび (EQUIPMENT) | EquipmentTab 0x42e210 | **5** | 0x5a0 (= 0x5a 件 × 0x10) |
| 魂 | SoulTab 0x4307c0 | 0x13 | 0x4b0 (= 0x64 件 × 0x0c) |
| だいじなもの (IMPORTANT) | ImportantTab 0x42ed10 | **6** | 0x5a0 (= 0xb4 件 × 0x08) |
| 妖怪大辞典 | MedalliumTab 0x431760 | 1 | — |
| 情報1 (INFO1) | Section1Tab 0x42f590 | **1** | 0x650 |
| 情報2 (INFO2) | Section9Tab 0x42ff40 | **9** | 0xfc |

ファイルを開いた後、MainWindow は全タブの `update()` (vtable +0xb4) を順に呼ぶ (0x41cfe0)。

---

## 1. リスト型タブ共通 (ListTab)

### 1.1 ListTab のメンバー (0x421fa0)

| オフセット | 意味 | 設定関数 |
|---|---|---|
| `+0x20` | itemsCount (件数) | setter 0x4223a0 / getter 0x4222d0 |
| `+0x24` | num1Offset (自動付番で番号1に足す値) | setter 0x4223b0 |
| `+0x28` | itemSize (1 件のバイト数) | setter 0x422390 |
| `+0x2c` | ListTab の UI (listWidget `+0xc`、検索欄 `+0x14`、自動付番ボタン `+0x2c`、リセット `+0x30`、適用 `+0x34`) | setupUi 0x416de0、文言 0x414f20 |

各タブの値 (逆アセンブルの `push` を確認済み):

| タブ | num1Offset | itemsCount | itemSize | 根拠 |
|---|---|---|---|---|
| ItemTab | 0x0000 | 0x1ae (430) | 0x0c | 0x42d850-0x42d869 |
| EquipmentTab | 0x1000 | 0x5a (90) | 0x10 | 0x42e2d0-0x42e2e9 |
| ImportantTab | 0x2000 | 0xb4 (180) | 0x08 | 0x42edd0-0x42edec |
| (参考) SoulTab | 0x3000 | 0x64 (100) | 0x0c | 0x430880-0x430899 |
| (参考) YoukaiTab | 0x0000 | 0x196 (406) | 0x5c | 0x42273c-0x422755 |

### 1.2 vtable の並び (ItemTab の vtable 0x442604 を読んで確認)

| vtable | 中身 | ItemTab | EquipmentTab | ImportantTab |
|---|---|---|---|---|
| +0xb4 | update() 一覧の文字を作り直す | 0x42dea0 | 0x42e960 | 0x42f230 |
| +0xb8 | loadCurrentItem() (共通) | 0x42e7e0 | 0x42e7e0 | 0x42e7e0 |
| +0xbc | loadItemAt(int row) | 0x42dd60 | 0x42e800 | 0x42f110 |
| +0xc0 | writeCurrentItem() (共通) | 0x42eab0 | 0x42eab0 | 0x42eab0 |
| +0xc4 | writeItemAt(int row) | 0x42dff0 | 0x42ead0 | 0x42f380 |

### 1.3 シグナルとスロット (0x421fa0 と各タブのコンストラクタ)

- listWidget `currentRowChanged(int)` → `loadItemAt(int)`
- 自動付番ボタン → `automaticNumbering()` (0x422160)
- リセット → `loadCurrentItem()` (選択中の行をセーブから読み直す)
- 適用 → `writeCurrentItem()` (選択中の行へ書く)
- 検索欄 `textChanged(QString)` → `updateFilter(QString)` (0x4223f0)
- 注意: 各タブのコンストラクタが ListTab と **同じ接続をもう一度** している (例 0x42d790 末尾)。
  このため 1 回の操作で loadItemAt / writeCurrentItem が 2 回ずつ動く。書く値は同じなので結果は変わらない。3DS 版では 1 回でよい。
- `setButtonsEnabled(bool)` (0x422360): 適用・リセット・自動付番の 3 つを有効/無効にする。起動直後は無効 (0x416de0)、update() で有効。
- Editor 2 には B2 にある「全部入れる」「消去」ボタンはない (UI 文字列にもない)。

### 1.4 update() (一覧の作り直し) — 3 タブとも同じ形

```cpp
// ItemTab 0x42dea0 / EquipmentTab 0x42e960 / ImportantTab 0x42f230
for (int i = 0; i < itemsCount; ++i) {
    uint32_t id = read_u32(4 + itemSize * i);           // 種類 ID
    int idx = combo.findData(id);                        // UserRole, MatchExactly|CaseSensitive (0x10)
    list[i].text = (idx < 0) ? tr("(UNKNOWN)")           // 日本語訳「(不明)」
                             : combo.itemText(idx);
}
setButtonsEnabled(true);
list.setCurrentRow(0);   // 毎回 0 行目へ戻る
loadCurrentItem();
```

- **空きの判定はない。** ID が 0 の空き枠は表に 0 がないので「(不明)」と表示されるだけ。
  ID が表にない (未知の) 項目も同じく「(不明)」。
- 自動付番 (1.6) だけは「ID (+4 の u32) が 0 でない = 使用中」として扱う。3DS 版の空き判定もこれに合わせて **ID == 0 を空き** とする。
- 実データ確認: 22 個のセーブすべてで、使用中の枠 (ID≠0) は先頭から詰まって並び (途中に空きなし)、
  ID が 0 の枠は 1 件分すべて 0 だった。使用中の ID はすべて XML 表にあった。

### 1.5 loadItemAt / writeItemAt の共通の形

```cpp
void loadItemAt(int row) {            // 範囲外 (row<0 || row>=itemsCount) は何もしない
    num1SB.setValue(read_u16(row*size + 0));
    num2SB.setValue(read_u16(row*size + 2));
    combo.setCurrentIndex(combo.findData(read_u32(row*size + 4)));  // 未知なら -1 (空欄)
    /* タブごとの個数欄 (下記) */
}
void writeItemAt(int row) {
    if (0 <= row && row < itemsCount) {
        write_u16(num1SB.value(), row*size + 0);
        write_u16(num2SB.value(), row*size + 2);
        if (combo.currentIndex() >= 0)                 // 種類が空欄なら ID は書かない (元の値を残す)
            write_u32(combo.currentData().toUInt(), row*size + 4);
        /* タブごとの個数欄 (下記) */
    }
    loadItemAt(row);                                   // 書いた後に読み直す (vtable +0xbc)
    list[row].text = 名前 or tr("(UNKNOWN)");          // update() と同じ決め方
}
```

- スピンボックスは Qt の QSpinBox (int)。読み込んだ値が上限を超えていると **上限に丸めて表示し、適用するとその丸めた値を書く**。
  (例: 個数欄の上限は 99。セーブに 100 以上があると適用で 99 になる。)
- ID はコンボボックスに入っている表の値しか書けない。

### 1.6 自動付番 automaticNumbering() (0x422160) — 確認済み

```cpp
if (QMessageBox::question(tr("CONFIRM"), tr("AUTOMATIC_NUMBERING_WARNING"),
                          Ok|Cancel, 既定=Cancel) == Ok) {
    writeCurrentItem();                    // まず画面の入力を選択行へ書き込む (vtable +0xc0)
    uint16_t k = 0;
    for (int i = 0; i < itemsCount; ++i) {
        if (read_u32(itemSize*i + 4) != 0) {               // ID が 0 でない枠だけ
            write_u16((uint16_t)(num1Offset + k), itemSize*i + 0);   // 番号1 = 基準値 + k
            write_u16((uint16_t)(k + 1),          itemSize*i + 2);   // 番号2 = k + 1
            ++k;
        }
    }
    update();                              // vtable +0xb4
}
```

- ID が 0 の枠の番号1/番号2 は書き換えない。
- 結果: どうぐ 0x0000,0x0001,… / そうび 0x1000,0x1001,… / だいじなもの 0x2000,0x2001,… と、番号2 = 1,2,3,…。
- 警告文 (日本語訳) は「…セクション7の領域が変更され…」と書いてあるが、実際に変わるのは **そのタブ自身のセクション** (Editor 1 からの文言の流用)。

番号1/番号2 の意味 (ゲーム側) — **未確認**。実データでの観察:
- 番号1 は種類ごとに一意で、基準値 (0 / 0x1000 / 0x2000) 以上。多くのセーブでは「基準値 + 枠の位置」だが、
  そうでないセーブもある (例: 1 個のセーブでどうぐ 102 件、そうび 5 件が位置と一致しない)。
- 番号2 は一意とは限らない (同じ値が複数ある)。並べ替え順や入手順のような値と思われるが **未確認**。
- ゲームが自動付番後の値を受け付けることは Editor 2 の機能として提供されているが、ゲーム内での検証はしていない (**未確認**)。

### 1.7 検索 updateFilter(QString) (0x4223f0)

- 文字列が空 → 全行を表示 (0x422280)。
- それ以外 → 全行を隠し (0x4222e0)、`listWidget.findItems(term, Qt::MatchContains(1))` に当たった行だけ表示。
  大文字小文字は区別しない (MatchCaseSensitive なし)。表示名 (「(不明)」を含む) が対象。

---

## 2. どうぐ (ItemTab) — セクション 4

| 項目 | 値 | 根拠 |
|---|---|---|
| セクション ID | 4 | 0x41a710 |
| 1 件の大きさ | 0x0c | 0x42d865 `push $0xc` |
| 件数 | 0x1ae = 430 (0x1ae × 0xc = 0x1428 = 真打のセクション長) | 0x42d859 |
| 先頭 | セクション 4 の本体先頭 + 0 | — |
| num1Offset | 0 | 0x42d850 |

1 件の中身 (offset は 1 件の先頭から):

| offset | 幅 | 符号 | UI (ラベル) | UI 範囲 | 読み / 書き |
|---|---|---|---|---|---|
| 0x00 | u16 | なし | 番号1 (NUM1) | 0〜65535 (setMaximum 0xffff) | 0x42dd60 / 0x42dff0 |
| 0x02 | u16 | なし | 番号2 (NUM2) | 0〜65535 | 同上 |
| 0x04 | u32 | なし | 種類 (TYPE) コンボ | 表の ID のみ | 同上 (コンボが空欄なら書かない) |
| 0x08 | u8 | なし | 個数 (QTY) | **0〜99** (setMinimum 0 のみ、上限は QSpinBox 既定の 99) | 同上 |
| 0x09〜0x0b | — | — | Editor 2 は読まない・書かない | — | 実データでは常に 0 |

- スピンボックスの範囲: ItemTabForm setupUi 0x4166f0。逆アセンブルで setMaximum (0x43d038) 0xffff が 2 回、
  setMinimum (0x43d03c) 0 が 1 回 (個数欄) だけであることを確認 (0x416a48, 0x416b4f, 0x416d5f)。
- 種類コンボの中身 (0x42d790、文字列は .rdata で確認):
  1. まず `creature` 表 (いきもの: 虫・魚) を XML の順に追加 (`push $0x441be0` = "creature")
  2. 次に `consume` 表 (どうぐ) を XML の順に追加 (`push $0x441bec` = "consume")
  - 表示名 = `name` 属性、データ = `id` (uint)。最初は未選択 (`setCurrentIndex(-1)`)。
  - 2 つの表の ID に重なりはない (creature 198 件、consume 205 件、計 403 件)。
- 実データ確認: セクション 4 にいきもの (ミンミンゼミ等) とどうぐが混ざって入っている。個数 (0x08) の実値は 0〜90 程度。

## 3. そうび (EquipmentTab) — セクション 5

| 項目 | 値 | 根拠 |
|---|---|---|
| セクション ID | 5 | 0x41a710 |
| 1 件の大きさ | 0x10 | 0x42e2e5 |
| 件数 | 0x5a = 90 (90 × 0x10 = 0x5a0) | 0x42e2dc |
| num1Offset | 0x1000 | 0x42e2d0 |

| offset | 幅 | 符号 | UI (ラベル) | UI 範囲 | 根拠 |
|---|---|---|---|---|---|
| 0x00 | u16 | なし | 番号1 | 0〜65535 | 0x42e800 / 0x42ead0 |
| 0x02 | u16 | なし | 番号2 | 0〜65535 | 同上 |
| 0x04 | u32 | なし | 種類 (コンボ) | 表の ID のみ | 同上 |
| 0x08 | u8 | なし | 個数1 (QTY1) | **0〜99** (setMinimum 0 のみ) | 同上 (逆アセンブル 0x42e871-0x42e893 で +8 と +0xc を u8 で読むのを確認) |
| 0x09〜0x0b | — | — | 読まない・書かない | — | 実データでは常に 0 |
| 0x0c | u8 | なし | 個数2 (QTY2) | **0〜99** (範囲の設定なし = Qt 既定) | 同上 |
| 0x0d〜0x0f | — | — | 読まない・書かない | — | 実データでは常に 0 |

- 範囲: EquipmentTabForm setupUi 0x415950 (setMaximum 0xffff ×2 = 0x415ca8/0x415daf、setMinimum 0 = 0x415fbf)。
- 個数2 の意味は **未確認** (実データでは大半が 0、まれに 2 など。装備中の数などの可能性)。
- 種類コンボ (0x42e210):
  1. `equipment` 表を XML の順に追加
  2. `battle` 表を追加しようとするが、GameData は `battle` を読み込まない (4 章) ので **何も増えない**。
- 表は 74 件。

## 4. だいじなもの (ImportantTab) — セクション 6

| 項目 | 値 | 根拠 |
|---|---|---|
| セクション ID | 6 | 0x41a710 |
| 1 件の大きさ | 0x08 | 0x42ede8 |
| 件数 | 0xb4 = 180 (180 × 8 = 0x5a0) | 0x42eddc |
| num1Offset | 0x2000 | 0x42edd0 |

| offset | 幅 | 符号 | UI (ラベル) | UI 範囲 | 根拠 |
|---|---|---|---|---|---|
| 0x00 | u16 | なし | 番号1 | 0〜65535 | 0x42f110 / 0x42f380 |
| 0x02 | u16 | なし | 番号2 | 0〜65535 | 同上 |
| 0x04 | u32 | なし | 種類 (コンボ) | 表の ID のみ | 同上 |

- 個数欄はない (B2 のような個数・フラグもない)。setupUi 0x416120 (setMaximum 0xffff ×2 のみ)。
- 種類コンボ: `important` 表 (162 件) を XML の順に追加 (0x42ed10)。表には同じ名前で ID が違うもの (「妖怪ウォッチ」×2 など) がある。

---

## 5. 情報1 (Section1Tab) — セクション 1

| 項目 | 内容 | 根拠 |
|---|---|---|
| 画面の項目 | 「残りガシャ回数」(REMAINING_CRANK_A_KAI) のスピンボックス 1 つだけ (objectName `gashaRemainingCB`) | 0x42f7e0, 0x42f8e0, .rdata 0x442a84 |
| 位置 | セクション 1 の本体先頭 + **0x150** | 0x42fdd0 (`push $0x150; call 0x421db0`) / 0x42f7c0 (`push $0x150; call 0x421e10`) |
| 幅 | **u8** (符号なし) | 同上 |
| UI 範囲 | 0〜**255** (setMaximum 0xff、0x42fb66) | 0x42f8e0 |
| update() | 0x42fdd0: u8 を読んで表示し、適用・リセットを有効化 | vtable / 接続文字列 0x442b40 `1update()` |
| apply() | 0x42f7c0: スピンボックスの値を u8 で書く | 接続文字列 0x442b4c `1apply()` |
| ボタン | リセット (`+0x18`) → update()、適用 (`+0x1c`) → apply() (0x42f590) | |

- 実データ確認: 値は 0, 3, 6, 85, 99 など。1 日の残り回数として妥当。
- Editor 2 の情報1 には **プレイ時間・名前・その他の項目はない**。トロフィーやレジェンド解放 (B2 の Section1Tab) もない。

## 6. 情報2 (Section9Tab) — セクション 9

| 項目 | 内容 | 根拠 |
|---|---|---|
| 画面の項目 | 「お金」(MONEY) のスピンボックス 1 つだけ (objectName `moneyCB`) | 0x430190, 0x430290, .rdata 0x442d20 |
| 位置 | セクション 9 の本体先頭 + **0x14** | 0x430780 (`push $0x14; call 0x421df0`) / 0x430170 (`push $0x14; call 0x421e50`) |
| 幅 | **u32** (読みは int としてスピンボックスへ) | 同上 |
| UI 範囲 | 0〜**999999** (setMaximum 0xf423f、0x430516) | 0x430290 |
| update() | 0x430780 | |
| apply() | 0x430170 | |

- 実データ確認: 22 個中ほとんどが 999999 (0x0f423f)、他に 25130、997846。
- B2 (妖怪ウォッチ バスターズ) では offset 0 だが、Editor 2 (妖怪ウォッチ2) は **0x14**。混同しないこと。
- 情報2 にもお金以外の項目はない。

---

## 7. XML 表 (GameData) の読み込み (0x4243c0)

- 一度だけ作られる静的オブジェクト (データ 0x50f400、初期化済みフラグ 0x50f408 bit0)。最初に表を使ったときに読み込む。
- 読み込む表の名前 (この順で一覧を作る): `ai, creature, consume, equipment, important, soul, youkai, youkaiNum`。
  `battle` は含まれない。
- ファイル: `":/data/data/%1.xml"` の `%1` に名前を入れた Qt リソース。**コードの中では言語を選んでいない。**
  - 言語ごとの XML は Qt リソースの「locale 付きリソース」として同じパスに入っている (RESOURCES.tsv の country/language 列)。
    `resources/data/data/` の `.ja.xml` などの名前は抽出ツール (extract_qrc.py) が付けたもの。
  - Qt (QResource) の選び方: 既定の QLocale (`QLocale::setDefault` の呼び出しは見当たらないので = OS のロケール) について
    ① 言語と国の両方が一致 → ② 言語が一致し国の指定なし → ③ 言語指定なし (C, 無印の `consume.xml` = 英語) の順。
  - 例: 日本語環境 → `*.ja.xml`、英国 → `*.en_GB.xml`、それ以外の未対応言語 → 無印 (英語)。
  - どの言語の表も ID の並びは完全に同じ (確認済み)。名前だけが違う。3DS 版は `.ja.xml` (または本体の言語に合わせて選択) でよい。
- XML の形: `<items><item id="10進数" name="名前"/>…</items>`。
  - `item` 要素ごとに `id` を `toUInt(10)` で数にし、`id` 以外の属性 (実際は `name` だけ) を `QHash<QString,QString>` に入れる。
  - 1 表 = `QList<QPair<uint id, QHash 属性>>`、XML の出現順。
- コンボボックスへの入れ方 (各タブ共通): `addItem(属性.value("name"), QVariant(uint id))` (0x423d50 = QHash::value)。
  `findData(id, Qt::UserRole, Qt::MatchExactly|Qt::MatchCaseSensitive)` で引き、最初に一致した行を使う。

| 表 | 件数 | 使うタブ |
|---|---|---|
| creature | 198 | どうぐ (先に追加) |
| consume | 205 | どうぐ (後に追加) |
| equipment | 74 | そうび |
| important | 162 | だいじなもの |

- 表示用の翻訳 (.qm) は `QLocale::system()` で `:/translations/translations/app_<locale>` を読み、失敗したら `app_en.qm` (main 0x41a3e0)。
  「(UNKNOWN)」の日本語訳は「(不明)」。

---

## 8. バイナリエディタ (ManualEditDialog)

| 項目 | 内容 | 根拠 |
|---|---|---|
| 開く | ダイアログ表示時に木の先頭のセクションを選び読み込む | 0x4259d0 |
| セクション切り替え | セーブ管理の木 (QTreeWidget) を共用。`currentItemChanged` → 選択行の文字 (10 進の ID) を toInt して読み込み | 0x425d10, 0x425aa0 |
| 読み込み | `getSectionData(id, 見出しなし)` = 本体だけ (`mid(本体先頭, 長さ)`、8 バイトの見出しと 4 バイトの末尾は含まない) | 0x425a00 → 0x41eb70 (第 4 引数 0) |
| 保存 | 「保存」(QDialogButtonBox::Save 0x800) を押した瞬間 (`pressed()`) に、表示中のデータの **先頭からセクションの長さ分** を読み、`body.replace(本体先頭, 長さ, データ)` で置き換える | 0x425bf0, 0x420120 |
| 閉じたあと | Save は accepted 扱いなので、ダイアログが閉じ (exec の戻り値 1)、全タブの update() が呼ばれる | 0x41cf10 |
| 切り替えた場合 | 保存せずに別のセクションへ切り替えると編集は捨てられる (警告文どおり) | 0x425a00 |

制約 (警告文 MANUAL_EDIT_WARNING_MESSAGE の内容と処理から):
- 保存はセクション単位。保存しないで切り替えると破棄。
- **長さを変えてはいけない。** 使っている QHexEdit は Insert キーで挿入モードにでき、Delete/Backspace で削除もできる。
  長くした場合は後ろが切り捨てられ (読むのは長さ分だけ)、短くした場合は `replace` で本体が縮み、見出しの長さと合わなくなって壊れる。
  Editor 2 は長さのチェックをしない。
- 3DS 版の方針: 上書きのみの 16 進エディタにし、保存時は必ず「セクションの長さちょうど」を同じ位置へ書き戻す。
- 親セクション (f1/f2/f3、3、8 など) も選べる。その本体には子セクションの見出しも含まれる。

---

## 9. 文字列の扱い (参考)

- この文書の対象タブ (どうぐ・そうび・だいじなもの・情報1・情報2) には **文字列の欄はない**。
- 参考: Tab の readString/writeString (0x421ed0 → 0x41f8f0、0x421f20 → 0x420850) は SaveManager `+0x1c` の bit0 が 1 なら
  **Shift_JIS**、0 なら **UTF-8** で変換する (妖怪のニックネームなどで使用、対象外)。
  - 読み: 指定バイト数の範囲で最初の 0 の手前まで。書き: 先頭から 1 文字ずつ増やして指定バイト数に収まる最長の文字列 + 0 を書く。
- その `+0x1c` はファイルを開いたとき 0x420220 で決まる:
  セクション 0xf2 の本体 +0 の u8 が 4 なら 3、そうでなくセクション 0xb の長さが 0x1394 なら 1、それ以外は 0。
  (真打では 0xb の長さ 0x1394。どの値がどの版かの対応は **未確認**。この値は文字コードの選択にしか使われていない。)

---

## 10. 3DS 版 (Qt なし C++) への移し方の例

```cpp
// セクション本体への読み書き (リトルエンディアン)。Editor 2 と違い範囲チェックを入れる。
struct SectionRef { uint32_t bodyOffset; uint32_t size; };   // 0x41f240 の解析結果
// ID 検索は木を深さ優先でたどり最初に一致したもの (0x41eaa0 と同じ)

// リスト型タブの定義 (Editor 2 の値そのまま)
struct ListDef { uint8_t sectionId; uint16_t num1Offset; uint16_t count; uint8_t entrySize; };
constexpr ListDef kItem      {0x04, 0x0000, 430, 0x0c};  // どうぐ
constexpr ListDef kEquipment {0x05, 0x1000,  90, 0x10};  // そうび
constexpr ListDef kImportant {0x06, 0x2000, 180, 0x08};  // だいじなもの

struct ListEntry {
    uint16_t num1;   // +0
    uint16_t num2;   // +2
    uint32_t id;     // +4  0 = 空き
    uint8_t  qty1;   // どうぐ +8 / そうび +8 (だいじなもの: なし)
    uint8_t  qty2;   // そうび +0xc のみ
};

// 自動付番 (0x422160 と同じ)
void autoNumber(Save& s, const ListDef& d) {
    uint16_t k = 0;
    for (int i = 0; i < d.count; ++i) {
        uint32_t base = i * d.entrySize;
        if (s.readU32(d.sectionId, base + 4) != 0) {
            s.writeU16(d.sectionId, base + 0, uint16_t(d.num1Offset + k));
            s.writeU16(d.sectionId, base + 2, uint16_t(k + 1));
            ++k;
        }
    }
}

// 情報1 / 情報2
constexpr uint8_t  kSecInfo1 = 0x01; constexpr uint32_t kOffCrankRemaining = 0x150; // u8, 0..255
constexpr uint8_t  kSecInfo2 = 0x09; constexpr uint32_t kOffMoney          = 0x14;  // u32, UI 0..999999
```

UI の上限 (Editor 2 と同じにする場合): 番号1/番号2 0〜65535、どうぐ個数 0〜99、そうび個数1/個数2 0〜99、
残りガシャ回数 0〜255、お金 0〜999999。これらは Editor 2 の画面の制限で、ゲームの上限かどうかは **未確認**。

---

## 11. まとめ

確認済み (逆コンパイル + 逆アセンブル、構造は実データでも一致):
- タブとセクション ID: どうぐ 4、そうび 5、だいじなもの 6、情報1 1、情報2 9。
- 1 件の大きさ・件数・番号1の基準値: どうぐ 0xc×430 / 0、そうび 0x10×90 / 0x1000、だいじなもの 0x8×180 / 0x2000。
  いずれも真打のセクション長とちょうど一致。
- 各欄: 番号1 u16 @0、番号2 u16 @2、ID u32 @4、どうぐ個数 u8 @8、そうび個数1 u8 @8・個数2 u8 @0xc。
  これ以外のバイトは読み書きしない。すべてリトルエンディアン、範囲チェックなし。
- UI 範囲: 番号 0〜0xffff、個数 0〜99 (Qt 既定の上限)、残りガシャ回数 0〜255、お金 0〜999999。
- 残りガシャ回数 = セクション 1 +0x150 の u8、お金 = セクション 9 +0x14 の u32。
- 自動付番の規則、(不明) の出し方、空きの扱い (ID 0 は自動付番だけが空きとみなす)、検索の動き。
- XML: 読む表の一覧 (battle はない)、どうぐのコンボは creature → consume の順、言語は Qt の locale 付きリソースで暗黙に選ぶ。
- バイナリエディタ: 本体だけを表示、保存は長さ分を同じ位置へ置き換え、長さチェックなし。

未確認:
- 番号1・番号2 のゲーム上の意味 (番号1 は種類内で一意、番号2 は重複あり、という観察のみ)。自動付番した値をゲームが問題なく扱うか。
- そうびの個数2 (+0xc) の意味。
- 各欄のゲーム側の上限 (個数 99、お金 999999 などは Editor 2 の画面の制限)。
- 元祖・本家のセーブで各セクションの長さが真打と同じか (Editor 2 は版を問わず同じ件数で読み書きする)。
- 0x420220 の版判定の値 (0/1/3) と版の対応。
- Editor 2 には プレイ時間・主人公名などの欄は存在しない (情報1 は残りガシャ回数、情報2 はお金だけ)。それらの位置は未調査。
