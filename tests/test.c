/* Correctness tests (Tasks 1-6) (handout "Small tests before benchmarking"). Run: make test */
#include "benchmark.h"
#include "grid.h"
#include "serial.h"
#include "validation.h"
#include "diagnostics.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void test_known_values(void) {
    Grid g;
    grid_create(&g, 3, 3);
    RunInfo r = serial_run(&g, 1);
    CHECK(r.final[4] == 25.0, "3x3 after 1 step = %g", r.final[4]);
    grid_reset(&g);
    r = serial_run(&g, 2);
    CHECK(r.final[4] == 25.0, "3x3 after 2 steps = %g", r.final[4]);
    grid_free(&g);

    grid_create(&g, 5, 5);
    CHECK(g.a[0] == 0 && g.a[1] == 100 && g.a[3] == 100 && g.a[4] == 0, "top boundary / corners");
    CHECK(g.a[5] == 0 && g.b[1] == 100, "both buffers initialised identically");
    r = serial_run(&g, 1);
    for (size_t j = 1; j < 4; j++) CHECK(r.final[5 + j] == 25.0, "5x5 step1 row1");
    for (size_t i = 2; i < 4; i++) for (size_t j = 1; j < 4; j++) CHECK(r.final[i * 5 + j] == 0.0, "5x5 step1 other rows");
    grid_reset(&g);
    r = serial_run(&g, 2);
    const double e[3][3] = {{31.25, 37.5, 31.25}, {6.25, 6.25, 6.25}, {0, 0, 0}};
    for (size_t i = 0; i < 3; i++) for (size_t j = 0; j < 3; j++)
        CHECK(fabs(r.final[(i + 1) * 5 + j + 1] - e[i][j]) < 1e-12, "5x5 step2 (%zu,%zu)", i, j);
    grid_free(&g);
}

static void test_versions_vs_serial(void) {
    struct V { Version v; const char *sched; int chunk, tile; } vs[] = {
        {V_BASIC_ROW, "static", 0, 0}, {V_COL_STATIC, "static", 0, 0},
        {V_ROW_RUNTIME, "static", 0, 0}, {V_ROW_RUNTIME, "static", 1, 0},
        {V_ROW_RUNTIME, "dynamic", 1, 0}, {V_ROW_RUNTIME, "dynamic", 16, 0},
        {V_ROW_RUNTIME, "guided", 1, 0},
        {V_TILED, "static", 0, 2}, {V_TILED, "static", 0, 3}, {V_TILED, "static", 0, 16},
        {V_TILED, "static", 0, 32}, {V_TILED, "static", 0, 64},
        {V_PERSISTENT, "static", 0, 0}, {V_PERSISTENT_NOWAIT, "static", 0, 0},
    };
    const size_t dims[][2] = {{3, 3}, {5, 7}, {35, 37}, {64, 64}};
    const int Ks[] = {1, 2, 7}, Ns[] = {1, 2, 4};
    for (size_t vi = 0; vi < sizeof vs / sizeof vs[0]; vi++)
    for (int d = 0; d < 4; d++) for (int k = 0; k < 3; k++) for (int n = 0; n < 3; n++) {
        const size_t R = dims[d][0], C = dims[d][1];
        Grid rg, g;
        grid_create(&rg, R, C); grid_create(&g, R, C);
        RunInfo rr = serial_run(&rg, Ks[k]);
        Config c; config_defaults(&c);
        c.v = vs[vi].v; c.R = R; c.C = C; c.K = Ks[k]; c.N = Ns[n];
        snprintf(c.sched, sizeof c.sched, "%s", vs[vi].sched);
        c.chunk = vs[vi].chunk; c.tile = vs[vi].tile;
        bench_setup(&c);
        RunInfo r = bench_dispatch(&c, &g, NULL);
        double err = 0;
        CHECK(validate_grid(r.final, rr.final, R, C, &err), "%s %s,%d tile=%d %zux%zu K=%d N=%d err=%g",
              version_name(c.v), c.sched, c.chunk, c.tile, R, C, Ks[k], Ns[n], err);
        CHECK(r.K_actual == Ks[k] && r.N_actual == Ns[n], "K_actual/N_actual");
        grid_free(&rg); grid_free(&g);
    }
}

