#include "grid.h"
#include <math.h>
#include <stdlib.h>

static double *alloc_buf(size_t n) {
    size_t bytes = n * sizeof(double);
    bytes = (bytes + 63) / 64 * 64;          /* aligned_alloc needs a multiple */
    return (double *)aligned_alloc(64, bytes);
}

/* Top boundary (excluding both corners) = 100; every other cell = 0. */
double grid_boundary_value(size_t i, size_t j, size_t R, size_t C) {
    (void)R;
    return (i == 0 && j > 0 && j < C - 1) ? 100.0 : 0.0;
}

void grid_init_buffer(double *buf, size_t R, size_t C) {
    for (size_t i = 0; i < R; i++)
        for (size_t j = 0; j < C; j++)
            buf[i * C + j] = grid_boundary_value(i, j, R, C);
}

void grid_reset(Grid *g) {            /* same values in both buffers */
    grid_init_buffer(g->a, g->R, g->C);
    grid_init_buffer(g->b, g->R, g->C);
}

int grid_create(Grid *g, size_t R, size_t C) {
    g->R = R; g->C = C; g->a = g->b = NULL;
    if (R < 3 || C < 3) return -1;
    g->a = alloc_buf(R * C);
    g->b = alloc_buf(R * C);
    if (!g->a || !g->b) { grid_free(g); return -1; }
    grid_reset(g);
    return 0;
}

void grid_free(Grid *g) {
    free(g->a); free(g->b);
    g->a = g->b = NULL;
}

double grid_checksum(const double *g, size_t R, size_t C) {
    double s = 0.0;
    for (size_t i = 0; i < R * C; i++) s += g[i];
    (void)C;
    return s;
}

int grid_write_csv(const char *path, const double *g, size_t R, size_t C) {
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); return -1; }
    for (size_t i = 0; i < R; i++) {
        for (size_t j = 0; j < C; j++)
            fprintf(f, "%s%.10g", j ? "," : "", g[i * C + j]);
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}
