#include "amq/bloom_filter.hpp"
#include "amq/hash.hpp"
#include "verify_common.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>

namespace
{

void verify_hash_invariants()
{
    constexpr std::array<std::size_t, 7> ranges{1, 2, 7, 64, 511, 512, 100'003};
    std::mt19937_64 rng(2026);

    for (std::size_t i = 0; i < 10'000; ++i)
    {
        const std::uint64_t key = rng();
        const amq::HashPair pair = amq::HashPair::create(key);
        const amq::HashTrio trio = amq::HashTrio::create(key);

        if ((pair.h2 & 1ULL) != 1ULL || (trio.h3 & 1ULL) != 1ULL)
        {
            std::cerr << "[FAIL] Kirsch-Mitzenmacher step hash must be odd!\n";
            std::exit(1);
        }

        for (std::size_t range : ranges)
        {
            if (amq::fast_range64(pair.nth_hash(i % 16), range) >= range)
            {
                std::cerr << "[FAIL] fast_range64 out of bounds for range " << range << "!\n";
                std::exit(1);
            }
        }
    }
    std::cout << "[PASS] Hash invariants and fast_range64 bounds verified.\n\n";
}

}  // namespace

int main()
{
    verify_hash_invariants();
    amq::test::verify_basic_amq<amq::StandardBloomFilter>("Standard Bloom Filter", 100'000, 0.01,
                                                          500'000);
    return 0;
}
