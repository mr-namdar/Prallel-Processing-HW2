#!/usr/bin/env python3
"""usage: analyze_results.py [1 | 2 | 3 | 4 | 5 | --best-tile | --threshold-only]
Raw CSV -> results/processed: median/min/max over the 3 runs, S(N)=T_serial/T_parallel(N) when a serial
baseline exists for the same workload, E(N)=S/N, MLUPS=(R-2)(C-2)K_actual/(1e6 T). Task 2 also parses perf logs."""
import csv, glob, os, re, statistics as st, sys
from collections import defaultdict

RAW, PROC, PERF = "results/raw", "results/processed", "results/perf"
os.makedirs(PROC, exist_ok=True)
KEY = ("version", "rows", "cols", "K_requested", "N_requested", "schedule", "chunk", "tile", "tol")
COLS = list(KEY) + ["K_actual", "N_actual", "repeat", "n_runs", "n_failed", "median_s", "min_s", "max_s",
                    "speedup", "efficiency", "mlups"]

def read(p):
    with open(p) as f: return list(csv.DictReader(f))

def summarize(rows):
    good, bad = defaultdict(list), defaultdict(int)
    for r in rows:
        k = tuple(r[c] for c in KEY)
        if r["status"] == "ok" and r["ok"] == "1": good[k].append(r)
        else: bad[k] += 1
    base = {(k[1], k[2], k[3], k[8]): st.median(float(r["time_s"]) for r in g) for k, g in good.items() if k[0] in ("serial", "conv_serial")}
    out = []
    for k in set(good) | set(bad):
        g = good.get(k, [])
        d = dict(zip(KEY, k)); d["n_runs"], d["n_failed"] = len(g), bad.get(k, 0)
        if g:
            t = [float(r["time_s"]) for r in g]; med = st.median(t)
            d.update(K_actual=g[-1]["K_actual"], N_actual=g[-1]["N_actual"], repeat=g[-1]["repeat"],
                     median_s=med, min_s=min(t), max_s=max(t))
            d["mlups"] = (int(k[1]) - 2) * (int(k[2]) - 2) * int(g[-1]["K_actual"]) / 1e6 / med
            b = base.get((k[1], k[2], k[3], k[8]))
            if b:
                d["speedup"] = b / med
                d["efficiency"] = d["speedup"] / int(g[-1]["N_actual"])
        out.append(d)
    out.sort(key=lambda d: (int(d["rows"]), d["version"] != "serial", int(d["N_requested"]), d["version"], d["schedule"], d["chunk"], d["tile"]))
    return out

def write(path, rows, cols):
    with open(path, "w", newline="") as f:
        w = csv.writer(f); w.writerow(cols)
        for d in rows: w.writerow([d.get(c, "") for c in cols])
    if "--best-tile" not in sys.argv: print("wrote", path)

def do_files(names):
    for n in names:
        p = f"{RAW}/{n}.csv"
        if os.path.exists(p): write(f"{PROC}/summary_{n}.csv", summarize(read(p)), COLS)
        else: print("missing", p)

def perf_summary():
    EV = ["task-clock", "context-switches", "cycles", "instructions", "cache-misses", "L1-dcache-load-misses", "page-faults"]
    out = []
    for p in sorted(glob.glob(f"{PERF}/*.perf.txt")):
        d = {"name": os.path.basename(p)[:-9]}
        for line in open(p):
            m = re.match(r"\s*([\d,\.]+)\s", line)
            if not m: continue
            for ev in EV:
                if re.search(r"(^|[\s/])" + re.escape(ev) + r"(/|\s|:|$)", line):
                    d[ev] = d.get(ev, 0.0) + float(m.group(1).replace(",", ""))   # hybrid CPUs: sum per-PMU lines
        rp = p[:-9] + ".run.txt"
        if os.path.exists(rp):
            m = re.search(r"lattice_updates=([\d\.e\+]+)", open(rp).read())
            if m: d["lattice_updates"] = float(m.group(1))
        if d.get("cycles") and d.get("instructions"): d["IPC"] = d["instructions"] / d["cycles"]
        if "cache-misses" in d and d.get("lattice_updates"): d["cache_misses_per_update"] = d["cache-misses"] / d["lattice_updates"]
        if "L1-dcache-load-misses" in d and d.get("lattice_updates"): d["L1_misses_per_update"] = d["L1-dcache-load-misses"] / d["lattice_updates"]
        out.append(d)
    if out:
        write(f"{PROC}/perf_summary.csv", out, ["name"] + EV + ["lattice_updates", "IPC", "cache_misses_per_update", "L1_misses_per_update"])

