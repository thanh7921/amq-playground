#include "amq/bloom_filter.hpp"
#include "bench_common.hpp"

namespace
{

using amq::bench::AMQFixture;
using amq::bench::ApplyStandardRange;
using amq::bench::BM_Insert;

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupHit, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present_shuffled); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupHit)->Apply(ApplyStandardRange);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Standard_LookupMiss, amq::StandardBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Standard_LookupMiss)->Apply(ApplyStandardRange);

BENCHMARK_TEMPLATE(BM_Insert, amq::StandardBloomFilter)->Apply(ApplyStandardRange);

}  // namespace
