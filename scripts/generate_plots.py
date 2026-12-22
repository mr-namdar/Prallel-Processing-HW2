
#!/usr/bin/env python3
"""usage: generate_plots.py 1 | 2 | 3 | 4 | 5 | 6"""
import csv
import os
import sys
import math

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


RAW, PROC = "results/raw", "results/processed"


def read(p):
    return list(csv.DictReader(open(p))) if os.path.exists(p) else []


def fl(x):
    return float(x) if x not in ("", None) else None


def save(fig, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)
    print("wrote", path)


def bars(groups, series_names, getter, title, ylabel, path, err=True):
    """groups: x categories; series_names: bars per group; getter(group, series)->row|None"""
    fig, ax = plt.subplots(figsize=(1.6 * max(4, len(groups)) + 2, 4))
    w = 0.8 / len(series_names)

    for si, s in enumerate(series_names):
        xs, ys, lo, hi = [], [], [], []

        for gi, g in enumerate(groups):
            r = getter(g, s)
            if not r or fl(r["median_s"]) is None:
                continue

            med = fl(r["median_s"]) if ylabel.startswith("time") else fl(
                r["mlups"] if ylabel == "MLUPS" else r["speedup"]
            )

            if med is None:
                continue

            xs.append(gi + si * w - 0.4 + w / 2)
            ys.append(med)

            if ylabel.startswith("time"):
                lo.append(med - fl(r["min_s"]))
                hi.append(fl(r["max_s"]) - med)

        if xs:
            ax.bar(xs, ys, w, label=s, yerr=([lo, hi] if err and lo else None), capsize=3)

    ax.set_xticks(range(len(groups)))
    ax.set_xticklabels(groups)
    ax.set_ylabel(ylabel)
    ax.set_title(title)
    ax.grid(axis="y", alpha=.3)
    ax.legend(fontsize=8)
    save(fig, path)


def plots1():
    OUT = "plots/task1"

    for k in (1, 20, 100):
        p = f"{RAW}/heatmap_G256_K{k}.csv"

        if not os.path.exists(p):
            continue

        data = [[float(x) for x in line.split(",")] for line in open(p) if line.strip()]
        fig, ax = plt.subplots(figsize=(5, 4.3))
        im = ax.imshow(data, vmin=0, vmax=100, cmap="inferno")
        fig.colorbar(im, label="temperature")
        ax.set_title(f"G=256 after {k} timestep(s)")
        save(fig, f"{OUT}/heatmap_G256_K{k}.png")

    rows = [
        r for r in read(f"{PROC}/summary_task1.csv")
        if r["version"] == "basic_row" and r["speedup"]
    ]

    rows.sort(key=lambda r: int(r["N_actual"]))

    if rows:
        N = [int(r["N_actual"]) for r in rows]

        for key, yl, ttl in (
            ("speedup", "S(N) = T_serial / T_parallel(N)", "Task 1: speedup (G=1024, K=100)"),
            ("efficiency", "E(N) = S(N) / N", "Task 1: efficiency (G=1024, K=100)")
        ):
            fig, ax = plt.subplots(figsize=(6, 4))
            ax.plot(N, [float(r[key]) for r in rows], "o-", label="basic OpenMP (static rows)")

            if key == "speedup":
                ax.plot(N, N, "k--", lw=.8, label="ideal")
            else:
                ax.axhline(1.0, color="k", ls="--", lw=.8, label="ideal")

            ax.set_xlabel("threads N")
            ax.set_ylabel(yl)
            ax.set_title(ttl)
            ax.grid(alpha=.3)
            ax.legend()
            save(fig, f"{OUT}/{key}.png")


