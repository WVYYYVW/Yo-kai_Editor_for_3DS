# Yo-kai Editor for 3DS

作者: **WVYYYVW** ([GitHub](https://github.com/WVYYYVW))

3DS の上で動く、妖怪ウォッチ2 (元祖・本家・真打)・妖怪ウォッチ3 (スシ・テンプラ・スキヤキ)・妖怪ウォッチバスターズ (赤猫団・白犬隊・月兎組) のセーブエディタです。
ゲームのセーブを直接読み書きします。書き込む前には、セーブ領域の全ファイルを必ず SD カードにバックアップします。

### 妖怪ウォッチバスターズで編集できるもの

Yo-kai Editor Getto v0.4 の解析と実セーブ 3 個 (月兎組の前 2 個・後 1 個) で確かめた位置に合わせています。
月兎組のアップデートの前と後のどちらのセーブも開けます (枠の数はセーブに合わせて変わります)。

| 画面 | 内容 |
|---|---|
| 妖怪大辞典 | 見た / ともだち (470 体) |
| ともだち妖怪 (414 枠 / 月兎組 418 枠) | 種類、ニックネーム、レベル、経験値、IV (HP・ちから・ようりょく・まもり の 4 つ)、わざ 1〜3、持たせた そうび・魂 (選ぶ)、NEW!、持ち主 ID、入手番号、不明2 |
| どうぐ・そざい / バトル・そうび / だいじなもの / 魂 | 種類と個数 (バトル・そうびは持たせている数、魂はレベル・経験値) |
| プレイヤー | 鬼玉、記章、今日の残りガシャ回数、1 日のガシャ回数、オーラ |

一覧のツール: 選んでいる妖怪を複製、IVを修正、IDを修正、並びを直す (Getto の「妖怪番号更新」)、自動付番。
新しく加えた妖怪には、Getto の表にあるその妖怪の初期のわざが入ります。

セーブの場所: 月兎組のアップデートを当てた日本版では、セーブは追加データ (extdata) の `yw` で始まるフォルダに入ります。
アプリは通常のセーブ領域と追加データの両方を探し、見つかったものをそれぞれ一覧に出します (追加データの方は名前に「追加データ」と付きます)。

### 妖怪ウォッチ3 で編集できるもの

Yo-kai Editor 3 の解析 (`docs/spec_yw3_tabs.md`) に合わせています。セーブを開くと、どちらのゲームかを自動で見分けます。

| 画面 | 内容 |
|---|---|
| 妖怪大辞典 | ケータの図鑑 (954 体)。見た / ともだち |
| ともだち妖怪 (656 枠) | 種類、ニックネーム、レベル、さぼり度、せいかく、IV、スポーツクラブ、こうげき・ようじゅつ・ひっさつレベル、特別・NEW!・改造の印、持ち主 ID |
| どうぐ・そうび・だいじなもの・魂 | ケータの持ち物。どうぐは 620 枠すべて (Editor 3 は最後の 2 つを出せない) |
| イナホの持ち物 | どうぐ・そうび・だいじなもの |
| バスターズT・ゾンビナイト | 武器・防具・アイテムボックス・ポーチ (位置・強化値)、秘宝殿、ゾンビナイトの持ち物 |
| プレイヤー | お金・ジャングルポイント・ガッツポイント (ケータとイナホ)、今日の残りガシャ回数、予約された大辞典の枠、死なない、ウォンテッドポイント、ケータとイナホのいる場所、フラグ 204 個 (Editor 3 の一覧。名前は地名) |

一覧のツール: 選んでいる妖怪を複製、IVを修正 (特別な妖怪は HP16・他 8)、IDを修正、勝利ポーズ全部、自動付番。どうぐ (ケータ・イナホ) に いきもの全部。
プレイヤーのツール (X): 一日一回イベントリセット、レジェンド再解放 (Editor 3 と同じ。妖怪ウォッチ3 での意味はゲームで未確認)。

まだ無いもの: トロフィー、座標・時計、イナホの図鑑、ガシャの予測 (解析は `docs/spec_yw3_gasha.md` にあり)。

## インストール (FBI で QR コードを読み取る)

3DS の FBI で「Remote Install」→「Scan QR Code」を選び、下の QR コードにカメラを向けると、Releases のいちばん新しい CIA をそのままインストールできます。

| ふつうの版 (2・3・バスターズ) | 妖怪ウォッチ2 専用版 |
| :---: | :---: |
| ![YokaiEditor.cia の QR コード](docs/images/qr_yokaieditor.png) | ![YokaiEditorYW2.cia の QR コード](docs/images/qr_yokaieditor_yw2.png) |
| `YokaiEditor.cia` | `YokaiEditorYW2.cia` |

- QR コードの中身は `https://github.com/WVYYYVW/Yo-kai_Editor_for_3DS/releases/latest/download/<ファイル名>` で、新しい版を出しても作り直す必要はありません
  (Releases の CIA の名前を毎回同じにし、プレリリースにしないこと)
- 読み取りにくいときは、画面を拡大して QR コードを大きく映してください
- 一度入れたあとは、アプリのタイトル画面の「更新」(SELECT) で新しい版に入れ替えられます

## できること

| 画面 | 内容 |
|---|---|
| 妖怪大辞典 | 図鑑の順に全妖怪を一覧表示します (見た/ともだち/持っている数)。妖怪を選ぶと、持っている個体の一覧と編集画面に進みます。新しく加えることもできます。図鑑の状態を「見ていない/見た/ともだち」に変えられます。 |
| ともだち妖怪 | 持っている妖怪の一覧と編集画面です。編集できるのは種類、ニックネーム、レベル、経験値、さぼり度、せいかく、IV/EV/スポーツクラブ、こうげき・ようじゅつ・ひっさつわざのレベル、持ち物 (そうびか魂を選ぶ)、持ち主 ID、入手番号です。一覧のツール: 選んでいる妖怪を複製 (番号・入手番号は新しくし、持ち物は写さない)、IVを修正、IDを修正、自動付番、技レベルを最大に。加えた妖怪はゲームの「新しい順」で一番上に出ます。 |
| どうぐ・そうび・だいじなもの・魂 | 種類と個数 (魂はレベル・経験値) を編集します。追加と削除もできます。どうぐには「いきもの全部」(持っていない虫・魚を全部 1 つずつ加える) があります。 |
| プレイヤー | お金、今日の残りガシャ回数 |
| コード適用 | Editor 3 形式のコード (0/1/2・@セクション・4 ループ・70/71/72・8 検索・93) を、手入力または `sd:/3ds/YokaiEditor/codes/*.txt` から適用します。 |
| バックアップ | 一覧から選んで復元します (復元の直前にもバックアップを取ります)。手動でもバックアップできます。要らないものは Y で消せます (選んでいるもの・新しい 5 個を残して古いもの・すべて)。 |

すべての一覧で使える機能:

- **並べ替え** (Y): セーブの順、図鑑番号、名前 (五十音)、ID、個数、レベル、**ランク** (S → E)、**種族** (イサマシ族 → … の図鑑の並び)。それぞれ逆順にもできます。
  - ランク・種族は妖怪の一覧・妖怪大辞典・妖怪を選ぶ画面で使えます (妖怪ウォッチ2・3)。下画面の枠にも「ランク S・イサマシ族」の形で出します。
  - ランク・種族の表 (`3ds/romfs/data/<ゲーム>/youkai_info.tsv`) は `tools/make_youkai_info.py` で、公開のデータ ([Emerick2/yo-kai-API](https://github.com/Emerick2/yo-kai-API)、[jimmyhillis/yokai-watch](https://github.com/jimmyhillis/yokai-watch)) から作りました。ボスや一部の特別な妖怪 (2 は 10 体、3 は 40 体) は分からないので、並べると最後に来ます。
- **検索** (X): 名前の一部で探せます。ひらがなとカタカナ、全角と半角は区別しません。
- **空きを隠す、目印で絞り込む**
- 種類を選ぶ画面 (妖怪・アイテムの選択) でも、同じ並べ替えと検索が使えます。妖怪と魂は **種族・ランクで絞り込めます** (SELECT。魂は名前から元の妖怪を探し、その図鑑番号・種族・ランクを使います)。
- 魂の一覧のツール (L) で、選んでいる魂を複製できます (番号は新しくし、妖怪には持たせていない状態で加えます)。

Editor 3 から取り入れた機能:

- **複数選択と一括編集** (SELECT): 変えた項目だけを、選んだすべての枠に書き込みます。
- **色のテーマ**: タイトル画面のボタンで、明るい色 (白地に黒い文字。既定) と暗い色を切り替えられます。選んだテーマは SD の `3ds/YokaiEditor/config/theme` に残ります。
- **3gx プラグインの切り替え** (タイトル画面の「3gx」/ R): ゲームごとに、`luma/plugins/<タイトル ID>/` にある 3gx から使うものを 1 つ選べます。Luma は小文字の `.3gx` で終わる名前を最初に見つけた 1 つだけ読むので、使わないものは `.3gx.off` に名前を変えて止めます。
- **パソコンと Wi-Fi で 3gx をやり取り** (「3gx」→「パソコンと Wi-Fi でやり取りする」): 3DS の画面に出るアドレス (`http://<3DS の IP>:8080/`) を、同じ Wi-Fi のパソコンのブラウザで開くと、SD カードを抜かずに 3gx を送る・ダウンロードする・使うものを選ぶ・消すことができます。送り先は各ゲームのフォルダか、置き場 (`3ds/YokaiEditor/plugins/`) です。画面を開いている間だけ受け付けます。パスワードは無いので、同じ Wi-Fi の機器ならだれでも開けます (終わったら B で閉じてください)。
- **未適用の変更を青で表示**
- **枠の削除** (00 で埋めます)
- **コード適用**

Editor 2 にあったツール (一覧で L を押します):

- 自動付番
- IVを修正
- IDを修正

### 表示について

- **さぼり度** は、数値ではなくゲーム内の表示 (超まじめ・まじめ・すなお・気まま・ずぼら・超ずぼら) で出します。
  セーブの値 0〜5 とこの表示の対応は、実セーブでの分布から推定したものです。
- **せいかく** は、短気・れいせい・しんちょう … の 12 種類から選びます。
- **IV と EV** には説明を付けました (各項目の下の説明文。X で全文を表示)。
  - IV (個体値): 生まれつきの能力の配分です。5 つの能力で合計 40 点を分け合い、HP だけは 2 倍の値で入ります。
    「HP÷2 + ちから + ようりょく + まもり + すばやさ = 40」が正しい形です。
  - EV (努力値): 後から増える分です (0〜127)。
  - SC (スポーツクラブ): スポーツクラブで鍛えた分です (−10〜25)。マイナスにもなります。

## 操作

初めて起動したときは **使い方** (6 ページ) が出ます。閉じると `sd:/3ds/YokaiEditor/config/seen_intro` が作られ、次からは出ません。
タイトル画面の X (「使い方」ボタン) から、いつでも見直せます。

画面は **上画面に一覧**、**下画面に選んでいるものと操作ボタン** を出す配置です。

- 下画面の「選んでいるもの」の枠を上下になぞると、上画面の一覧が動きます。▲▼ で 1 ページずつ動かせます。
- 枠をタップすると決定 (A と同じ) です。
- 編集画面では、下画面のボタンで −10 / −1 / +1 / +10 (プレイヤーは ±1000) と、適用・元に戻す・削除ができます。
- 画面は暗い無彩色に赤を 1 色だけ差した、細い線と平らな面のミニマルなデザインです。押したボタンが少し沈む、触れた所に薄い輪が出る、画面が切り替わるときにすべり込む、などの控えめな動きを付けています。

| ボタン | 一覧 | 編集画面 |
|---|---|---|
| A | 開く・選ぶ | 項目を変える (数値はテンキー、種類は一覧から) |
| B | 戻る | 戻る (未適用の変更があれば確認) |
| X | 追加 | — |
| Y | 並べ替え・絞り込み | — |
| L | ツール | (←→ と一緒に押すと ±10) |
| SELECT | 複数選択の開始・終了 | — |
| START | (複数選択中) 一括編集 | 適用 |
| ←→ | — | 数値を ±1 |

メインメニューで START を押すか「保存する」を選ぶと、ゲームのセーブに書き戻します。

## バックアップ

`sd:/3ds/YokaiEditor/backups/<タイトル ID>/<日時>_<理由>/` に、セーブ領域の全ファイルをそのままコピーします。
コピーした後に読み直して、内容を確かめます。

| 理由 | 取るとき |
|---|---|
| `open` | (以前の版のみ) セーブを開いたとき。今は開くだけではバックアップしません |
| `before-write` | 書き戻す直前 |
| `before-restore` | 復元する直前 |
| `manual` | 手動 |

書き戻すときは、作ったファイルを一度読み直して元の内容と一致することを確かめてから書き込みます。
書き込んだ後にもう一度読み、書いた内容と同じかを確認します。

## ビルド (Windows)

1. **devkitPro を入れる**: [devkitPro のインストーラ](https://github.com/devkitPro/installer/releases) (`devkitProUpdater-*.exe`) を実行し、
   部品の選択で **3DS Development** にチェックを入れます (libctru・citro2d・citro3d・3dsxtool などが入ります)。
   すでに devkitPro がある場合は、devkitPro の MSYS2 (スタートメニューの「MSYS2」) で次を実行します。
   ```sh
   pacman -S 3ds-dev
   ```
   アプリ内アップデートの通信に使う部品も入れます (devkitPro の MSYS2 で)。
   ```sh
   pacman -S 3ds-curl 3ds-mbedtls 3ds-zlib
   ```
2. **makerom と bannertool を `3ds` フォルダに置く** (CIA を作るときだけ必要):
   - makerom: [Project_CTR のリリース](https://github.com/3DSGuy/Project_CTR/releases) の Windows 用 zip から `makerom.exe`
   - bannertool: [bannertool のリリース](https://github.com/Epicpkmn11/bannertool/releases) の zip の `windows-x86_64/bannertool.exe`
3. **ビルドする**: devkitPro の MSYS2 で、このリポジトリの `3ds` フォルダに移って `make` を実行します。
   ```sh
   cd /c/<リポジトリの場所>/3ds
   make          # YokaiEditor.3dsx と YokaiEditor.cia ができる
   make 3dsx     # Homebrew Launcher 用の .3dsx だけ
   make YW2_ONLY=1   # 妖怪ウォッチ2 専用版 (YokaiEditorYW2.cia)
   ```
4. **3DS に入れる**: `YokaiEditor.cia` を SD カードにコピーし、FBI などでインストールします
   (`.3dsx` は `sd:/3ds/` に置けば Homebrew Launcher から起動できます)。

- アイコンとタイトル (`3ds/assets/icon.smdh`) は `tools/make_smdh.py` で作ったものを使います。
  日本語のタイトルをコマンドラインで渡すと、Windows では文字化けすることがあるためです。
  アイコンとバナーの絵 (`3ds/assets/icon.png`、`banner.png`) は、`3ds/assets/src/icon_source.png` から `tools/make_assets.py` で作ります。
  バナーは暗い無地に絵と英字の題字を置いたミニマルな絵で、題字のフォントは Ubuntu (Ubuntu Font Licence、WSL の `/usr/share/fonts/truetype/ubuntu/` にあるもの) です。
  `python tools/make_assets.py 3ds/assets - <Ubuntu フォントのフォルダ>`
- HOME メニューでアプリを選んだときに鳴る曲 (`3ds/assets/banner.wav`、約 1.9 秒、ステレオ・16 ビット・44.1 kHz) は、このアプリのために作った静かな曲で、`tools/make_banner_sound.py` で作ります。

### 妖怪ウォッチ2 専用版 (YokaiEditorYW2.cia)

妖怪ウォッチ2 (元祖・本家・真打) だけを編集する版です。`make YW2_ONLY=1` で作ります。

- タイトル ID・名前 (「妖怪ウォッチ2 セーブエディタ」)・アイコン (右下に「2」の印) がふつうの版と別なので、両方を並べて入れられます。
  バナーと曲はふつうの版と同じです。
- 妖怪ウォッチ3・バスターズのセーブは一覧に出さず、開こうとしても断ります。romfs には 2 の表だけを入れるので、少し小さくなります。
- バックアップと設定 (テーマなど) は、ふつうの版と同じ `sd:/3ds/YokaiEditor/` を使います。
- アプリ内の更新は、Releases の `YokaiEditorYW2.cia` を取ってきます。Releases には `YokaiEditor.cia` と `YokaiEditorYW2.cia` の両方を載せてください。
- アイコンは `python tools/make_smdh.py --yw2 3ds/assets/icon.png 3ds/assets/icon_yw2.smdh` で作ります。

### 動くバナー (HOME メニューでアプリを選んだときの上画面)

HOME メニューのバナーは、ふだんは動かない静止画 (`3ds/assets/banner.png`) です。
`make BANNER3D=1` としたときだけ、動くバナー `3ds/assets/banner.cgfx` を使います (リポジトリに作ったものを入れてあります。pycgfx 6c2e0cd で変換)。
絵や動きを変えたときだけ、次の手順で作り直します。
キャラクターがふわふわ揺れ、題名が脈打ち、星がきらめく 3D バナーです (2.4 秒で 1 周)。
動きは板ごとの位置・回転・大きさだけにしてあります。骨で変形させる動きは、実機の HOME メニューが固まることがあるためです。

1. glTF を作る: `python tools/make_banner3d.py 3ds/assets` → `3ds/assets/banner3d/banner.gltf`
   (`--preview out.gif` を付けると、動きの目安の GIF も作ります)
2. [pycgfx](https://github.com/skyfloogle/pycgfx) (MIT) で CGFX に変換する:
   ```sh
   pip install gltflib pillow
   git clone https://github.com/skyfloogle/pycgfx
   python pycgfx/main.py 3ds/assets/banner3d/banner.gltf 3ds/assets/banner.cgfx
   ```
   512KB を超えると 3DS では使えません (超えると警告が出ます)。
3. `make` で CIA を作り直す。動かない・HOME メニューが固まる場合は `banner.cgfx` を消すと静止画に戻ります。
- `3ds/romfs/data/yw2/*.tsv` は Yo-kai Editor 2 の XML から `tools/convert_data.py` で作ります。
- `3ds/romfs/data/sjis.bin` は `tools/make_sjis.py` で作ります。日本語版のニックネームは Shift_JIS で入っているためです。

### PC での確認 (ywtool)

```sh
g++ -std=c++17 -O2 -Icore/include core/src/*.cpp pc/ywtool.cpp -o build/ywtool
./build/ywtool roundtrip game1.yw head.yw          # 開いて何も変えずに保存し、元と 1 バイトも違わないか
./build/ywtool show      game1.yw head.yw 3ds/romfs # 編集項目の定義で読んだ内容を表示
./build/ywtool selftest  game1.yw head.yw 3ds/romfs out.yw   # 書き換え → 保存 → 読み直しの確認
```

## 構成

```
core/   セーブの暗号・セクション・編集項目 (3DS と PC で共通。外部ライブラリなし)
3ds/    3DS アプリ (libctru + citro2d)
pc/     確認用のコマンドラインツール
tools/  データ変換、画像の生成、Python での試作
docs/   セーブの仕様 (Yo-kai Editor 2 の解析と実セーブでの確認結果)
```

## まだ確かめていないこと

- 元祖・本家のセーブ (手元のセーブはすべて真打)。図鑑の位置 (0x400 / 0x440 / 0x5EC) は Editor 2 のコードの値で、実データで確かめていません。
- 新しく加えた妖怪が、ゲーム内で正しく扱われるか。
  - 同じ種類の妖怪を持っていれば、その個体を見本にします。
  - 持っていなければ、最初の妖怪を見本にします。
  - その上で、種類、レベル 1、IV、持ち主、通し番号を設定し、妖怪の並び (セクション 0x0a) にも加えます。
- さぼり度の値と表示の対応 (上に書いたとおり、推定です)。

## クレジット

- 作者: WVYYYVW
- 元にしたエディタ: Yo-kai Editor / Yo-kai Editor 2 / Yo-kai Editor 3 / Yo-kai Editor B2 / Yo-kai Editor Getto (togenyan)
- 妖怪のランク・種族のデータ: [Emerick2/yo-kai-API](https://github.com/Emerick2/yo-kai-API)、[jimmyhillis/yokai-watch](https://github.com/jimmyhillis/yokai-watch)
- 使った道具: devkitPro (libctru・citro2d・citro3d)、curl、Mbed TLS、zlib

## 参考

- Yo-kai Editor / Yo-kai Editor B2 (togenyan, MIT License): セーブの暗号とセクションの仕組み
- Yo-kai Editor 2 / Yo-kai Editor 3: 機能と項目の位置 (動作を解析して確認しました)
- Yo-kai Editor Getto v0.4 (togenyan, MIT License): バスターズのデータ表・わざの初期値・項目の位置 (`docs/spec_ywb_save.md`)
- yw_save (togenyan, MIT License): バスターズの鍵の作り方とセクションの並べ替え
