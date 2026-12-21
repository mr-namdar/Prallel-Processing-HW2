#include "benchmark.h"
#include "parallel.h"
#include "serial.h"
#include "validation.h"
#include <math.h>
#include <omp.h>
#include <stdlib.h>
#include <string.h>

#define N_RUNS         3        /* measured runs after one warm-up */
#define TIMEOUT_S      60.0
#define TARGET_UPDATES 1.0e8    /* one measurement covers ~1e8 lattice updates (~0.1 s) */

static const struct { const char *name; Version v; } VTAB[] = {
    {"serial", V_SERIAL}, {"basic_row", V_BASIC_ROW}, {"col_static", V_COL_STATIC},
    {"row_runtime", V_ROW_RUNTIME}, {"tiled", V_TILED},
    {"persistent", V_PERSISTENT}, {"persistent_nowait", V_PERSISTENT_NOWAIT},
};
#define NV (sizeof VTAB / sizeof VTAB[0])

const char *version_name(Version v) {
    for (size_t i = 0; i < NV; i++) if (VTAB[i].v == v) return VTAB[i].name;
    return "unknown";
}
int version_parse(const char *s, Version *v) {
    for (size_t i = 0; i < NV; i++) if (!strcmp(VTAB[i].name, s)) { *v = VTAB[i].v; return 0; }
    return -1;
}
void config_defaults(Config *c) {
    memset(c, 0, sizeof *c);
    c->v = V_SERIAL; c->R = c->C = 1024; c->K = 100; c->N = 1;
    strcpy(c->sched, "static");
}

/* OMP_DYNAMIC=FALSE and, for row_runtime, the schedule used by schedule(runtime). */
void bench_setup(const Config *c) {
    omp_set_dynamic(0);
    if (c->v == V_ROW_RUNTIME) {
        omp_sched_t k = omp_sched_static;
        if (!strcmp(c->sched, "dynamic")) k = omp_sched_dynamic;
        else if (!strcmp(c->sched, "guided")) k = omp_sched_guided;
        omp_set_schedule(k, c->chunk);
    }
}

/* Depends only on the workload, so serial and parallel runs of one workload
 * always get the same repeat count. */
int bench_default_repeat(const Config *c) {
    double r = ceil(TARGET_UPDATES / ((double)(c->R - 2) * (double)(c->C - 2) * c->K));
    if (r < 1) r = 1;
    if (r > 100000) r = 100000;
    return (int)r;
}

RunInfo bench_dispatch(const Config *c, Grid *g) {
    switch (c->v) {
    case V_BASIC_ROW:   return par_basic_row(g, c->K, c->N);
    case V_COL_STATIC:  return par_col_static(g, c->K, c->N);
    case V_ROW_RUNTIME: return par_row_runtime(g, c->K, c->N);
    case V_TILED:       return par_tiled(g, c->K, c->N, c->tile);
    case V_PERSISTENT:  return par_persistent(g, c->K, c->N);
    case V_PERSISTENT_NOWAIT: return par_persistent_nowait(g, c->K, c->N);
    default:            return serial_run(g, c->K);
    }
}

FILE *csv_open(const char *path, const char *header) {
    if (!path) return NULL;
    FILE *f = fopen(path, "a+");
    if (!f) { perror(path); return NULL; }
    fseek(f, 0, SEEK_END);
    if (ftell(f) == 0) fprintf(f, "%s\n", header);
    return f;
}

static void write_row(FILE *f, const Config *c, int repeat, int run, int valid, const RunInfo *r,
                      double t, double checksum, double maxerr, int ok, const char *status) {
    char kact[16] = "NA", nact[16] = "NA", ts[32] = "NA", cs[40] = "NA", me[32] = "NA";
    if (valid) {
        snprintf(kact, sizeof kact, "%d", r->K_actual);
        snprintf(nact, sizeof nact, "%d", r->N_actual);
        snprintf(ts, sizeof ts, "%.9e", t);
        snprintf(cs, sizeof cs, "%.12e", checksum);
        snprintf(me, sizeof me, "%.3e", maxerr);
    }
    char chunk[16] = "NA", tile[16] = "NA";
    if (c->v == V_ROW_RUNTIME && c->chunk > 0) snprintf(chunk, sizeof chunk, "%d", c->chunk);
    if (c->v == V_TILED) snprintf(tile, sizeof tile, "%d", c->tile);
    const char *sched = c->v == V_SERIAL ? "NA" : (c->v == V_ROW_RUNTIME ? c->sched : "static");
    fprintf(f, "%s,%zu,%zu,%d,%s,%d,%s,%s,%s,%s,fixed,NA,%d,%d,%s,%s,%s,%d,%s\n",
            version_name(c->v), c->R, c->C, c->K, kact, c->v == V_SERIAL ? 1 : c->N, nact,
            sched, chunk, tile, repeat, run, ts, cs, me, ok, status);
    fflush(f);
}

