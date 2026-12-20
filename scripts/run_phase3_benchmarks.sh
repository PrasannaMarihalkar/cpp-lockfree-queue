#!/usr/bin/env bash
# Reproducible Phase 3 benchmark runner for cpp-lockfree-queue.
# Supports --mode=unrestricted|taskset|per-thread.
# Never modifies source files, installs packages, changes kernel settings, or
# silently overwrites an existing output directory.

set -euo pipefail

MODE="unrestricted"
PRODUCER_CPU=""
CONSUMER_CPU=""
ITEMS=5000000
RUNS=5
INVOCATIONS=3
LATENCY_ITERS=50000
PAYLOAD="all"
QUEUE="all"
BATCH="all"
BENCH_BIN="${BENCH_BIN:-${PWD}/build-experiments/phase3_benchmark}"
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
OUT_DIR="reports/performance/phase3-run-${STAMP}"
EXPERIMENT_ID="phase3"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --mode=*) MODE="${1#*=}"; shift ;;
    --producer-cpu=*) PRODUCER_CPU="${1#*=}"; shift ;;
    --consumer-cpu=*) CONSUMER_CPU="${1#*=}"; shift ;;
    --items=*) ITEMS="${1#*=}"; shift ;;
    --runs=*) RUNS="${1#*=}"; shift ;;
    --invocations=*) INVOCATIONS="${1#*=}"; shift ;;
    --latency-iters=*) LATENCY_ITERS="${1#*=}"; shift ;;
    --payload=*) PAYLOAD="${1#*=}"; shift ;;
    --queue=*) QUEUE="${1#*=}"; shift ;;
    --batch=*) BATCH="${1#*=}"; shift ;;
    --bin=*) BENCH_BIN="${1#*=}"; shift ;;
    --out=*) OUT_DIR="${1#*=}"; shift ;;
    --experiment-id=*) EXPERIMENT_ID="${1#*=}"; shift ;;
    --help|-h)
      echo "Usage: $0 [--mode=unrestricted|taskset|per-thread] [--producer-cpu=N] [--consumer-cpu=N] [--items=N] [--runs=N] [--invocations=K] [--latency-iters=N] [--payload=8|64|256|all] [--queue=spsc|mutex|batched|all] [--batch=1|4|16|64|all] [--bin=PATH] [--out=DIR]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

# 1. Verify repository root
if [[ ! -f "include/spsc_queue.hpp" || ! -f "benchmarks/experiments/phase3_benchmark.cpp" ]]; then
  echo "ERROR: Run this script from the repository root." >&2
  exit 1
fi

# 2. Verify mode
case "$MODE" in
  unrestricted|taskset|per-thread) ;;
  *) echo "ERROR: Invalid --mode=$MODE" >&2; exit 2 ;;
esac

# 3. Verify benchmark executable
if [[ ! -x "$BENCH_BIN" ]]; then
  echo "ERROR: Executable not found or not executable: $BENCH_BIN" >&2
  exit 1
fi

# 4. Refuse to overwrite existing output directory
if [[ -e "$OUT_DIR" ]]; then
  echo "ERROR: Output directory already exists: $OUT_DIR" >&2
  exit 1
fi
mkdir -p "$OUT_DIR/raw"

# 5. Detect environment & record system metadata
ENV_TYPE="Linux"
if grep -qiE "microsoft|wsl" /proc/version 2>/dev/null; then
  ENV_TYPE="WSL2"
fi
echo "Detected environment: $ENV_TYPE"

{
  echo "=== ENV_TYPE ==="; echo "$ENV_TYPE"
  echo "=== DATE ==="; date -u +%Y-%m-%dT%H:%M:%SZ
  echo "=== UNAME ==="; uname -a
  echo "=== OS RELEASE ==="; cat /etc/os-release 2>/dev/null || true
  echo "=== ALLOWED CPUS ==="; grep Cpus_allowed_list /proc/self/status 2>/dev/null || true
  echo "=== LSCPU ==="; lscpu 2>/dev/null || true
  echo "=== LSCPU TOPOLOGY ==="; lscpu -e=CPU,CORE,SOCKET,NODE,ONLINE 2>/dev/null || true
  echo "=== SYSFS CPU CAPACITY (if exposed) ==="
  for d in /sys/devices/system/cpu/cpu[0-9]*; do
    if [[ -f "$d/cpu_capacity" ]]; then
      echo "$(basename "$d"): capacity=$(cat "$d/cpu_capacity") core=$(cat "$d/topology/core_id" 2>/dev/null || echo unknown) pkg=$(cat "$d/topology/physical_package_id" 2>/dev/null || echo unknown)"
    fi
  done
  echo "=== COMPILER ==="; (g++ --version 2>/dev/null || true) | head -n 1
  echo "=== PERF ==="; (perf --version 2>/dev/null || echo "perf: NOT FOUND")
  echo "=== PERF_EVENT_PARANOID ==="; cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null || echo "unavailable"
} > "$OUT_DIR/environment.txt" 2>&1

