#include "amq/blocked_bloom_filter.hpp"
#include "bench_common.hpp"

namespace
{

using amq::bench::AMQFixture;
using amq::bench::BM_Insert;

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Blocked_LookupHit, amq::BlockedBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(AMQFixture, Blocked_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Blocked_LookupMiss, amq::BlockedBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Blocked_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE(BM_Insert, amq::BlockedBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);

}  // namespace
