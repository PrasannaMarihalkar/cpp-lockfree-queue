#!/usr/bin/env bash
# Reproducible Phase 5 batched SPSC benchmark runner.
# Supports --mode=unrestricted|per-thread, never modifies source, refuses to
# overwrite existing directories, and handles unavailable perf gracefully.

set -euo pipefail

MODE="unrestricted"
PRODUCER_CPU=""
CONSUMER_CPU=""
ITEMS=5000000
RUNS=5
INVOCATIONS=3
LAT_SAMPLES=100000
PAYLOAD="all"
QUEUE="all"
BATCH="all"
BENCH_BIN="${BENCH_BIN:-${PWD}/build-experiments/phase5_benchmark}"
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
OUT_DIR="reports/performance/phase5-run-${STAMP}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --mode=*) MODE="${1#*=}"; shift ;;
    --producer-cpu=*) PRODUCER_CPU="${1#*=}"; shift ;;
    --consumer-cpu=*) CONSUMER_CPU="${1#*=}"; shift ;;
    --items=*) ITEMS="${1#*=}"; shift ;;
    --runs=*) RUNS="${1#*=}"; shift ;;
    --invocations=*) INVOCATIONS="${1#*=}"; shift ;;
    --latency-samples=*) LAT_SAMPLES="${1#*=}"; shift ;;
    --payload=*) PAYLOAD="${1#*=}"; shift ;;
    --queue=*) QUEUE="${1#*=}"; shift ;;
    --batch=*) BATCH="${1#*=}"; shift ;;
    --bin=*) BENCH_BIN="${1#*=}"; shift ;;
    --out=*) OUT_DIR="${1#*=}"; shift ;;
    --help|-h)
      echo "Usage: $0 [--mode=unrestricted|per-thread] [--producer-cpu=N] [--consumer-cpu=N] [--items=N] [--runs=N] [--invocations=K] [--latency-samples=N] [--payload=8|64|256|all] [--queue=spsc|batched_spsc|mutex|direct_mutex|all] [--batch=1|4|16|64|all] [--bin=PATH] [--out=DIR]"
      exit 0 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

[[ -f "include/spsc_queue.hpp" && -f "benchmarks/experiments/phase5_benchmark.cpp" ]] || { echo "ERROR: Run from repo root." >&2; exit 1; }
case "$MODE" in
  unrestricted|per-thread) ;;
  *) echo "ERROR: Invalid --mode=$MODE (expected unrestricted or per-thread)" >&2; exit 2 ;;
esac
[[ -x "$BENCH_BIN" ]] || { echo "ERROR: Executable not found: $BENCH_BIN" >&2; exit 1; }
[[ ! -e "$OUT_DIR" ]] || { echo "ERROR: Output dir exists: $OUT_DIR" >&2; exit 1; }
mkdir -p "$OUT_DIR/raw"

ENV_TYPE="Linux"
grep -qiE "microsoft|wsl" /proc/version 2>/dev/null && ENV_TYPE="WSL2"
echo "Detected environment: $ENV_TYPE"

{
  echo "=== ENV_TYPE ==="; echo "$ENV_TYPE"
  echo "=== DATE ==="; date -u +%Y-%m-%dT%H:%M:%SZ
  echo "=== UNAME ==="; uname -a
  echo "=== ALLOWED CPUS ==="; grep Cpus_allowed_list /proc/self/status 2>/dev/null || true
  echo "=== LSCPU TOPOLOGY ==="; lscpu -e=CPU,CORE,SOCKET,NODE,ONLINE 2>/dev/null || true
  echo "=== COMPILER ==="; (g++ --version 2>/dev/null || true) | head -n 1
  echo "=== PERF ==="; (perf --version 2>/dev/null || echo "perf: NOT FOUND")
} > "$OUT_DIR/environment.txt" 2>&1

if [[ "$MODE" == "per-thread" && ( -z "$PRODUCER_CPU" || -z "$CONSUMER_CPU" ) ]]; then
  DISCOVERED="$(python3 - <<'PY' 2>/dev/null || true
import subprocess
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
by_sock = {}
for line in out.splitlines():
    if line.startswith("#") or not line.strip():
        continue
    cpu, core, sock, online = line.split(",")
    ci = int(cpu)
    if ci in allowed and online.lower() in ("yes", "1", "true", "y"):
        by_sock.setdefault(int(sock), {}).setdefault(int(core), ci)
for sock in sorted(by_sock):
    cores = sorted(by_sock[sock])
    if len(cores) >= 2:
        print(f"{by_sock[sock][cores[0]]} {by_sock[sock][cores[1]]}")
        break
PY
)"
  [[ -n "$DISCOVERED" ]] || { echo "ERROR: Could not discover two permitted cores." >&2; exit 1; }
  read -r PRODUCER_CPU CONSUMER_CPU <<< "$DISCOVERED"
fi

SMOKE_ARGS=("--smoke" "--mode=$MODE" "--payload=8" "--queue=batched_spsc" "--batch=16")
[[ "$MODE" == "per-thread" ]] && SMOKE_ARGS+=("--producer-cpu=$PRODUCER_CPU" "--consumer-cpu=$CONSUMER_CPU")
"$BENCH_BIN" "${SMOKE_ARGS[@]}" > "$OUT_DIR/raw/smoke.log" 2>&1

CSV_OUT="$OUT_DIR/summary.csv"
for ((inv = 1; inv <= INVOCATIONS; ++inv)); do
  log="$OUT_DIR/raw/${MODE}_inv${inv}.log"
  ARGS=(
    "--mode=$MODE" "--payload=$PAYLOAD" "--queue=$QUEUE" "--batch=$BATCH"
    "--items=$ITEMS" "--runs=$RUNS" "--latency-samples=$LAT_SAMPLES"
    "--experiment-id=phase5_${MODE}" "--invocation=$inv" "--csv=$CSV_OUT"
  )
  [[ "$MODE" == "per-thread" ]] && ARGS+=("--producer-cpu=$PRODUCER_CPU" "--consumer-cpu=$CONSUMER_CPU")
  echo "--- cmd: $BENCH_BIN ${ARGS[*]} ---" > "$log"
  if "$BENCH_BIN" "${ARGS[@]}" >> "$log" 2>&1; then ec=0; else ec=$?; fi
  echo "--- exit=$ec ---" >> "$log"
  [[ $ec -eq 0 ]] || { echo "ERROR: inv $inv failed exit=$ec" >&2; exit $ec; }
done

if command -v perf >/dev/null 2>&1; then
  perf --version > "$OUT_DIR/raw/perf_status.log" 2>&1 || true
else
  echo "perf: NOT FOUND (env=$ENV_TYPE); hardware counter collection skipped." > "$OUT_DIR/raw/perf_status.log"
fi

echo "Done ($ENV_TYPE, mode=$MODE). Outputs in: $OUT_DIR"
