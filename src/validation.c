#include "validation.h"
#include "grid.h"
#include <math.h>

int validate_grid(const double *test, const double *ref, size_t R, size_t C, double *max_err) {
    int ok = 1;
    double me = 0.0;
    for (size_t i = 0; i < R; i++)
        for (size_t j = 0; j < C; j++) {
            const size_t p = i * C + j;
            const double v = test[p];
            if (!isfinite(v)) { ok = 0; me = INFINITY; continue; }
            const int boundary = (i == 0 || j == 0 || i == R - 1 || j == C - 1);
            if (boundary && v != grid_boundary_value(i, j, R, C)) ok = 0;
            if (v < -GRID_TOL || v > 100.0 + GRID_TOL) ok = 0;
            const double e = fabs(v - ref[p]);
            if (e > me) me = e;
        }
    if (max_err) *max_err = me;
    if (!(me <= GRID_TOL)) ok = 0;
    return ok;
}
