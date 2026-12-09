#!/usr/bin/env bash
# ビルドした ywtool で、フォルダ内の全セーブ (サブフォルダごとに head.yw + game*.yw) を往復させる
# usage: tools/roundtrip_all.sh <ywtool> <セーブのフォルダ>
tool=$1; root=$2; ok=0; n=0
for d in "$root"/*/; do
  for g in "$d"game*.yw; do
    [ -f "$g" ] || continue
    n=$((n+1)); r=$("$tool" roundtrip "$g" "$d/head.yw" 2>&1)
    case $r in MATCH*ywd-ok*) ok=$((ok+1));; *) echo "NG: $g: $r";; esac
  done
done
echo "$ok / $n 一致"
