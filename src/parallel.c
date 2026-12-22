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
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

/* ---- Task 2a: column-based order. Each thread owns a block of columns; the inner
 * loop walks down a column (stride C doubles) while the layout stays row-major. */
RunInfo par_col_static(Grid *g, int K, int N) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    int actual = 0;
    for (int k = 0; k < K; k++) {
        #pragma omp parallel for schedule(static) num_threads(N) shared(old, nw, actual)
        for (long j = 1; j < (long)C - 1; j++) {
            if (j == 1) actual = omp_get_num_threads();
            for (size_t i = 1; i + 1 < R; i++) {
                const size_t p = i * C + (size_t)j;
                nw[p] = update_cell(old, p, C);
            }
        }
        double *t = old; old = nw; nw = t;
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

/* ---- Task 2b: same row loop, schedule(runtime) ---- */
RunInfo par_row_runtime(Grid *g, int K, int N) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    int actual = 0;
    for (int k = 0; k < K; k++) {
        #pragma omp parallel for schedule(runtime) num_threads(N) shared(old, nw, actual)
        for (long i = 1; i < (long)R - 1; i++) {
            if (i == 1) actual = omp_get_num_threads();
            const size_t base = (size_t)i * C;
            for (size_t j = 1; j + 1 < C; j++) {
                const size_t p = base + j;
                nw[p] = update_cell(old, p, C);
            }
        }
        double *t = old; old = nw; nw = t;
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

/* ---- Task 2c: tiles. ONE parallel loop over flattened tile ids (no nested teams),
 * static block schedule, row-major order inside each tile, partial tiles clipped. */
RunInfo par_tiled(Grid *g, int K, int N, int tile) {
    const size_t R = g->R, C = g->C;
    const size_t T = (size_t)(tile > 0 ? tile : 1);
    const size_t nTR = (R - 2 + T - 1) / T, nTC = (C - 2 + T - 1) / T;
    const long ntiles = (long)(nTR * nTC);
    double *old = g->a, *nw = g->b;
    int actual = 0;
    for (int k = 0; k < K; k++) {
        #pragma omp parallel for schedule(static) num_threads(N) shared(old, nw, actual)
        for (long t = 0; t < ntiles; t++) {
            if (t == 0) actual = omp_get_num_threads();
            const size_t ti = (size_t)t / nTC, tj = (size_t)t % nTC;
            const size_t i0 = 1 + ti * T, j0 = 1 + tj * T;
            size_t i1 = i0 + T, j1 = j0 + T;
            if (i1 > R - 1) i1 = R - 1;
            if (j1 > C - 1) j1 = C - 1;
            for (size_t i = i0; i < i1; i++) {
                const size_t base = i * C;
                for (size_t j = j0; j < j1; j++) {
                    const size_t p = base + j;
                    nw[p] = update_cell(old, p, C);
                }
            }
        }
        double *t = old; old = nw; nw = t;
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

/* ---- Task 3a: persistent parallel region.
 * `old` / `nw` are SHARED pointers; only the thread that executes `single` changes them.
 * Per timestep there are exactly two synchronisation points, both implicit barriers:
 *   1. end of `omp for`   : every row of nw is written before anyone swaps the pointers
 *   2. end of `omp single`: the swap is visible to every thread before the next timestep reads it
 * Every thread encounters the same constructs in the same order (the K loop is private and identical). */
RunInfo par_persistent(Grid *g, int K, int N) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    int actual = 0;
    #pragma omp parallel num_threads(N) shared(old, nw, actual)
    {
        #pragma omp single nowait
        actual = omp_get_num_threads();             /* team size observed inside the region */
        for (int k = 0; k < K; k++) {
            #pragma omp for schedule(static)
            for (long i = 1; i < (long)R - 1; i++) {
                const size_t base = (size_t)i * C;
                for (size_t j = 1; j + 1 < C; j++) {
                    const size_t p = base + j;
                    nw[p] = update_cell(old, p, C);
                }
            }
            #pragma omp single
            { double *t = old; old = nw; nw = t; }
        }
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

/* ---- Task 3b: the loop-end barrier is removed with nowait, but an EXPLICIT barrier is placed
 * before the swap, so no thread can swap while another is still writing (correct version).
 * The synchronisation after `single` is kept. */
RunInfo par_persistent_nowait(Grid *g, int K, int N) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    int actual = 0;
    #pragma omp parallel num_threads(N) shared(old, nw, actual)
    {
        #pragma omp single nowait
        actual = omp_get_num_threads();
        for (int k = 0; k < K; k++) {
            #pragma omp for schedule(static) nowait
            for (long i = 1; i < (long)R - 1; i++) {
                const size_t base = (size_t)i * C;
                for (size_t j = 1; j + 1 < C; j++) {
                    const size_t p = base + j;
                    nw[p] = update_cell(old, p, C);
                }
            }
            #pragma omp barrier
            #pragma omp single
            { double *t = old; old = nw; nw = t; }
        }
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}

RunInfo par_adaptive(Grid *g, int K, int N, int threshold_G) {
    const size_t R = g->R, C = g->C;
    const size_t G = R < C ? R : C;
    const int par = (threshold_G <= 0) || (G >= (size_t)threshold_G);
    double *old = g->a, *nw = g->b;
    int actual = 0;
    #pragma omp parallel num_threads(N) if(par) shared(old, nw, actual)
    {
        #pragma omp single nowait
        actual = omp_get_num_threads();
        for (int k = 0; k < K; k++) {
            #pragma omp for schedule(static)
            for (long i = 1; i < (long)R - 1; i++) {
                const size_t base = (size_t)i * C;
                for (size_t j = 1; j + 1 < C; j++) {
                    const size_t p = base + j;
                    nw[p] = update_cell(old, p, C);
                }
            }
            #pragma omp single
            { double *t = old; old = nw; nw = t; }
        }
    }
    RunInfo r = { old, K, actual, 0.0, 0 };
    return r;
}
