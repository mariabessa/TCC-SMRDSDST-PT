#!/usr/bin/env bash
# Uso: bash scripts/run_convergence.sh [BINARIO] [LISTA_INSTANCIAS] [DIR_SAIDA]
set -euo pipefail
export LC_ALL=C

binary=${1:-build/mainSMRDSDST}
list=${2:-scripts/convergence_instances.txt}
output_dir=${3:-results/SMRDSDST/Convergence_r6t6}

ptl_cap=${PTL_CAP:-"25:20000 50:110000 75:260000 100:450000 125:650000 150:850000"}
time_cap=${TIME_CAP:-"25:6 50:33 75:92 100:192 125:335 150:516"}
replicas=${REPLICAS:-6}
threads=${THREADS:-$replicas}
mcl=${MCL:-500}
temp_min=${TEMP_MIN:-0.01}
temp_distribution=${TEMP_DIST:-2}
update_type=${UPDATE_TYPE:-1}
update_freq=${UPDATE_FREQ:-4}
construction=${CONSTRUCTION:-random}
neighbor_mode=${NEIGHBOR_MODE:-random}
operators=${NEIGHBOR_OPERATORS:-1111111111}
export TMAX_MODE=${TMAX_MODE:-descent}

mkdir -p "$output_dir/curves" "$output_dir/logs"
mapfile -t instances < <(grep -v '^\s*$' "$list")

cat > "$output_dir/config.txt" <<CFG
date=$(date -Iseconds)
ptl_cap=$ptl_cap
time_cap=$time_cap
replicas=$replicas
threads=$threads
mcl=$mcl
temp_min=$temp_min
tmax_mode=$TMAX_MODE
temp_distribution=$temp_distribution
update_type=$update_type
update_freq=$update_freq
construction=$construction
neighbor_mode=$neighbor_mode
neighbor_operators=$operators
parallel_runs=1
instances=${#instances[@]}
CFG

for instance in "${instances[@]}"; do
  name=$(basename "$instance" .dat)
  if [[ -s "$output_dir/logs/$name.validation" ]]; then continue; fi
  jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
  ptl=""
  for pair in $ptl_cap; do [[ ${pair%%:*} == "$jobs" ]] && ptl=${pair##*:}; done
  [[ -z $ptl ]] && { echo "sem PTL para n=$jobs" >&2; exit 1; }
  limit=0
  for pair in $time_cap; do [[ ${pair%%:*} == "$jobs" ]] && limit=${pair##*:}; done
  temp_update=$(( ptl / update_freq ))
  NEIGHBOR_MODE="$neighbor_mode" NEIGHBOR_OPERATORS="$operators" \
    TIME_LIMIT="$limit" CONVERGENCE_CSV="$output_dir/curves/$name.csv" \
    "$binary" "$instance" pt "$temp_min" 1 "$replicas" "$mcl" "$ptl" \
    "$temp_distribution" "$update_type" "$temp_update" "$threads" \
    "$construction" 0.2 2 8 0.01 0.5 > "$output_dir/logs/$name.log"
  solution=$(awk -F= '$1 == "solution" { print $2 }' "$output_dir/logs/$name.log")
  sequence=$(awk -F= '$1 == "sequence" { print $2 }' "$output_dir/logs/$name.log")
  "$binary" "$instance" validate-solution "$solution" $sequence \
    | awk -F': ' '$1 == "overall" { print $2 }' > "$output_dir/logs/$name.validation"
  echo "$(date +%T) $name n=$jobs ptl=$ptl limite=${limit}s solution=$solution $(cat "$output_dir/logs/$name.validation")"
done
echo "curves=$output_dir/curves"
