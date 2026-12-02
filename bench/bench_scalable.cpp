#include "amq/scalable_bloom_filter.hpp"
#include "bench_common.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace
{

constexpr size_t SCALABLE_INITIAL_CAPACITY = 4096;

class ScalableFixture : public benchmark::Fixture
{
public:
    size_t num_items_ = 0;
    size_t index_mask_ = 0;
    const amq::bench::TestDataset *dataset_ = nullptr;
    std::unique_ptr<amq::ScalableBloomFilter> filter_;

    void SetUp(const ::benchmark::State &state) override
    {
        num_items_ = static_cast<size_t>(state.range(0));
        assert(num_items_ > 0 && (num_items_ & (num_items_ - 1)) == 0
               && "Range sizes must be powers of 2 for bitmask indexing");

        index_mask_ = num_items_ - 1;
        dataset_ = &amq::bench::get_test_dataset(num_items_);

        filter_ = std::make_unique<amq::ScalableBloomFilter>(SCALABLE_INITIAL_CAPACITY,
                                                             amq::bench::TARGET_FPR);
        for (uint64_t k : dataset_->present)
        {
            filter_->insert(k);
        }
    }

    void TearDown(const ::benchmark::State &) override { filter_.reset(); }

    void run_lookup(benchmark::State &state, const std::vector<uint64_t> &queries) const
    {
        const amq::ScalableBloomFilter *f = filter_.get();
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

BENCHMARK_DEFINE_F(ScalableFixture, Scalable_LookupHit)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(ScalableFixture, Scalable_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_DEFINE_F(ScalableFixture, Scalable_LookupMiss)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(ScalableFixture, Scalable_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

void BM_ScalableInsert(benchmark::State &state)
{
    const auto num_items = static_cast<size_t>(state.range(0));
    const auto &dataset = amq::bench::get_test_dataset(num_items);

    amq::ScalableBloomFilter local_filter(SCALABLE_INITIAL_CAPACITY, amq::bench::TARGET_FPR);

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

BENCHMARK(BM_ScalableInsert)->RangeMultiplier(8)->Range(4096, 1 << 23);

}  // namespace
