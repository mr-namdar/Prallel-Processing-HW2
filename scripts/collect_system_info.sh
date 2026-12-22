#!/usr/bin/env bash
# Saves everything the handout asks for before measuring + detects the P-core CPU set
# (hybrid Intel 12th gen). Override detection with PCORE_CPUS="0-11".
set -u
OUT="${1:-system-info}"; mkdir -p "$OUT"
lscpu                  > "$OUT/lscpu.txt"
lscpu -e               > "$OUT/lscpu_e.txt" 2>&1
lscpu -p=CPU,CORE,SOCKET,MAXMHZ,MINMHZ > "$OUT/lscpu_p.txt" 2>&1
nproc                  > "$OUT/nproc.txt"
{ gcc --version | head -1; uname -a; } > "$OUT/compiler_kernel.txt" 2>&1
{ echo "virtualization: $(systemd-detect-virt 2>/dev/null || echo none)";
  grep -qi microsoft /proc/version 2>/dev/null && echo "WSL: yes" || echo "WSL: no"; } > "$OUT/platform.txt"
{ echo "governor(s):"; cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor 2>/dev/null | sort | uniq -c;
  echo "intel_pstate no_turbo: $(cat /sys/devices/system/cpu/intel_pstate/no_turbo 2>/dev/null || echo n/a)"; } > "$OUT/cpu_freq.txt"

if [ -n "${PCORE_CPUS:-}" ]; then
  PC="$PCORE_CPUS"
else
  PC=$(lscpu -p=CPU,MAXMHZ | grep -v '^#' | awk -F, '
    { cpu[NR]=$1; m[NR]=$2+0; if (m[NR]>mx) mx=m[NR]; if (mn==0||m[NR]<mn) mn=m[NR] }
    END { mid=(mx+mn)/2;
          for (i=1;i<=NR;i++) if (mx==mn || m[i]>=mid) printf "%s%s", (n++?",":""), cpu[i];
          print "" }')
fi
echo "$PC" > "$OUT/pcore_cpus.txt"
FIRST=${PC%%[,-]*}
if command -v taskset >/dev/null; then taskset -c "$FIRST" getconf -a 2>/dev/null | grep -i CACHE > "$OUT/cache_getconf_pcore.txt"; else getconf -a 2>/dev/null | grep -i CACHE > "$OUT/cache_getconf_pcore.txt"; fi
if command -v taskset >/dev/null; then H=$(taskset -c "$PC" nproc); else H=$(nproc); fi
echo "$H" > "$OUT/H.txt"
{ echo "Affinity policy: pin to P-core CPUs [$PC]; H = $H hardware threads in that set."
  echo "Check lscpu_e.txt: P-cores should be the CPUs with the higher MAXMHZ (and SMT siblings)."
  echo "Override with: PCORE_CPUS=<list> scripts/collect_system_info.sh"; } > "$OUT/affinity_policy.txt"
{ perf --version 2>&1; echo "perf_event_paranoid: $(cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null || echo n/a)"; } > "$OUT/perf.txt"
cat "$OUT/affinity_policy.txt"
