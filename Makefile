CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -fopenmp -ffp-contract=off -Wall -Wextra -Iinclude
LDFLAGS ?= -fopenmp
LDLIBS  ?= -lm

SRC := $(wildcard src/*.c)
SRC := $(filter-out src/main.c,$(SRC))
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
HDR := $(wildcard include/*.h)

.PHONY: all test system-info task1 task2 task3 task4 task5a task5b task5c task5 profile2 profile3 profile5 analyze1 analyze2 analyze3 analyze4 analyze5 plots1 plots2 plots3 plots4 plots5 task6 profile6 analyze6 plots6 clean help
all: build/heat

help:
	@echo "make              build ./build/heat"
	@echo "make test         correctness tests (Tasks 1-6)"
	@echo "make task1        Task 1 experiments  -> results/raw/task1.csv + heatmaps"
	@echo "make plots1       Task 1 analysis + plots -> plots/task1/"
	@echo "make task2        Task 2 experiments  -> results/raw/task2{a,b,c}.csv"
	@echo "make profile2     Task 2 perf stat runs -> results/perf/   (run after make task2)"
	@echo "make plots2       Task 2 analysis + plots -> plots/task2/"
	@echo "make task3        Task 3: repeated vs persistent region, nowait+barrier -> results/raw/task3{a,b}.csv"
	@echo "make profile3     Task 3 perf stat (repeated and persistent at H, G=32) -> results/perf/"
	@echo "make plots3       Task 3 analysis + plots -> plots/task3/"
	@echo "make task4        Task 4: serial/critical/reduction convergence, residual history -> results/raw/task4*.csv"
	@echo "make plots4       Task 4 analysis + plots -> plots/task4/"
	@echo "make task5a       Task 5a strong scaling (serial, basic_row, persistent; G=256..2048)"
	@echo "make task5b       Task 5b break-even sweep, freezes the threshold rule"
	@echo "make task5c       Task 5c adaptive vs always-parallel vs serial on unseen sizes (needs 5b)"
	@echo "make task5        5a, 5b, 5c in order"
	@echo "make profile5     Task 5 perf stat (persistent at H, G=256 and 2048)"
	@echo "make plots5       Task 5 analysis + plots -> plots/task5/"
	@echo "make task6        Task 6 functional-parallelism sweep -> results/raw/functional.csv"
	@echo "make profile6     Task 6 perf stat (diagnostics only, G=2048) -> results/perf/"
	@echo "make analyze6     Task 6 median, speedup and efficiency tables"
	@echo "make plots6       Task 6 time, speedup and efficiency plots -> plots/task6/"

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

task3: build/heat system-info
	./scripts/run_sweep.sh task3

task4: build/heat system-info
	./scripts/run_sweep.sh task4

task5a: build/heat system-info
	./scripts/run_sweep.sh task5a

task5b: build/heat system-info
	./scripts/run_sweep.sh task5b

task5c: build/heat system-info
	./scripts/run_sweep.sh task5c

task5: build/heat system-info
	./scripts/run_sweep.sh task5

task6: build/heat system-info
	./scripts/run_sweep.sh task6

profile6: build/heat
	./scripts/run_sweep.sh profile6

analyze6:
	python3 scripts/analyze_results.py 6

plots6: analyze6
	python3 scripts/generate_plots.py 6

profile5: build/heat
	./scripts/run_sweep.sh profile5

profile2: build/heat
	./scripts/run_sweep.sh profile2

profile3: build/heat
	./scripts/run_sweep.sh profile3

analyze1:
	python3 scripts/.py 1

analyze2:
	python3 scripts/analyze_results.py 2

analyze3:
	python3 scripts/analyze_results.py 3

plots3: analyze3
	python3 scripts/generate_plots.py 3

analyze4:
	python3 scripts/analyze_results.py 4

plots4: analyze4
	python3 scripts/generate_plots.py 4

analyze5:
	python3 scripts/analyze_results.py 5

plots5: analyze5
	python3 scripts/generate_plots.py 5

plots1: analyze1
	python3 scripts/generate_plots.py 1

plots2: analyze2
	python3 scripts/generate_plots.py 2

clean:analyze_results
	rm -rf build