static void test_convergence(void) {
    const Version cv[] = {V_CONV_CRITICAL, V_CONV_REDUCTION};
    const size_t dims[][2] = {{3, 3}, {5, 7}, {35, 37}, {64, 64}};
    const double tols[] = {0.1, 0.01, 0.0};
    const int Ns[] = {1, 2, 4};
    for (int v = 0; v < 2; v++) for (int d = 0; d < 4; d++)
    for (int t = 0; t < 3; t++) for (int n = 0; n < 3; n++) {
        const size_t R = dims[d][0], C = dims[d][1];
        Config c; config_defaults(&c);
        c.v = cv[v]; c.R = R; c.C = C; c.N = Ns[n]; c.tol = tols[t];
        c.maxK = (tols[t] == 0.0) ? 50 : 2000;
        Grid rg, g;
        grid_create(&rg, R, C); grid_create(&g, R, C);
        double *rh = calloc((size_t)c.maxK, sizeof(double));
        double *ph = calloc((size_t)c.maxK, sizeof(double));
        RunInfo rr = serial_converge(&rg, c.tol, c.maxK, rh);
        RunInfo r = bench_dispatch(&c, &g, ph);
        double err = 0;
        CHECK(validate_grid(r.final, rr.final, R, C, &err), "%s grid %zux%zu tol=%g N=%d err=%g",
              version_name(c.v), R, C, c.tol, c.N, err);
        CHECK(r.K_actual == rr.K_actual, "%s stopping step %d vs %d (%zux%zu tol=%g N=%d)",
              version_name(c.v), r.K_actual, rr.K_actual, R, C, c.tol, c.N);
        CHECK(r.converged == rr.converged, "%s converged flag", version_name(c.v));
        CHECK(fabs(r.residual - rr.residual) <= 1e-12, "%s final residual %g vs %g", version_name(c.v), r.residual, rr.residual);
        CHECK(r.N_actual == Ns[n], "%s team size %d != %d", version_name(c.v), r.N_actual, Ns[n]);
        int same = (r.K_actual == rr.K_actual);
        for (int k = 0; same && k < rr.K_actual; k++) if (fabs(ph[k] - rh[k]) > 1e-12) same = 0;
        CHECK(same, "%s residual history differs", version_name(c.v));
        if (tols[t] == 0.0 && R > 3) CHECK(!r.converged && r.K_actual == 50, "cap of %d steps not honoured", c.maxK);
        if (tols[t] == 0.0 && R == 3) CHECK(r.converged && r.K_actual == 2 && r.residual == 0.0, "3x3 must converge exactly at step 2");
        if (rr.converged) CHECK(rr.residual <= c.tol, "serial converged but residual above tol");
        free(rh); free(ph);
        grid_free(&rg); grid_free(&g);
    }
}

static void test_adaptive(void) {
    const size_t dims[][2] = {{3, 3}, {5, 7}, {35, 37}, {64, 64}};
    const int thr[] = {0, 1, 40, 1000000};
    const int Ks[] = {1, 2, 7}, Ns[] = {1, 2, 4};
    for (int d = 0; d < 4; d++) for (int t = 0; t < 4; t++)
    for (int k = 0; k < 3; k++) for (int n = 0; n < 3; n++) {
        const size_t R = dims[d][0], C = dims[d][1];
        Grid rg, g;
        grid_create(&rg, R, C); grid_create(&g, R, C);
        RunInfo rr = serial_run(&rg, Ks[k]);
        Config c; config_defaults(&c);
        c.v = V_ADAPTIVE; c.R = R; c.C = C; c.K = Ks[k]; c.N = Ns[n]; c.threshold = thr[t];
        RunInfo r = bench_dispatch(&c, &g, NULL);
        double err = 0;
        CHECK(validate_grid(r.final, rr.final, R, C, &err), "adaptive %zux%zu thr=%d K=%d N=%d err=%g", R, C, thr[t], Ks[k], Ns[n], err);
        const size_t G = R < C ? R : C;
        const int par = thr[t] <= 0 || G >= (size_t)thr[t];
        CHECK(r.N_actual == (par ? Ns[n] : 1), "adaptive team size %d (par=%d N=%d)", r.N_actual, par, Ns[n]);
        grid_free(&rg); grid_free(&g);
    }
}


static void test_task6_diagnostics(void) {
    const size_t dims[][2] = {{5, 7}, {35, 37}};
    const int Ns[] = {1, 2, 3, 4};
    for (int d = 0; d < 2; ++d) {
        size_t R=dims[d][0], C=dims[d][1];
        double *previous=NULL, *current=NULL;
        CHECK(diagnostics_make_inputs(R,C,&previous,&current)==0, "Task6 input snapshots %zux%zu",R,C);
        if (!previous || !current) { free(previous); free(current); continue; }
        DiagnosticStats ref=diagnostics_sequential(previous,current,R,C);
        for (int n=0;n<4;n++) {
            int actual=0;
            DiagnosticStats data=diagnostics_data_parallel(previous,current,R,C,Ns[n],&actual);
            CHECK(diagnostics_validate(&data,&ref), "Task6 data parallel %zux%zu N=%d",R,C,Ns[n]);
            CHECK(actual==Ns[n], "Task6 data team %d != %d",actual,Ns[n]);
            DiagnosticStats functional=diagnostics_functional_parallel(previous,current,R,C,Ns[n],&actual);
            CHECK(diagnostics_validate(&functional,&ref), "Task6 functional %zux%zu N=%d",R,C,Ns[n]);
            CHECK(actual==Ns[n], "Task6 functional team %d != %d",actual,Ns[n]);
        }
        /* Inputs must remain unchanged after all diagnostic implementations. */
        double *p2=NULL,*c2=NULL;
        CHECK(diagnostics_make_inputs(R,C,&p2,&c2)==0, "Task6 snapshot rebuild");
        if(p2&&c2) {
            CHECK(memcmp(previous,p2,R*C*sizeof(double))==0, "Task6 previous input modified");
            CHECK(memcmp(current,c2,R*C*sizeof(double))==0, "Task6 current input modified");
        }
        free(p2);free(c2);free(previous);free(current);
    }
}

int main(void) {
    test_known_values();
    test_versions_vs_serial();
    test_convergence();
    test_adaptive();
    test_task6_diagnostics();
    printf("%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
