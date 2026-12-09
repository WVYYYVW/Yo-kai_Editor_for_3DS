"""Yo-kai Editor 2 から取り出したデータ表 (XML) を、3DS アプリの romfs に入れる TSV に変換する。

usage: python -I convert_data.py <XML のフォルダ (resources/data/data)> <出力フォルダ (romfs/data/yw2)>
       python -I convert_data.py --yw3 <Editor 3 の XML のフォルダ> <出力フォルダ (romfs/data/yw3)>
       python -I convert_data.py --ywb <Editor Getto から取り出した XML のフォルダ> <出力フォルダ (romfs/data/ywb)>

出力: <表の名前>.<言語>.tsv   各行 "id<TAB>index<TAB>name" (無い値は空)
  妖怪ウォッチ2: 言語は ja (日本語) と en (既定の XML = 英語)。
  妖怪ウォッチ3: Editor 3 の表は日本語だけ (<表>.xml) なので ja だけを作る。
"""
import os
import sys
import xml.etree.ElementTree as ET

yw3 = sys.argv[1] == '--yw3'
ywb = sys.argv[1] == '--ywb'          # 妖怪ウォッチバスターズ (月兎組): Yo-kai Editor Getto の表
args = sys.argv[2:] if (yw3 or ywb) else sys.argv[1:]
src, dst = args[0], args[1]
os.makedirs(dst, exist_ok=True)
tables = ['youkai', 'youkaiNum', 'creature', 'equipment', 'ai', 'soul', 'important', 'consume']
if yw3:
    tables += ['hackslash', 'busters_equipment', 'busters_hidden_treasure', 'map', 'flags']
if ywb:
    tables = ['youkai', 'technic', 'consume', 'battle', 'element', 'equipment', 'important', 'soul', 'aura']
langs = (('ja', ''),) if yw3 else (('ja', '.ja'), ('en', ''))
for t in tables:
    for lang, suffix in langs:
        path = os.path.join(src, t + suffix + '.xml')
        rows = []
        for item in ET.parse(path).getroot().iter('item'):
            name = (item.get('name') or '').replace('\t', ' ').replace('\n', ' ')
            index = item.get('index', '')
            if yw3 and t == 'youkaiNum':      # Editor 3 の youkaiNum は id がそのまま図鑑番号 (index は無い)
                index = item.get('id', '')
            rows.append('%s\t%s\t%s' % (item.get('id', ''), index, name))
        with open(os.path.join(dst, '%s.%s.tsv' % (t, lang)), 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(rows) + '\n')
        print('%-10s %s %4d' % (t, lang, len(rows)))
if ywb:
    # 妖怪ごとのわざの初期値 (Editor Getto の youkai.json: 妖怪 ID → [わざ1, わざ2, わざ3])。
    # 新しく加える妖怪に入れる。行の形: <妖怪 ID>\t\t<わざ1> <わざ2> <わざ3>
    import json
    path = os.path.join(src, 'techdefault.json')
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            j = json.load(f)
        rows = ['%s\t\t%s' % (k, ' '.join(str(x) for x in v)) for k, v in j.items()]
        for lang in ('ja', 'en'):
            with open(os.path.join(dst, 'techdefault.%s.tsv' % lang), 'w', encoding='utf-8', newline='\n') as f:
                f.write('\n'.join(rows) + '\n')
        print('%-10s    %4d' % ('techdefault', len(rows)))
