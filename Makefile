CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -fopenmp -ffp-contract=off -Wall -Wextra -Iinclude
LDFLAGS ?= -fopenmp
LDLIBS  ?= -lm

SRC := $(filter-out src/main.c,$(wildcard src/*.c))
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
HDR := $(wildcard include/*.h)

.PHONY: all test sweep analyze plots system-info clean help
all: build/heat

help:
	@echo "make           build ./build/heat"
	@echo "make test      correctness tests"
	@echo "make sweep     system info + Task 1 experiments -> results/raw/"
	@echo "make analyze   raw CSV -> results/processed/"
	@echo "make plots     heatmaps + speedup/efficiency -> plots/task1/"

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

sweep: build/heat system-info
	./scripts/run_sweep.sh

analyze:
	python3 scripts/analyze_results.py

plots: analyze
	python3 scripts/generate_plots.py

clean:
	rm -rf build
