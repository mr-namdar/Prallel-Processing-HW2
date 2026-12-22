#!/usr/bin/env bash
# usage: scripts/run_sweep.sh task1 | task2 | task3 | task4 | task5a | task5b | task5c | task5 | task6 | profile2 | profile3 | profile5 | profile6
# Pinned to the P-core CPU set, OMP_DYNAMIC=FALSE. ./heat does warm-up + 3 measured runs per config.
set -euo pipefail
cd "$(dirname "$0")/.."
HEAT=${HEAT:-build/heat}; RAW=results/raw; PERF=results/perf; PROC=results/processed
mkdir -p "$RAW" "$PERF" "$PROC"
[ -x "$HEAT" ] || { echo "build first: make"; exit 1; }

if [ -n "${PCORE_CPUS:-}" ]; then PCORES=$PCORE_CPUS
else [ -f system-info/pcore_cpus.txt ] || scripts/collect_system_info.sh system-info >/dev/null
     PCORES=$(cat system-info/pcore_cpus.txt); fi
if command -v taskset >/dev/null; then PIN=(taskset -c "$PCORES"); H=$("${PIN[@]}" nproc)
else PIN=(); H=$(nproc); echo "WARNING: taskset missing, no affinity pinning" >&2; fi
export OMP_DYNAMIC=FALSE OMP_PROC_BIND=close OMP_PLACES=cores
echo "P-core CPUs: $PCORES   H=$H"

heat() { "${PIN[@]+"${PIN[@]}"}" "$HEAT" "$@"; }
R()    { heat run "$@"; }
fresh(){ local x; for x in "$@"; do if [ -f "$x" ]; then mv "$x" "$x.bak.$(date +%Y%m%d-%H%M%S)"; fi; done; return 0; }
TLIST=$(for t in 1 2 4 8 "$H"; do if [ "$t" -le "$H" ]; then echo "$t"; fi; done | sort -nu | tr '\n' ' ')
NLIST2=$(for t in 2 "$H"; do if [ "$t" -le "$H" ]; then echo "$t"; fi; done | sort -nu | tr '\n' ' ')
[ -n "$NLIST2" ] || NLIST2=$H
NLIST3=$(for t in 1 2 "$H"; do if [ "$t" -le "$H" ]; then echo "$t"; fi; done | sort -nu | tr '\n' ' ')

task1() { local f=$RAW/task1.csv; fresh $f
  for K in 1 20 100; do heat heatmap --G 256 --K $K --out $RAW/heatmap_G256_K$K.csv; done
  R --version serial --G 1024 --K 100 --threads 1 --csv $f
  for N in $TLIST; do R --version basic_row --G 1024 --K 100 --threads $N --csv $f; done; }

task2() { fresh $RAW/task2a.csv $RAW/task2b.csv $RAW/task2c.csv
  echo "== 2a loop order (G=1024, K=100, N=$NLIST2)"; local f=$RAW/task2a.csv
  for N in $NLIST2; do for v in basic_row col_static; do R --version $v --G 1024 --K 100 --threads $N --csv $f; done; done
  echo "== 2b scheduling (row version, N=H=$H)"; f=$RAW/task2b.csv
  for s in "static 0" "static 1" "dynamic 1" "dynamic 16" "guided 1"; do set -- $s
    R --version row_runtime --G 1024 --K 100 --threads $H --schedule $1 --chunk $2 --csv $f; done
  echo "== 2c tiling (N=H, K=100)"; f=$RAW/task2c.csv
  for G in 1024 2048; do R --version basic_row --G $G --K 100 --threads $H --csv $f
    for T in 16 32 64; do R --version tiled --G $G --K 100 --threads $H --tile $T --csv $f; done; done; }

task3() { fresh $RAW/task3a.csv $RAW/task3b.csv
  echo "== 3a repeated (basic_row) vs persistent, K=500, N=$NLIST3"; local f=$RAW/task3a.csv
  for G in 32 128 1024; do for N in $NLIST3; do for v in basic_row persistent; do
    R --version $v --G $G --K 500 --threads $N --csv $f; done; done; done
  echo "== 3b nowait + explicit barrier at N=H=$H, K=500"; f=$RAW/task3b.csv
  for G in 32 1024; do R --version persistent_nowait --G $G --K 500 --threads $H --csv $f; done; }

task4() { local f=$RAW/task4.csv cf=$RAW/task4_convergence.csv h=$RAW/task4_residual_history.csv so=$RAW/task4_stencil_only.csv
  fresh $f $cf $h $so
  echo "== convergence: G=64,256  tol=0.1,0.01  serial + critical + reduction at N=$NLIST2"
  for G in 64 256; do for tol in 0.1 0.01; do
    R --version conv_serial --G $G --tol $tol --threads 1 --csv $f --conv-csv $cf
    for N in $NLIST2; do for v in conv_critical conv_reduction; do
      R --version $v --G $G --tol $tol --threads $N --csv $f --conv-csv $cf; done; done; done; done
  echo "== residual history (G=64, tol=0.01), separate diagnostic runs"
  heat residuals --version conv_serial --G 64 --tol 0.01 --threads 1 --out $h
  for v in conv_critical conv_reduction; do heat residuals --version $v --G 64 --tol 0.01 --threads $H --out $h; done
  echo "== stencil-only runs with the same K_actual (cost of the residual)"
  for G in 64 256; do for tol in 0.1 0.01; do
    K=$(awk -F, -v g=$G -v t=$tol '$1=="conv_serial" && $2==g && $3+0==t+0 {k=$6} END{print k}' $cf)
    R --version serial --G $G --K $K --threads 1 --csv $so
    for N in $NLIST2; do R --version persistent --G $G --K $K --threads $N --csv $so; done; done; done; }

