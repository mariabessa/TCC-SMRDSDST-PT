#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C

binary=${1:-build/mainSMRDSDST}
input_dir=${2:-data/instances/Instances}
output_dir=${3:-results/SMRDSDST/PT}
ptl=${4:-1000}
max_instances=${5:-10}
instance_prefix=${INSTANCE_PREFIX:-in18}

temp_min=${TEMP_MIN:-1}
temp_max=${TEMP_MAX:-1000}
replicas=${REPLICAS:-10}
mcl=${MCL:-500}
temp_distribution=${TEMP_DIST:-3}
update_type=${UPDATE_TYPE:-0}
temp_update=${TEMP_UPDATE:-50}
threads=${THREADS:-1}
construction=${CONSTRUCTION:-random}
rcl_percent=${RCL_PERCENT:-0.2}
beam_width=${BEAM_WIDTH:-2}
beam_size=${BEAM_SIZE:-8}
beam_gamma=${BEAM_GAMMA:-0.01}
random_percent=${RANDOM_PERCENT:-0}

monotonic_ns() {
  python3 -c 'import time; print(time.monotonic_ns())'
}

if [[ ! -x "$binary" ]]; then
  echo "binary not executable: $binary" >&2
  exit 2
fi

mkdir -p "$output_dir"
csv="$output_dir/pt_ptl_${ptl}.csv"
printf 'instance,jobs,ptl,makespan,time_ms,validation\n' > "$csv"

mapfile -t instances < <(
  for instance in "$input_dir"/"$instance_prefix"*.dat; do
    [[ -f "$instance" ]] || continue
    jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
    [[ "$jobs" =~ ^[0-9]+$ ]] || continue
    printf '%s\t%s\n' "$jobs" "$instance"
  done | sort -nr -k1,1 -k2,2 | head -n "$max_instances" | cut -f2-
)

if ((${#instances[@]} == 0)); then
  echo "no ${instance_prefix}*.dat instances found in $input_dir" >&2
  exit 2
fi

for instance in "${instances[@]}"; do
  name=$(basename "$instance")
  jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
  start_ns=$(monotonic_ns)
  result=$(
    "$binary" "$instance" pt "$temp_min" "$temp_max" "$replicas" \
      "$mcl" "$ptl" "$temp_distribution" "$update_type" \
      "$temp_update" "$threads" "$construction" "$rcl_percent" \
      "$beam_width" "$beam_size" "$beam_gamma" "$random_percent"
  )
  end_ns=$(monotonic_ns)
  time_ms=$(( (end_ns - start_ns) / 1000000 ))

  makespan=$(printf '%s\n' "$result" | awk -F= '$1 == "solution" { print $2; exit }')
  sequence=$(printf '%s\n' "$result" | awk -F= '$1 == "sequence" { sub(/^sequence=/, ""); print; exit }')
  validation_output=$("$binary" "$instance" validate-solution "$makespan" $sequence 2>&1) || true
  validation=$(printf '%s\n' "$validation_output" | awk -F': ' '$1 == "overall" { print $2; exit }')

  printf '%s,%s,%s,%s,%s,%s\n' "$name" "$jobs" "$ptl" "$makespan" \
    "$time_ms" "${validation:-UNKNOWN}" >> "$csv"
  printf '%s jobs=%s makespan=%s time_ms=%s validation=%s\n' "$name" "$jobs" \
    "$makespan" "$time_ms" "${validation:-UNKNOWN}"
done

echo "results=$csv"