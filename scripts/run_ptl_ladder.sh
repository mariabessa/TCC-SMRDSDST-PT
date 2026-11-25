#!/usr/bin/env bash
# Uso: bash scripts/run_ptl_ladder.sh [BINARIO] [LISTA_INSTANCIAS] [DIR_SAIDA]
set -euo pipefail
export LC_ALL=C

binary=${1:-build/mainSMRDSDST}
list=${2:-scripts/ladder_instances.txt}
output_dir=${3:-results/SMRDSDST/PTL_ladder_311}

ptl_max=${PTL_MAX:-"25:7500 50:43000 75:102000 100:183000 125:261000 150:332000"}
time_cap=${TIME_CAP:-"25:6 50:33 75:92 100:192 125:335 150:516"}
levels=${LEVELS:-"1 2 4 8"}
min_gain=${MIN_GAIN:-0.05}
anand_csv=${ANAND_CSV:-data/instances/ILS-BS/ResultsILS-BS.csv}
replicas=${REPLICAS:-6}
threads=${THREADS:-$replicas}
mcl=${MCL:-500}
temp_min=${TEMP_MIN:-0.01}
temp_distribution=${TEMP_DIST:-2}
update_type=${UPDATE_TYPE:-1}
update_freq=${UPDATE_FREQ:-4}
construction=${CONSTRUCTION:-beam}
operators=${NEIGHBOR_OPERATORS:-0111100001}
export TMAX_MODE=${TMAX_MODE:-descent} NEIGHBOR_MODE=${NEIGHBOR_MODE:-random}
export NEIGHBOR_OPERATORS=$operators

lookup() { local v=""; for pair in $1; do [[ ${pair%%:*} == "$2" ]] && v=${pair##*:}; done; echo "$v"; }

mkdir -p "$output_dir/logs"
results="$output_dir/ladder.csv"
[[ -f $results ]] || echo "jobs,level,ptl,instance,cmax,anand_best,gap_percent,time_ms,validation" > "$results"

cat > "$output_dir/config.txt" <<CFG
date=$(date -Iseconds)
ptl_max=$ptl_max
time_cap=$time_cap
levels=$levels (x PTL_MAX/8)
min_gain=$min_gain
replicas=$replicas
threads=$threads
mcl=$mcl
temp_min=$temp_min
tmax_mode=$TMAX_MODE
temp_distribution=$temp_distribution
update_type=$update_type
update_freq=$update_freq
construction=$construction
neighbor_operators=$operators
CFG

mapfile -t instances < <(grep -v '^\s*$' "$list")
declare -A by_size
for instance in "${instances[@]}"; do
  jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
  by_size[$jobs]+="$instance "
done

summary="$output_dir/summary.txt"
: > "$summary"
chosen_all=""

for jobs in $(printf '%s\n' "${!by_size[@]}" | sort -n); do
  max=$(lookup "$ptl_max" "$jobs")
  limit=$(lookup "$time_cap" "$jobs")
  gaps=() ptls=() chosen="" status=""
  for level in $levels; do
    ptl=$(( max * level / 8 ))
    temp_update=$(( ptl / update_freq ))
    for instance in ${by_size[$jobs]}; do
      name=$(basename "$instance" .dat)
      log="$output_dir/logs/${name}_L${level}.log"
      if grep -q "^$jobs,$level,$ptl,$name," "$results"; then continue; fi
      TIME_LIMIT="${limit:-0}" "$binary" "$instance" pt "$temp_min" 1 "$replicas" "$mcl" "$ptl" \
        "$temp_distribution" "$update_type" "$temp_update" "$threads" \
        "$construction" 0.2 2 8 0.01 0.5 > "$log"
      cmax=$(awk -F= '$1 == "solution" { print $2 }' "$log")
      sequence=$(awk -F= '$1 == "sequence" { print $2 }' "$log")
      time_ms=$(awk -F= '$1 == "time_ms" { print $2 }' "$log")
      validation=$("$binary" "$instance" validate-solution "$cmax" $sequence | awk -F': ' '$1 == "overall" { print $2 }')
      best=$(awk -F, -v n="$name.dat" '$1 == n { print $2; exit }' "$anand_csv")
      gap=$(awk -v c="$cmax" -v b="$best" 'BEGIN { printf "%.4f", 100 * (c - b) / b }')
      echo "$jobs,$level,$ptl,$name,$cmax,$best,$gap,$time_ms,$validation" >> "$results"
      echo "$(date +%T) n=$jobs ptl=$ptl $name cmax=$cmax gap=$gap% $validation"
    done
    gap=$(awk -F, -v j="$jobs" -v l="$level" '$1 == j && $2 == l { s += 100 * ($5 - $6) / $6; k++ } END { printf "%.4f", s / k }' "$results")
    echo "n=$jobs ptl=$ptl gap_medio=$gap%" | tee -a "$summary"
    gaps+=("$gap") ptls+=("$ptl")
    k=${#gaps[@]}
    if (( k >= 3 )) && awk -v a="${gaps[k-3]}" -v b="${gaps[k-2]}" -v c="$gap" -v m="$min_gain" \
        'BEGIN { exit !(a - b < m && b - c < m) }'; then
      chosen=${ptls[k-3]} status="estabilizou"
      break
    fi
  done
  if [[ -z $chosen ]]; then
    k=${#gaps[@]}
    if (( k >= 2 )) && awk -v a="${gaps[k-2]}" -v b="${gaps[k-1]}" -v m="$min_gain" 'BEGIN { exit !(a - b < m) }'; then
      chosen=${ptls[k-2]} status="estabilizou no ultimo degrau"
    else
      chosen=${ptls[k-1]} status="ainda melhorando no maximo"
    fi
  fi
  echo "n=$jobs PTL escolhido=$chosen ($status)" | tee -a "$summary"
  chosen_all+="$jobs:$chosen "
done

echo "PTL_BY_SIZE=\"${chosen_all% }\"" | tee -a "$summary"
