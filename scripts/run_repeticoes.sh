#!/usr/bin/env bash
# Uso: bash scripts/run_repeticoes.sh ARQUIVO_ENV [PREFIXO_SAIDA] [R_INICIO] [R_FIM]
set -euo pipefail
export LC_ALL=C

env_file=${1:?informe o arquivo de env}
prefix=${2:-results/SMRDSDST/Baseline_irace311_rep}
first=${3:-1}
last=${4:-10}

source "$env_file"

for r in $(seq "$first" "$last"); do
  out="${prefix}${r}"
  if [[ -f "$out/DONE" ]]; then echo "rep $r ja concluida, pulando"; continue; fi
  echo "=== repeticao $r/$last (SEED=$r) -> $out  $(date -Is)"
  SEED=$r bash scripts/run_baseline_batch.sh build/mainSMRDSDST \
    data/instances/Instances data/instances/ILS-BS/ResultsILS-BS.csv "$out"
  touch "$out/DONE"
done
echo "REPETICOES_DONE $(date -Is)"
