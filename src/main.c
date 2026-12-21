#include "benchmark.h"
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *opt(int argc, char **argv, const char *key, const char *def) {
    for (int i = 2; i + 1 < argc; i++) if (!strcmp(argv[i], key)) return argv[i + 1];
    return def;
}

static void usage(void) {
    puts("usage: heat <command> [options]\n"
         "  run      --version serial|basic_row|col_static|row_runtime|tiled|\n"
         "           persistent|persistent_nowait --G n --K 100 --threads N\n"
         "           [--schedule static|dynamic|guided --chunk c] [--tile t] [--repeat n] --csv file\n"
         "  profile  (same options as run, no --csv) [--target-seconds 2]   for perf stat\n"
         "  heatmap  --G n --K k --out file.csv\n"
         "  info");
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 1; }
    omp_set_dynamic(0);
    if (!strcmp(argv[1], "info")) {
        printf("H (omp_get_num_procs, respects affinity) = %d\n", omp_get_num_procs());
        return 0;
    }
    if (!strcmp(argv[1], "heatmap")) {
        const char *p = opt(argc, argv, "--out", NULL);
        if (!p) { usage(); return 2; }
        return bench_heatmap((size_t)atol(opt(argc, argv, "--G", "256")), atoi(opt(argc, argv, "--K", "100")), p) ? 2 : 0;
    }
    if (!strcmp(argv[1], "run") || !strcmp(argv[1], "profile")) {
        Config c; config_defaults(&c);
        if (version_parse(opt(argc, argv, "--version", "serial"), &c.v)) { fprintf(stderr, "unknown --version\n"); return 2; }
        c.R = c.C = (size_t)atol(opt(argc, argv, "--G", "1024"));
        c.K = atoi(opt(argc, argv, "--K", "100"));
        c.N = atoi(opt(argc, argv, "--threads", "1"));
        c.repeat = atoi(opt(argc, argv, "--repeat", "0"));
        snprintf(c.sched, sizeof c.sched, "%s", opt(argc, argv, "--schedule", "static"));
        c.chunk = atoi(opt(argc, argv, "--chunk", "0"));
        c.tile = atoi(opt(argc, argv, "--tile", "0"));
        if (c.R < 3 || c.N < 1) { fprintf(stderr, "bad size/threads\n"); return 2; }
        if (c.v == V_TILED && c.tile < 1) { fprintf(stderr, "--tile required for tiled\n"); return 2; }
        if (strcmp(c.sched, "static") && strcmp(c.sched, "dynamic") && strcmp(c.sched, "guided")) {
            fprintf(stderr, "bad --schedule\n"); return 2; }
        if (!strcmp(argv[1], "profile"))
            return bench_profile(&c, atof(opt(argc, argv, "--target-seconds", "2")));
        FILE *csv = csv_open(opt(argc, argv, "--csv", NULL), CSV_MAIN_HEADER);
        if (!csv) { fprintf(stderr, "--csv is required\n"); return 2; }
        int rc = bench_run_config(&c, csv);
        fclose(csv);
        return rc;
    }
    usage();
    return 1;
}
