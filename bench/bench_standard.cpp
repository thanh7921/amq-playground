#include "amq/bloom_filter.hpp"
#include "bench_common.hpp"

namespace
{

using amq::bench::AMQFixture;
using amq::bench::BM_Insert;

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupHit, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupHit)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupMiss, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupMiss)->RangeMultiplier(8)->Range(4096, 1 << 23);

BENCHMARK_TEMPLATE(BM_Insert, amq::StandardBloomFilter)->RangeMultiplier(8)->Range(4096, 1 << 23);

}  // namespace
