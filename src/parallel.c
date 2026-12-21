#include "parallel.h"
#include <omp.h>

/* Shared: old, nw (pointers, only changed outside the region), R, C.
 * Private: i (loop index). Each thread writes only the rows of its own block
 * of nw and only READS old, so no two threads write the same element: no lock needed. */
RunInfo par_basic_row(Grid *g, int K, int N) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    int actual = 0;
    for (int k = 0; k < K; k++) {                       /* sequential timestep loop */
        #pragma omp parallel for schedule(static) num_threads(N) shared(old, nw, actual)
        for (long i = 1; i < (long)R - 1; i++) {
            if (i == 1) actual = omp_get_num_threads(); /* one writer per timestep */
            const size_t base = (size_t)i * C;
            for (size_t j = 1; j + 1 < C; j++) {
                const size_t p = base + j;
                nw[p] = update_cell(old, p, C);
            }
        }                                               /* implicit barrier: all cells written */
        double *t = old; old = nw; nw = t;              /* swap after the loop completed */
    }
    RunInfo r = { old, K, actual };
    return r;
}
