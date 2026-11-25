#!/usr/bin/env bash
# Uso (da raiz do projeto): bash scripts/irace/run_irace.sh [--check]
set -euo pipefail
export LC_ALL=C
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
log_dir=${LOG_DIR:-$root/results/SMRDSDST/irace_r6t6}
mkdir -p "$log_dir"
irace --scenario "$root/scripts/irace/scenario.txt" \
  --exec-dir "$root" \
  --parameter-file "$root/scripts/irace/parameters.txt" \
  --train-instances-dir "$root" \
  --train-instances-file "$root/scripts/irace/instances.txt" \
  --target-runner "$root/scripts/irace/target-runner" \
  --log-file "$log_dir/irace.Rdata" \
  "$@"
