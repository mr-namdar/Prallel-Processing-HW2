#ifndef GRID_H
#define GRID_H
#include <stddef.h>
#include <stdio.h>

/* Two row-major buffers of doubles; element (i,j) is at i*C+j. */
typedef struct {
    size_t R, C;
    double *a, *b;
} Grid;

/* Result of one simulation. `final` is the buffer that holds the last
 * computed timestep (the buffer `old` points to after the final swap). */
typedef struct {
    const double *final;
    int K_actual;
    int N_actual;      /* team size observed inside the parallel region */
    double residual;
    int converged;
} RunInfo;

/* The work function required by the handout - used in every version. */
static inline double update_cell(const double *old, size_t p, size_t C) {
    return 0.25 * (old[p - C] + old[p + C] + old[p - 1] + old[p + 1]);
}

int    grid_create(Grid *g, size_t R, size_t C);
void   grid_free(Grid *g);
void   grid_reset(Grid *g);                       /* re-init BOTH buffers */
void   grid_init_buffer(double *buf, size_t R, size_t C);
double grid_boundary_value(size_t i, size_t j, size_t R, size_t C);
double grid_checksum(const double *g, size_t R, size_t C);
int    grid_write_csv(const char *path, const double *g, size_t R, size_t C);
#endif
