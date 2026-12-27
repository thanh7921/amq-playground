#pragma once

#include "amq/concept.hpp"

#include <benchmark/benchmark.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace amq::bench
{

inline constexpr double TARGET_FPR = 0.01;
inline constexpr size_t STANDARD_MIN_ITEMS = 1ULL << 12;  // 4,096
inline constexpr size_t STANDARD_MAX_ITEMS = 1ULL
                                             << 24;      // 16,777,216 (deep into DRAM on 3 MiB LLC)
inline constexpr size_t DYNAMIC_MAX_ITEMS = 1ULL << 18;  // 262,144 (64 slices @ 4,096/slice)

struct TestDataset
{
    std::vector<uint64_t> present;
    std::vector<uint64_t> present_shuffled;  // Breaks slice locality for LookupHit
    std::vector<uint64_t> absent;
};

// Shared dataset cache across all benchmark translation units
const TestDataset &get_test_dataset(size_t num_items);

// Patch C: dense power-of-two ranges capturing L1d -> L2 -> L3 (3 MiB) -> DRAM
inline void ApplyStandardRange(benchmark::Benchmark *b)
{
    b->RangeMultiplier(2)->Range(static_cast<int64_t>(STANDARD_MIN_ITEMS),
                                 static_cast<int64_t>(STANDARD_MAX_ITEMS));
}

inline void ApplyDynamicRange(benchmark::Benchmark *b)
{
    b->RangeMultiplier(2)->Range(static_cast<int64_t>(STANDARD_MIN_ITEMS),
                                 static_cast<int64_t>(DYNAMIC_MAX_ITEMS));
}

// Patch B: shared metadata counter exporter
template <amq::AMQFilter Filter>
void record_filter_counters(benchmark::State &state, const Filter &filter, size_t num_items)
{
    const auto bytes = static_cast<double>(filter.size_in_bytes());
    state.counters["bytes"] = bytes;
    state.counters["bits_per_item"] = (bytes * 8.0) / static_cast<double>(num_items);
    if constexpr (requires { filter.num_hashes(); })
    {
        state.counters["k"] = static_cast<double>(filter.num_hashes());
    }
    if constexpr (requires { filter.num_slices(); })
    {
        state.counters["slices"] = static_cast<double>(filter.num_slices());
    }
}

// Shared lookup loop used by AMQFixture, DynamicFixture
template <amq::AMQFilter Filter>
void run_lookup_loop(benchmark::State &state, const Filter *filter,
                     const std::vector<uint64_t> &queries, size_t index_mask, size_t num_items)
{
    // Hoist into locals so DoNotOptimize's memory clobber doesn't reload fixture fields
    const uint64_t *keys = queries.data();
    size_t i = 0;
    for (auto _ : state)
    {
        bool found = filter->contains(keys[i & index_mask]);
        benchmark::DoNotOptimize(found);
        ++i;
    }
    state.SetItemsProcessed(state.iterations());
    record_filter_counters(state, *filter, num_items);
}

// Lookup loop for non-power-of-2 cardinalities (avoids integer division via predicted wrap).
template <amq::AMQFilter Filter>
void run_lookup_loop_n(benchmark::State &state, const Filter *filter, const uint64_t *keys,
                       size_t query_count, size_t num_items)
{
    assert(query_count > 0);
    size_t i = 0;
    for (auto _ : state)
    {
        bool found = filter->contains(keys[i]);
        benchmark::DoNotOptimize(found);
        if (++i == query_count)
        {
            i = 0;
        }
    }
    state.SetItemsProcessed(state.iterations());
    record_filter_counters(state, *filter, num_items);
}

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
        run_lookup_loop(state, filter_.get(), queries, index_mask_, num_items_);
    }
};

template <amq::AMQFilter Filter>
void BM_Insert(benchmark::State &state)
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
    record_filter_counters(state, local_filter, num_items);
}

template <amq::DeletableAMQFilter Filter>
void BM_Remove(benchmark::State &state)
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
    record_filter_counters(state, local_filter, num_items);
}

}  // namespace amq::bench