task5a() { local f=$RAW/task5a.csv; fresh $f
  for G in 256 512 1024 2048; do
    R --version serial --G $G --K 100 --threads 1 --csv $f
    for N in $TLIST; do for v in basic_row persistent; do
      R --version $v --G $G --K 100 --threads $N --csv $f; done; done; done; }

task5b() { local f=$RAW/task5b.csv; fresh $f
  for G in 16 32 64 128 256 512 1024; do
    R --version serial --G $G --K 100 --threads 1 --csv $f
    R --version persistent --G $G --K 100 --threads $H --csv $f; done
  python3 scripts/analyze_results.py --threshold-only; }

task5c() { local f=$RAW/task5c.csv thr=${THRESHOLD_G:-}
  if [ -z "$thr" ] && [ -f $PROC/threshold.txt ]; then thr=$(cat $PROC/threshold.txt); fi
  [ -n "$thr" ] || { echo "no frozen threshold: run task5b first"; exit 1; }
  fresh $f $RAW/threshold_used.txt
  echo "$thr" > $RAW/threshold_used.txt
  echo "frozen rule: parallel iff G >= $thr (N=$H)"
  for G in 48 192 768; do
    R --version serial --G $G --K 100 --threads 1 --csv $f
    R --version persistent --G $G --K 100 --threads $H --csv $f
    R --version adaptive --G $G --K 100 --threads $H --threshold "$thr" --csv $f; done; }

task5() { task5a; task5b; task5c; }

# perf stat: ONE implementation per process; hardware counters if available, else software events
perf_probe() {
  if perf stat -e cycles,instructions -- true >/dev/null 2>"$PERF/perf_probe.err"; then
    EVENTS=task-clock,context-switches,cycles,instructions,cache-misses,L1-dcache-load-misses
    rm -f "$PERF/LIMITATION.txt"
  else EVENTS=task-clock,context-switches,page-faults
    { echo "Hardware counters unavailable; using software events. perf error:"; cat "$PERF/perf_probe.err"; } > "$PERF/LIMITATION.txt"
    echo "WARNING: hardware counters unavailable (see $PERF/LIMITATION.txt)"; fi; }
perf_run() { local name=$1 n=$2; shift 2; local b=$PERF/$name
  OMP_NUM_THREADS=$n "${PIN[@]+"${PIN[@]}"}" perf stat -e "$EVENTS" -o "$b.perf.txt" -- "$HEAT" profile "$@" --threads $n > "$b.run.txt" 2> "$b.err.txt" \
    || echo "perf run failed: $name (see $b.err.txt)"; }

profile2() { perf_probe
  python3 scripts/analyze_results.py 2 >/dev/null 2>&1 || true
  perf_run t2a_row_G1024_N$H $H --version basic_row  --G 1024 --K 100     # 2a: both at H
  perf_run t2a_col_G1024_N$H $H --version col_static --G 1024 --K 100
  BT=$(python3 scripts/analyze_results.py --best-tile 2>/dev/null) || { echo "run 'make task2' first (best tile unknown)"; exit 1; }
  echo "best tile at G=2048: $BT"
  perf_run t2c_tile${BT}_G2048_N$H $H --version tiled --tile "$BT" --G 2048 --K 100   # 2c
  perf_run t2c_untiled_G2048_N$H $H --version basic_row --G 2048 --K 100; }

profile3() { perf_probe                                      # 3a: both versions at H, G=32, K=500
  perf_run t3a_repeated_G32_N$H   $H --version basic_row  --G 32 --K 500
  perf_run t3a_persistent_G32_N$H $H --version persistent --G 32 --K 500; }

profile5() { perf_probe
  for G in 256 2048; do perf_run t5a_persistent_G${G}_N$H $H --version persistent --G $G --K 100; done; }


task6() { local f=$RAW/functional.csv; fresh $f
  echo "== Task 6: diagnostics only; input snapshots generated by the serial solver before timing; H=$H"
  for G in 256 1024 2048; do echo "-- G=$G"; heat functional --G "$G" --threads "$H" --csv "$f"; done
  echo "== Task 6 instrumented section timing (separate, not benchmark timing)"
  heat functional-prepare --G 2048 --out "$PROC/functional_G2048.bin"
  heat functional-instrument --G 2048 --threads "$H" --input "$PROC/functional_G2048.bin" --out "$RAW/functional_sections_instrumented.csv"; }

profile6() { perf_probe
  heat functional-prepare --G 2048 --out "$PROC/functional_G2048.bin"
  local input=$PROC/functional_G2048.bin
  local runprof name n v
  runprof() { name=$1; v=$2; n=$3
    OMP_NUM_THREADS=$n "${PIN[@]+"${PIN[@]}"}" perf stat -e "$EVENTS" -o "$PERF/$name.perf.txt" -- \
      "$HEAT" functional-profile --version "$v" --G 2048 --threads "$n" --repeat 8 --input "$input" \
      > "$PERF/$name.run.txt" 2> "$PERF/$name.err.txt" || echo "perf run failed: $name"; }
  runprof t6_sequential_G2048_N1 sequential 1
  for v in data_parallel functional_parallel; do
    runprof "t6_${v}_G2048_N3" "$v" 3
    if [ "$H" -ne 3 ]; then runprof "t6_${v}_G2048_N${H}" "$v" "$H"; fi
  done
}

case "${1:-}" in
  task5a|task5b|task5c|task5|task6|profile5|profile6) "$1" ;;
  task1|task2|task3|task4|profile2|profile3) "$1" ;;
  *) echo "usage: $0 task1|task2|task3|task4|task5a|task5b|task5c|task5|task6|profile2|profile3|profile5|profile6"; exit 1 ;;
esac
echo "done."
