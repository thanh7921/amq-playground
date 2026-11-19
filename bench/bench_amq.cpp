#include "amq/bloom_filter.hpp"
#include "amq/concept.hpp"
#include "amq/counting_bloom_filter.hpp"

#include <benchmark/benchmark.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

namespace
{

constexpr double TARGET_FPR = 0.01;

struct TestDataset
{
    std::vector<uint64_t> present;
    std::vector<uint64_t> absent;
};

// Cache generated key vectors per size so multiple benchmarks don't re-run RNG setup
const TestDataset &get_test_dataset(size_t num_items)
{
    static std::unordered_map<size_t, TestDataset> cache;
    auto [it, inserted] = cache.try_emplace(num_items);
    if (inserted)
    {
        it->second.present.reserve(num_items);
        it->second.absent.reserve(num_items);

        std::mt19937_64 rng_present(42);
        std::mt19937_64 rng_absent(99);
        for (size_t i = 0; i < num_items; ++i)
        {
            it->second.present.push_back(rng_present());
            it->second.absent.push_back(rng_absent());
        }
    }
    return it->second;
}

}  // namespace

template <amq::AMQFilter Filter>
class AMQFixture : public benchmark::Fixture
{
public:
    size_t num_items_ = 0;
    size_t index_mask_ = 0;
    const TestDataset *dataset_ = nullptr;
    std::unique_ptr<Filter> filter_;

    void SetUp(const ::benchmark::State &state) override
    {
        num_items_ = static_cast<size_t>(state.range(0));
        assert(num_items_ > 0 && (num_items_ & (num_items_ - 1)) == 0
               && "Range sizes must be powers of 2 for bitmask indexing");

        index_mask_ = num_items_ - 1;
        dataset_ = &get_test_dataset(num_items_);

        filter_ = std::make_unique<Filter>(num_items_, TARGET_FPR);
        for (uint64_t k : dataset_->present)
        {
            filter_->insert(k);
        }
    }

    void TearDown(const ::benchmark::State &) override { filter_.reset(); }

    void run_lookup(benchmark::State &state, const std::vector<uint64_t> &queries) const
    {
        // Hoist into locals so DoNotOptimize's memory clobber doesn't reload fixture fields
        const Filter *f = filter_.get();
        const uint64_t *keys = queries.data();
        const size_t mask = index_mask_;

        size_t i = 0;
        for (auto _ : state)
        {
            bool found = f->contains(keys[i & mask]);
            benchmark::DoNotOptimize(found);
            ++i;
        }
        state.SetItemsProcessed(state.iterations());
    }
};

// --- Lookup Benchmarks (4K to 8M items, spanning L1/L2/L3/DRAM) ---

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupHit, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupMiss, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupHit, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupMiss, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

// --- Batch Insertion & Deletion Benchmarks (reset per iteration to prevent saturation/drain) ---

template <amq::AMQFilter Filter>
static void BM_Insert(benchmark::State &state)
{
    const auto num_items = static_cast<size_t>(state.range(0));
    const auto &dataset = get_test_dataset(num_items);

    Filter local_filter(num_items, TARGET_FPR);

    for (auto _ : state)
    {
        state.PauseTiming();
        local_filter.clear();
        state.ResumeTiming();

        for (uint64_t k : dataset.present)
        {
            local_filter.insert(k);
        }
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(state.iterations())
                            * static_cast<int64_t>(num_items));
}

BENCHMARK_TEMPLATE(BM_Insert, amq::StandardBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);
BENCHMARK_TEMPLATE(BM_Insert, amq::CountingBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);

template <amq::DeletableAMQFilter Filter>
static void BM_Remove(benchmark::State &state)
{
    const auto num_items = static_cast<size_t>(state.range(0));
    const auto &dataset = get_test_dataset(num_items);

    Filter local_filter(num_items, TARGET_FPR);

    for (auto _ : state)
    {
        state.PauseTiming();
        local_filter.clear();
        for (uint64_t k : dataset.present)
        {
            local_filter.insert(k);
        }
        state.ResumeTiming();

        for (uint64_t k : dataset.present)
        {
            bool removed = local_filter.remove(k);
            benchmark::DoNotOptimize(removed);
        }
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(state.iterations())
                            * static_cast<int64_t>(num_items));
}

BENCHMARK_TEMPLATE(BM_Remove, amq::CountingBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_MAIN();