def plots2():
    OUT = "plots/task2"

    # 2a loop order
    a = read(f"{PROC}/summary_task2a.csv")

    if a:
        Ns = sorted({int(r["N_requested"]) for r in a})
        get = lambda n, v: next(
            (r for r in a if r["version"] == v and int(r["N_requested"]) == int(n.split("=")[1])),
            None
        )

        groups = [f"N={n}" for n in Ns]
        names = ["basic_row", "col_static"]

        bars(groups, names, get, "Task 2a: loop order (G=1024, K=100)", "time per simulation (s)", f"{OUT}/loop_order_time.png")
        bars(groups, names, get, "Task 2a: loop order (G=1024, K=100)", "MLUPS", f"{OUT}/loop_order_mlups.png", err=False)

    # 2b scheduling
    b = read(f"{PROC}/summary_task2b.csv")

    if b:
        lab = lambda r: r["schedule"] + ("" if r["chunk"] == "NA" else "," + r["chunk"])
        order = ["static", "static,1", "dynamic,1", "dynamic,16", "guided,1"]
        get = lambda g, s: next((r for r in b if lab(r) == g), None)
        n = b[0]["N_actual"]

        bars(order, ["row version"], get, f"Task 2b: scheduling (G=1024, K=100, N={n})", "time per simulation (s)", f"{OUT}/scheduling_time.png")
        bars(order, ["row version"], get, f"Task 2b: scheduling (G=1024, K=100, N={n})", "MLUPS", f"{OUT}/scheduling_mlups.png", err=False)

    # 2c tiling
    c = read(f"{PROC}/summary_task2c.csv")

    if c:
        def get(g, s):
            G = g.split("=")[1]

            for r in c:
                if r["rows"] != G:
                    continue

                if s == "untiled" and r["version"] == "basic_row":
                    return r

                if s != "untiled" and r["version"] == "tiled" and r["tile"] == s.split("x")[0]:
                    return r

        groups = sorted(
            {f"G={r['rows']}" for r in c},
            key=lambda x: int(x.split("=")[1])
        )

        names = ["untiled", "16x16", "32x32", "64x64"]
        n = c[0]["N_actual"]

        bars(groups, names, get, f"Task 2c: tiling (K=100, N={n})", "time per simulation (s)", f"{OUT}/tiling_time.png")
        bars(groups, names, get, f"Task 2c: tiling (K=100, N={n})", "MLUPS", f"{OUT}/tiling_mlups.png", err=False)

    # perf counters
    pf = [r for r in read(f"{PROC}/perf_summary.csv") if r["name"].startswith("t2")]

    for key, yl in (
        ("L1_misses_per_update", "L1-dcache-load-misses per lattice update"),
        ("cache_misses_per_update", "cache-misses per lattice update"),
        ("IPC", "instructions per cycle")
    ):
        rows = [r for r in pf if r.get(key)]

        if not rows:
            continue

        fig, ax = plt.subplots(figsize=(1.5 * len(rows) + 2, 4))
        ax.bar(range(len(rows)), [float(r[key]) for r in rows])
        ax.set_xticks(range(len(rows)))
        ax.set_xticklabels([r["name"] for r in rows], rotation=30, ha="right", fontsize=7)
        ax.set_ylabel(yl)
        ax.set_title("Task 2 perf stat: " + key)
        ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/perf_{key}.png")


