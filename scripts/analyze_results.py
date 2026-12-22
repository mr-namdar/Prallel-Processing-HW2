import csv, glob, os, re, statistics as st, sys
from collections import defaultdict

RAW, PROC, PERF = "results/raw", "results/processed", "results/perf"
os.makedirs(PROC, exist_ok=True)


def read(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def summarize(rows, keys, time_key="time_s"):
    groups = defaultdict(list)
    for r in rows:
        if r.get("status", "ok") != "ok":
            continue
        groups[tuple(r[k] for k in keys)].append(float(r[time_key]))

    out = []
    for key, values in sorted(groups.items()):
        out.append({
            **dict(zip(keys, key)),
            "median_s": f"{st.median(values):.9e}",
            "min_s": f"{min(values):.9e}",
            "max_s": f"{max(values):.9e}",
            "runs": len(values)
        })
    return out


def write(path, rows):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if not rows:
        return
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
    print(f"wrote {path} ({len(rows)} rows)")


def do_files(names):
    for name in names:
        path = f"{RAW}/{name}.csv"
        if not os.path.exists(path):
            continue

        rows = read(path)
        if not rows:
            continue

        keys = [
            k for k in rows[0]
            if k not in ("run", "time_s", "status", "error")
        ]

        out = summarize(rows, keys)
        write(f"{PROC}/{name}_summary.csv", out)


def perf_summary():
    for path in glob.glob(f"{PERF}/*.csv"):
        rows = read(path)
        if not rows:
            continue

        keys = [
            k for k in rows[0]
            if k not in ("run", "time_s", "status", "error")
        ]

        out = summarize(rows, keys)
        name = os.path.splitext(os.path.basename(path))[0]
        write(f"{PROC}/{name}_summary.csv", out)


def ratios3():
    a = f"{PROC}/task3a_summary.csv"
    b = f"{PROC}/task3b_summary.csv"

    if not os.path.exists(a) or not os.path.exists(b):
        return

    ra, rb = read(a), read(b)

    def index(rows):
        return {
            tuple(r[k] for k in ("N",)): float(r["median_s"])
            for r in rows
        }

    ia, ib = index(ra), index(rb)
    out = []

    for n in sorted(set(ia) & set(ib), key=int):
        out.append({
            "N": n,
            "task3a_median_s": f"{ia[n]:.9e}",
            "task3b_median_s": f"{ib[n]:.9e}",
            "ratio_3a_over_3b": f"{ia[n] / ib[n]:.6f}"
        })

    write(f"{PROC}/task3_ratios.csv", out)


def task4_tables():
    path = f"{PROC}/task4_summary.csv"
    if not os.path.exists(path):
        return

    rows = read(path)
    if not rows:
        return

    write(f"{PROC}/task4_table.csv", rows)


def threshold_rule():
    path = f"{RAW}/task4_convergence.csv"
    if not os.path.exists(path):
        raise SystemExit(f"missing {path}")

    rows = read(path)
    if not rows:
        return

    write(f"{PROC}/task4_convergence_summary.csv",
          summarize(rows, [
              k for k in rows[0]
              if k not in ("run", "time_s", "status", "error")
          ]))


def parse_size(value):
    match = re.search(r"(\d+)", str(value))
    return int(match.group(1)) if match else 0


def cache_sizes():
    path = f"{RAW}/task5a.csv"
    if not os.path.exists(path):
        return

    rows = read(path)
    if not rows:
        return

    out = summarize(
        rows,
        [
            k for k in rows[0]
            if k not in ("run", "time_s", "status", "error")
        ]
    )

    write(f"{PROC}/task5a_cache_summary.csv", out)


def working_set():
    path = f"{RAW}/task5a.csv"
    if not os.path.exists(path):
        return

    rows = read(path)
    if not rows:
        return

    out = summarize(
        rows,
        [
            k for k in rows[0]
            if k not in ("run", "time_s", "status", "error")
        ]
    )

    write(f"{PROC}/task5a_working_set.csv", out)


def task5_tables():
    for name in ("task5a", "task5b", "task5c"):
        path = f"{PROC}/{name}_summary.csv"
        if os.path.exists(path):
            rows = read(path)
            write(f"{PROC}/{name}_table.csv", rows)


def best_tile():
    path = f"{RAW}/task6.csv"
    if not os.path.exists(path):
        raise SystemExit(f"missing {path}")

    rows = read(path)
    if not rows:
        return

    valid = [
        r for r in rows
        if r.get("status", "ok") == "ok"
    ]

    if not valid:
        print("No valid rows found.")
        return

    best = min(valid, key=lambda r: float(r["time_s"]))
    print("Best tile configuration:")
    print(best)


import statistics

FUNCTIONAL_RAW = "results/raw/functional.csv"
FUNCTIONAL_OUT = "results/processed/functional_summary.csv"


def main():
    if not os.path.exists(FUNCTIONAL_RAW):
        raise SystemExit(
            f"missing {FUNCTIONAL_RAW}; run make task6 first"
        )

    groups = defaultdict(list)

    with open(FUNCTIONAL_RAW, newline="") as f:
        for r in csv.DictReader(f):
            if r["status"] != "ok" or r["ok"] != "1":
                continue

            key = (
                r["version"],
                int(r["G"]),
                int(r["N_requested"]),
                int(r["N_actual"])
            )

            groups[key].append(float(r["time_s"]))

    med = {
        k: statistics.median(v)
        for k, v in groups.items()
    }

    rows = []

    for (version, G, n, actual), t in sorted(
        med.items(),
        key=lambda x: (x[0][1], x[0][0], x[0][2])
    ):
        base = med.get(("sequential", G, 1, 1))

        speed = base / t if base else float("nan")
        eff = speed / n if version != "sequential" else 1.0

        rows.append(dict(
            version=version,
            G=G,
            N_requested=n,
            N_actual=actual,
            median_time_s=f"{t:.9e}",
            speedup=f"{speed:.6f}",
            efficiency=f"{eff:.6f}"
        ))

    os.makedirs(os.path.dirname(FUNCTIONAL_OUT), exist_ok=True)

    with open(FUNCTIONAL_OUT, "w", newline="") as f:
        w = csv.DictWriter(
            f,
            fieldnames=list(rows[0]) if rows else [
                "version",
                "G",
                "N_requested",
                "N_actual",
                "median_time_s",
                "speedup",
                "efficiency"
            ]
        )

        w.writeheader()
        w.writerows(rows)

    print(
        f"wrote {FUNCTIONAL_OUT} ({len(rows)} configurations)"
    )

    for r in rows:
        print(r)


if __name__ == "__main__":
    a = sys.argv[1] if len(sys.argv) > 1 else ""

    if a == "--best-tile":
        best_tile()

    elif a == "":
        have = lambda n: os.path.exists(f"{RAW}/{n}.csv")

        do_files([
            n for n in (
                "task1", "task2a", "task2b", "task2c",
                "task3a", "task3b", "task4",
                "task5a", "task5b", "task5c"
            )
            if have(n)
        ])

        if have("task3a") and have("task3b"):
            ratios3()

        if have("task4") and have("task4_convergence"):
            task4_tables()

        if have("task5c"):
            task5_tables()

        if have("task5a"):
            working_set()

        perf_summary()

    elif a == "1":
        do_files(["task1"])

    elif a == "2":
        do_files(["task2a", "task2b", "task2c"])
        perf_summary()

    elif a == "3":
        do_files(["task3a", "task3b"])
        ratios3()
        perf_summary()

    elif a == "4":
        do_files(["task4"])
        task4_tables()

    elif a == "5":
        do_files(["task5a", "task5b", "task5c"])

        if os.path.exists(f"{RAW}/task5c.csv"):
            task5_tables()

        working_set()
        perf_summary()

    elif a == "6":
        main()

    elif a == "--threshold-only":
        threshold_rule()

    else:
        sys.exit(
            "usage: analyze_results.py "
            "[1|2|3|4|5|6|--best-tile|--threshold-only]"
        )