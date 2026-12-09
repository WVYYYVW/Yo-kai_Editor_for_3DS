"""妖怪のランクと種族の表 (romfs/data/<ゲーム>/youkai_info.tsv) を作る。並べ替え (ランク順・種族順) に使う。

usage: python -I make_youkai_info.py <Emerick2/yo-kai-API の data/yokai_data のフォルダ> <jimmyhillis/yokai-watch の yokai.json>
                                    <romfs/data のフォルダ>

元にするデータ (どちらも公開のリポジトリ):
  - https://github.com/Emerick2/yo-kai-API   data/yokai_data/<n>.json  (日本語名・ゲームごとの図鑑番号・Tribue・Rang)
  - https://github.com/jimmyhillis/yokai-watch  yokai.json            (日本語名・class・rank)
妖怪の対応は、まずゲームごとの図鑑番号と日本語名が両方合うもの、次に日本語名だけで合うもの、の順に取る。

出力: 各行 "妖怪 ID<TAB>ランク (S/A/B/C/D/E、不明は空)<TAB>種族の番号 (下の TRIBES の順、不明は 0)"
"""
import glob
import json
import os
import sys
import unicodedata

# 種族の番号 (並べ替えの順。図鑑の並びに合わせる)。3DS 側の app.cpp の kTribeNames と同じ順
TRIBES = ['イサマシ', 'フシギ', 'ゴーケツ', 'プリチー', 'ポカポカ', 'ブキミー', 'ウスラカゲ', 'ニョロロン', '怪魔', 'エンマ', 'ボス']
TRIBE_ALIASES = {
    'Vaillant': 1, 'Brave': 1,
    'Mystérieu': 2, 'Mystérieux': 2, 'Mysterious': 2, 'Myterious': 2,
    'Costaud': 3, 'Tough': 3,
    'Mignon': 4, 'Charming': 4,
    'Bienveillant': 5, 'Heartful': 5,
    'Sombre': 6, 'Shady': 6,
    'Sinistre': 7, 'Eerie': 7,
    'Insaisissable': 8, 'Slippery': 8,
    'Perfide': 9, 'Wicked': 9, 'Kaima': 9,
    'Enma': 10, 'Emma': 10,
    'Boss Yo-kai': 11, 'Boss': 11,
}
RANKS = 'SABCDE'


def norm(s):
    return unicodedata.normalize('NFKC', s or '').replace(' ', '').replace('・', '')


def tribe_of(v):
    if not v:
        return 0
    v = v.strip()
    for k, n in TRIBE_ALIASES.items():
        if v.lower() == k.lower():
            return n
    return 0


def rank_of(v):
    v = (str(v) if v is not None else '').strip().upper()
    return v if len(v) == 1 and v in RANKS else ''


em_dir, jh_path, romfs = sys.argv[1], sys.argv[2], sys.argv[3]
em = []
for f in glob.glob(os.path.join(em_dir, '*.json')):
    e = json.load(open(f, encoding='utf-8'))
    ja = e.get('nom_original') or ((e.get('localized_names') or {}).get('Japanese') or [''])[0]
    em.append({'ja': norm(ja), 'ids': e.get('medallium_ids') or {}, 'rank': rank_of(e.get('Rang')),
               'tribe': tribe_of(e.get('Tribue'))})
jh = {}
for e in json.load(open(jh_path, encoding='utf-8')):
    if e.get('japanese'):
        jh[norm(e['japanese'])] = {'rank': rank_of(e.get('rank')), 'tribe': tribe_of(e.get('class'))}

for game in ('yw2', 'yw3'):
    by_num, by_name = {}, {}
    for e in em:
        n = e['ids'].get(game)
        if n and str(n).isdigit():
            by_num[int(n)] = e
        if e['ja']:
            by_name.setdefault(e['ja'], e)
    out, stats = [], {'番号と名前': 0, '名前': 0, '補い': 0, '不明': 0}
    for line in open(os.path.join(romfs, game, 'youkai.ja.tsv'), encoding='utf-8'):
        cols = line.rstrip('\n').split('\t')
        if len(cols) < 3 or not cols[0]:
            continue
        yid, idx, name = cols[0], cols[1], norm(cols[2])
        # 「おにぎり侍 (鬼斬り)」のような、とくせい違いの妖怪は ( ) の前の名前で探す
        base = norm(cols[2].split(' (')[0].split('（')[0])
        if name not in by_name and name not in jh:
            name = base
        rank, tribe = '', 0
        e = by_num.get(int(idx)) if idx.isdigit() else None
        if e and e['ja'] == name:
            stats['番号と名前'] += 1
        else:
            e = by_name.get(name)
            if e:
                stats['名前'] += 1
        if e:
            rank, tribe = e['rank'], e['tribe']
        j = jh.get(name)
        if j and (not rank or not tribe):
            stats['補い'] += 1
            rank, tribe = rank or j['rank'], tribe or j['tribe']
        if not rank and not tribe:
            stats['不明'] += 1
            continue
        out.append('%s\t%s\t%d' % (yid, rank, tribe))
    with open(os.path.join(romfs, game, 'youkai_info.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    print(game, len(out), stats)
