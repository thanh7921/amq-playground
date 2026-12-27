# amq-playground

A header-only C++20 library and stabilized benchmarking harness for Bloom-lineage Approximate Membership Query (AMQ) filters, developed as part of a coursework research report evaluating dynamic updates and scalability with FPR control.

## Implemented Filters

All filters live in `include/amq/` and satisfy the `AMQFilter` concept (`concept.hpp`):

| Header | Class | Concept | Notes |
| --- | --- | --- | --- |
| `bloom_filter.hpp` | `StandardBloomFilter` | `AMQFilter` | 64-bit word storage, Kirsch–Mitzenmacher double hashing (`SplitMix64` + Lemire `fast_range64`) |
| `blocked_bloom_filter.hpp` | `BlockedBloomFilter` | `AMQFilter` | 64-byte-aligned 512-bit blocks with exact Poisson-compensated sizing |
| `counting_bloom_filter.hpp` | `CountingBloomFilter` | `DeletableAMQFilter` | 4-bit sticky saturating counters (max `15`), two counters per byte |
| `dynamic_bloom_filter.hpp` | `DynamicBloomFilter` | `AMQFilter` | Homogeneous slice chaining (Guo et al.), scans oldest-to-newest |
| `scalable_bloom_filter.hpp` | `ScalableBloomFilter` | `AMQFilter` | Geometric growth (`s = 2`) and FPR tightening (`r = 0.85`, Almeida et al.), scans newest-to-oldest |

## Repository Layout

```text
amq-playground/
├── CMakeLists.txt
├── CMakePresets.json     # debug (ASan/UBSan), release (-march=native), release-pmu (libpfm)
├── Makefile              # Convenience wrappers for build, test, bench, PMU, and plots
├── include/amq/          # Header-only C++20 implementations & concepts
├── tests/                # Correctness, zero-FN, deletion/saturation, and empirical FPR checks
├── bench/                # Google Benchmark suite (bench_amq) and stats collector (bench_stats)
└── scripts/              # Stabilized runner (run_bench.sh) and matplotlib plotting scripts
```

## Prerequisites

- **Core build:** C++20 compiler (`g++` or `clang++`), CMake `>= 3.24`, and internet access on first configure (fetches Google Benchmark `v1.10.0` via `FetchContent`).
- **PMU profiling (optional, Linux):** `libpfm4-dev` and `sudo` access for `perf_event_paranoid` and CPU stabilization settings.
- **Plotting (optional):** [`uv`](https://docs.astral.sh/uv/) (invoked as `uv run --with matplotlib`).

## Quick Start (Makefile)

```bash
# Build & run sanitizer-instrumented verification tests (ASan + UBSan)
make verify

# Quick unstabilized benchmark run (Release + -march=native)
make bench

# Full stabilized Tier 1 pipeline: stats CSV + timed JSON + plots
make plots

# Hardware PMU counter run + PMU plots (requires libpfm4-dev, Linux, sudo)
make plots-pmu
```

### All Make Targets

| Target | Action |
| --- | --- |
| `debug` / `release` / `release-pmu` | Configure and build the corresponding CMake preset |
| `verify` | Run all tests via `ctest --preset debug` |
| `bench` | Run `./build/release/bench_amq` directly (no stabilization) |
| `stats` | Generate `results/tier1_stats.csv` via `bench_stats` |
| `results` | Generate `results/tier1_stats.csv` and stabilized `results/tier1.json` |
| `pmu` | Generate stabilized `results/tier1_pmu.json` with `libpfm` counters |
| `plots` | Run `results`, then render throughput, memory, and stats figures into `graphics/` |
| `plots-only` | Re-render figures from existing `results/` files without re-running benchmarks |
| `plots-pmu` | Run `pmu`, then render PMU figures into `graphics/` |

## Manual Commands

### 1. Verification Tests

```bash
cmake --preset debug && cmake --build --preset debug -j
ctest --preset debug

# Run a single filter test verbosely
ctest --preset debug -R blocked -V
```

### 2. Accuracy, Memory, and Overflow Stats (CSV)

```bash
cmake --preset release && cmake --build --preset release -j
./build/release/bench_stats --output=results/tier1_stats.csv
```

Runs three sweeps: target FPR (`n = 100,000`, `1e-1` to `1e-4`), full-slice growth (`n0 = 4,096`, `eps = 1%`), and fixed-capacity overflow (`0.25x` to `4x` load).

### 3. Stabilized Benchmarks & PMU Profiling

`scripts/run_bench.sh` warns if running on battery, pins execution with `taskset`, switches CPU governors to `performance`, disables Intel Turbo Boost (`intel_pstate/no_turbo`) and ASLR, and (with `--pmu`) temporarily sets `perf_event_paranoid=-1`. All original settings are restored automatically on exit or `Ctrl+C`.

```bash
# Throughput only
./scripts/run_bench.sh --bin=./build/release/bench_amq --out=results/tier1.json

# With hardware PMU counters (requires release-pmu preset)
cmake --preset release-pmu && cmake --build --preset release-pmu -j
./scripts/run_bench.sh --bin=./build/release-pmu/bench_amq --out=results/tier1_pmu.json --pmu
```

Useful `run_bench.sh` flags: `--reps=5`, `--min-time=0.2s`, `--cpu=0`, `--counters=LIST`.

For quick ad-hoc profiling of a single case without the wrapper script:

```bash
taskset -c 0 ./build/release-pmu/bench_amq \
  --benchmark_filter=Standard_LookupMiss/16777216 \
  --benchmark_perf_counters=CYCLES,INSTRUCTIONS,L1-DCACHE-LOAD-MISSES,LLC-LOAD-MISSES,BRANCH-MISSES
```

## Benchmark Notes & Known Limitations

- **Cardinality ranges:** `Standard`, `Blocked`, and `Counting` sweep powers of two from `2^12` (`4,096`) to `2^24` (`16,777,216`). `Dynamic` caps at `2^18` (`64` slices @ `4,096`/slice, where aggregate FPR reaches `47.44%`). `Scalable` evaluates exact full-slice boundaries `4,096 * (2^c - 1)` for `c = 1..12` (up to `16,773,120`) to isolate packed steady-state behavior from post-expansion doubling slack.
- **Hardcoded cache markers:** `plot_tier1.py` and `plot_pmu.py` draw L2 (`256 KiB`) and L3 (`3 MiB`) reference lines for a Skylake-U CPU (Intel Core i5-6300U); adjust `add_cache_lines()` when plotting runs from different hardware.
- **Blocked BF double-hashing floor:** Linear double hashing modulo `512` inside a 512-bit block limits each key to a small family of arithmetic progressions, causing an empirical FPR floor near `10^-3` at strict targets (e.g., `9.96e-4` at target `1e-4`). `verify_basic_amq` currently logs `[WARN]` rather than failing on FPR deviation.
- **Counting BF insert branching:** The 4-bit nibble update path incurs `~2.7` branch misses/op during inserts due to the high/low-nibble conditional branch.
- **Insertion harness:** `BM_Insert` / `BM_Remove` call `clear()` inside `PauseTiming()`/`ResumeTiming()`, which adds small overhead at low `n` and frees/reallocates slices on every iteration for `Dynamic` and `Scalable` filters.

## License

MIT License — see [`LICENSE`](LICENSE).
