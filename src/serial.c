/* Sequential reference: intentionally contains NO OpenMP directives. */
#include "serial.h"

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
    RunInfo r = { old, K, 1 };
    return r;
}
