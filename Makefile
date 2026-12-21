CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -fopenmp -ffp-contract=off -Wall -Wextra -Iinclude
LDFLAGS ?= -fopenmp
LDLIBS  ?= -lm

SRC := $(wildcard src/*.c)
SRC := $(filter-out src/main.c,$(SRC))
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
HDR := $(wildcard include/*.h)

.PHONY: all test system-info task1 task2 profile2 analyze1 analyze2 plots1 plots2 clean help
all: build/heat

help:
	@echo "make              build ./build/heat"
	@echo "make test         correctness tests (Tasks 1-2)"
	@echo "make task1        Task 1 experiments  -> results/raw/task1.csv + heatmaps"
	@echo "make plots1       Task 1 analysis + plots -> plots/task1/"
	@echo "make task2        Task 2 experiments  -> results/raw/task2{a,b,c}.csv"
	@echo "make profile2     Task 2 perf stat runs -> results/perf/   (run after make task2)"
	@echo "make plots2       Task 2 analysis + plots -> plots/task2/"

build:
	mkdir -p build

build/%.o: src/%.c $(HDR) | build
	$(CC) $(CFLAGS) -c $< -o $@

build/heat: build/main.o $(OBJ)
	$(CC) $(LDFLAGS) $^ -o $@ $(LDLIBS)

build/test_runner: tests/test.c $(OBJ) $(HDR) | build
	$(CC) $(CFLAGS) tests/test.c $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

test: build/test_runner
	OMP_DYNAMIC=FALSE ./build/test_runner

system-info:
	./scripts/collect_system_info.sh system-info

task1: build/heat system-info
	./scripts/run_sweep.sh task1

task2: build/heat system-info
	./scripts/run_sweep.sh task2

profile2: build/heat
	./scripts/run_sweep.sh profile2

analyze1:
	python3 scripts/analyze_results.py 1

analyze2:
	python3 scripts/analyze_results.py 2

plots1: analyze1
	python3 scripts/generate_plots.py 1

plots2: analyze2
	python3 scripts/generate_plots.py 2

clean:
	rm -rf build
