#!/usr/bin/env bash
# Uso: bash scripts/run_baseline_batch.sh [BINARIO] [DIR_INSTANCIAS] [CSV_ANAND] [DIR_SAIDA] [PTL] [MAX_INSTANCIAS]
set -euo pipefail
export LC_ALL=C

binary=${1:-build/mainSMRDSDST}
input_dir=${2:-data/instances/Instances}
anand_csv=${3:-data/instances/ILS-BS/ResultsILS-BS.csv}
output_dir=${4:-results/SMRDSDST/Baseline}
ptl=${5:-150}
max_instances=${6:-0}
ptl_by_size=${PTL_BY_SIZE:-}
if [[ -n "$ptl_by_size" ]]; then ptl=bysize; fi
instance_prefix=${INSTANCE_PREFIX:-}
parallel=${PARALLEL:-4}

temp_min=${TEMP_MIN:-1}
temp_max=${TEMP_MAX:-2133} # Tmax fixo do warm start (p=0.9), ver scripts/README.md
replicas=${REPLICAS:-10}
mcl=${MCL:-500}
temp_distribution=${TEMP_DIST:-3}
update_type=${UPDATE_TYPE:-0}
temp_update=${TEMP_UPDATE:-50}
threads=${THREADS:-1}
rcl_percent=${RCL_PERCENT:-0.2}
beam_width=${BEAM_WIDTH:-2}
beam_size=${BEAM_SIZE:-8}
beam_gamma=${BEAM_GAMMA:-0.01}
random_percent=${RANDOM_PERCENT:-0}
tmax_csv=${TMAX_CSV:-}
neighbor_mode=${NEIGHBOR_MODE:-random}
construction=${CONSTRUCTION:-random}
update_freq=${UPDATE_FREQ:-}
mcl_ref=${MCL_REF:-}

if [[ ! -x "$binary" ]]; then
  echo "binary not executable: $binary" >&2
  exit 2
fi
if [[ -n "$tmax_csv" && ! -f "$tmax_csv" ]]; then
  echo "Tmax CSV not found: $tmax_csv" >&2
  exit 2
fi
if [[ ! -f "$anand_csv" ]]; then
  echo "Anand CSV not found: $anand_csv" >&2
  exit 2
fi

mkdir -p "$output_dir"
tag=""
if [[ -n "${TMAX_MODE:-}" ]]; then tag="_tmax_${TMAX_MODE}"; fi
csv="$output_dir/baseline_ptl_${ptl}${tag}.csv"
parts="$output_dir/parts_ptl_${ptl}${tag}"
mkdir -p "$parts"
header='instance,jobs,ptl,temp_max,anand_best_cmax,anand_avg_time,pt_baseline_cmax,pt_time_ms,pt_validation,gap_pt_vs_anand_percent'

mapfile -t instances < <(
  for instance in "$input_dir"/"$instance_prefix"*.dat; do
    [[ -f "$instance" ]] || continue
    jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
    [[ "$jobs" =~ ^[0-9]+$ ]] || continue
    printf '%s\t%s\n' "$jobs" "$instance"
  done | sort -k2,2 | cut -f2-
)