# 6. Auto-discover two distinct online, permitted cores if needed
if [[ "$MODE" != "unrestricted" && ( -z "$PRODUCER_CPU" || -z "$CONSUMER_CPU" ) ]]; then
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
    cpu_i = int(cpu)
    if cpu_i in allowed and online.lower() in ("yes", "1", "true", "y"):
        by_sock.setdefault(int(sock), {}).setdefault(int(core), cpu_i)
for sock_i in sorted(by_sock):
    cores = sorted(by_sock[sock_i])
    if len(cores) >= 2:
        print(f"{by_sock[sock_i][cores[0]]} {by_sock[sock_i][cores[1]]}")
        break
PY
)"
  if [[ -n "$DISCOVERED" ]]; then
    read -r PRODUCER_CPU CONSUMER_CPU <<< "$DISCOVERED"
  else
    echo "ERROR: Could not auto-discover two distinct permitted cores." >&2
    exit 1
  fi
fi

# 7. Smoke test
echo "Running smoke test..."
SMOKE_ARGS=("--smoke" "--mode=$MODE" "--payload=8" "--queue=all" "--batch=16")
if [[ "$MODE" == "per-thread" ]]; then
  SMOKE_ARGS+=("--producer-cpu=$PRODUCER_CPU" "--consumer-cpu=$CONSUMER_CPU")
fi
if [[ "$MODE" == "taskset" ]]; then
  taskset -c "${PRODUCER_CPU},${CONSUMER_CPU}" "$BENCH_BIN" "${SMOKE_ARGS[@]}" > "$OUT_DIR/raw/smoke.log" 2>&1
else
  "$BENCH_BIN" "${SMOKE_ARGS[@]}" > "$OUT_DIR/raw/smoke.log" 2>&1
fi
echo "Smoke test passed."

# 8. Execute requested matrix
CSV_OUT="$OUT_DIR/summary.csv"
for ((inv = 1; inv <= INVOCATIONS; ++inv)); do
  log="$OUT_DIR/raw/${MODE}_inv${inv}.log"
  ARGS=(
    "--mode=$MODE"
    "--payload=$PAYLOAD"
    "--queue=$QUEUE"
    "--batch=$BATCH"
    "--items=$ITEMS"
    "--runs=$RUNS"
    "--latency-iters=$LATENCY_ITERS"
    "--experiment-id=${EXPERIMENT_ID}_${MODE}"
    "--invocation=$inv"
    "--csv=$CSV_OUT"
  )
  if [[ "$MODE" == "per-thread" ]]; then
    ARGS+=("--producer-cpu=$PRODUCER_CPU" "--consumer-cpu=$CONSUMER_CPU")
  fi
  echo "--- ${MODE} inv=${inv} env=${ENV_TYPE} pcpu=${PRODUCER_CPU:-auto} ccpu=${CONSUMER_CPU:-auto} start=$(date -u +%Y-%m-%dT%H:%M:%SZ) ---" > "$log"
  if [[ "$MODE" == "taskset" ]]; then
    taskset -c "${PRODUCER_CPU},${CONSUMER_CPU}" "$BENCH_BIN" "${ARGS[@]}" >> "$log" 2>&1
  else
    "$BENCH_BIN" "${ARGS[@]}" >> "$log" 2>&1
  fi
  ec=$?
  echo "--- ${MODE} inv=${inv} end=$(date -u +%Y-%m-%dT%H:%M:%SZ) exit=$ec ---" >> "$log"
  [[ $ec -eq 0 ]] || { echo "ERROR: ${MODE} inv=${inv} exited with $ec" >&2; exit $ec; }
done

# 9. Record perf status
if command -v perf >/dev/null 2>&1; then
  perf --version > "$OUT_DIR/raw/perf_status.log" 2>&1 || true
else
  echo "perf: NOT FOUND (env=$ENV_TYPE); hardware counter collection skipped." > "$OUT_DIR/raw/perf_status.log"
fi

echo "Done ($ENV_TYPE, mode=$MODE). Outputs in: $OUT_DIR"
