/* Correctness tests (Tasks 1-2) (handout "Small tests before benchmarking"). Run: make test */
#include "benchmark.h"
#include "grid.h"
#include "serial.h"
#include "validation.h"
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
        RunInfo r = bench_dispatch(&c, &g);
        double err = 0;
        CHECK(validate_grid(r.final, rr.final, R, C, &err), "%s %s,%d tile=%d %zux%zu K=%d N=%d err=%g",
              version_name(c.v), c.sched, c.chunk, c.tile, R, C, Ks[k], Ns[n], err);
        CHECK(r.K_actual == Ks[k] && r.N_actual == Ns[n], "K_actual/N_actual");
        grid_free(&rg); grid_free(&g);
    }
}

int main(void) {
    test_known_values();
    test_versions_vs_serial();
    printf("%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
