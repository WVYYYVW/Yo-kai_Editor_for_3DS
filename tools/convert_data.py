"""Yo-kai Editor 2 から取り出したデータ表 (XML) を、3DS アプリの romfs に入れる TSV に変換する。

usage: python -I convert_data.py <XML のフォルダ (resources/data/data)> <出力フォルダ (romfs/data/yw2)>

出力: <表の名前>.<言語>.tsv   各行 "id<TAB>index<TAB>name" (無い値は空)
  言語は ja (日本語) と en (既定の XML = 英語)。
"""
import os
import sys
import xml.etree.ElementTree as ET

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
tables = ['youkai', 'youkaiNum', 'creature', 'equipment', 'ai', 'soul', 'important', 'consume']
for t in tables:
    for lang, suffix in (('ja', '.ja'), ('en', '')):
        path = os.path.join(src, t + suffix + '.xml')
        rows = []
        for item in ET.parse(path).getroot().iter('item'):
            name = (item.get('name') or '').replace('\t', ' ').replace('\n', ' ')
            rows.append('%s\t%s\t%s' % (item.get('id', ''), item.get('index', ''), name))
        with open(os.path.join(dst, '%s.%s.tsv' % (t, lang)), 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(rows) + '\n')
        print('%-10s %s %4d' % (t, lang, len(rows)))
