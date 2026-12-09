#!/usr/bin/env python3
"""妖怪ウォッチ3 スキヤキ: ガシャの景品予測 (Yo-kai Editor 3 の GashaTab / GashaLot の再現)。

仕様は docs/spec_yw3_gasha.md。根拠のアドレスは Yo-kai Editor 3 0.7.1 の exe。

使い方:
  python yw3gasha.py BODY.bin [-n N] [--data DIR] [--usa] [--menu] [--only ID,...]
  python yw3gasha.py BODY.bin --advance SEED[xK] ... --out NEW.bin

  BODY.bin  復号済みの本体 (yw3save.py の decrypt 結果。セクション列のみ)
  -n N      各行について次の N 回分を出す (Editor 3 の「進める」を N-1 回押したのと同じ)
  --data    gashaData.json / youkai.xml / consume.xml / equipment.xml のあるフォルダ
  --usa     「次の景品(USA)」の列も出す
  --menu    type 1 の行についてお品書き (lot ごとの候補) も出す
  --treasure  Editor 3 では数字のまま出る「〜の秘宝」(busters_hidden_treasure.xml) に名前を添える
  --advance SEED[xK]  乱数 SEED を K 回 (既定 1 回) 進める = Editor 3 の「進める」K 回。
                      1 回 = xorshift を 2 ステップ。--out を付けると「適用」と同じく
                      セクション 0x0E を書き戻した本体を保存する (暗号化は yw3save.py で)。
"""
import argparse
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import yw3save  # noqa: E402

SECTION_ID = 0x0E      # 0x41d9d5: GashaTab(save, parent, 0x0e)
MENU_RNG = 0x3A        # 0x43d690: GashaLot+0x18 = 0x3a (お品書き用の乱数)
ONI_COIN = 0x28451CCA  # 0x43f888: 鬼ガシャコイン (675617994)
LOT_NAMES = {1: '粗品', 2: '小当たり', 3: '中当たり', 4: '大当たり'}   # GashaLot LOT1..LOT4
M32 = 0xFFFFFFFF

DEFAULT_DATA = os.path.normpath(os.path.join(
    os.path.dirname(os.path.abspath(__file__)), '..', '..', 'yke3', 'resources', 'data', 'data'))


# ---------------------------------------------------------------- 乱数 (0x424ab0 / 0x4249e0)
class Xorshift:
    __slots__ = ('s',)

    def __init__(self, s=(0, 0, 0, 0)):
        self.s = list(s)

    def copy(self):
        return Xorshift(self.s)

    def next(self, n=0):
        """0x424ab0: 1 ステップ進めて新しい s[3] を返す (n>0 なら % n)。"""
        s = self.s
        t = (s[0] ^ (s[0] << 11)) & M32
        w = s[3]
        s[0], s[1], s[2] = s[1], s[2], w
        s[3] = (w ^ (w >> 19) ^ t ^ (t >> 8)) & M32
        return s[3] % n if n > 0 else s[3]

    def current(self, n=0):
        """0x4249e0: いまの s[3] を (n>0 なら符号なし % n で) 返してから 1 ステップ進める。"""
        v = self.s[3]
        self.next()
        return v % n if n > 0 else v


