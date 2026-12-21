#!/usr/bin/env python3
"""results/raw/task1.csv -> results/processed/summary_task1.csv
median/min/max over the 3 runs, S(N)=T_serial/T_parallel(N), E(N)=S/N, MLUPS."""
import csv, os, statistics as st
from collections import defaultdict

RAW, PROC = "results/raw", "results/processed"
os.makedirs(PROC, exist_ok=True)
rows = list(csv.DictReader(open(f"{RAW}/task1.csv")))

good, bad = defaultdict(list), defaultdict(int)
for r in rows:
    k = (r["version"], r["rows"], r["cols"], r["K_requested"], r["N_requested"])
    if r["status"] == "ok" and r["ok"] == "1": good[k].append(r)
    else: bad[k] += 1

base = {(k[1], k[2], k[3]): st.median(float(r["time_s"]) for r in g) for k, g in good.items() if k[0] == "serial"}
cols = ["version", "rows", "cols", "K_requested", "K_actual", "N_requested", "N_actual", "repeat",
        "n_runs", "n_failed", "median_s", "min_s", "max_s", "speedup", "efficiency", "mlups"]
out = []
for k in set(good) | set(bad):
    g = good.get(k, [])
    d = dict(zip(["version", "rows", "cols", "K_requested", "N_requested"], k))
    d["n_runs"], d["n_failed"] = len(g), bad.get(k, 0)
    if g:
        t = [float(r["time_s"]) for r in g]; med = st.median(t)
        d.update(K_actual=g[-1]["K_actual"], N_actual=g[-1]["N_actual"], repeat=g[-1]["repeat"],
                 median_s=med, min_s=min(t), max_s=max(t))
        d["mlups"] = (int(k[1]) - 2) * (int(k[2]) - 2) * int(g[-1]["K_actual"]) / 1e6 / med
        b = base.get((k[1], k[2], k[3]))
        if b:
            d["speedup"] = b / med
            d["efficiency"] = d["speedup"] / int(g[-1]["N_actual"])
    out.append(d)
out.sort(key=lambda d: (d["version"] != "serial", int(d["N_requested"])))
with open(f"{PROC}/summary_task1.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(cols)
    for d in out: w.writerow([d.get(c, "") for c in cols])
print(f"wrote {PROC}/summary_task1.csv")
