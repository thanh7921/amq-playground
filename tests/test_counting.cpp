#include "amq/counting_bloom_filter.hpp"
#include "verify_common.hpp"

int main()
{
    amq::test::verify_basic_amq<amq::CountingBloomFilter>("Counting Bloom Filter", 50'000, 0.01,
                                                          200'000);
    amq::test::verify_deletable_amq<amq::CountingBloomFilter>("Counting Bloom Filter", 50'000, 0.01,
                                                              200'000);
    return 0;
}
