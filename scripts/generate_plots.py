#!/usr/bin/env python3
"""Task 1 plots: heatmaps (same 0..100 colour scale) + speedup and efficiency vs N."""
import csv, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

RAW, PROC, OUT = "results/raw", "results/processed", "plots/task1"
os.makedirs(OUT, exist_ok=True)

for k in (1, 20, 100):
    p = f"{RAW}/heatmap_G256_K{k}.csv"
    if not os.path.exists(p): continue
    data = [[float(x) for x in line.split(",")] for line in open(p)]
    fig, ax = plt.subplots(figsize=(5, 4.3))
    im = ax.imshow(data, vmin=0, vmax=100, cmap="inferno")
    fig.colorbar(im, label="temperature"); ax.set_title(f"G=256 after {k} timestep(s)")
    fig.tight_layout(); fig.savefig(f"{OUT}/heatmap_G256_K{k}.png", dpi=150); plt.close(fig)

p = f"{PROC}/summary_task1.csv"
rows = [r for r in csv.DictReader(open(p))
        if r["version"] == "basic_row" and r["speedup"]] if os.path.exists(p) else []
rows.sort(key=lambda r: int(r["N_actual"]))
if rows:
    N = [int(r["N_actual"]) for r in rows]
    for key, ylabel, title, name in (("speedup", "S(N) = T_serial / T_parallel(N)", "Task 1: speedup (G=1024, K=100)", "speedup"),
                                      ("efficiency", "E(N) = S(N) / N", "Task 1: efficiency (G=1024, K=100)", "efficiency")):
        y = [float(r[key]) for r in rows]
        fig, ax = plt.subplots(figsize=(6, 4))
        ax.plot(N, y, "o-", label="basic OpenMP (static rows)")
        if key == "speedup": ax.plot(N, N, "k--", lw=0.8, label="ideal")
        else: ax.axhline(1.0, color="k", ls="--", lw=0.8, label="ideal")
        ax.set_xlabel("threads N"); ax.set_ylabel(ylabel); ax.set_title(title)
        ax.grid(alpha=.3); ax.legend()
        fig.tight_layout(); fig.savefig(f"{OUT}/{name}.png", dpi=150); plt.close(fig)
print("plots written to", OUT)