int bench_run_config(const Config *c0, FILE *csv) {
    Config c = *c0;
    if (c.repeat <= 0) c.repeat = bench_default_repeat(&c);
    bench_setup(&c);

    Grid g, rg;                                           /* reference computed once, untimed */
    if (grid_create(&g, c.R, c.C) || grid_create(&rg, c.R, c.C)) { fprintf(stderr, "alloc failed\n"); return -1; }
    RunInfo rr = serial_run(&rg, c.K);

    grid_reset(&g);                                       /* warm-up: not recorded */
    double w0 = omp_get_wtime();
    RunInfo r = bench_dispatch(&c, &g);
    if (omp_get_wtime() - w0 > TIMEOUT_S) {
        write_row(csv, &c, c.repeat, 0, 0, &r, 0, 0, 0, 0, "timeout");
        grid_free(&g); grid_free(&rg);
        return 0;
    }
    int failures = 0;
    for (int run = 1; run <= N_RUNS; run++) {
        double total = 0.0, maxerr = 0.0;
        int ok = 1;
        for (int rep = 0; rep < c.repeat; rep++) {
            grid_reset(&g);                               /* outside the timed interval */
            double t0 = omp_get_wtime();
            r = bench_dispatch(&c, &g);
            total += omp_get_wtime() - t0;
            double e = 0.0;                               /* validation outside timing */
            if (!validate_grid(r.final, rr.final, c.R, c.C, &e) || r.K_actual != c.K) ok = 0;
            if (e > maxerr) maxerr = e;
        }
        const double t = total / c.repeat;
        const char *status = t > TIMEOUT_S ? "timeout" : (!ok ? "invalid" :
            ((c.v != V_SERIAL && r.N_actual != c.N) ? "n_mismatch" : "ok"));
        if (!ok) failures++;
        write_row(csv, &c, c.repeat, run, 1, &r, t, grid_checksum(r.final, c.R, c.C), maxerr, ok, status);
    }
    grid_free(&g); grid_free(&rg);
    return failures ? 1 : 0;
}

/* Heatmap data: generated OUTSIDE any timed run. */
int bench_heatmap(size_t G, int K, const char *path) {
    Grid g;
    if (grid_create(&g, G, G)) return -1;
    RunInfo r = serial_run(&g, K);
    int rc = grid_write_csv(path, r.final, G, G);
    grid_free(&g);
    return rc;
}

/* perf-stat friendly mode: setup (allocation/reset) is also counted by perf but is tiny
 * compared with the simulations; no serial reference is run in this process. */
int bench_profile(const Config *c0, double target_s) {
    Config c = *c0;
    bench_setup(&c);
    Grid g;
    if (grid_create(&g, c.R, c.C)) return -1;
    RunInfo r = bench_dispatch(&c, &g);                   /* warm-up */
    int rep = 0;
    double w0 = omp_get_wtime(), elapsed, timed = 0.0;
    do {
        grid_reset(&g);
        double t0 = omp_get_wtime();
        r = bench_dispatch(&c, &g);
        timed += omp_get_wtime() - t0;
        rep++;
        elapsed = omp_get_wtime() - w0;
    } while (c0->repeat > 0 ? rep < c0->repeat : elapsed < target_s);
    const double updates = (double)(c.R - 2) * (double)(c.C - 2) * r.K_actual * (rep + 1);
    printf("profile version=%s G=%zu K_actual=%d N_requested=%d N_actual=%d repeat=%d warmup=1 "
           "lattice_updates=%.0f time_per_sim=%.9e checksum=%.12e\n",
           version_name(c.v), c.R, r.K_actual, c.N, r.N_actual, rep, updates, timed / rep,
           grid_checksum(r.final, c.R, c.C));
    grid_free(&g);
    return 0;
}
