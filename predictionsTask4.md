## 1. Stopping step and correctness
- Prediction: serial, critical and reduction stop at exactly the same timestep with exactly the same final residual
  and the same final grid (max error 0, or at most 1e-13), for every N.
- Because: every cell is computed with the same arithmetic from the same old grid, and a maximum does not depend on the
  order in which partial maxima are combined (unlike a floating-point sum).
- Check: summary_task4_convergence.csv, columns same_steps_as_serial and same_residual_as_serial must all be 1.
- Prediction about the number of steps: tol=0.1 needs a few hundred steps for both G=64 and G=256;
  tol=0.01 needs about 1000-2000 steps for G=64; G=256 with tol=0.01 will probably hit the 2000-step cap and
  be reported as NOT converged (converged=0).
- Because: Jacobi error in the lowest mode decays by a factor of about cos(pi/(G-1)) per step, so larger grids need
  many more steps to reach the same tolerance.
- Check: K_actual and converged columns of the convergence CSV.

## 2. Speedup of the parallel convergence versions (G=64 and G=256, N=2 and N=H)
- G=64: one timestep is only 62x62 = 3844 updates (a few microseconds) and each timestep needs two barriers, so I predict
  no real speedup: about 0.5-1.3 at N=2 and below 1 at N=H.
- G=256: one timestep is 254x254 = 64516 updates (tens of microseconds), so I predict speedup about 1.5-1.9 at N=2
  and about 2.5-5 at N=H, below ideal because of the two barriers per timestep and memory bandwidth.
- Check: speedup and efficiency columns of summary_task4.csv; for G=64 compare the time per timestep
  (T / K_actual) with the cost of a barrier.

## 3. Critical vs reduction (question: does the reduction version outperform critical?)
- Prediction: reduction is not meaningfully faster. T_critical / T_reduction is between 0.95 and 1.10 for all cases;
  the largest gap (critical up to about 10% slower) is at G=64 with N=H.
- Because: critical is entered once per thread per timestep (N lock acquisitions, well under a microsecond each when
  uncontended), which is small compared with the barrier and the stencil work; the reduction performs the same merge
  with a different mechanism.
- Check: task4_critical_vs_reduction.csv.

## 4. Cost of the residual compared with the stencil (question: is it important?)
- Prediction: a convergence timestep is clearly slower than a plain stencil timestep:
  T_convergence / T_stencil_only about 1.3-2.2 (serial and parallel), smaller when memory bound
  (large grids, many threads).
- Because: every cell gets an extra subtraction, absolute value and comparison, and the loop-carried maximum stops the
  compiler from vectorising the inner loop, while the plain stencil loop can be vectorised.
- Check: task4_residual_overhead.csv (convergence run time divided by a fixed-step run with the same K_actual), and
  instructions per update from perf stat if counters are available.

## 5. Residual history (G=64, tol=0.01)
- Prediction: the three residual curves (serial, critical, reduction) are identical; the residual falls quickly at first,
  then decays almost exponentially and crosses 0.01 after roughly 1000-1500 steps.
- Check: plots/task4/residual_history.png and the raw task4_residual_history.csv.

## Reasoning behind the predictions (explanations I will use in the report)
- Why the shared residual must be reset every timestep: with reduction(max:residual) the private partial maxima are
  combined WITH the value already stored in the shared variable. If the previous timestep's residual is not reset to 0,
  a large old residual can survive and the new residual is wrong (too large), so the run would stop too late or never.
  The critical version has the same problem: it only does "if (local > residual) residual = local".
  In my implementation the reset happens inside the same omp single that swaps the pointers, so it is done before any
  thread starts the next timestep.
- Why the convergence decision must be synchronized: the stopping test reads the residual of the COMPLETE timestep.
  If a thread tested it before every thread had merged its local maximum, it could see a too small residual and stop
  early, and threads that disagree about stopping would leave the loop at different timesteps. Then some threads would wait
  at a barrier that the others never reach (deadlock) or the grids would differ. So the decision is made by one
  thread inside single, and the implicit barrier at the end of single publishes it to every thread before anyone tests it.
- Why two synchronization points per timestep cannot be removed: (1) the barrier after the stencil loop / after the
  merge, so that all cells and all partial maxima are ready before the swap and the test; (2) the barrier at the end of
  single, so that the swapped pointers, the reset residual and the stopping flag are visible to all threads.
- Why the number of steps is the same in all versions: the stopping rule uses the same residual definition
  (maximum absolute change of the interior) and the same cap (2000), so equal residuals give equal stopping steps.