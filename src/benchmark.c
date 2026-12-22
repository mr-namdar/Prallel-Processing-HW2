#include "benchmark.h"
#include "convergence.h"
#include "parallel.h"
#include "serial.h"
#include "validation.h"
#include <math.h>
#include <omp.h>
#include <stdlib.h>
#include <string.h>

#define N_RUNS         3
#define TIMEOUT_S      60.0
#define TARGET_UPDATES 1.0e8

static const struct { const char *name; Version v; } VTAB[] = {
    {"serial", V_SERIAL}, {"basic_row", V_BASIC_ROW}, {"col_static", V_COL_STATIC},
    {"row_runtime", V_ROW_RUNTIME}, {"tiled", V_TILED},
    {"persistent", V_PERSISTENT}, {"persistent_nowait", V_PERSISTENT_NOWAIT},
    {"adaptive", V_ADAPTIVE},
    {"conv_serial", V_CONV_SERIAL}, {"conv_critical", V_CONV_CRITICAL},
    {"conv_reduction", V_CONV_REDUCTION},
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

int version_is_conv(Version v) { return v >= V_CONV_SERIAL; }

void config_defaults(Config *c) {
    memset(c, 0, sizeof *c);
    c->v = V_SERIAL; c->R = c->C = 1024; c->K = 100; c->N = 1;
    strcpy(c->sched, "static");
    c->tol = 0.01; c->maxK = 2000;
}

void bench_setup(const Config *c) {
    omp_set_dynamic(0);
    if (c->v == V_ROW_RUNTIME) {
        omp_sched_t k = omp_sched_static;
        if (!strcmp(c->sched, "dynamic")) k = omp_sched_dynamic;
        else if (!strcmp(c->sched, "guided")) k = omp_sched_guided;
        omp_set_schedule(k, c->chunk);
    }
}

int bench_default_repeat(const Config *c, int K_eff) {
    if (K_eff < 1) K_eff = 1;
    double r = ceil(TARGET_UPDATES / ((double)(c->R - 2) * (double)(c->C - 2) * K_eff));
    if (r < 1) r = 1;
    if (r > 100000) r = 100000;
    return (int)r;
}

RunInfo bench_dispatch(const Config *c, Grid *g, double *hist) {
    switch (c->v) {
    case V_BASIC_ROW:         return par_basic_row(g, c->K, c->N);
    case V_COL_STATIC:        return par_col_static(g, c->K, c->N);
    case V_ROW_RUNTIME:       return par_row_runtime(g, c->K, c->N);
    case V_TILED:             return par_tiled(g, c->K, c->N, c->tile);
    case V_PERSISTENT:        return par_persistent(g, c->K, c->N);
    case V_PERSISTENT_NOWAIT: return par_persistent_nowait(g, c->K, c->N);
    case V_ADAPTIVE:          return par_adaptive(g, c->K, c->N, c->threshold);
    case V_CONV_SERIAL:       return serial_converge(g, c->tol, c->maxK, hist);
    case V_CONV_CRITICAL:     return conv_critical(g, c->tol, c->maxK, c->N, hist);
    case V_CONV_REDUCTION:    return conv_reduction(g, c->tol, c->maxK, c->N, hist);
    default:                  return serial_run(g, c->K);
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

static int is_serial(Version v) { return v == V_SERIAL || v == V_CONV_SERIAL; }

static void write_row(FILE *f, const Config *c, int repeat, int run, int valid, const RunInfo *r,
                      double t, double checksum, double maxerr, int ok, const char *status) {
    const int conv = version_is_conv(c->v);
    char kact[16] = "NA", nact[16] = "NA", ts[32] = "NA", cs[40] = "NA", me[32] = "NA";
    char chunk[16] = "NA", tile[16] = "NA", tol[32] = "NA";
    if (valid) {
        snprintf(kact, sizeof kact, "%d", r->K_actual);
        snprintf(nact, sizeof nact, "%d", r->N_actual);
        snprintf(ts, sizeof ts, "%.9e", t);
        snprintf(cs, sizeof cs, "%.12e", checksum);
        snprintf(me, sizeof me, "%.3e", maxerr);
    }
    if (c->v == V_ROW_RUNTIME && c->chunk > 0) snprintf(chunk, sizeof chunk, "%d", c->chunk);
    if (c->v == V_TILED) snprintf(tile, sizeof tile, "%d", c->tile);
    if (conv) snprintf(tol, sizeof tol, "%g", c->tol);
    const char *sched = is_serial(c->v) ? "NA" : (c->v == V_ROW_RUNTIME ? c->sched : "static");
    fprintf(f, "%s,%zu,%zu,%d,%s,%d,%s,%s,%s,%s,%s,%s,%d,%d,%s,%s,%s,%d,%s\n",
            version_name(c->v), c->R, c->C, conv ? c->maxK : c->K, kact,
            is_serial(c->v) ? 1 : c->N, nact, sched, chunk, tile,
            conv ? "convergence" : "fixed", tol, repeat, run, ts, cs, me, ok, status);
    fflush(f);
}

typedef struct {
    int valid;
    size_t R, C;
    int conv, K, maxK;
    double tol;
    double *final;
    RunInfo info;
} RefCache;

static RefCache REF;

static int ref_prepare(const Config *c) {
    const int conv = version_is_conv(c->v);
    const int K = conv ? 0 : c->K;
    if (REF.valid && REF.R == c->R && REF.C == c->C && REF.conv == conv && REF.K == K &&
        REF.maxK == c->maxK && (!conv || REF.tol == c->tol))
        return 0;
    free(REF.final);
    REF.final = NULL;
    REF.valid = 0;
    Grid g;
    if (grid_create(&g, c->R, c->C)) return -1;
    RunInfo r = conv ? serial_converge(&g, c->tol, c->maxK, NULL) : serial_run(&g, c->K);
    REF.final = (double *)malloc(c->R * c->C * sizeof(double));
    if (!REF.final) { grid_free(&g); return -1; }
    memcpy(REF.final, r.final, c->R * c->C * sizeof(double));
    REF.info = r;
    REF.info.final = REF.final;
    REF.R = c->R; REF.C = c->C; REF.conv = conv; REF.K = K; REF.maxK = c->maxK;
    REF.tol = c->tol; REF.valid = 1;
    grid_free(&g);
    return 0;
}

static int validate_run(const Config *c, const RunInfo *r, double *err) {
    int ok = validate_grid(r->final, REF.final, c->R, c->C, err);
    if (r->K_actual != REF.info.K_actual) ok = 0;
    if (version_is_conv(c->v)) {
        if (r->converged != REF.info.converged) ok = 0;
        if (fabs(r->residual - REF.info.residual) > GRID_TOL) ok = 0;
    }
    return ok;
}

int bench_run_config(const Config *c0, FILE *csv, FILE *conv_csv) {
    Config c = *c0;
    const int conv = version_is_conv(c.v);
    bench_setup(&c);
    if (ref_prepare(&c)) { fprintf(stderr, "reference failed\n"); return -1; }
    if (c.repeat <= 0) c.repeat = bench_default_repeat(&c, conv ? REF.info.K_actual : c.K);
    Grid g;
    if (grid_create(&g, c.R, c.C)) { fprintf(stderr, "allocation failed\n"); return -1; }

    grid_reset(&g);
    double w0 = omp_get_wtime();
    RunInfo r = bench_dispatch(&c, &g, NULL);
    if (omp_get_wtime() - w0 > TIMEOUT_S) {
        write_row(csv, &c, c.repeat, 0, 0, &r, 0, 0, 0, 0, "timeout");
        grid_free(&g);
        return 0;
    }
    int failures = 0;
    for (int run = 1; run <= N_RUNS; run++) {
        double total = 0.0, maxerr = 0.0;
        int ok = 1;
        for (int rep = 0; rep < c.repeat; rep++) {
            grid_reset(&g);
            double t0 = omp_get_wtime();
            r = bench_dispatch(&c, &g, NULL);
            total += omp_get_wtime() - t0;
            double e = 0.0;
            if (!validate_run(&c, &r, &e)) ok = 0;
            if (e > maxerr) maxerr = e;
        }
        const double t = total / c.repeat;
        const char *status = t > TIMEOUT_S ? "timeout" : (!ok ? "invalid" :
            ((!is_serial(c.v) && c.v != V_ADAPTIVE && r.N_actual != c.N) ? "n_mismatch" : "ok"));
        if (!ok) failures++;
        write_row(csv, &c, c.repeat, run, 1, &r, t, grid_checksum(r.final, c.R, c.C), maxerr, ok, status);
        if (conv && conv_csv) {
            fprintf(conv_csv, "%s,%zu,%g,%d,%d,%d,%.12e,%d,%.3e,%d\n", version_name(c.v), c.R, c.tol,
                    r.N_actual, run, r.K_actual, r.residual, r.converged, maxerr, ok);
            fflush(conv_csv);
        }
    }
    grid_free(&g);
    return failures ? 1 : 0;
}

int bench_residual_history(const Config *c0, FILE *out) {
    Config c = *c0;
    bench_setup(&c);
    Grid g;
    if (grid_create(&g, c.R, c.C)) return -1;
    double *hist = (double *)calloc((size_t)c.maxK, sizeof(double));
    if (!hist) { grid_free(&g); return -1; }
    RunInfo r = bench_dispatch(&c, &g, hist);
    for (int k = 0; k < r.K_actual; k++)
        fprintf(out, "%s,%zu,%g,%d,%d,%.12e\n", version_name(c.v), c.R, c.tol, r.N_actual, k + 1, hist[k]);
    fflush(out);
    free(hist);
    grid_free(&g);
    return 0;
}

int bench_heatmap(size_t G, int K, const char *path) {
    Grid g;
    if (grid_create(&g, G, G)) return -1;
    RunInfo r = serial_run(&g, K);
    int rc = grid_write_csv(path, r.final, G, G);
    grid_free(&g);
    return rc;
}

int bench_profile(const Config *c0, double target_s) {
    Config c = *c0;
    bench_setup(&c);
    Grid g;
    if (grid_create(&g, c.R, c.C)) return -1;
    RunInfo r = bench_dispatch(&c, &g, NULL);
    int rep = 0;
    double w0 = omp_get_wtime(), elapsed, timed = 0.0;
    do {
        grid_reset(&g);
        double t0 = omp_get_wtime();
        r = bench_dispatch(&c, &g, NULL);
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