def plots5():
    OUT = "plots/task5"

    a = [
        r for r in read(f"{PROC}/summary_task5a.csv")
        if r["version"] != "serial" and r["median_s"]
    ]

    if a:
        Gs = sorted({int(r["rows"]) for r in a})

        for key, yl, ideal in (
            ("speedup", "S(N) = T_serial / T_parallel(N)", True),
            ("efficiency", "E(N) = S(N) / N", False),
            ("mlups", "MLUPS", False)
        ):
            fig, ax = plt.subplots(figsize=(7, 4.5))

            for gi, G in enumerate(Gs):
                for v, ls in (("basic_row", "--"), ("persistent", "-")):
                    pts = sorted(
                        (int(r["N_actual"]), float(r[key]))
                        for r in a
                        if r["version"] == v and int(r["rows"]) == G and r[key]
                    )

                    if pts:
                        ax.plot(*zip(*pts), ls, marker="o", color=f"C{gi}", label=f"{v} G={G}")

            xs = sorted({int(r["N_actual"]) for r in a})

            if key == "speedup":
                ax.plot(xs, xs, "k:", lw=.9, label="ideal")

            if key == "efficiency":
                ax.axhline(1.0, color="k", ls=":", lw=.9)

            ax.set_xlabel("threads N")
            ax.set_ylabel(yl)
            ax.set_title(f"Task 5a: {key} (K=100, static block)")
            ax.grid(alpha=.3)
            ax.legend(fontsize=6, ncol=2)
            save(fig, f"{OUT}/strong_{key}.png")

    b = [r for r in read(f"{PROC}/summary_task5b.csv") if r["median_s"]]

    if b:
        pts = sorted(
            (int(r["rows"]), float(r["speedup"]))
            for r in b
            if r["version"] == "persistent" and r["speedup"]
        )

        thr = open(f"{PROC}/threshold.txt").read().strip() if os.path.exists(f"{PROC}/threshold.txt") else None

        fig, ax = plt.subplots(figsize=(6.5, 4))
        ax.plot(*zip(*pts), "o-", label="persistent, N=H")
        ax.axhline(1.0, color="k", ls="--", lw=.8)

        if thr and int(thr) < 10 ** 8:
            ax.axvline(int(thr), color="r", ls=":", label=f"frozen threshold G >= {thr}")

        ax.set_xscale("log", base=2)
        ax.set_xlabel("grid size G")
        ax.set_ylabel("speedup over serial")
        ax.set_title("Task 5b: break-even (K=100)")
        ax.grid(alpha=.3, which="both")
        ax.legend()
        save(fig, f"{OUT}/breakeven_speedup.png")

        fig, ax = plt.subplots(figsize=(6.5, 4))

        for v in ("serial", "persistent"):
            q = sorted(
                (int(r["rows"]), float(r["median_s"]))
                for r in b if r["version"] == v
            )

            if q:
                ax.plot(*zip(*q), "o-", label=v)

        ax.set_xscale("log", base=2)
        ax.set_yscale("log")
        ax.set_xlabel("grid size G")
        ax.set_ylabel("time per simulation (s)")
        ax.set_title("Task 5b: time vs grid size (K=100)")
        ax.grid(alpha=.3, which="both")
        ax.legend()
        save(fig, f"{OUT}/breakeven_time.png")

    c = read(f"{PROC}/summary_task5c.csv")

    if c:
        groups = [
            f"G={g}" for g in sorted({int(r["rows"]) for r in c})
        ]

        def get(grp, s):
            g = grp.split("=")[1]
            v = {
                "serial": "serial",
                "always parallel": "persistent",
                "adaptive": "adaptive"
            }[s]

            return next(
                (r for r in c if r["version"] == v and r["rows"] == g),
                None
            )

        names = ["serial", "always parallel", "adaptive"]

        bars(groups, names, get, "Task 5c: unseen grid sizes (K=100)", "time per simulation (s)", f"{OUT}/adaptive_time.png")
        bars(groups, names[1:], get, "Task 5c: speedup over serial", "speedup", f"{OUT}/adaptive_speedup.png", err=False)

    pf = [r for r in read(f"{PROC}/perf_summary.csv") if r["name"].startswith("t5")]

    for key, yl in (
        ("L1_misses_per_update", "L1-dcache-load-misses per lattice update"),
        ("cache_misses_per_update", "cache-misses per lattice update"),
        ("IPC", "instructions per cycle")
    ):
        rows = [r for r in pf if r.get(key)]

        if not rows:
            continue

        fig, ax = plt.subplots(figsize=(1.8 * len(rows) + 2, 4))
        ax.bar(range(len(rows)), [float(r[key]) for r in rows])
        ax.set_xticks(range(len(rows)))
        ax.set_xticklabels([r["name"] for r in rows], rotation=30, ha="right", fontsize=7)
        ax.set_ylabel(yl)
        ax.set_title("Task 5 perf stat: " + key)
        ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/perf_{key}.png")