if ((max_instances > 0 && ${#instances[@]} > max_instances)); then
  instances=("${instances[@]:0:max_instances}")
fi
if ((${#instances[@]} == 0)); then
  echo "no ${instance_prefix}*.dat instances found in $input_dir" >&2
  exit 2
fi

cat > "$output_dir/config_ptl_${ptl}${tag}.txt" <<CFG
date=$(date -Iseconds)
ptl=$ptl
ptl_by_size=$ptl_by_size
temp_min=$temp_min
temp_max=$temp_max
tmax_csv=$tmax_csv
replicas=$replicas
mcl=$mcl
temp_distribution=$temp_distribution
update_type=$update_type
temp_update=$temp_update
threads=$threads
construction=$construction
update_freq=$update_freq
mcl_ref=$mcl_ref
random_percent=$random_percent
neighbor_mode=$neighbor_mode
parallel_runs=$parallel
instances=${#instances[@]}
CFG

run_one() {
  instance=$1
  name=$(basename "$instance")
  part="$parts/$name.line"
  [[ -s "$part" ]] && return 0

  jobs=$(awk 'NR == 1 { print $1; exit }' "$instance")
  inst_ptl=$ptl
  if [[ -n "$ptl_by_size" ]]; then
    inst_ptl=$(tr ' ' '\n' <<< "$ptl_by_size" | awk -F: -v j="$jobs" '$1 == j { print $2; exit }')
    if [[ -z "$inst_ptl" ]]; then echo "sem PTL para n=$jobs ($name)" >&2; return 0; fi
    if [[ -n "$mcl_ref" ]]; then inst_ptl=$(( (inst_ptl * mcl_ref + mcl / 2) / mcl )); fi
  fi
  inst_temp_update=$temp_update
  if [[ -n "$update_freq" ]]; then inst_temp_update=$(( inst_ptl / update_freq )); fi
  anand=$(awk -F',' -v name="$name" '$1 == name { print $2 "," $4; exit }' "$anand_csv")
  if [[ -z "$anand" ]]; then
    echo "missing Anand result for $name" >&2
    return 0
  fi
  IFS=',' read -r anand_best anand_time <<< "$anand"

  instance_temp_max=$temp_max
  if [[ -n "$tmax_csv" ]]; then
    instance_temp_max=$(awk -F',' -v name="$name" '$1 == name { print $4; exit }' "$tmax_csv")
    if [[ -z "$instance_temp_max" ]]; then
      echo "missing Tmax for $name in $tmax_csv" >&2
      return 0
    fi
  fi

  result=$(NEIGHBOR_MODE="$neighbor_mode" "$binary" "$instance" pt \
    "$temp_min" "$instance_temp_max" "$replicas" "$mcl" "$inst_ptl" \
    "$temp_distribution" "$update_type" "$inst_temp_update" "$threads" \
    "$construction" "$rcl_percent" "$beam_width" "$beam_size" "$beam_gamma" \
    "$random_percent")

  if ! printf '%s\n' "$result" | grep -q '^solution='; then
    echo "ERRO: $binary nao devolveu solution= para $name" >&2
    exit 255
  fi

  used=$(printf '%s\n' "$result" | awk -F= '$1 == "tmax_used" { print $2; exit }')
  if [[ -n "${TMAX_MODE:-}" && -n "$used" ]]; then instance_temp_max=$used; fi
  baseline=$(printf '%s\n' "$result" | awk -F= '$1 == "solution" { print $2; exit }')
  time_ms=$(printf '%s\n' "$result" | awk -F= '$1 == "time_ms" { print $2; exit }')
  sequence=$(printf '%s\n' "$result" | awk -F= '$1 == "sequence" { sub(/^sequence=/, ""); print; exit }')
  validation_output=$("$binary" "$instance" validate-solution "$baseline" $sequence 2>&1) || true
  validation=$(printf '%s\n' "$validation_output" | awk -F': ' '$1 == "overall" { print $2; exit }')
  gap=$(awk -v baseline="$baseline" -v reference="$anand_best" \
    'BEGIN { if (reference == 0) print ""; else printf "%.4f", 100 * (baseline - reference) / reference }')

  printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' "$name" "$jobs" "$inst_ptl" \
    "$instance_temp_max" "$anand_best" "$anand_time" "$baseline" "$time_ms" \
    "${validation:-UNKNOWN}" "$gap" > "$part.tmp"
  printf '%s,%s,%s\n' "$name" "$baseline" "$sequence" > "$parts/$name.sequence"
  mv "$part.tmp" "$part"
  printf '%s jobs=%s anand_best=%s pt=%s time_ms=%s validation=%s gap=%s%%\n' \
    "$name" "$jobs" "$anand_best" "$baseline" "$time_ms" \
    "${validation:-UNKNOWN}" "$gap"
}
export -f run_one
export construction update_freq mcl_ref ptl_by_size TMAX_MODE TMAX_PROB TMAX_SAMPLES parts anand_csv tmax_csv temp_max temp_min replicas mcl ptl \
  temp_distribution update_type temp_update threads rcl_percent beam_width \
  beam_size beam_gamma random_percent neighbor_mode binary

echo "instances=${#instances[@]} ptl=$ptl temp_max=$temp_max parallel=$parallel threads=$threads"
printf '%s\n' "${instances[@]}" | xargs -P "$parallel" -I{} bash -c 'run_one "$1"' _ {}

{
  echo "$header"
  for instance in "${instances[@]}"; do
    part="$parts/$(basename "$instance").line"
    [[ -s "$part" ]] && cat "$part"
  done
} > "$csv"

done_count=$(($(wc -l < "$csv") - 1))
echo "done=$done_count/${#instances[@]}"
echo "results=$csv"
