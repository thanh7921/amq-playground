#include "amq/counting_bloom_filter.hpp"
#include "bench_common.hpp"

namespace
{

using amq::bench::AMQFixture;
using amq::bench::ApplyStandardRange;
using amq::bench::BM_Insert;
using amq::bench::BM_Remove;

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupHit, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->present_shuffled); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupHit)->Apply(ApplyStandardRange);

BENCHMARK_TEMPLATE_DEFINE_F(AMQFixture, Counting_LookupMiss, amq::CountingBloomFilter)
(benchmark::State &state) { run_lookup(state, dataset_->absent); }
BENCHMARK_REGISTER_F(AMQFixture, Counting_LookupMiss)->Apply(ApplyStandardRange);

BENCHMARK_TEMPLATE(BM_Insert, amq::CountingBloomFilter)->Apply(ApplyStandardRange);
BENCHMARK_TEMPLATE(BM_Remove, amq::CountingBloomFilter)->Apply(ApplyStandardRange);

}  // namespace
