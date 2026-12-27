#!/usr/bin/env bash
set -euo pipefail

# Defaults
PIN_CPU="${PIN_CPU:-0}"
BIN=""
OUT_JSON=""
USE_PMU=0
REPS=5
MIN_TIME="0.2s"
PERF_COUNTERS="${PERF_COUNTERS:-CYCLES,INSTRUCTIONS,L1-DCACHE-LOAD-MISSES,LLC-LOAD-MISSES,BRANCH-MISSES}"

while [[ $# -gt 0 ]]; do
  case "$1" in
  --bin=*) BIN="${1#*=}" ;;
  --out=*) OUT_JSON="${1#*=}" ;;
  --reps=*) REPS="${1#*=}" ;;
  --min-time=*) MIN_TIME="${1#*=}" ;;
  --cpu=*) PIN_CPU="${1#*=}" ;;
  --pmu) USE_PMU=1 ;;
  --counters=*)
    PERF_COUNTERS="${1#*=}"
    USE_PMU=1
    ;;
  *)
    echo "Unknown arg: $1" >&2
    exit 2
    ;;
  esac
  shift
done

if [[ -z "$BIN" || -z "$OUT_JSON" ]]; then
  echo "Usage: $0 --bin=PATH --out=PATH [--pmu] [--counters=LIST] [--reps=5] [--min-time=0.2s] [--cpu=0]" >&2
  exit 2
fi

mkdir -p "$(dirname "$OUT_JSON")"

# Check AC power (warn loudly if running on battery)
for ac in /sys/class/power_supply/AC*/online /sys/class/power_supply/ADP*/online; do
  if [[ -f "$ac" && "$(cat "$ac")" != "1" ]]; then
    echo "[WARN] Laptop appears to be on BATTERY ($ac=0). Results may throttle!" >&2
  fi
done

# Acquire sudo once upfront so setup and cleanup don't prompt mid-run
sudo -v

# Keep sudo timestamp alive during long benchmark runs
(while true; do
  sudo -n true
  sleep 50
done) 2>/dev/null &
SUDO_KEEPALIVE_PID=$!

# Snapshot original values
declare -A ORIG_GOV=()
ORIG_NO_TURBO=""
ORIG_ASLR=""
ORIG_PARANOID=""
APPLIED=0

cleanup() {
  set +e
  if [[ "$APPLIED" -eq 1 ]]; then
    echo "[bench] Restoring original system settings..."
    for f in "${!ORIG_GOV[@]}"; do
      printf '%s\n' "${ORIG_GOV[$f]}" | sudo tee "$f" >/dev/null
    done
    if [[ -n "$ORIG_NO_TURBO" ]]; then
      printf '%s\n' "$ORIG_NO_TURBO" | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo >/dev/null
    fi
    if [[ -n "$ORIG_ASLR" ]]; then
      printf '%s\n' "$ORIG_ASLR" | sudo tee /proc/sys/kernel/randomize_va_space >/dev/null
    fi
    if [[ -n "$ORIG_PARANOID" ]]; then
      printf '%s\n' "$ORIG_PARANOID" | sudo tee /proc/sys/kernel/perf_event_paranoid >/dev/null
    fi
  fi
  kill "$SUDO_KEEPALIVE_PID" 2>/dev/null || true
  wait "$SUDO_KEEPALIVE_PID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

# Snapshot + apply stabilization settings
APPLIED=1
for f in /sys/devices/system/cpu/cpu[0-9]*/cpufreq/scaling_governor; do
  if [[ -f "$f" ]]; then
    ORIG_GOV["$f"]="$(cat "$f")"
    echo performance | sudo tee "$f" >/dev/null
  fi
done

NO_TURBO_PATH="/sys/devices/system/cpu/intel_pstate/no_turbo"
if [[ -f "$NO_TURBO_PATH" ]]; then
  ORIG_NO_TURBO="$(cat "$NO_TURBO_PATH")"
  echo 1 | sudo tee "$NO_TURBO_PATH" >/dev/null
fi

ASLR_PATH="/proc/sys/kernel/randomize_va_space"
if [[ -f "$ASLR_PATH" ]]; then
  ORIG_ASLR="$(cat "$ASLR_PATH")"
  echo 0 | sudo tee "$ASLR_PATH" >/dev/null
fi

CTX="governor=performance,pinned_cpu=${PIN_CPU},no_turbo=$([[ -n "$ORIG_NO_TURBO" ]] && echo 1 || echo n/a),aslr=0"

GB_ARGS=(
  "--benchmark_repetitions=${REPS}"
  "--benchmark_min_time=${MIN_TIME}"
  "--benchmark_out=${OUT_JSON}"
  "--benchmark_out_format=json"
  "--benchmark_context=${CTX}"
)

if [[ "$USE_PMU" -eq 1 ]]; then
  PARANOID_PATH="/proc/sys/kernel/perf_event_paranoid"
  if [[ -f "$PARANOID_PATH" ]]; then
    ORIG_PARANOID="$(cat "$PARANOID_PATH")"
    if ((ORIG_PARANOID > 0)); then
      # Temporarily allow user-space/kernel PMU reads; restored automatically on exit
      echo -1 | sudo tee "$PARANOID_PATH" >/dev/null
    fi
  fi
  GB_ARGS+=("--benchmark_perf_counters=${PERF_COUNTERS}")
  echo "[bench] PMU counters enabled: ${PERF_COUNTERS}"
fi

echo "[bench] Running on CPU ${PIN_CPU} -> ${OUT_JSON}"
taskset -c "$PIN_CPU" "$BIN" "${GB_ARGS[@]}"
