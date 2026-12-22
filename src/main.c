#include "benchmark.h"
#include "task6.h"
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
         "  run        --version V --G n --K 100 --threads N [--repeat n] --csv file\n"
         "             [--schedule static|dynamic|guided --chunk c] [--tile t]\n"
         "             [--tol x --maxK 2000 --conv-csv file]   (conv_* versions)\n"
         "             [--threshold G]                         (adaptive: parallel iff G >= threshold)\n"
         "  profile    same options as run, without --csv  [--target-seconds 2]\n"
         "  residuals  --version conv_* --G n --tol x --threads N --out file\n"
         "  heatmap    --G n --K k --out file.csv\n"
         "  functional   --G n --threads H --csv results/raw/functional.csv\n"
         "  functional-prepare --G n --out file.bin\n"
         "  functional-profile --version sequential|data_parallel|functional_parallel --G n --threads N --repeat n --input file.bin\n"
         "  functional-instrument --G n --threads N --input file.bin --out file.csv\n"
         "  info\n"
         "versions: serial basic_row col_static row_runtime tiled persistent persistent_nowait\n"
         "          conv_serial conv_critical conv_reduction");
}

static int parse_config(int argc, char **argv, Config *c) {
    config_defaults(c);
    if (version_parse(opt(argc, argv, "--version", "serial"), &c->v)) {
        fprintf(stderr, "unknown --version\n");
        return -1;
    }
    size_t G = (size_t)atol(opt(argc, argv, "--G", "1024"));
    c->R = c->C = G;
    c->K = atoi(opt(argc, argv, "--K", "100"));
    c->N = atoi(opt(argc, argv, "--threads", "1"));
    c->repeat = atoi(opt(argc, argv, "--repeat", "0"));
    snprintf(c->sched, sizeof c->sched, "%s", opt(argc, argv, "--schedule", "static"));
    c->chunk = atoi(opt(argc, argv, "--chunk", "0"));
    c->tile = atoi(opt(argc, argv, "--tile", "0"));
    c->tol = atof(opt(argc, argv, "--tol", "0.01"));
    c->maxK = atoi(opt(argc, argv, "--maxK", "2000"));
    c->threshold = atoi(opt(argc, argv, "--threshold", "0"));
    if (c->R < 3 || c->N < 1) { fprintf(stderr, "bad size/threads\n"); return -1; }
    if (c->v == V_TILED && c->tile < 1) { fprintf(stderr, "--tile required for tiled\n"); return -1; }
    if (strcmp(c->sched, "static") && strcmp(c->sched, "dynamic") && strcmp(c->sched, "guided")) {
        fprintf(stderr, "bad --schedule\n");
        return -1;
    }
    if (version_is_conv(c->v) && (c->tol < 0 || c->maxK < 1)) { fprintf(stderr, "bad --tol/--maxK\n"); return -1; }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 1; }
    const char *cmd = argv[1];
    omp_set_dynamic(0);
    if (!strcmp(cmd, "info")) {
        printf("H (omp_get_num_procs, respects affinity) = %d\n", omp_get_num_procs());
        return 0;
    }
    if (!strcmp(cmd, "functional-prepare")) {
        const char *p = opt(argc, argv, "--out", NULL);
        if (!p) return 2;
        return task6_prepare((size_t)atol(opt(argc, argv, "--G", "256")), p) ? 2 : 0;
    }
    if (!strcmp(cmd, "functional")) {
        const char *p = opt(argc, argv, "--csv", NULL);
        if (!p) return 2;
        return task6_benchmark((size_t)atol(opt(argc, argv, "--G", "256")),
                               atoi(opt(argc, argv, "--threads", "1")), p) ? 2 : 0;
    }
    if (!strcmp(cmd, "functional-profile")) {
        int v;
        if (task6_parse_version(opt(argc, argv, "--version", "sequential"), &v)) return 2;
        const char *p=opt(argc, argv, "--input", NULL); if(!p) return 2;
        return task6_profile_version((size_t)atol(opt(argc, argv,"--G","2048")),v,
            atoi(opt(argc,argv,"--threads","1")),atoi(opt(argc,argv,"--repeat","10")),p) ? 2:0;
    }
    if (!strcmp(cmd, "functional-instrument")) {
        const char *p=opt(argc,argv,"--input",NULL), *o=opt(argc,argv,"--out",NULL);
        if(!p||!o)return 2;
        return task6_instrument((size_t)atol(opt(argc,argv,"--G","2048")),
            atoi(opt(argc,argv,"--threads","4")),p,o) ? 2:0;
    }
    if (!strcmp(cmd, "heatmap")) {
        const char *p = opt(argc, argv, "--out", NULL);
        if (!p) { usage(); return 2; }
        return bench_heatmap((size_t)atol(opt(argc, argv, "--G", "256")), atoi(opt(argc, argv, "--K", "100")), p) ? 2 : 0;
    }
    if (!strcmp(cmd, "run") || !strcmp(cmd, "profile") || !strcmp(cmd, "residuals")) {
        Config c;
        if (parse_config(argc, argv, &c)) return 2;
        if (!strcmp(cmd, "profile"))
            return bench_profile(&c, atof(opt(argc, argv, "--target-seconds", "2")));
        if (!strcmp(cmd, "residuals")) {
            const char *p = opt(argc, argv, "--out", NULL);
            if (!version_is_conv(c.v) || !p) { fprintf(stderr, "need a conv_* version and --out\n"); return 2; }
            FILE *f = csv_open(p, CSV_HIST_HEADER);
            if (!f) return 2;
            int rc = bench_residual_history(&c, f);
            fclose(f);
            return rc ? 2 : 0;
        }
        FILE *csv = csv_open(opt(argc, argv, "--csv", NULL), CSV_MAIN_HEADER);
        if (!csv) { fprintf(stderr, "--csv is required\n"); return 2; }
        FILE *cc = version_is_conv(c.v) ? csv_open(opt(argc, argv, "--conv-csv", NULL), CSV_CONV_HEADER) : NULL;
        int rc = bench_run_config(&c, csv, cc);
        fclose(csv);
        if (cc) fclose(cc);
        return rc;
    }
    usage();
    return 1;
}
