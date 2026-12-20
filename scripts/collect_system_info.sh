#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT_DIR="$PROJECT_DIR/system-info"
OUTPUT_FILE="$OUTPUT_DIR/hardware-info.csv"

mkdir -p "$OUTPUT_DIR"

python3 - "$OUTPUT_FILE" <<'PY'
import csv
import subprocess
import sys

output = sys.argv[1]

def run(command):
    return subprocess.check_output(command, text=True).strip()

with open(output, "w", newline="", encoding="utf-8") as f:
    writer = csv.writer(f)
    writer.writerow(["section", "field", "value"])

    # General CPU and system information from lscpu
    for line in run(["lscpu"]).splitlines():
        if ":" in line:
            key, value = line.split(":", 1)
            writer.writerow(["lscpu", key.strip(), value.strip()])

    # One CSV row per logical CPU
    topology = run([
        "lscpu", "-e=CPU,CORE,SOCKET,NODE,ONLINE"
    ]).splitlines()

    if topology:
        headers = topology[0].split()
        for line in topology[1:]:
            values = line.split()
            if len(values) == len(headers):
                for field, value in zip(headers, values):
                    writer.writerow(["cpu_topology", field, value])

    writer.writerow([
        "system", "nproc", run(["nproc"])
    ])

print(f"Hardware information saved to: {output}")
PY