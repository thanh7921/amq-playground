#include "amq/scalable_bloom_filter.hpp"
#include "bench_common.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace
{

constexpr size_t SCALABLE_INITIAL_CAPACITY = 4096;
constexpr size_t SCALABLE_MIN_SLICES = 1;
constexpr size_t SCALABLE_MAX_SLICES = 12;  // 4,096 * (2^12 - 1) = 16,773,120 <= 2^24

// Exact full-slice boundaries: n = n_0 * (2^c - 1) for c = 1..12
void ApplyScalableRange(benchmark::Benchmark *b)
{
    for (size_t c = SCALABLE_MIN_SLICES; c <= SCALABLE_MAX_SLICES; ++c)
    {
        const size_t full_n = SCALABLE_INITIAL_CAPACITY * ((1ULL << c) - 1ULL);
        b->Arg(static_cast<int64_t>(full_n));
    }
}

// Reuses the already-cached STANDARD_MAX_ITEMS dataset and caches only the
// active prefix shuffle so calibration passes/repetitions don't re-shuffle.
const std::vector<uint64_t> &get_scalable_present_shuffled(size_t num_items)
{
    static size_t cached_n = 0;
    static std::vector<uint64_t> cached_keys;
    if (cached_n != num_items)
    {
        const auto &base = amq::bench::get_test_dataset(amq::bench::STANDARD_MAX_ITEMS);
        cached_keys.assign(base.present.begin(),
                           base.present.begin() + static_cast<std::ptrdiff_t>(num_items));
        std::mt19937_64 rng_shuffle(12345);
        std::shuffle(cached_keys.begin(), cached_keys.end(), rng_shuffle);
        cached_n = num_items;
    }
    return cached_keys;
}

class ScalableFixture : public benchmark::Fixture
{
public:
    size_t num_items_ = 0;
    const uint64_t *absent_keys_ = nullptr;
    std::unique_ptr<amq::ScalableBloomFilter> filter_;

    void SetUp(const ::benchmark::State &state) override
    {
        num_items_ = static_cast<size_t>(state.range(0));
        assert(num_items_ > 0 && num_items_ <= amq::bench::STANDARD_MAX_ITEMS
               && "Scalable range sizes must be in (0, STANDARD_MAX_ITEMS]");

        const auto &base = amq::bench::get_test_dataset(amq::bench::STANDARD_MAX_ITEMS);
        absent_keys_ = base.absent.data();

        filter_ = std::make_unique<amq::ScalableBloomFilter>(SCALABLE_INITIAL_CAPACITY,
                                                             amq::bench::TARGET_FPR);
        for (size_t i = 0; i < num_items_; ++i)
        {
            filter_->insert(base.present[i]);
        }
    }

    void TearDown(const ::benchmark::State &) override
    {
        filter_.reset();
        absent_keys_ = nullptr;
    }
};

BENCHMARK_DEFINE_F(ScalableFixture, Scalable_LookupHit)
(benchmark::State &state)
{
    const auto &queries = get_scalable_present_shuffled(num_items_);
    amq::bench::run_lookup_loop_n(state, filter_.get(), queries.data(), num_items_, num_items_);
}
BENCHMARK_REGISTER_F(ScalableFixture, Scalable_LookupHit)->Apply(ApplyScalableRange);

BENCHMARK_DEFINE_F(ScalableFixture, Scalable_LookupMiss)
(benchmark::State &state)
{
    amq::bench::run_lookup_loop_n(state, filter_.get(), absent_keys_, num_items_, num_items_);
}
BENCHMARK_REGISTER_F(ScalableFixture, Scalable_LookupMiss)->Apply(ApplyScalableRange);

void BM_ScalableInsert(benchmark::State &state)
{
    const auto num_items = static_cast<size_t>(state.range(0));
    assert(num_items > 0 && num_items <= amq::bench::STANDARD_MAX_ITEMS);
    const auto &base = amq::bench::get_test_dataset(amq::bench::STANDARD_MAX_ITEMS);
    const uint64_t *keys = base.present.data();

    amq::ScalableBloomFilter local_filter(SCALABLE_INITIAL_CAPACITY, amq::bench::TARGET_FPR);

    for (auto _ : state)
    {
        state.PauseTiming();
        local_filter.clear();
        state.ResumeTiming();

        for (size_t i = 0; i < num_items; ++i)
        {
            local_filter.insert(keys[i]);
        }
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(state.iterations())
                            * static_cast<int64_t>(num_items));
    amq::bench::record_filter_counters(state, local_filter, num_items);
}

BENCHMARK(BM_ScalableInsert)->Apply(ApplyScalableRange);

}  // namespace
