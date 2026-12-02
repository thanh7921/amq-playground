#include "amq/scalable_bloom_filter.hpp"
#include "verify_common.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <string_view>
#include <vector>

namespace
{

void verify_scalable_growth(std::string_view name, std::size_t initial_capacity,
                            std::size_t total_items, double target_fpr, double tightening_ratio,
                            std::size_t growth_factor, std::size_t test_queries,
                            std::size_t expected_slices)
{
    std::cout << "========================================\n";
    std::cout << "  " << name << "\n";
    std::cout << "========================================\n";
    std::cout << "Initial Cap: " << initial_capacity << " | Growth Factor: " << growth_factor
              << " | Tightening Ratio: " << tightening_ratio << "\n";
    std::cout << "Total Items: " << total_items << " | Target FPR Bound: " << target_fpr * 100.0
              << "%\n";

    amq::ScalableBloomFilter filter(initial_capacity, target_fpr, tightening_ratio, growth_factor);
    const std::size_t initial_bytes = filter.size_in_bytes();

    std::mt19937_64 rng(202604);
    std::vector<std::uint64_t> keys;
    keys.reserve(total_items);
    for (std::size_t i = 0; i < total_items; ++i)
    {
        keys.push_back(rng());
    }

    // Verify exact slice transition boundary on the first slice
    for (std::size_t i = 0; i < initial_capacity; ++i)
    {
        filter.insert(keys[i]);
    }
    if (filter.num_slices() != 1)
    {
        std::cerr << "[FAIL] Expected 1 slice at initial capacity, got " << filter.num_slices()
                  << "!\n";
        std::exit(1);
    }
    filter.insert(keys[initial_capacity]);
    if (filter.num_slices() != 2)
    {
        std::cerr << "[FAIL] Expected slice expansion to 2 at capacity + 1, got "
                  << filter.num_slices() << "!\n";
        std::exit(1);
    }

    for (std::size_t i = initial_capacity + 1; i < total_items; ++i)
    {
        filter.insert(keys[i]);
    }

    if (filter.num_slices() != expected_slices || filter.total_items() != total_items)
    {
        std::cerr << "[FAIL] Unexpected slice count or item count: slices=" << filter.num_slices()
                  << " (expected " << expected_slices << "), items=" << filter.total_items()
                  << "!\n";
        std::exit(1);
    }

    const std::size_t grown_bytes = filter.size_in_bytes();
    std::cout << "Expanded to " << filter.num_slices()
              << " slices | Total Capacity: " << filter.total_capacity()
              << " | Memory: " << grown_bytes << " bytes (" << std::fixed << std::setprecision(2)
              << (static_cast<double>(grown_bytes) * 8.0) / static_cast<double>(total_items)
              << " bits/item)\n";

    // Zero false negatives across every slice
    for (std::uint64_t key : keys)
    {
        if (!filter.contains(key))
        {
            std::cerr << "[FAIL] False negative detected after growth for key: " << key << "!\n";
            std::exit(1);
        }
    }
    std::cout << "[PASS] 0 False Negatives across " << total_items << " keys and "
              << filter.num_slices() << " slices.\n";

    // Empirical FPR must remain bounded by target_fpr
    std::mt19937_64 rng_disjoint(88888);
    std::size_t false_positives = 0;
    for (std::size_t i = 0; i < test_queries; ++i)
    {
        if (filter.contains(rng_disjoint()))
        {
            ++false_positives;
        }
    }

    const double empirical_fpr =
        static_cast<double>(false_positives) / static_cast<double>(test_queries);
    std::cout << "[INFO] Empirical FPR after " << filter.num_slices() << " slices: " << std::fixed
              << std::setprecision(4) << (empirical_fpr * 100.0)
              << "% (False Positives: " << false_positives << " / " << test_queries << ")\n";

    if (empirical_fpr > target_fpr * 1.2)
    {
        std::cerr << "[FAIL] Empirical FPR exceeded target bound (" << target_fpr * 100.0
                  << "%)!\n";
        std::exit(1);
    }
    std::cout << "[PASS] Empirical FPR satisfies asymptotic bound <= " << target_fpr * 100.0
              << "%.\n";

    // clear() must shrink back to 1 slice cleanly
    filter.clear();
    if (filter.num_slices() != 1 || filter.total_items() != 0
        || filter.size_in_bytes() != initial_bytes)
    {
        std::cerr << "[FAIL] clear() did not reset ScalableBloomFilter to initial 1-slice state!\n";
        std::exit(1);
    }
    for (std::uint64_t key : keys)
    {
        if (filter.contains(key))
        {
            std::cerr << "[FAIL] Stale key found after clear()!\n";
            std::exit(1);
        }
    }

    // Re-growth cycle after clear()
    for (std::size_t i = 0; i < initial_capacity * 3; ++i)
    {
        filter.insert(keys[i]);
    }
    if (filter.num_slices() != 2 || !filter.contains(keys.front())
        || !filter.contains(keys[initial_capacity * 3 - 1]))
    {
        std::cerr << "[FAIL] Re-growth after clear() failed!\n";
        std::exit(1);
    }
    std::cout << "[PASS] clear() and subsequent re-growth verified.\n\n";
}

}  // namespace

int main()
{
    amq::test::verify_basic_amq<amq::ScalableBloomFilter>(
        "Scalable Bloom Filter (1-Slice Baseline)", 100'000, 0.01, 500'000);

    // 1,000 * (2^8 - 1) = 255,000 capacity -> 8 slices for 200,000 items
    verify_scalable_growth("Scalable Bloom Filter (200x Growth, r=0.85, s=2)", 1'000, 200'000, 0.01,
                           0.85, 2, 1'000'000, 8);

    // 512 * (4^5 - 1) / 3 = 174,592 capacity -> 5 slices for 50,000 items
    verify_scalable_growth("Scalable Bloom Filter (Custom r=0.5, s=4)", 512, 50'000, 0.005, 0.5, 4,
                           500'000, 5);

    return 0;
}
