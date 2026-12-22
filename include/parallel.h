#ifndef PARALLEL_H
#define PARALLEL_H
#include "grid.h"
/* Task 1b: #pragma omp parallel for on the outer row loop, schedule(static),
 * region created at every timestep, pointer swap only after the loop completes. */
RunInfo par_basic_row(Grid *g, int K, int N);
/* Task 2a: column-based order (outer = columns, inner = rows), same row-major layout */
RunInfo par_col_static(Grid *g, int K, int N);
/* Task 2b: row version with schedule(runtime); the caller picks the schedule with omp_set_schedule */
RunInfo par_row_runtime(Grid *g, int K, int N);
/* Task 2c: one parallel for over flattened tile ids, static block schedule */
RunInfo par_tiled(Grid *g, int K, int N, int tile);
/* Task 3a: ONE parallel region around the whole timestep loop: omp for + synchronized single swap */
RunInfo par_persistent(Grid *g, int K, int N);
/* Task 3b: persistent region with omp for nowait + explicit omp barrier before the single swap */
RunInfo par_persistent_nowait(Grid *g, int K, int N);
RunInfo par_adaptive(Grid *g, int K, int N, int threshold_G);
#endif
