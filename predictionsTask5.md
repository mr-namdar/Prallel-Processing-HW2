## 5a. Strong scaling (serial, basic_row, persistent; G = 256, 512, 1024, 2048; K=100; N = 1, 2, 4, 8, H)
- Working set of both buffers = 2*G*G*8 bytes: G=256 -> 1 MiB, G=512 -> 4 MiB, G=1024 -> 16 MiB, G=2048 -> 64 MiB.
  Prediction: 1 MiB fits in the L2 of one P-core, 4 MiB fits in the shared L3 but not in one L2, 16 MiB fits in L3 only if
  L3 >= 16 MiB, and 64 MiB does not fit in any cache (it streams from DRAM).
  Check: task5_working_set.csv (working set vs L1d/L2/L3 from lscpu / getconf).
- persistent vs basic_row at N=H: persistent is faster by about 20-100% at G=256, about 5-30% at G=512, and within 3% at G=1024 and 2048.
  Because: the fork/join cost of the repeated region (paid 100 times) is a large part of a small timestep and negligible for a large one.
  Check: ratio T_basic_row / T_persistent from summary_task5a.csv.
- Speedup at N=H over the serial version: about 2-4 for G=256, 3-5 for G=512 and G=1024, 2.5-4.5 for G=2048.
  Efficiency decreases as N grows: roughly 0.8-1.0 at N=2, 0.5-0.8 at N=4, and below 0.5 at N=H.
  Because: the stencil does very little arithmetic per byte moved, so the threads run out of memory/cache bandwidth before they run out of cores,
  and each timestep ends with barriers whose cost grows with the number of threads.
- Speedup stops improving when N goes beyond p (the physical cores): the SMT siblings share the execution units and caches of a core,
  so going from p to H threads adds at most 10-25% for G <= 1024 and less than 10% for G=2048.
  Check: the speedup curve flattens between N=p and N=H; efficiency at N=H is about half of the efficiency at N=p.
- MLUPS: highest for sizes whose data stays in cache while all threads work (G=512 or G=1024); G=2048 is 10-40% lower at N=H.
- perf (persistent at H): G=2048 shows many more cache-misses per lattice update than G=256 (about 5-20x) and a lower IPC.
  This supports "the large grid is limited by cache/memory", but cache misses alone do not prove that bandwidth is saturated.

## 5b. Break-even (serial vs persistent at N=H; G = 16, 32, 64, 128, 256, 512, 1024; K=100)
- Prediction (speedup = T_serial / T_persistent): G=16: 0.1-0.5, G=32: 0.2-0.7, G=64: 0.5-1.1, G=128: 1.0-2.0, G=256: 1.5-3.
  The crossover (speedup >= 1.05) is at G about 64-128, and I expect the sustained crossover to be G=128 (or 256 if G=128 is noisy).
- Because: a timestep of a small grid is only a few microseconds of work and the two barriers per timestep with H threads cost about as much.
- Check: speedup column of summary_task5b.csv and the frozen rule in results/processed/threshold_rule.txt.

## 5c. Adaptive execution (unseen G = 48, 192, 768; N=H; K=100; rule frozen from 5b before the runs)
- G=48: below the threshold, so the rule runs the serial path. Prediction: adaptive is within 0-10% of plain serial and at least 2x faster
  than always-parallel (the always-parallel run loses at this size).
  Because: the region is still entered once (with one thread), which costs about a microsecond, and the barriers of a one-thread team are almost free.
- G=768: above the threshold, so adaptive is parallel. Prediction: adaptive is within 3% of always-parallel and 3-5x faster than serial.
- G=192: this is the risky size. If the frozen threshold is 128, adaptive is parallel and within 3% of always-parallel. If the threshold is 256,
  adaptive runs serial at G=192 and I predict it is 10-50% slower than the best of serial/parallel, because the unseen size lies between two measured sizes.
- Is the threshold stable across unseen sizes? I predict yes for 48 and 768 and uncertain for 192 (it depends on how close 192 is to the true crossover).
- Check: task5c_comparison.csv, column adaptive_over_best (1.0 means the rule picked the best path).

## Reasoning behind the predictions (explanations I will use in the report)
- Why a break-even size exists: parallel execution adds a fixed cost per timestep (barriers; for the repeated region also fork/join) that does not shrink
  with the grid, while the useful work per timestep shrinks with G*G. Below the break-even size the fixed cost is larger than the saved computation time.
- Why speedup stops improving with more threads: (1) barriers cost more with more threads, (2) the SMT threads of one core share its resources,
  (3) the stencil is memory/cache-bound for large grids. The measured evidence is the efficiency curve, MLUPS saturation and misses per update;
  anything about "saturated DRAM bandwidth" is speculation unless a bandwidth test confirms it.
- Why the `if` clause rule can still cost something: with if(false) the region is executed by one thread but is still created, so the measured
  time includes the entry/exit of a serialized region and one-thread barriers. This is included in the adaptive times on purpose.
- Why the rule must be frozen before the unseen sizes: otherwise the threshold would be tuned on the test sizes and the result would not show how the rule generalises.
