# predictions_task3.md - written BEFORE the Task 3 sweep (commit it first, never edit afterwards)

Note for the report: the original predictions.md (written before the Task 2 sweep) did not cover persistent regions,
so these Task 3 predictions were written after the Task 2 sweep but before any Task 3 measurement.

Machine: Intel 12th-gen hybrid, bare metal, runs pinned to the P-core set, H = hardware threads of that set.
Format: I predict (number) -> because (one cause) -> I will check it with (one test/counter).

## 3a. Repeated parallel region (parallel for every timestep) vs one persistent region, K=500, N = 1, 2, H
- Prediction (ratio = T_repeated / T_persistent):
  - N=1: ratio about 1.0 (between 0.95 and 1.15), because a team of one thread has almost no fork/join cost.
  - G=32, N=H: ratio clearly above 1, about 2-5x, because one timestep of G=32 is only 900 cell updates
    (about a microsecond of work) while entering and leaving a parallel region with H threads costs several microseconds, and it is paid 500 times.
  - G=128: ratio about 1.2-2 at N=H (16K cells per step: work and overhead are comparable).
  - G=1024: ratio about 1.0 (within 3%), because one timestep is about a millisecond and the fork/join cost is negligible.
- Persistent is not free: it still pays two barriers per timestep. For G=32 at N=H I predict the persistent version is still
  faster than the repeated one but may be slower than N=1 (the parallel work is too small to pay for the barriers).
- Check: perf stat at H, G=32: context-switches and task-clock. The repeated version should show more context switches
  and more total CPU time (threads waking and sleeping) than the persistent one; and compare the time difference per timestep
  (T_repeated - T_persistent)/K with the expected fork/join cost.

## 3b. nowait + explicit barrier vs the implicit barrier of omp for (G=32 and G=1024, N=H, K=500)
- Prediction: no speedup. The ratio T_nowait / T_persistent is about 1.0 (between 0.95 and 1.05) at both sizes.
- Because: nowait only removes the implicit barrier at the end of the loop, and the explicit barrier I put right after it is the same
  barrier at the same place. The number of synchronisation points per timestep stays the same (barrier + single with its implicit barrier).
  Removing the barrier without replacing it would be unsafe (a thread could swap the pointers while others still write the new grid).
- Check: compare the two times and the number of context switches; if they are within noise the barrier is simply moved, not removed.
