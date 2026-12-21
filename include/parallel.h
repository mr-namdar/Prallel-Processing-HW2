#ifndef PARALLEL_H
#define PARALLEL_H
#include "grid.h"
/* Task 1b: #pragma omp parallel for on the outer row loop, schedule(static),
 * region created at every timestep, pointer swap only after the loop completes. */
RunInfo par_basic_row(Grid *g, int K, int N);
#endif
