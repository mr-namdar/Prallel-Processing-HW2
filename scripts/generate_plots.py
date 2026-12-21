#!/usr/bin/env python3
"""usage: generate_plots.py 1 | 2   (regenerable from results/processed + raw heatmaps)"""
import csv, os, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

RAW, PROC = "results/raw", "results/processed"
def read(p): return list(csv.DictReader(open(p))) if os.path.exists(p) else []
def fl(x): return float(x) if x not in ("", None) else None
def save(fig, path):
    os.makedirs(os.path.dirname(path), exist_ok=True); fig.tight_layout(); fig.savefig(path, dpi=150); plt.close(fig); print("wrote", path)

def bars(groups, series_names, getter, title, ylabel, path, err=True):
    """groups: x categories; series_names: bars per group; getter(group, series)->row|None"""
    fig, ax = plt.subplots(figsize=(1.6 * max(4, len(groups)) + 2, 4))
    w = 0.8 / len(series_names)
    for si, s in enumerate(series_names):
        xs, ys, lo, hi = [], [], [], []
        for gi, g in enumerate(groups):
            r = getter(g, s)
            if not r or fl(r["median_s"]) is None: continue
            med = fl(r["median_s"]) if ylabel.startswith("time") else fl(r["mlups"])
            xs.append(gi + si * w - 0.4 + w / 2); ys.append(med)
            if ylabel.startswith("time"): lo.append(med - fl(r["min_s"])); hi.append(fl(r["max_s"]) - med)
        if xs: ax.bar(xs, ys, w, label=s, yerr=([lo, hi] if err and lo else None), capsize=3)
    ax.set_xticks(range(len(groups))); ax.set_xticklabels(groups)
    ax.set_ylabel(ylabel); ax.set_title(title); ax.grid(axis="y", alpha=.3); ax.legend(fontsize=8)
    save(fig, path)

def plots1():
    OUT = "plots/task1"
    for k in (1, 20, 100):
        p = f"{RAW}/heatmap_G256_K{k}.csv"
        if not os.path.exists(p): continue
        data = [[float(x) for x in line.split(",")] for line in open(p) if line.strip()]
        fig, ax = plt.subplots(figsize=(5, 4.3))
        im = ax.imshow(data, vmin=0, vmax=100, cmap="inferno")          # same 0..100 scale everywhere
        fig.colorbar(im, label="temperature"); ax.set_title(f"G=256 after {k} timestep(s)")
        save(fig, f"{OUT}/heatmap_G256_K{k}.png")
    rows = [r for r in read(f"{PROC}/summary_task1.csv") if r["version"] == "basic_row" and r["speedup"]]
    rows.sort(key=lambda r: int(r["N_actual"]))
    if rows:
        N = [int(r["N_actual"]) for r in rows]
        for key, yl, ttl in (("speedup", "S(N) = T_serial / T_parallel(N)", "Task 1: speedup (G=1024, K=100)"),
                             ("efficiency", "E(N) = S(N) / N", "Task 1: efficiency (G=1024, K=100)")):
            fig, ax = plt.subplots(figsize=(6, 4))
            ax.plot(N, [float(r[key]) for r in rows], "o-", label="basic OpenMP (static rows)")
            if key == "speedup": ax.plot(N, N, "k--", lw=.8, label="ideal")
            else: ax.axhline(1.0, color="k", ls="--", lw=.8, label="ideal")
            ax.set_xlabel("threads N"); ax.set_ylabel(yl); ax.set_title(ttl); ax.grid(alpha=.3); ax.legend()
            save(fig, f"{OUT}/{key}.png")

def plots2():
    OUT = "plots/task2"
    # 2a loop order
    a = read(f"{PROC}/summary_task2a.csv")
    if a:
        Ns = sorted({int(r["N_requested"]) for r in a})
        get = lambda n, v: next((r for r in a if r["version"] == v and int(r["N_requested"]) == int(n.split("=")[1])), None)
        groups = [f"N={n}" for n in Ns]; names = ["basic_row", "col_static"]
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
                if r["rows"] != G: continue
                if s == "untiled" and r["version"] == "basic_row": return r
                if s != "untiled" and r["version"] == "tiled" and r["tile"] == s.split("x")[0]: return r
        groups = sorted({f"G={r['rows']}" for r in c}, key=lambda x: int(x.split("=")[1]))
        names = ["untiled", "16x16", "32x32", "64x64"]
        n = c[0]["N_actual"]
        bars(groups, names, get, f"Task 2c: tiling (K=100, N={n})", "time per simulation (s)", f"{OUT}/tiling_time.png")
        bars(groups, names, get, f"Task 2c: tiling (K=100, N={n})", "MLUPS", f"{OUT}/tiling_mlups.png", err=False)
    # perf counters
    pf = read(f"{PROC}/perf_summary.csv")
    for key, yl in (("L1_misses_per_update", "L1-dcache-load-misses per lattice update"),
                    ("cache_misses_per_update", "cache-misses per lattice update"), ("IPC", "instructions per cycle")):
        rows = [r for r in pf if r.get(key)]
        if not rows: continue
        fig, ax = plt.subplots(figsize=(1.5 * len(rows) + 2, 4))
        ax.bar(range(len(rows)), [float(r[key]) for r in rows])
        ax.set_xticks(range(len(rows))); ax.set_xticklabels([r["name"] for r in rows], rotation=30, ha="right", fontsize=7)
        ax.set_ylabel(yl); ax.set_title("Task 2 perf stat: " + key); ax.grid(axis="y", alpha=.3)
        save(fig, f"{OUT}/perf_{key}.png")

if __name__ == "__main__":
    {"1": plots1, "2": plots2}.get(sys.argv[1] if len(sys.argv) > 1 else "", lambda: sys.exit("usage: generate_plots.py 1|2"))()
