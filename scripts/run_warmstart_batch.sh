#!/usr/bin/env bash
# Uso: bash scripts/run_warmstart_batch.sh [BINARIO] [DIR_INSTANCIAS] [DIR_SAIDA] [PROB] [AMOSTRAS] [MAX_INSTANCIAS]
set -euo pipefail
export LC_ALL=C

binary=${1:-build/mainSMRDSDST}
input_dir=${2:-data/instances/Instances}
output_dir=${3:-results/SMRDSDST/WarmStart}
probability=${4:-0.9}
samples=${5:-10000}
max_instances=${6:-0}
instance_prefix=${INSTANCE_PREFIX:-}
neighbor_mode=${NEIGHBOR_MODE:-random}
construction=${CONSTRUCTION:-random}

if [[ ! -x "$binary" ]]; then
  echo "binary not executable: $binary" >&2
  exit 2
fi

mkdir -p "$output_dir"
csv="$output_dir/tmax_p${probability}_${neighbor_mode}.csv"
printf 'instance,jobs,probability,tmax,tmax_mean_delta,achieved_acceptance,samples,worsening,improving,neutral,mean_delta,min_delta,max_delta,initial_eval,best_eval,neighbor_mode,time_ms\n' > "$csv"

mapfile -t instances < <(ls "$input_dir"/"$instance_prefix"*.dat 2>/dev/null | sort)
if ((max_instances > 0 && ${#instances[@]} > max_instances)); then
  instances=("${instances[@]:0:max_instances}")
fi
if ((${#instances[@]} == 0)); then
  echo "no ${instance_prefix}*.dat instances found in $input_dir" >&2
  exit 2
fi

count=0
for instance in "${instances[@]}"; do
  name=$(basename "$instance")
  jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
  NEIGHBOR_MODE="$neighbor_mode" "$binary" "$instance" warmstart \
    "$probability" "$samples" "$construction" |
    awk -F= -v name="$name" -v jobs="$jobs" '
      { v[$1] = $2 }
      END {
        printf "%s,%s,%s,%.4f,%.4f,%.4f,%s,%s,%s,%s,%.4f,%s,%s,%s,%s,%s,%s\n",
          name, jobs, v["probability"], v["tmax"], v["tmax_mean_delta"],
          v["achieved_acceptance"], v["samples"], v["worsening"],
          v["improving"], v["neutral"], v["mean_delta"], v["min_delta"],
          v["max_delta"], v["initial_eval"], v["best_eval"],
          v["neighbor_mode"], v["time_ms"]
      }' >> "$csv"
  count=$((count + 1))
  if ((count % 100 == 0)); then
    echo "$count/${#instances[@]} instances done"
  fi
done

echo "results=$csv"