# ---------------------------------------------------------------- セーブ
def read_states(body):
    """0x4485b0: セクション 0x0E の本体を 16 バイトずつ {u32 LE x4} として読む。"""
    sec = yw3save.find(yw3save.parse(body), SECTION_ID)
    if sec is None:
        raise ValueError('セクション 0x0E がない')
    raw = body[sec.off:sec.off + sec.size]
    return sec, [Xorshift(struct.unpack_from('<4I', raw, 16 * i)) for i in range(len(raw) // 16)]


def write_states(body, sec, states):
    """0x448860 (+0x43cb20 適用): 全状態を LE で並べて同じ場所に書き戻す。長さは変わらない。"""
    raw = b''.join(struct.pack('<4I', *x.s) for x in states)
    assert len(raw) == (sec.size // 16) * 16
    return body[:sec.off] + raw + body[sec.off + len(raw):]


def get_rng(states, idx):
    """0x448370: 範囲外なら全 0 の状態 (0x424910)。"""
    return states[idx].copy() if 0 <= idx < len(states) else Xorshift()


def advance(states, idx):
    """0x448050 (「進める」0x43d860 → 0x448050): 状態 idx を 2 ステップ進める。範囲外は何もしない。"""
    if 0 <= idx < len(states):
        states[idx].next()
        states[idx].next()


# ---------------------------------------------------------------- 名前
class Names:
    def __init__(self, data_dir, treasure=False):
        def load(fn):
            p = os.path.join(data_dir, fn)
            if not os.path.exists(p):
                return {}
            txt = open(p, encoding='utf-8').read()
            return {int(m.group(1)): m.group(2)
                    for m in re.finditer(r'<item id="(\d+)"[^>]*?name="([^"]*)"', txt)}
        self.youkai = load('youkai.xml')
        self.consume = load('consume.xml')
        self.equipment = load('equipment.xml')
        # Editor 3 は引かない。トレジャーコインの「〜の秘宝」4 個だけがここにある (--treasure で補う)
        self.treasure = load('busters_hidden_treasure.xml') if treasure else {}

    def prize(self, pid, is_item):
        """0x43da90: is_item なら consume → equipment、そうでなければ youkai。無ければ 10 進の id。"""
        if is_item:
            if pid in self.consume:
                return self.consume[pid]
            if pid in self.equipment:
                return self.equipment[pid]
        elif pid in self.youkai:
            return self.youkai[pid]
        if pid in self.treasure:
            return '%d [%s]' % (pid, self.treasure[pid])
        return '%d' % pid

    def row(self, cid):
        """0x43bc50: 行見出し。id 0 = 鬼ガシャ、10 = ゲームコイン、他は consume の名前 (無ければ id)。"""
        if cid == 0:
            return '鬼ガシャ'
        if cid == 10:
            return 'ゲームコイン'
        return self.consume.get(cid, '%d' % cid)


# ---------------------------------------------------------------- 抽選 (0x43de40)
def find_match(num, weights):
    """0x43d930: 累積和が num を超えた最初の添字 (符号付き比較)。無ければ -1。"""
    acc = 0
    for i, w in enumerate(weights):
        acc += w
        if num < acc:
            return i
    return -1


def build_menu(obj, menu, counts):
    """type 1 のお品書き。counts = [(lot 番号, 個数), ...] の順に、重み付きで重複なしに選ぶ。"""
    out = {}
    for lot, k in counts:
        items = list(obj['lot%d' % lot])
        chosen = []
        for _ in range(k):
            w = [e[0] for e in items]
            i = find_match(menu.current(sum(w)), w)
            if i < 0:
                raise ValueError('lot%d の候補が足りない' % lot)
            chosen.append(items.pop(i))
        out[lot] = chosen
    return out


def draw(entry, states, usa=False, want_menu=False):
    """1 行分の「次の景品」。戻り値 (lot 番号, 景品 [重み, is_item, id], お品書き or None)。
    Editor 3 と同じく states は書き換えない (コピーで計算)。"""
    key = 'usa' if usa else 'japan'
    if key not in entry:
        return None                                   # 0x43df03: 空文字
    obj = entry[key]
    seed = int(entry.get('seed', 0))                  # 0x43d690: 無ければ 0
    rng = get_rng(states, seed)                       # 0x43e058
    menu = get_rng(states, MENU_RNG)                  # 0x43e070
    cid = int(entry['id'])
    typ = obj.get('type')

    if typ == 1:
        if cid == 0:                                  # 鬼ガシャ (0x43ebf4〜)
            menu = rng.copy()                         # 0x424a20 + 0x424b60
            for _ in range(seed):
                menu.current()
            m = build_menu(obj, menu, [(4, 3), (3, 5), (2, 5), (1, 5)])
            rn = rng.current(99)                      # 0x43f28a: push 0x63
            lot = 1 if rn < 15 else 2 if rn < 50 else 3 if rn < 90 else 4
        elif cid == ONI_COIN:                         # 鬼ガシャコイン (0x43f8c3〜)
            for _ in range(seed):
                menu.current()
            m = build_menu(obj, menu, [(4, 1), (3, 5), (2, 5)])
            rn = rng.current(100)                     # 0x43fba8
            lot = 2 if rn < 25 else 3 if rn < 60 else 4
        else:                                         # 普通のコイン (0x440099〜)
            for _ in range(seed):
                menu.current()
            m = build_menu(obj, menu, [(4, 1), (3, 5), (2, 5), (1, 5)])
            rn = rng.current(100)                     # 0x4404a8
            lot = 1 if rn < 36 else 2 if rn < 72 else 3 if rn < 96 else 4
        prize = m[lot][rng.current(len(m[lot]))]
        return lot, prize, (m if want_menu else None)

    if typ == 2:                                      # 0x440a95〜
        w = {k: [e[0] for e in obj['lot%d' % k]] for k in (1, 2, 3, 4)}
        rate = [sum(w[k]) for k in (1, 2, 3, 4)]
        rn = rng.current(sum(rate))
        if rn < rate[0]:
            lot = 1
        elif rn < rate[0] + rate[1]:
            lot = 2
        elif rn < rate[0] + rate[1] + rate[2]:
            lot = 3
        else:
            lot = 4
        i = find_match(rng.current(rate[lot - 1]), w[lot])
        if i < 0:
            raise ValueError('抽選が範囲外')
        return lot, obj['lot%d' % lot][i], None

    # 0x441415: type が 1/2 以外 (gashaData.json には無い)
    return 'raw', '%d-%d' % (rng.current(100), rng.current(25)), None


def fmt(names, res):
    if res is None:
        return ''
    lot, prize, _ = res
    if lot == 'raw':
        return prize
    return '%s (%s)' % (names.prize(int(prize[2]), bool(prize[1])), LOT_NAMES[lot])   # "%1 (%2)"


# ---------------------------------------------------------------- CLI
def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('body')
    ap.add_argument('-n', type=int, default=1)
    ap.add_argument('--data', default=DEFAULT_DATA)
    ap.add_argument('--usa', action='store_true')
    ap.add_argument('--menu', action='store_true')
    ap.add_argument('--treasure', action='store_true',
                    help='Editor 3 が数字のまま出す秘宝 4 個に名前を添える (Editor 3 には無い動き)')
    ap.add_argument('--only', default='', help='行番号 (0 始まり) をカンマ区切り')
    ap.add_argument('--advance', action='append', default=[], help='SEED[xK]')
    ap.add_argument('--out')
    a = ap.parse_args(argv)

    body = open(a.body, 'rb').read()
    sec, states = read_states(body)
    table = json.load(open(os.path.join(a.data, 'gashaData.json'), encoding='utf-8'))
    names = Names(a.data, a.treasure)

    for spec in a.advance:
        seed, _, k = spec.partition('x')
        for _ in range(int(k or 1)):
            advance(states, int(seed, 0))
    if a.out:
        open(a.out, 'wb').write(write_states(body, sec, states))
        print('書き出し: %s (セクション 0x0E, %d 状態)' % (a.out, len(states)))

    print('セクション 0x0E: off=0x%X size=0x%X 状態 %d 個 (お品書き用 #%d = %08X %08X %08X %08X)'
          % (sec.off, sec.size, len(states), MENU_RNG, *get_rng(states, MENU_RNG).s))
    only = {int(x) for x in a.only.split(',') if x.strip()}
    for row, e in enumerate(table):
        if only and row not in only:
            continue
        seed = int(e.get('seed', 0))
        st = get_rng(states, seed)
        print('[%2d] %s  id=%d seed=%d type=%s  state=%08X %08X %08X %08X'
              % (row, names.row(int(e['id'])), int(e['id']), seed,
                 e.get('japan', e.get('usa', {})).get('type'), *st.s))
        work = [x.copy() for x in states]
        for k in range(a.n):
            jp = draw(e, work, usa=False, want_menu=(a.menu and k == 0))
            line = '      %2d: 日本 %s' % (k + 1, fmt(names, jp))
            if a.usa:
                line += '  | USA %s' % fmt(names, draw(e, work, usa=True))
            print(line)
            if jp and jp[2]:
                for lot in (4, 3, 2, 1):
                    if lot in jp[2]:
                        print('          お品書き %s: %s' % (LOT_NAMES[lot], ', '.join(
                            names.prize(int(p[2]), bool(p[1])) for p in jp[2][lot])))
            advance(work, seed)
    return 0


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    sys.exit(main())
