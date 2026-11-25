#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C

binary=${1:-./mainSMRDSDST}
mode=${2:-beam}
input_dir=${3:-data/instances/Instances}
output_dir=${4:-results/SMRDSDST}
beam_width=${5:-2}
beam_size=${6:-8}
gamma=${7:-0.01}
rcl_percent=${5:-0.2}

mkdir -p "$output_dir/gantt"
: > "$output_dir/bestSolutions.txt"
printf 'instance,best c_max,avg c_max,avg time\n' > "$output_dir/ResultsSMRDSDST.csv"

for instance in "$input_dir"/*.dat; do
  [ -e "$instance" ] || continue
  name=$(basename "$instance")
  result_file="$output_dir/$name.result"
  gantt_file="$output_dir/gantt/$name.json"

  case "$mode" in
    beam)
      start_time=$(date +%s%N)
      "$binary" "$instance" gantt beam "$beam_width" "$beam_size" "$gamma" > "$gantt_file"
      ;;
    grasp)
      start_time=$(date +%s%N)
      "$binary" "$instance" gantt grasp "$rcl_percent" > "$gantt_file"
      ;;
    random)
      start_time=$(date +%s%N)
      "$binary" "$instance" gantt random > "$gantt_file"
      ;;
    *)
      echo "mode must be beam, grasp or random" >&2
      exit 2
      ;;
  esac
  end_time=$(date +%s%N)
  elapsed_ms=$(( (end_time - start_time) / 1000000 ))

  python3 - "$gantt_file" "$result_file" <<'PY'
import json
import sys

gantt_path, result_path = sys.argv[1:]
with open(gantt_path, encoding="utf-8") as source:
    result = json.load(source)

instance = result.get("instance", "")
if not instance:
    instance = gantt_path.rsplit("/", 1)[-1].removesuffix(".json")

with open(result_path, "w", encoding="utf-8") as target:
    target.write(f"{instance},{result['makespan']}\n")
    target.write("[" + ", ".join(map(str, result["sequence"])) + "]\n\n")
PY

  cat "$result_file" >> "$output_dir/bestSolutions.txt"
  value=$(awk -F',' 'NR == 1 { print $2 }' "$result_file")
  printf '%s,%s,%s,%s\n' "$name" "$value" "$value" "$elapsed_ms" \
    >> "$output_dir/ResultsSMRDSDST.csv"
done

echo "Results written to $output_dir"
