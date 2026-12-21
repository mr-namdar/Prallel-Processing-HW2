/* Sequential reference: intentionally contains NO OpenMP directives. */
#include "serial.h"
#include <math.h>

void serial_step(const double *old, double *nw, size_t R, size_t C) {
    for (size_t i = 1; i + 1 < R; i++)
        for (size_t j = 1; j + 1 < C; j++) {
            size_t p = i * C + j;
            nw[p] = update_cell(old, p, C);
        }
}

RunInfo serial_run(Grid *g, int K) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    for (int k = 0; k < K; k++) {
        serial_step(old, nw, R, C);
        double *t = old; old = nw; nw = t;   /* final grid = `old` after the last swap */
    }
    RunInfo r = { old, K, 1, 0.0, 0 };
    return r;
}

RunInfo serial_converge(Grid *g, double tol, int maxK, double *hist) {
    const size_t R = g->R, C = g->C;
    double *old = g->a, *nw = g->b;
    double res = 0.0;
    int steps = 0, conv = 0;
    while (steps < maxK) {
        res = 0.0;
        for (size_t i = 1; i + 1 < R; i++)
            for (size_t j = 1; j + 1 < C; j++) {
                const size_t p = i * C + j;
                const double v = update_cell(old, p, C);
                nw[p] = v;
                const double d = fabs(v - old[p]);
                if (d > res) res = d;
            }
        double *t = old; old = nw; nw = t;
        steps++;
        if (hist) hist[steps - 1] = res;
        if (res <= tol) { conv = 1; break; }
    }
    RunInfo r = { old, steps, 1, res, conv };
    return r;
}
