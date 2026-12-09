"""Yo-kai Editor Getto (v0.4) の exe から、日本語と英語のデータ表を名前付きの XML にして出す。
わざの初期値の表 (妖怪 ID → わざ 3 つ、Getto の youkai.json) も techdefault.json として出す。

usage: python -I extract_getto_tables.py <Yo-kai Editor Getto.exe> <出力フォルダ>
その後: python -I convert_data.py --ywb <出力フォルダ> ../3ds/romfs/data/ywb
"""
import sys, re, zlib, os
exe, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
d = open(exe, 'rb').read()
blobs = []
for m in re.finditer(rb'\x78[\x01\x5e\x9c\xda]', d):
    try:
        do = zlib.decompressobj(); x = do.decompress(d[m.start():m.start() + 4_000_000])
    except Exception:
        continue
    if do.eof and b'<items' in x[:200]: blobs.append(x)
    if do.eof and x.lstrip()[:1] == b'{' and b'[' in x[:200]:
        open(os.path.join(out, 'techdefault.json'), 'wb').write(x)
for m in re.finditer(rb'<\?xml[^>]*>\s*<items', d):
    e = d.find(b'</items>', m.start()) + len(b'</items>')
    blobs.append(d[m.start():e])
# 表ごとの 2 番目の項目の英語名 (英語版を見分ける) と、日本語版の見分け方 (2 番目の項目の id)
second_en = {'technic': None, 'youkai': 'Undy', 'consume': 'Yellow Coin', 'equipment': 'Starling Sword',
             'soul': 'Slimamander Soul', 'element': 'Mysterious Shard', 'aura': 'Sure Jackpot',
             'important': 'Gratitude Trophy', 'battle': 'Plum Rice Ball'}
first_id = {'technic': '4015396270', 'youkai': '2046011958', 'consume': '367732779', 'equipment': '2870987530',
            'soul': '1178824207', 'element': '2592718716', 'aura': '2415208695', 'important': '1332445335',
            'battle': '3379315793'}
jp = re.compile('[぀-ヿ一-鿿]')
found = {}
for x in blobs:
    s = x.decode('utf-8', 'replace')
    items = re.findall(r'<item ([^>]*?)/?>', s)
    if len(items) < 2: continue
    ids = [re.search(r'id="(\d+)"', it).group(1) for it in items[:3]]
    names = [re.search(r'name="([^"]*)"', it).group(1) for it in items[:3]]
    for t in first_id:
        if first_id[t] not in ids and not (t == 'technic' and len(items) > 900): continue
        if t == 'technic' and len(items) < 900: continue
        if t != 'technic' and ids[0] != first_id[t] and not (t == 'soul' and ids[0] == '3927021870'): continue
        if jp.search(''.join(names)) and not re.search('[가-힯]', ''.join(names)):
            found.setdefault((t, 'ja'), s)
        elif second_en[t] and names[1] == second_en[t]:
            found.setdefault((t, 'en'), s)
        elif t == 'technic' and names[1] == "A Father's Scorn":
            found.setdefault((t, 'en'), s)
for (t, lang), s in sorted(found.items()):
    open(os.path.join(out, t + ('.ja' if lang == 'ja' else '') + '.xml'), 'w', encoding='utf-8').write(s)
    print(t, lang, len(re.findall('<item ', s)))