def ratios3():
    """3a: T_repeated / T_persistent per (G,N);  3b: T_nowait / T_persistent per G at N=H (persistent from 3a)."""
    a = {(r["version"], r["rows"], r["N_requested"]): r for r in read(f"{PROC}/summary_task3a.csv") if r["median_s"]}
    out = []
    for (v, g, n), r in sorted(a.items(), key=lambda kv: (int(kv[0][1]), int(kv[0][2]))):
        if v == "basic_row" and ("persistent", g, n) in a:
            p = a[("persistent", g, n)]
            out.append(dict(rows=g, N=n, repeated_s=r["median_s"], persistent_s=p["median_s"],
                            repeated_mlups=r["mlups"], persistent_mlups=p["mlups"],
                            ratio=float(r["median_s"]) / float(p["median_s"])))
    write(f"{PROC}/task3a_ratio.csv", out, ["rows", "N", "repeated_s", "persistent_s", "repeated_mlups", "persistent_mlups", "ratio"])
    if os.path.exists(f"{PROC}/summary_task3b.csv"):
        out = []
        for r in read(f"{PROC}/summary_task3b.csv"):
            p = a.get(("persistent", r["rows"], r["N_requested"]))
            if p and r["median_s"]:
                out.append(dict(rows=r["rows"], N=r["N_requested"], persistent_s=p["median_s"], nowait_barrier_s=r["median_s"],
                                ratio_nowait_over_persistent=float(r["median_s"]) / float(p["median_s"])))
        write(f"{PROC}/task3b_ratio.csv", out, ["rows", "N", "persistent_s", "nowait_barrier_s", "ratio_nowait_over_persistent"])

def task4_tables():
    summ = {(r["version"], r["rows"], r["tol"], r["N_requested"]): r for r in read(f"{PROC}/summary_task4.csv") if r["median_s"]}
    conv = defaultdict(list)
    for r in read(f"{RAW}/task4_convergence.csv"): conv[(r["version"], r["G"], r["tol"], r["N_actual"])].append(r)
    serial_k = {(g, t): v[-1] for (ver, g, t, n), v in conv.items() if ver == "conv_serial"}
    rows = []
    for (ver, g, t, n), v in sorted(conv.items(), key=lambda kv: (int(kv[0][1]), float(kv[0][2]), kv[0][0], int(kv[0][3]))):
        ref = serial_k.get((g, t))
        last = v[-1]
        rows.append(dict(version=ver, G=g, tol=t, N_actual=n, K_actual=last["K_actual"], final_residual=last["final_residual"],
                         converged=last["converged"], all_ok=int(all(x["ok"] == "1" for x in v)),
                         same_steps_as_serial=int(bool(ref) and ref["K_actual"] == last["K_actual"]),
                         same_residual_as_serial=int(bool(ref) and abs(float(ref["final_residual"]) - float(last["final_residual"])) <= 1e-12)))
    write(f"{PROC}/summary_task4_convergence.csv", rows, ["version", "G", "tol", "N_actual", "K_actual", "final_residual", "converged", "all_ok", "same_steps_as_serial", "same_residual_as_serial"])
    rows = []
    for (ver, g, t, n), r in summ.items():
        if ver != "conv_critical": continue
        q = summ.get(("conv_reduction", g, t, n))
        if not q: continue
        rows.append(dict(G=g, tol=t, N=n, critical_s=r["median_s"], reduction_s=q["median_s"],
                         ratio_critical_over_reduction=float(r["median_s"]) / float(q["median_s"]),
                         critical_speedup=r["speedup"], reduction_speedup=q["speedup"]))
    rows.sort(key=lambda d: (int(d["G"]), float(d["tol"]), int(d["N"])))
    write(f"{PROC}/task4_critical_vs_reduction.csv", rows, ["G", "tol", "N", "critical_s", "reduction_s", "ratio_critical_over_reduction", "critical_speedup", "reduction_speedup"])
    so = {}
    p = f"{RAW}/task4_stencil_only.csv"
    if os.path.exists(p):
        write(f"{PROC}/summary_task4_stencil_only.csv", summarize(read(p)), COLS)
        so = {(r["version"], r["rows"], r["K_requested"], r["N_requested"]): r for r in read(f"{PROC}/summary_task4_stencil_only.csv") if r["median_s"]}
    rows = []
    for (ver, g, t, n), r in sorted(summ.items(), key=lambda kv: (int(kv[0][1]), float(kv[0][2]), kv[0][0], int(kv[0][3]))):
        k = serial_k.get((g, t))
        if not k: continue
        base = so.get(("serial", g, k["K_actual"], "1")) if ver == "conv_serial" else so.get(("persistent", g, k["K_actual"], n))
        if base:
            rows.append(dict(version=ver, G=g, tol=t, N=n, K_actual=k["K_actual"], convergence_s=r["median_s"],
                             stencil_only_s=base["median_s"], residual_overhead=float(r["median_s"]) / float(base["median_s"])))
    write(f"{PROC}/task4_residual_overhead.csv", rows, ["version", "G", "tol", "N", "K_actual", "convergence_s", "stencil_only_s", "residual_overhead"])

