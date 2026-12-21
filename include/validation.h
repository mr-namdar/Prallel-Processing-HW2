#ifndef VALIDATION_H
#define VALIDATION_H
#include <stddef.h>
#define GRID_TOL 1e-10
/* finite, boundaries unchanged, within [0,100], max |test-ref| <= 1e-10 */
int validate_grid(const double *test, const double *ref, size_t R, size_t C, double *max_err);
#endif
