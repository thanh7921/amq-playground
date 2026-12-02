#include "bench_common.hpp"

#include <random>
#include <unordered_map>

namespace amq::bench
{

const TestDataset &get_test_dataset(size_t num_items)
{
    static std::unordered_map<size_t, TestDataset> cache;
    auto [it, inserted] = cache.try_emplace(num_items);
    if (inserted)
    {
        it->second.present.reserve(num_items);
        it->second.absent.reserve(num_items);

        std::mt19937_64 rng_present(42);
        std::mt19937_64 rng_absent(99);
        for (size_t i = 0; i < num_items; ++i)
        {
            it->second.present.push_back(rng_present());
            it->second.absent.push_back(rng_absent());
        }
    }
    return it->second;
}

}  // namespace amq::bench
