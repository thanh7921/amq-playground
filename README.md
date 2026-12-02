# Some AMQs code

## How to Build & Run

### A. Run Verification

```bash
# Configure & compile with sanitizers for safety testing
cmake --preset debug
cmake --build --preset debug -j

# Run all verification tests via CTest (add -j4 for parallel execution)
ctest --preset debug

# Run a single filter's tests verbosely
ctest --preset debug -R blocked -V
```

Or there a Makefile for convenience:

```bash
make debug
make verify
```

### B. Run Benchmarks (Release Mode)

```bash
# Clean build in Release mode (disable sanitizers for true performance)
cmake --preset release
cmake --build --preset release -j

# Run the benchmark
./build/release/bench_amq
```

Or there a Makefile for convenience:

```bash
make release
make bench
```

### C. Run Micro-architectural Profiling (`perf`)

#### Option 1: Built-in PMU counters via `libpfm` (Recommended, Linux)

Measures only the timed benchmark loop without `SetUp()` or process startup noise:

```bash
# Requires libpfm4-dev installed on the system
cmake --preset release -DENABLE_LIBPFM=ON
cmake --build --preset release -j

./build/bench_amq --benchmark_perf_counters=CYCLES,INSTRUCTIONS,L1-DCACHE-LOAD-MISSES,BRANCH-MISSES
```

#### Option 2: External `perf stat` (Includes `SetUp()` overhead)

```bash
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Standard_LookupHit/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Standard_LookupMiss/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Counting_LookupHit/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Counting_LookupMiss/8388608
```
