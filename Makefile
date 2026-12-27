BUILD_DIR    := build
RESULTS_DIR  := results
GRAPHICS_DIR := graphics

PRESETS      := debug release release-pmu
PLOT         := uv run --with matplotlib

STATS_CSV    := $(RESULTS_DIR)/tier1_stats.csv
TIER1_JSON   := $(RESULTS_DIR)/tier1.json
PMU_JSON     := $(RESULTS_DIR)/tier1_pmu.json

.PHONY: $(PRESETS) verify bench stats results pmu plots plots-only plots-pmu

# --- Build ---
$(PRESETS):
	cmake --preset $@ && cmake --build --preset $@ -j

# --- Test / quick run ---
verify: debug
	ctest --preset debug

bench: release
	./$(BUILD_DIR)/release/bench_amq

# --- Benchmarks (file targets do the work; phony targets are aliases) ---
$(STATS_CSV): release
	mkdir -p $(@D)
	./$(BUILD_DIR)/release/bench_stats --output=$@

$(TIER1_JSON): release
	mkdir -p $(@D)
	./scripts/run_bench.sh --bin=./$(BUILD_DIR)/release/bench_amq --out=$@

$(PMU_JSON): release-pmu
	mkdir -p $(@D)
	./scripts/run_bench.sh --bin=./$(BUILD_DIR)/release-pmu/bench_amq --out=$@ --pmu

stats: $(STATS_CSV)
results: $(STATS_CSV) $(TIER1_JSON)
pmu: $(PMU_JSON)

# --- Plots ---
define run_tier1_plots
mkdir -p $(GRAPHICS_DIR)
$(PLOT) scripts/plot_tier1.py $(TIER1_JSON) --outdir $(GRAPHICS_DIR)
$(PLOT) scripts/plot_stats.py $(STATS_CSV) --outdir $(GRAPHICS_DIR)
endef

plots: results
	$(run_tier1_plots)

plots-only:
	$(run_tier1_plots)

plots-pmu: $(PMU_JSON)
	mkdir -p $(GRAPHICS_DIR)
	$(PLOT) scripts/plot_pmu.py $(PMU_JSON) --outdir $(GRAPHICS_DIR)
