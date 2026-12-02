#include "amq/blocked_bloom_filter.hpp"
#include "verify_common.hpp"

int main()
{
    amq::test::verify_basic_amq<amq::BlockedBloomFilter>("Blocked Bloom Filter", 100'000, 0.01,
                                                         500'000);
    amq::test::verify_basic_amq<amq::BlockedBloomFilter>("Blocked Bloom Filter (Low FPR)", 100'000,
                                                         0.001, 1'000'000);
    amq::test::verify_basic_amq<amq::BlockedBloomFilter>("Blocked Bloom Filter (Single Block)", 10,
                                                         0.01, 50'000);
    return 0;
}
