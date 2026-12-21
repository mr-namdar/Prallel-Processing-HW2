#ifndef SERIAL_H
#define SERIAL_H
#include "grid.h"
/* Sequential reference. No OpenMP directives anywhere in serial.c. */
void    serial_step(const double *old, double *nw, size_t R, size_t C);
RunInfo serial_run(Grid *g, int K);
RunInfo serial_converge(Grid *g, double tol, int maxK, double *hist);
#endif
