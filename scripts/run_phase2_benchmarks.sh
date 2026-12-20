#!/usr/bin/env bash
# Reproducible Phase 2 benchmark runner for cpp-lockfree-queue.
# Must be invoked from the repository root. Never modifies source files and
# refuses to overwrite an existing output directory.
#
# Usage:
#   ./scripts/run_phase2_benchmarks.sh [--items N] [--runs N] [--invocations K] [--out DIR] [--bin PATH]

set -euo pipefail

ITEMS=20000000
RUNS=7
INVOCATIONS=3
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
OUT_DIR="reports/performance/run-${STAMP}"
BENCH_BIN="${BENCH_BIN:-${PWD}/build/queue_benchmark}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --items) ITEMS="$2"; shift 2 ;;
    --runs) RUNS="$2"; shift 2 ;;
    --invocations) INVOCATIONS="$2"; shift 2 ;;
    --out) OUT_DIR="$2"; shift 2 ;;
    --bin) BENCH_BIN="$2"; shift 2 ;;
    --help|-h)
      echo "Usage: $0 [--items N] [--runs N] [--invocations K] [--out DIR] [--bin PATH]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

# 1. Verify repository root
if [[ ! -f "include/spsc_queue.hpp" || ! -f "benchmarks/benchmark.cpp" ]]; then
  echo "ERROR: Run this script from the repository root." >&2
  exit 1
fi

# 2. Check benchmark executable
if [[ ! -x "$BENCH_BIN" ]]; then
  echo "ERROR: Benchmark executable not found or not executable: $BENCH_BIN" >&2
  echo "Build it first (e.g. via cmake Release or g++ -std=c++17 -O3 -DNDEBUG -pthread -Iinclude benchmarks/benchmark.cpp -o $BENCH_BIN)." >&2
  exit 1
fi

# 3. Refuse to overwrite existing output directory
if [[ -e "$OUT_DIR" ]]; then
  echo "ERROR: Output directory already exists: $OUT_DIR" >&2
  exit 1
fi
mkdir -p "$OUT_DIR/raw"

# 4. Record system and toolchain environment
{
  echo "=== DATE ==="; date -u +%Y-%m-%dT%H:%M:%SZ
  echo "=== UNAME ==="; uname -a
  echo "=== OS RELEASE ==="; cat /etc/os-release 2>/dev/null || true
  echo "=== ALLOWED CPUS ==="; grep Cpus_allowed_list /proc/self/status 2>/dev/null || true
  echo "=== LSCPU ==="; lscpu 2>/dev/null || true
  echo "=== LSCPU TOPOLOGY ==="; lscpu -e=CPU,CORE,SOCKET,NODE,ONLINE 2>/dev/null || true
  echo "=== COMPILER ==="; (g++ --version 2>/dev/null || true) | head -n 1
  echo "=== PERF ==="; (perf --version 2>/dev/null || echo "perf: NOT FOUND")
} > "$OUT_DIR/environment.txt" 2>&1

# 5. Discover two permitted online CPUs on different cores (same socket preferred)
SELECT_CPUS=""
if command -v lscpu >/dev/null 2>&1 && command -v taskset >/dev/null 2>&1; then
  SELECT_CPUS="$(python3 - <<'PY' 2>/dev/null || true
import subprocess, re
allowed_txt = ""
with open("/proc/self/status") as f:
    for line in f:
        if line.startswith("Cpus_allowed_list:"):
            allowed_txt = line.split(":", 1)[1].strip()
            break
allowed = set()
for part in allowed_txt.split(","):
    if "-" in part:
        a, b = part.split("-", 1)
        allowed.update(range(int(a), int(b) + 1))
    elif part:
        allowed.add(int(part))
out = subprocess.check_output(["lscpu", "-p=CPU,CORE,SOCKET,ONLINE"], text=True)
rows = []
for line in out.splitlines():
    if line.startswith("#") or not line.strip():
        continue
    cpu, core, sock, online = line.split(",")
    cpu_i = int(cpu)
    if cpu_i in allowed and online.lower() in ("yes", "1", "true", "y"):
        rows.append((cpu_i, int(core), int(sock)))
by_sock = {}
for cpu_i, core_i, sock_i in rows:
    by_sock.setdefault(sock_i, {})
    by_sock[sock_i].setdefault(core_i, cpu_i)
for sock_i in sorted(by_sock):
    cores = sorted(by_sock[sock_i])
    if len(cores) >= 2:
        print(f"{by_sock[sock_i][cores[0]]},{by_sock[sock_i][cores[1]]}")
        break
PY
)"
fi

# 6. Smoke test before longer runs
echo "Running smoke test (--items 100000 --runs 2)..."
"$BENCH_BIN" --items 100000 --runs 2 > "$OUT_DIR/raw/smoke_benchmark.log" 2>&1
echo "Smoke test passed."

# 7. Experiment 1: Unrestricted execution
for ((i = 1; i <= INVOCATIONS; ++i)); do
  log="$OUT_DIR/raw/unrestricted_run${i}.log"
  echo "--- unrestricted run $i start: $(date -u +%Y-%m-%dT%H:%M:%SZ) ---" > "$log"
  "$BENCH_BIN" --items "$ITEMS" --runs "$RUNS" >> "$log" 2>&1
  ec=$?
  echo "--- unrestricted run $i end: $(date -u +%Y-%m-%dT%H:%M:%SZ) exit=$ec ---" >> "$log"
  [[ $ec -eq 0 ]] || { echo "ERROR: unrestricted run $i exited with $ec" >&2; exit $ec; }
done

# 8. Experiment 2: CPU-set-constrained execution (if two distinct cores discovered)
if [[ -n "$SELECT_CPUS" ]]; then
  echo "Selected CPU set (distinct cores, same socket preferred): $SELECT_CPUS"
  for ((i = 1; i <= INVOCATIONS; ++i)); do
    log="$OUT_DIR/raw/constrained_${SELECT_CPUS/,/_}_run${i}.log"
    echo "--- constrained ($SELECT_CPUS) run $i start: $(date -u +%Y-%m-%dT%H:%M:%SZ) ---" > "$log"
    taskset -c "$SELECT_CPUS" "$BENCH_BIN" --items "$ITEMS" --runs "$RUNS" >> "$log" 2>&1
    ec=$?
    echo "--- constrained ($SELECT_CPUS) run $i end: $(date -u +%Y-%m-%dT%H:%M:%SZ) exit=$ec ---" >> "$log"
    [[ $ec -eq 0 ]] || { echo "ERROR: constrained run $i exited with $ec" >&2; exit $ec; }
  done
else
  echo "NOTE: taskset or two distinct permitted cores unavailable; skipping constrained experiment."
fi

# 9. Optional perf stat (only if installed and usable without sudo)
if command -v perf >/dev/null 2>&1; then
  log="$OUT_DIR/raw/perf_unrestricted.log"
  perf stat -e cycles,instructions,cache-misses,context-switches,cpu-migrations \
    "$BENCH_BIN" --items "$ITEMS" --runs "$RUNS" > "$log" 2>&1 || true
else
  echo "perf not available; hardware counter collection skipped." > "$OUT_DIR/raw/perf_status.log"
fi

echo "Done. Results saved to: $OUT_DIR"