def threshold_rule():
    do_files(["task5b"])
    pts = sorted((int(r["rows"]), float(r["speedup"])) for r in read(f"{PROC}/summary_task5b.csv") if r["version"] == "persistent" and r["speedup"])
    thr = None
    for i, (g, _) in enumerate(pts):
        if all(sp >= 1.05 for _, sp in pts[i:]):
            thr = g
            break
    note = "clear crossover" if thr else "no sustained crossover: conservative rule, never parallelise"
    thr = thr if thr else 10**9
    open(f"{PROC}/threshold.txt", "w").write(f"{thr}\n")
    with open(f"{PROC}/threshold_rule.txt", "w") as f:
        f.write(f"rule: parallel iff G >= {thr} ({note}; smallest measured G whose median speedup and that of every larger measured G is >= 1.05)\n")
        for g, sp in pts: f.write(f"G={g} speedup={sp:.3f}\n")
    print(open(f"{PROC}/threshold_rule.txt").read())

def parse_size(v, unit):
    v = float(v)
    u = unit.upper()
    return v * (1024 ** 3 if u.startswith("G") else 1024 ** 2 if u.startswith("M") else 1024)

def cache_sizes():
    out = {}
    p = "system-info/cache_getconf_pcore.txt"
    if os.path.exists(p):
        for line in open(p):
            m = re.match(r"\s*LEVEL([123])_(D?CACHE|CACHE)_SIZE\s+(\d+)", line)
            if m and int(m.group(3)) > 0 and (m.group(1) != "1" or m.group(2) == "DCACHE"): out["L" + m.group(1)] = int(m.group(3))
    if len(out) < 3 and os.path.exists("system-info/lscpu.txt"):
        for line in open("system-info/lscpu.txt"):
            m = re.match(r"\s*(L1d|L2|L3)(?: cache)?:\s*([\d\.]+)\s*(KiB|MiB|GiB|K|M|G)\w*(?:\s*\((\d+) instances?\))?", line)
            if m:
                key = {"L1d": "L1", "L2": "L2", "L3": "L3"}[m.group(1)]
                tot = parse_size(m.group(2), m.group(3))
                n = int(m.group(4)) if m.group(4) else 1
                out.setdefault(key, int(tot / (n if key != "L3" else 1)))
    return out

