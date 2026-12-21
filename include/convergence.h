#ifndef CONVERGENCE_H
#define CONVERGENCE_H
#include "grid.h"
RunInfo conv_critical(Grid *g, double tol, int maxK, int N, double *hist);
RunInfo conv_reduction(Grid *g, double tol, int maxK, int N, double *hist);
#endif