def plots4():
    OUT = "plots/task4"
    t = read(f"{PROC}/summary_task4.csv")

    if t:
        H = max(int(r["N_requested"]) for r in t)
        Ns = sorted({int(r["N_requested"]) for r in t if r["version"] != "conv_serial"})
        groups = sorted({(int(r["rows"]), float(r["tol"])) for r in t})
        labels = [f"G={g}, tol={tl:g}" for g, tl in groups]
        names = ["serial"] + [f"{v} N={n}" for n in Ns for v in ("critical", "reduction")]

        def get(grp, s):
            g, tl = grp.split(", ")
            g = g.split("=")[1]
            tl = float(tl.split("=")[1])

            if s == "serial":
                ver, n = "conv_serial", 1
            else:
                a, b = s.split(" N=")
                ver, n = "conv_" + a, int(b)

            return next(
                (r for r in t if r["version"] == ver and r["rows"] == g and float(r["tol"]) == tl and int(r["N_requested"]) == n),
                None
            )

        bars(labels, names, get, "Task 4: convergence run time", "time per simulation (s)", f"{OUT}/time.png")
        bars(labels, names[1:], get, "Task 4: convergence speedup vs serial", "speedup", f"{OUT}/speedup.png", err=False)

    h = read(f"{RAW}/task4_residual_history.csv")

    if h:
        fig, ax = plt.subplots(figsize=(6.5, 4))
        series = {}

        for r in h:
            series.setdefault(f"{r['version']} (N={r['N_actual']})", []).append(
                (int(r["k"]), float(r["residual"]))
            )

        for name, pts in series.items():
            pts = [(k, v) for k, v in pts if v > 0]

            if pts:
                ax.semilogy(*zip(*pts), label=name, lw=1.2)

        ax.axhline(0.01, color="k", ls="--", lw=.8, label="tol = 0.01")
        ax.set_xlabel("timestep")
        ax.set_ylabel("residual (max |T(t+1) - T(t)|)")
        ax.set_title("Task 4: residual vs timestep (G=64, tol=0.01)")
        ax.grid(alpha=.3, which="both")
        ax.legend(fontsize=8)
        save(fig, f"{OUT}/residual_history.png")

    o = read(f"{PROC}/task4_residual_overhead.csv")

    if o:
        labels = [
            f"{r['version'].replace('conv_', '')}\nG={r['G']} tol={r['tol']} N={r['N']}"
            for r in o
        ]

        fig, ax = plt.subplots(figsize=(1.0 * len(o) + 2, 4.2))
        ax.bar(range(len(o)), [float(r["residual_overhead"]) for r in o])
        ax.axhline(1.0, color="k", ls="--", lw=.8)
        ax.set_xticks(range(len(o)))
        ax.set_xticklabels(labels, rotation=60, ha="right", fontsize=6)
        ax.set_ylabel("T_convergence / T_stencil_only (same K)")
        ax.set_title("Task 4: cost of residual + stopping test")
        ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/residual_overhead.png")

    cr = read(f"{PROC}/task4_critical_vs_reduction.csv")

    if cr:
        fig, ax = plt.subplots(figsize=(6, 4))
        labels = [f"G={r['G']}\ntol={r['tol']}\nN={r['N']}" for r in cr]
        ax.bar(range(len(cr)), [float(r["ratio_critical_over_reduction"]) for r in cr])
        ax.axhline(1.0, color="k", ls="--", lw=.8)
        ax.set_xticks(range(len(cr)))
        ax.set_xticklabels(labels, fontsize=7)
        ax.set_ylabel("T_critical / T_reduction")
        ax.set_title("Task 4: critical vs reduction")
        ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/critical_vs_reduction.png")


