# Some AMQs code

## How to Build & Run

### A. Run Verification

```bash
# Configure & compile with sanitizers for safety testing
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build build-debug -j

# Execute test
./build-debug/verify
```

### B. Run Benchmarks (Release Mode)

```bash
# Clean build in Release mode (disable sanitizers for true performance)
cmake -B build-release -DCMAKE_BUILD_TYPE=Release -DENABLE_SANITIZERS=OFF -DENABLE_NATIVE_ARCH=ON
cmake --build build-release -j

# Run the benchmark
./build-release/bench_amq
```

### C. Run Micro-architectural Profiling (`perf`)

#### Option 1: Built-in PMU counters via `libpfm` (Recommended, Linux)

Measures only the timed benchmark loop without `SetUp()` or process startup noise:

```bash
# Requires libpfm4-dev installed on the system
cmake -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_SANITIZERS=OFF -DENABLE_NATIVE_ARCH=ON -DENABLE_LIBPFM=ON
cmake --build build -j

./build/bench_amq --benchmark_perf_counters=CYCLES,INSTRUCTIONS,L1-DCACHE-LOAD-MISSES,BRANCH-MISSES
```

#### Option 2: External `perf stat` (Includes `SetUp()` overhead)

```bash
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Standard_LookupHit/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Standard_LookupMiss/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Counting_LookupHit/8388608
perf stat -e cycles,instructions,L1-dcache-load-misses,branch-misses ./build/bench_amq --benchmark_filter=Counting_LookupMiss/8388608
```
