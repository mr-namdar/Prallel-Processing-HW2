#include "diagnostics.h"
#include "grid.h"
#include "serial.h"
#include <math.h>
#include <omp.h>
#include <stdlib.h>

static double compute_average(const double *current, size_t R, size_t C) {
    double sum = 0.0;
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j) sum += current[i * C + j];
    return sum / ((double)(R - 2) * (double)(C - 2));
}

static double compute_max(const double *current, size_t R, size_t C) {
    double maximum = -INFINITY;
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j)
            if (current[i * C + j] > maximum) maximum = current[i * C + j];
    return maximum;
}

static double compute_total_change(const double *previous, const double *current,
                                   size_t R, size_t C) {
    double sum = 0.0;
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j) {
            size_t p = i * C + j;
            sum += fabs(current[p] - previous[p]);
        }
    return sum;
}

DiagnosticStats diagnostics_sequential(const double *previous, const double *current,
                                       size_t R, size_t C) {
    const double avg = compute_average(current, R, C);
    const double max_temp = compute_max(current, R, C);
    const double change = compute_total_change(previous, current, R, C);
    DiagnosticStats s = {avg, max_temp, change};
    return s;
}

DiagnosticStats diagnostics_data_parallel(const double *previous, const double *current,
                                           size_t R, size_t C, int threads, int *actual) {
    const size_t L = (R - 2) * (C - 2);
    double sum = 0.0, maximum = -INFINITY, change = 0.0;
    if (actual) {
        int team = 1;
        #pragma omp parallel num_threads(threads) shared(team)
        {
            #pragma omp single
            team = omp_get_num_threads();
        }
        *actual = team;
    }
    #pragma omp parallel for num_threads(threads) schedule(static) reduction(+:sum)
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j) sum += current[i * C + j];
    #pragma omp parallel for num_threads(threads) schedule(static) reduction(max:maximum)
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j)
            if (current[i * C + j] > maximum) maximum = current[i * C + j];
    #pragma omp parallel for num_threads(threads) schedule(static) reduction(+:change)
    for (size_t i = 1; i < R - 1; ++i)
        for (size_t j = 1; j + 1 < C; ++j) {
            size_t p = i * C + j;
            change += fabs(current[p] - previous[p]);
        }
    DiagnosticStats s = {sum / (double)L, maximum, change};
    return s;
}

DiagnosticStats diagnostics_functional_parallel(const double *previous, const double *current,
                                                size_t R, size_t C, int threads, int *actual) {
    double avg = 0.0, maximum = 0.0, change = 0.0;
    int team = 1;
    #pragma omp parallel sections num_threads(threads) shared(team, avg, maximum, change)
    {
        #pragma omp section
        { team = omp_get_num_threads(); avg = compute_average(current, R, C); }
        #pragma omp section
        { maximum = compute_max(current, R, C); }
        #pragma omp section
        { change = compute_total_change(previous, current, R, C); }
    }
    if (actual) *actual = team;
    DiagnosticStats s = {avg, maximum, change};
    return s;
}

int diagnostics_make_inputs(size_t R, size_t C, double **previous, double **current) {
    Grid g;
    if (!previous || !current || grid_create(&g, R, C)) return -1;
    const size_t bytes = R * C * sizeof(double);
    double *p = (double *)malloc(bytes), *c = (double *)malloc(bytes);
    if (!p || !c) { free(p); free(c); grid_free(&g); return -1; }
    double *old = g.a, *nw = g.b;
    for (int k = 1; k <= 100; ++k) {
        serial_step(old, nw, R, C);
        double *tmp = old; old = nw; nw = tmp;
        if (k == 99) for (size_t q = 0; q < R * C; ++q) p[q] = old[q];
    }
    for (size_t q = 0; q < R * C; ++q) c[q] = old[q];
    grid_free(&g);
    *previous = p; *current = c;
    return 0;
}

int diagnostics_validate(const DiagnosticStats *got, const DiagnosticStats *reference) {
    const double a[] = {got->avg, got->max_temp, got->total_change};
    const double b[] = {reference->avg, reference->max_temp, reference->total_change};
    for (int i = 0; i < 3; ++i) {
        if (!isfinite(a[i]) || !isfinite(b[i])) return 0;
        if (fabs(a[i] - b[i]) > 1e-10 * fmax(1.0, fabs(b[i]))) return 0;
    }
    return 1;
}

int diagnostics_instrument(const double *previous, const double *current, size_t R, size_t C,
                           int threads, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "section,thread_id,elapsed_s\n");
    #pragma omp parallel num_threads(threads)
    {
        #pragma omp sections
        {
            #pragma omp section
            { double t = omp_get_wtime(); volatile double x = compute_average(current, R, C);
              double d = omp_get_wtime() - t;
              #pragma omp critical
              fprintf(f, "average,%d,%.9e\n", omp_get_thread_num(), d);
              (void)x; }
            #pragma omp section
            { double t = omp_get_wtime(); volatile double x = compute_max(current, R, C);
              double d = omp_get_wtime() - t;
              #pragma omp critical
              fprintf(f, "maximum,%d,%.9e\n", omp_get_thread_num(), d);
              (void)x; }
            #pragma omp section
            { double t = omp_get_wtime(); volatile double x = compute_total_change(previous, current, R, C);
              double d = omp_get_wtime() - t;
              #pragma omp critical
              fprintf(f, "total_change,%d,%.9e\n", omp_get_thread_num(), d);
              (void)x; }
        }
    }
    fclose(f);
    return 0;
}