def plots3():
    OUT = "plots/task3"
    a = read(f"{PROC}/summary_task3a.csv")

    if a:
        Gs = sorted({int(r["rows"]) for r in a})
        Ns = sorted({int(r["N_requested"]) for r in a})
        groups = [f"G={g}, N={n}" for g in Gs for n in Ns]

        def get(grp, s):
            g, n = [int(x.split("=")[1]) for x in grp.split(", ")]
            v = "basic_row" if s == "repeated" else "persistent"

            return next(
                (r for r in a if r["version"] == v and int(r["rows"]) == g and int(r["N_requested"]) == n),
                None
            )

        names = ["repeated", "persistent"]
        bars(groups, names, get, "Task 3a: repeated vs persistent region (K=500)", "time per simulation (s)", f"{OUT}/time.png")
        bars(groups, names, get, "Task 3a: repeated vs persistent region (K=500)", "MLUPS", f"{OUT}/mlups.png", err=False)

    ra = read(f"{PROC}/task3a_ratio.csv")

    if ra:
        fig, ax = plt.subplots(figsize=(6, 4))

        for n in sorted({int(r["N"]) for r in ra}):
            pts = sorted(
                (int(r["rows"]), float(r["ratio"]))
                for r in ra if int(r["N"]) == n
            )

            if pts:
                ax.plot(*zip(*pts), "o-", label=f"N={n}")

        ax.axhline(1.0, color="k", ls="--", lw=.8)
        ax.set_xscale("log", base=2)
        ax.set_xlabel("grid size G")
        ax.set_ylabel("T_repeated / T_persistent")
        ax.set_title("Task 3a: repeated / persistent time ratio (K=500)")
        ax.grid(alpha=.3)
        ax.legend()
        save(fig, f"{OUT}/ratio.png")

    b = read(f"{PROC}/summary_task3b.csv")

    if a and b:
        H = max(int(r["N_requested"]) for r in b)
        groups = sorted(
            {f"G={r['rows']}" for r in b},
            key=lambda x: int(x.split("=")[1])
        )

        def get(grp, s):
            g = grp.split("=")[1]
            src = b if s == "persistent + nowait + barrier" else a
            v = "persistent_nowait" if s == "persistent + nowait + barrier" else "persistent"

            return next(
                (r for r in src if r["version"] == v and r["rows"] == g and int(r["N_requested"]) == H),
                None
            )

        names = ["persistent", "persistent + nowait + barrier"]
        bars(groups, names, get, f"Task 3b: implicit vs explicit barrier (N={H}, K=500)", "time per simulation (s)", f"{OUT}/barrier_time.png")

    pf = [r for r in read(f"{PROC}/perf_summary.csv") if r["name"].startswith("t3")]

    for key, yl in (
        ("L1_misses_per_update", "L1-dcache-load-misses per lattice update"),
        ("cache_misses_per_update", "cache-misses per lattice update"),
        ("IPC", "instructions per cycle"),
        ("context-switches", "context switches")
    ):
        rows = [r for r in pf if r.get(key)]

        if not rows:
            continue

        fig, ax = plt.subplots(figsize=(1.5 * len(rows) + 2, 4))
        ax.bar(range(len(rows)), [float(r[key]) for r in rows])
        ax.set_xticks(range(len(rows)))
        ax.set_xticklabels([r["name"] for r in rows], rotation=30, ha="right", fontsize=7)
        ax.set_ylabel(yl)
        ax.set_title("Task 3 perf stat: " + key)
        ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/perf_{key}.png")


