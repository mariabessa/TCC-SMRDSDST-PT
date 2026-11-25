#!/usr/bin/env bash
# Uso:  bash scripts/run_teste_threads.sh ARQUIVO_ENV [THREADS="1 6"] [SAIDA]
set -euo pipefail
export LC_ALL=C

env_file=${1:?informe o arquivo de env}
thread_list=${2:-"1 6"}
out=${3:-results/SMRDSDST/Teste_threads}
only_n=${SO_N:-"25 50 75 100 125 150"}

binary=build/mainSMRDSDST
inst_dir=data/instances/Instances
anand_csv=data/instances/ILS-BS/ResultsILS-BS.csv

source "$env_file"
export PARALLEL=1          # uma instancia por vez, para medir o tempo sem competicao
export SEED=${SEED:-1}

subset="$out/instancias"
mkdir -p "$subset"
declare -A start=([25]=1 [50]=61 [75]=121 [100]=181 [125]=241 [150]=301)
count=0
for n in $only_n; do
  for r in 02 06 10 14 18; do
    idx=$(printf '%03d' "${start[$n]}")
    f="$inst_dir/in${r}_${idx}.dat"
    [[ -f "$f" ]] || { echo "instancia ausente: $f" >&2; exit 2; }
    got=$(awk 'NR == 1 { print $1; exit }' "$f")
    [[ "$got" == "$n" ]] || { echo "esperado n=$n em $f, achado n=$got" >&2; exit 2; }
    ln -sf "$(realpath "$f")" "$subset/$(basename "$f")"
    count=$((count + 1))
  done
done
echo "subconjunto: $count instancias em $subset"

for t in $thread_list; do
  echo "=== THREADS=$t  $(date -Is)"
  THREADS=$t bash scripts/run_baseline_batch.sh "$binary" "$subset" "$anand_csv" "$out/t$t"
done

summary="$out/resumo_threads.csv"
first=${thread_list%% *}
{
  printf 'n'
  for t in $thread_list; do printf ',tempo_s_t%s,gap_t%s' "$t" "$t"; done
  for t in $thread_list; do [[ $t != "$first" ]] && printf ',aceleracao_t%s' "$t"; done
  printf '\n'
  for n in $only_n all; do
    printf '%s' "$n"
    declare -A tm=()
    for t in $thread_list; do
      f=$(ls "$out/t$t"/baseline_ptl_*.csv | head -1)
      read -r tt gg < <(awk -F, -v n="$n" 'NR > 1 && (n == "all" || $2 == n) { s += $8; g += $10; c++ }
        END { if (c) printf "%.2f %.4f\n", s / c / 1000, g / c; else print "NA NA" }' "$f")
      tm[$t]=$tt
      printf ',%s,%s' "$tt" "$gg"
    done
    for t in $thread_list; do
      [[ $t == "$first" ]] && continue
      awk -v a="${tm[$first]}" -v b="${tm[$t]}" 'BEGIN { if (b > 0) printf ",%.2f", a / b; else printf ",NA" }'
    done
    printf '\n'
    unset tm
  done
} > "$summary"

echo
column -s, -t "$summary"
echo "resumo: $summary"
