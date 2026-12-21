#!/usr/bin/env bash
# Task 1: heatmaps (G=256, K=1/20/100) + serial and basic OpenMP at G=1024, K=100, all thread counts P.
# Pinned to the P-core CPU set, OMP_DYNAMIC=FALSE. ./heat does warm-up + 3 measured runs per config.
set -euo pipefail
cd "$(dirname "$0")/.."
HEAT=${HEAT:-build/heat}; RAW=results/raw
mkdir -p "$RAW"
[ -x "$HEAT" ] || { echo "build first: make"; exit 1; }

if [ -n "${PCORE_CPUS:-}" ]; then PCORES=$PCORE_CPUS
else [ -f system-info/pcore_cpus.txt ] || scripts/collect_system_info.sh system-info >/dev/null
     PCORES=$(cat system-info/pcore_cpus.txt); fi
if command -v taskset >/dev/null; then PIN=(taskset -c "$PCORES"); H=$("${PIN[@]}" nproc)
else PIN=(); H=$(nproc); echo "WARNING: taskset missing, no affinity pinning" >&2; fi
export OMP_DYNAMIC=FALSE OMP_PROC_BIND=close OMP_PLACES=cores
echo "P-core CPUs: $PCORES   H=$H"

heat() { "${PIN[@]+"${PIN[@]}"}" "$HEAT" "$@"; }
TLIST=$(for t in 1 2 4 8 "$H"; do if [ "$t" -le "$H" ]; then echo "$t"; fi; done | sort -nu | tr '\n' ' ')
echo "thread counts P: $TLIST"

f=$RAW/task1.csv
if [ -f "$f" ]; then mv "$f" "$f.bak.$(date +%Y%m%d-%H%M%S)"; fi
for K in 1 20 100; do heat heatmap --G 256 --K $K --out $RAW/heatmap_G256_K$K.csv; done
heat run --version serial --G 1024 --K 100 --threads 1 --csv $f
for N in $TLIST; do heat run --version basic_row --G 1024 --K 100 --threads $N --csv $f; done
echo "done -> $f"