def plots6():
    OUT = "plots/task6"
    rows = read(f"{PROC}/functional_summary.csv")

    if not rows:
        raise SystemExit(f"Missing or empty input: {PROC}/functional_summary.csv")

    versions = ["sequential", "data_parallel", "functional_parallel"]
    labels = {
        "sequential": "Sequential",
        "data_parallel": "Data parallel",
        "functional_parallel": "Functional parallel",
    }

    def number(row, key):
        try:
            value = float(row[key])
            return value if math.isfinite(value) else None
        except (KeyError, TypeError, ValueError):
            return None

    rows = [
        r for r in rows
        if r.get("ok", "1").lower() in ("1", "true", "yes", "ok")
        and r.get("status", "ok").lower() in ("ok", "success", "")
    ]

    if not rows:
        raise SystemExit("No successful Task 6 results found.")

    sizes = sorted({int(r["G"]) for r in rows})

    def save6(fig, name):
        os.makedirs(OUT, exist_ok=True)
        fig.tight_layout()
        path = f"{OUT}/{name}"
        fig.savefig(path, dpi=150)
        plt.close(fig)
        print("wrote", path)

    def grouped_bars(G, metric, ylabel, title, filename, selected_versions, ideal=None):
        groups = sorted({
            int(r["N_requested"])
            for r in rows if int(r["G"]) == G
        })

        if not groups:
            return

        fig, ax = plt.subplots(figsize=(1.6 * max(4, len(groups)) + 2, 4))

        width = 0.8 / len(selected_versions)

        for si, version in enumerate(selected_versions):
            xs, ys = [], []

            for gi, N in enumerate(groups):
                candidates = [
                    r for r in rows
                    if int(r["G"]) == G
                    and r["version"] == version
                    and int(r["N_requested"]) == N
                ]

                if not candidates:
                    continue

                value = number(candidates[0], metric)

                if value is None:
                    continue

                xs.append(gi + si * width - 0.4 + width / 2)
                ys.append(value)

            if xs:
                ax.bar(xs, ys, width, label=labels[version])

        ax.set_xticks(range(len(groups)))
        ax.set_xticklabels(groups)
        ax.set_xlabel("Requested OpenMP threads")
        ax.set_ylabel(ylabel)
        ax.set_title(title)
        ax.grid(axis="y", alpha=0.3)

        if ideal is not None:
            ax.axhline(
                ideal, color="black", linestyle="--",
                linewidth=0.9, label="ideal"
            )

        ax.legend(fontsize=8)
        save6(fig, filename)

    def scaling_lines(G, metric, ylabel, title, filename, selected_versions, ideal=None):
        fig, ax = plt.subplots(figsize=(6.5, 4.5))

        for version in selected_versions:
            points = []

            for r in rows:
                if int(r["G"]) != G or r["version"] != version:
                    continue

                value = number(r, metric)

                if value is not None:
                    points.append((int(r["N_requested"]), value))

            points.sort()

            if points:
                xs, ys = zip(*points)
                ax.plot(
                    xs, ys, marker="o", linewidth=1.2,
                    label=labels[version]
                )

        if ideal is not None:
            ax.axhline(
                ideal, color="black", linestyle="--",
                linewidth=0.9, label="ideal"
            )

        ax.set_xlabel("Requested OpenMP threads")
        ax.set_ylabel(ylabel)
        ax.set_title(title)
        ax.grid(alpha=0.3)
        ax.legend(fontsize=8)
        save6(fig, filename)

    for G in sizes:
        grouped_bars(
            G, "median_time_s",
            "Time per diagnostic operation (s)",
            f"Task 6: execution time (G={G})",
            f"time_G{G}.png",
            versions,
        )

        grouped_bars(
            G, "speedup",
            "Speedup vs sequential",
            f"Task 6: speedup comparison (G={G})",
            f"speedup_G{G}.png",
            ["data_parallel", "functional_parallel"],
            ideal=1.0,
        )

        scaling_lines(
            G, "efficiency",
            "Efficiency (speedup / N)",
            f"Task 6: parallel efficiency (G={G})",
            f"efficiency_G{G}.png",
            ["data_parallel", "functional_parallel"],
            ideal=1.0,
        )

    print(f"\nTask 6 plots written to {OUT}/")


if __name__ == "__main__":
    {
        "1": plots1,
        "2": plots2,
        "3": plots3,
        "4": plots4,
        "5": plots5,
        "6": plots6,
    }.get(
        sys.argv[1] if len(sys.argv) > 1 else "",
        lambda: sys.exit("usage: generate_plots.py 1|2|3|4|5|6")
    )()
