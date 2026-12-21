#include "convergence.h"
#include <math.h>
#include <omp.h>

RunInfo conv_critical(Grid *g, double tol, int maxK, int N, double *hist) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    double residual = 0.0, final_res = 0.0;
    int done = (maxK <= 0), steps = 0, conv = 0, actual = 0;
    #pragma omp parallel num_threads(N) shared(old, nw, residual, final_res, done, steps, conv, actual)
    {
        while (!done) {
            double local = 0.0;
            #pragma omp for schedule(static) nowait
            for (long i = 1; i < (long)R - 1; i++) {
                const double *o = old;
                double *n = nw;
                for (size_t j = 1; j + 1 < C; j++) {
                    const size_t p = (size_t)i * C + j;
                    const double v = update_cell(o, p, C);
                    n[p] = v;
                    const double d = fabs(v - o[p]);
                    if (d > local) local = d;
                }
            }
            #pragma omp critical
            {
                if (local > residual) residual = local;
            }
            #pragma omp barrier
            #pragma omp single
            {
                double *t = old; old = nw; nw = t;
                steps++;
                final_res = residual;
                if (hist) hist[steps - 1] = residual;
                if (residual <= tol) { done = 1; conv = 1; }
                else if (steps >= maxK) done = 1;
                residual = 0.0;
                actual = omp_get_num_threads();
            }
        }
    }
    RunInfo r = { old, steps, actual, final_res, conv };
    return r;
}

RunInfo conv_reduction(Grid *g, double tol, int maxK, int N, double *hist) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    double residual = 0.0, final_res = 0.0;
    int done = (maxK <= 0), steps = 0, conv = 0, actual = 0;
    #pragma omp parallel num_threads(N) shared(old, nw, residual, final_res, done, steps, conv, actual)
    {
        while (!done) {
            #pragma omp for schedule(static) reduction(max:residual)
            for (long i = 1; i < (long)R - 1; i++) {
                const double *o = old;
                double *n = nw;
                for (size_t j = 1; j + 1 < C; j++) {
                    const size_t p = (size_t)i * C + j;
                    const double v = update_cell(o, p, C);
                    n[p] = v;
                    const double d = fabs(v - o[p]);
                    if (d > residual) residual = d;
                }
            }
            #pragma omp single
            {
                double *t = old; old = nw; nw = t;
                steps++;
                final_res = residual;
                if (hist) hist[steps - 1] = residual;
                if (residual <= tol) { done = 1; conv = 1; }
                else if (steps >= maxK) done = 1;
                residual = 0.0;
                actual = omp_get_num_threads();
            }
        }
    }
    RunInfo r = { old, steps, actual, final_res, conv };
    return r;
}
