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

struct TestDataset
{
    std::vector<uint64_t> present;
    std::vector<uint64_t> absent;
};

// Shared dataset cache across all benchmark translation units
const TestDataset &get_test_dataset(size_t num_items);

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
}

}  // namespace amq::bench