def working_set():
    c = cache_sizes()
    H = 1
    if os.path.exists("system-info/H.txt"): H = int(open("system-info/H.txt").read().strip() or 1)
    rows = []
    for G in (16, 32, 48, 64, 128, 192, 256, 512, 768, 1024, 2048):
        ws = 2 * G * G * 8
        d = dict(G=G, working_set_bytes=ws, working_set_MiB=round(ws / 2 ** 20, 4), share_per_thread_at_H_bytes=ws // H)
        for lvl, name in (("L1", "L1d_per_core"), ("L2", "L2_per_core"), ("L3", "L3_shared")):
            d[name + "_bytes"] = c.get(lvl, "")
            d["fits_" + name] = int(ws <= c[lvl]) if lvl in c else ""
        rows.append(d)
    cols = ["G", "working_set_bytes", "working_set_MiB", "share_per_thread_at_H_bytes", "L1d_per_core_bytes", "fits_L1d_per_core", "L2_per_core_bytes", "fits_L2_per_core", "L3_shared_bytes", "fits_L3_shared"]
    write(f"{PROC}/task5_working_set.csv", rows, cols)

def task5_tables():
    s = {(r["version"], r["rows"], r["N_requested"]): r for r in read(f"{PROC}/summary_task5c.csv") if r["median_s"]}
    rows = []
    for G in sorted({k[1] for k in s}, key=int):
        ser = s.get(("serial", G, "1"))
        par = next((r for k, r in s.items() if k[0] == "persistent" and k[1] == G), None)
        ada = next((r for k, r in s.items() if k[0] == "adaptive" and k[1] == G), None)
        if not (ser and par and ada): continue
        best = min(float(ser["median_s"]), float(par["median_s"]))
        rows.append(dict(G=G, serial_s=ser["median_s"], always_parallel_s=par["median_s"], adaptive_s=ada["median_s"],
                         adaptive_N_actual=ada["N_actual"], best_of_serial_parallel_s=best,
                         adaptive_over_best=float(ada["median_s"]) / best,
                         adaptive_speedup=ada["speedup"], parallel_speedup=par["speedup"]))
    write(f"{PROC}/task5c_comparison.csv", rows, ["G", "serial_s", "always_parallel_s", "adaptive_s", "adaptive_N_actual", "best_of_serial_parallel_s", "adaptive_over_best", "adaptive_speedup", "parallel_speedup"])

def best_tile():
    do_files(["task2c"])
    rows = [r for r in read(f"{PROC}/summary_task2c.csv") if r["version"] == "tiled" and r["rows"] == "2048" and r["median_s"]]
    if not rows: sys.exit("no tiled G=2048 results")
    print(min(rows, key=lambda r: float(r["median_s"]))["tile"])

if __name__ == "__main__":
    a = sys.argv[1] if len(sys.argv) > 1 else ""
    if a == "--best-tile":
        best_tile()
    elif a == "":
        have = lambda n: os.path.exists(f"{RAW}/{n}.csv")
        do_files([n for n in ("task1", "task2a", "task2b", "task2c", "task3a", "task3b", "task4", "task5a", "task5b", "task5c") if have(n)])
        if have("task3a") and have("task3b"): ratios3()
        if have("task4") and have("task4_convergence"): task4_tables()
        if have("task5c"): task5_tables()
        if have("task5a"): working_set()
        perf_summary()
    elif a == "1": do_files(["task1"])
    elif a == "2": do_files(["task2a", "task2b", "task2c"]); perf_summary()
    elif a == "5":
        do_files(["task5a", "task5b", "task5c"])
        if os.path.exists(f"{RAW}/task5c.csv"): task5_tables()
        working_set()
        perf_summary()
    elif a == "--threshold-only": threshold_rule()
    elif a == "4": do_files(["task4"]); task4_tables()
    elif a == "3": do_files(["task3a", "task3b"]); ratios3(); perf_summary()
    else: sys.exit("usage: analyze_results.py [1|2|3|4|5|--best-tile|--threshold-only]")
