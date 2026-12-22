#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H
#include <stddef.h>
#include <stdio.h>

typedef struct {
    double avg;
    double max_temp;
    double total_change;
} DiagnosticStats;

/* The two inputs are read-only and must remain alive until the call returns. */
DiagnosticStats diagnostics_sequential(const double *previous, const double *current,
                                       size_t R, size_t C);
DiagnosticStats diagnostics_data_parallel(const double *previous, const double *current,
                                           size_t R, size_t C, int threads, int *actual);
DiagnosticStats diagnostics_functional_parallel(const double *previous, const double *current,
                                                size_t R, size_t C, int threads, int *actual);

/* Build the exact t=99 and t=100 snapshots using the serial reference. */
int diagnostics_make_inputs(size_t R, size_t C, double **previous, double **current);
int diagnostics_validate(const DiagnosticStats *got, const DiagnosticStats *reference);
int diagnostics_instrument(const double *previous, const double *current, size_t R, size_t C,
                           int threads, const char *path);
#endif
