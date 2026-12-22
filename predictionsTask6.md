## 6a. Correctness and the three statistics
- Prediction: all three versions will return the same average, maximum and total change within the required relative tolerance `1e-10 * max(1, abs(reference))` for 5x7 and 35x37, and for every measured size/thread count.
- Because: all versions read the same two snapshots after exactly 100 serial timesteps, use the same three mathematical definitions, and never write either input grid. The only expected numerical difference is the addition order of the sum reductions.
- Check: the Task 6 correctness tests and the `ok` column in `results/raw/functional.csv`; also compare all three values, not only a checksum.
- Prediction: `total_change` will be much larger than the maximum residual from Task 4 in numerical value for these grids, because it sums absolute changes over all interior cells instead of taking their maximum. It is not expected to equal the Task 4 residual.
- Check: compare the independently computed Task 6 `total_change` with a sequential explicit sum; do not compare it as if it were the Task 4 maximum residual.

## 6b. Data parallel vs. functional parallel
- Prediction: for G=256, sequential will be the fastest or close to the fastest. Data parallel will likely be slower than sequential, and functional parallel will be faster than data parallel but may still lose to sequential.
- Because: there are only 254x254 = 64,516 interior cells per pass. The data-parallel version enters three separate OpenMP parallel regions for its three reductions. Functional parallel enters one region, but it still pays region and section scheduling overhead to run three relatively short functions.
- Check: median time per operation at G=256; compare sequential, data-parallel and functional-parallel at N=1,2,3,4.
- Prediction: at G=1024, data parallel will be faster than sequential by about 1.2-2.0x at N=4. Functional parallel will be about 1.1-1.8x faster than sequential at N=3, and will not improve meaningfully from N=3 to N=4.
- Because: each function processes about one million interior cells, so useful work is large enough to amortize OpenMP overhead. Data parallel can use the whole team for each pass; functional parallel can execute at most three independent functions at once.
- Check: `functional_summary.csv` speedup and efficiency, plus the time curves for G=1024.
- Prediction: at G=2048, data parallel will remain faster than sequential, with speedup about 1.3-2.2x at N=4. Functional parallel will achieve about 1.1-1.7x at N=3, with N=4 within roughly 5% of N=3.
- Because: the two snapshots occupy 64 MiB, which is larger than the 12 MiB shared L3. All three diagnostics repeatedly stream through the same large read-only arrays, so memory bandwidth and cache capacity can limit scaling. Functional parallel has only three useful sections and uses two physical P-cores plus an SMT sibling at most.
- Check: compare speedup/efficiency from G=1024 to G=2048 and inspect `task-clock`, cycles, instructions, cache-misses and L1-dcache-load-misses per diagnostic operation where supported. Cache misses alone will not be treated as proof of DRAM bandwidth saturation.

## 6c. Thread count and section imbalance
- Prediction: data-parallel time will generally decrease from N=1 to N=2 and may improve again at N=4, but the improvement from N=2 to N=4 will be smaller than ideal because CPUs 0/1 and 2/3 are SMT siblings on only two physical P-cores.
- Because: the three reductions are memory-streaming loops with limited arithmetic per byte, and SMT siblings share execution resources and caches of their physical core.
- Check: compare data-parallel speedup and efficiency at N=1,2,3,4 for each G; use the recorded CPU topology and profiling counters as supporting evidence.
- Prediction: functional parallelism will show its best result at N=3 or N=4, but N=4 will not be faster than N=3 by more than about 5%. At most three threads can execute useful section work at once because the implementation contains exactly three sections.
- Because: each section invokes one complete serial function; the fourth team member has no section to execute and waits at the end-of-sections barrier.
- Check: compare N=3 and N=4 timing and the separate instrumented section log, which records the executing thread ID and elapsed duration for each of the three sections.
- Prediction: the three section durations will not be identical. `compute_total_change` may take longer than `compute_max` because it reads both previous and current and performs an absolute difference and sum for every interior cell. `compute_average` and `compute_max` both read current, but have different reduction operations.
- Because: the total-change pass has two input streams and more arithmetic; actual duration also depends on cache sharing and memory-system behavior.
- Check: `functional_sections_instrumented.csv`; compare the three durations. This instrumented run is separate from the main benchmark and is not used as a timing result.

## 6d. Profiling and timing
- Prediction: at G=2048, the sequential profile will have lower total CPU task-clock than the parallel versions, while parallel versions may reduce wall-clock time. Data parallel will execute three parallel regions; functional parallel will execute one region with three sections.
- Because: task-clock sums CPU time across threads, whereas the benchmark's `time_s` is wall-clock time per diagnostic operation. Parallel execution can therefore reduce elapsed time while consuming more aggregate CPU time.
- Check: compare the profile output's wall-clock time with perf task-clock and context-switches. Report IPC only if both cycles and instructions are available.
- Prediction: no MLUPS will be reported for Task 6, because the timed work is diagnostic scans, not Jacobi lattice updates.
- Check: Task 6 plots and report tables will use time, speedup and efficiency only.

## Reasoning behind the predictions (explanations I will use in the report)
- Why the two grids must remain read-only: all three functions may execute concurrently and read overlapping portions of `current`; total-change also reads `previous`. Modifying either input while another section is reading it would create a data race and could make the three statistics describe different states. The simulation snapshots are therefore built before timing and treated as immutable until all sections finish.
- Why `omp for` and `omp sections` differ: `omp for` divides iterations of one loop among team threads, so all participating threads perform the same operation on different cells. `omp sections` assigns different code blocks to team threads, so each section performs a different complete diagnostic function.
- Why functional parallelism has a three-thread useful-work limit: there are three section blocks and each is executed once by one team thread. A team larger than three cannot create more independent sections; extra threads wait.
- Why one slow section matters: the parallel-sections region cannot finish until its slowest section finishes. The other threads can become idle after completing their own functions, so the total time is determined largely by the longest section plus region/barrier overhead.
- Why data parallelism may win for large grids: each diagnostic pass can use all requested threads, while functional parallelism assigns only one thread to each function. The trade-off is that data parallelism opens three parallel regions and performs three separate reductions.
- Why the timing repeats the complete diagnostic operation: one scan can be too short to time reliably. The same repeat count is used for every version at a given G, the snapshots are generated outside timing, and each result is consumed and validated. The measured time is divided by the repeat count to report one diagnostic operation.
