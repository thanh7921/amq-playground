#include "amq/counting_bloom_filter.hpp"
#include "bench_common.hpp"

namespace
{

using amq::bench::AMQFixture;
using amq::bench::BM_Insert;
using amq::bench::BM_Remove;

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupHit, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupMiss, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE(BM_Insert, amq::CountingBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);
BENCHMARK_TEMPLATE(BM_Remove, amq::CountingBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);

}  // namespace
