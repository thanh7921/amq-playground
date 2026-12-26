#include "amq/dynamic_bloom_filter.hpp"
#include "verify_common.hpp"

#include <cmath>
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

void verify_dynamic_growth(std::string_view name, std::size_t slice_capacity,
                           std::size_t total_items, double slice_fpr, std::size_t test_queries,
                           std::size_t expected_slices)
{
    std::cout << "========================================\n";
    std::cout << "  " << name << "\n";
    std::cout << "========================================\n";
    std::cout << "Slice Cap: " << slice_capacity << " | Slice FPR: " << slice_fpr * 100.0
              << "% | Total Items: " << total_items << "\n";

    amq::DynamicBloomFilter filter(slice_capacity, slice_fpr);
    const std::size_t initial_bytes = filter.size_in_bytes();

    std::mt19937_64 rng(202605);
    std::vector<std::uint64_t> keys;
    keys.reserve(total_items);
    for (std::size_t i = 0; i < total_items; ++i)
    {
        keys.push_back(rng());
    }

    // Verify exact boundary on the first slice
    for (std::size_t i = 0; i < slice_capacity; ++i)
    {
        filter.insert(keys[i]);
    }
    if (filter.num_slices() != 1)
    {
        std::cerr << "[FAIL] Expected 1 slice at slice_capacity, got " << filter.num_slices()
                  << "!\n";
        std::exit(1);
    }
    filter.insert(keys[slice_capacity]);
    if (filter.num_slices() != 2)
    {
        std::cerr << "[FAIL] Expected 2 slices at slice_capacity + 1, got " << filter.num_slices()
                  << "!\n";
        std::exit(1);
    }

    for (std::size_t i = slice_capacity + 1; i < total_items; ++i)
    {
        filter.insert(keys[i]);
    }

    if (filter.num_slices() != expected_slices || filter.total_items() != total_items
        || filter.total_capacity() != expected_slices * slice_capacity)
    {
        std::cerr << "[FAIL] Unexpected layout after growth: slices=" << filter.num_slices()
                  << " (expected " << expected_slices << "), items=" << filter.total_items()
                  << ", cap=" << filter.total_capacity() << "!\n";
        std::exit(1);
    }

    const std::size_t grown_bytes = filter.size_in_bytes();
    std::cout << "Expanded to " << filter.num_slices()
              << " slices | Total Capacity: " << filter.total_capacity()
              << " | Memory: " << grown_bytes << " bytes (" << std::fixed << std::setprecision(2)
              << (static_cast<double>(grown_bytes) * 8.0) / static_cast<double>(total_items)
              << " bits/item)\n";

    // Zero false negatives across all slices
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

    // Check empirical FPR against Guo et al.'s theoretical model: 1 - (1 - p_0)^s
    std::mt19937_64 rng_disjoint(77777);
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
    const double theoretical_fpr =
        1.0 - std::pow(1.0 - slice_fpr, static_cast<double>(filter.num_slices()));

    std::cout << "[INFO] Empirical FPR after " << filter.num_slices() << " slices: " << std::fixed
              << std::setprecision(4) << (empirical_fpr * 100.0)
              << "% | Theoretical 1-(1-p0)^s: " << (theoretical_fpr * 100.0) << "%\n";

    if (empirical_fpr < theoretical_fpr * 0.7 || empirical_fpr > theoretical_fpr * 1.3)
    {
        std::cerr << "[FAIL] Empirical FPR deviated unexpectedly from Guo et al. model!\n";
        std::exit(1);
    }
    std::cout << "[PASS] Empirical FPR matches theoretical 1 - (1 - p0)^s curve.\n";

    // clear() must reset back to 1 slice cleanly
    filter.clear();
    if (filter.num_slices() != 1 || filter.total_items() != 0
        || filter.total_capacity() != slice_capacity || filter.size_in_bytes() != initial_bytes)
    {
        std::cerr << "[FAIL] clear() did not reset DynamicBloomFilter to initial 1-slice state!\n";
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
    for (std::size_t i = 0; i < slice_capacity * 2 + 1; ++i)
    {
        filter.insert(keys[i]);
    }
    if (filter.num_slices() != 3 || !filter.contains(keys.front())
        || !filter.contains(keys[slice_capacity * 2]))
    {
        std::cerr << "[FAIL] Re-growth after clear() failed!\n";
        std::exit(1);
    }
    std::cout << "[PASS] clear() and subsequent re-growth verified.\n\n";
}

}  // namespace

int main()
{
    amq::test::verify_basic_amq<amq::DynamicBloomFilter>("Dynamic Bloom Filter (1-Slice Baseline)",
                                                         100'000, 0.01, 500'000);

    // 10 slices * 1,000 items @ 1% per-slice FPR -> ~9.56% overall theoretical FPR
    verify_dynamic_growth("Dynamic Bloom Filter (10x Growth, p0=0.01)", 1'000, 10'000, 0.01,
                          500'000, 10);

    // 20 slices * 2,000 items @ 0.1% per-slice FPR -> ~1.98% overall theoretical FPR
    verify_dynamic_growth("Dynamic Bloom Filter (20x Growth, p0=0.001)", 2'000, 40'000, 0.001,
                          500'000, 20);

    return 0;
}
