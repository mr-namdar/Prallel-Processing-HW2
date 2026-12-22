#ifndef BENCHMARK_H
#define BENCHMARK_H
#include <stdio.h>
#include "grid.h"

typedef enum {
    V_SERIAL = 0, V_BASIC_ROW, V_COL_STATIC, V_ROW_RUNTIME, V_TILED,
    V_PERSISTENT, V_PERSISTENT_NOWAIT, V_ADAPTIVE,
    V_CONV_SERIAL, V_CONV_CRITICAL, V_CONV_REDUCTION
} Version;

typedef struct {
    Version v;
    size_t R, C;
    int K;
    int N;
    char sched[16];
    int chunk;
    int tile;
    double tol;
    int maxK;
    int repeat;
    int threshold;
} Config;

#define CSV_MAIN_HEADER "version,rows,cols,K_requested,K_actual,N_requested,N_actual,schedule,chunk,tile,mode,tol,repeat,run,time_s,checksum,max_error,ok,status"
#define CSV_CONV_HEADER "version,G,tol,N_actual,run,K_actual,final_residual,converged,max_error,ok"
#define CSV_HIST_HEADER "version,G,tol,N_actual,k,residual"

const char *version_name(Version v);
int  version_parse(const char *s, Version *v);
int  version_is_conv(Version v);
void config_defaults(Config *c);
int  bench_default_repeat(const Config *c, int K_eff);
void bench_setup(const Config *c);
RunInfo bench_dispatch(const Config *c, Grid *g, double *hist);
FILE *csv_open(const char *path, const char *header);
int  bench_run_config(const Config *c, FILE *csv, FILE *conv_csv);
int  bench_residual_history(const Config *c, FILE *out);
int  bench_heatmap(size_t G, int K, const char *path);
int  bench_profile(const Config *c, double target_s);
#endif
