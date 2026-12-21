#ifndef BENCHMARK_H
#define BENCHMARK_H
#include <stdio.h>
#include "grid.h"

typedef enum { V_SERIAL = 0, V_BASIC_ROW } Version;

typedef struct {
    Version v;
    size_t R, C;
    int K;        /* timesteps (fixed-work) */
    int N;        /* requested threads */
    int repeat;   /* 0 = automatic (deterministic from workload size) */
} Config;

#define CSV_MAIN_HEADER "version,rows,cols,K_requested,K_actual,N_requested,N_actual,schedule,chunk,tile,mode,tol,repeat,run,time_s,checksum,max_error,ok,status"

const char *version_name(Version v);
int  version_parse(const char *s, Version *v);
void config_defaults(Config *c);
int  bench_default_repeat(const Config *c);
RunInfo bench_dispatch(const Config *c, Grid *g);     /* run ONE simulation */
FILE *csv_open(const char *path, const char *header);
/* warm-up + 3 measured runs, validation outside timing, one CSV line per run */
int  bench_run_config(const Config *c, FILE *csv);
int  bench_heatmap(size_t G, int K, const char *path);
#endif
