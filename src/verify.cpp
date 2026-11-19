#include "amq/bloom_filter.hpp"
#include "amq/concept.hpp"
#include "amq/counting_bloom_filter.hpp"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <string_view>
#include <vector>

template <amq::AMQFilter Filter>
void verify_basic_amq(std::string_view name, size_t num_items, double target_fpr,
                      size_t test_queries)
{
    std::cout << "========================================\n";
    std::cout << "  " << name << " Verification\n";
    std::cout << "========================================\n";
    std::cout << "Target Items: " << num_items << " | Target FPR: " << target_fpr * 100.0 << "%\n";

    Filter filter(num_items, target_fpr);

    const size_t allocated_bytes = filter.size_in_bytes();
    std::cout << "Allocated Memory: " << allocated_bytes << " bytes ("
              << (static_cast<double>(allocated_bytes) * 8.0) / static_cast<double>(num_items)
              << " bits/item)\n";
    std::cout << "Computed Hashes (k): " << filter.num_hashes() << "\n\n";

    // 1. Generate keys
    std::mt19937_64 rng(1337);
    std::vector<uint64_t> inserted_keys;
    inserted_keys.reserve(num_items);
    for (size_t i = 0; i < num_items; ++i)
    {
        inserted_keys.push_back(rng());
    }

    // 2. Insert items
    for (uint64_t key : inserted_keys)
    {
        filter.insert(key);
    }

    // 3. Test False Negatives (Must strictly be 0)
    for (uint64_t key : inserted_keys)
    {
        if (!filter.contains(key))
        {
            std::cerr << "[FAIL] False negative detected in " << name << " for key: " << key
                      << "!\n";
            std::exit(1);
        }
    }
    std::cout << "[PASS] 0 False Negatives detected across " << num_items << " inserted keys.\n";

    // 4. Test Empirical False Positives
    std::mt19937_64 rng_disjoint(9999);
    size_t false_positives = 0;
    for (size_t i = 0; i < test_queries; ++i)
    {
        if (filter.contains(rng_disjoint()))
        {
            false_positives++;
        }
    }

    const double empirical_fpr =
        static_cast<double>(false_positives) / static_cast<double>(test_queries);
    std::cout << "[INFO] Tested " << test_queries << " negative queries.\n";
    std::cout << "[INFO] Empirical FPR: " << std::fixed << std::setprecision(4)
              << (empirical_fpr * 100.0) << "% (False Positives: " << false_positives << ")\n";

    if (empirical_fpr > target_fpr * 1.5)
    {
        std::cerr << "[WARN] Empirical FPR is higher than theoretical tolerance!\n";
    }
    else
    {
        std::cout << "[PASS] Empirical FPR matches expected probability model.\n";
    }

    // 5. Test clear() resets state cleanly without freeing backing storage
    filter.clear();
    if (filter.size_in_bytes() != allocated_bytes)
    {
        std::cerr << "[FAIL] size_in_bytes() changed after clear() in " << name << "!\n";
        std::exit(1);
    }
    for (uint64_t key : inserted_keys)
    {
        if (filter.contains(key))
        {
            std::cerr << "[FAIL] Stale key found after clear() in " << name << "!\n";
            std::exit(1);
        }
    }

    // Confirm filter remains usable after clear()
    filter.insert(inserted_keys.front());
    if (!filter.contains(inserted_keys.front()))
    {
        std::cerr << "[FAIL] Re-insertion failed after clear() in " << name << "!\n";
        std::exit(1);
    }
    std::cout << "[PASS] clear() and re-insertion verified.\n\n";
}

template <amq::DeletableAMQFilter Filter>
void verify_deletable_amq(std::string_view name, size_t num_items, double target_fpr,
                          size_t test_queries)
{
    std::cout << "========================================\n";
    std::cout << "  " << name << " Deletion Verification\n";
    std::cout << "========================================\n";

    Filter filter(num_items, target_fpr);

    std::mt19937_64 rng(777);
    std::vector<uint64_t> keys(num_items);
    for (auto &key : keys)
    {
        key = rng();
    }

    for (uint64_t key : keys)
    {
        filter.insert(key);
    }

    // 1. Delete first half of the items
    const size_t delete_count = num_items / 2;
    for (size_t i = 0; i < delete_count; ++i)
    {
        if (!filter.remove(keys[i]))
        {
            std::cerr << "[FAIL] Removal reported false on known-inserted key!\n";
            std::exit(1);
        }
    }
    std::cout << "[PASS] Successfully executed remove() on " << delete_count << " keys.\n";

    // 2. Collateral damage check: untouched keys MUST still be present
    for (size_t i = delete_count; i < num_items; ++i)
    {
        if (!filter.contains(keys[i]))
        {
            std::cerr << "[FAIL] Collateral damage! Untouched key went missing: " << keys[i]
                      << "!\n";
            std::exit(1);
        }
    }
    std::cout << "[PASS] Untouched keys remain safely intact.\n";

    // 3. Check ghost presence (deleted items still testing true due to collisions)
    size_t ghosts = 0;
    for (size_t i = 0; i < delete_count; ++i)
    {
        if (filter.contains(keys[i]))
        {
            ghosts++;
        }
    }
    std::cout << "[INFO] Deleted keys still reporting true (residual collisions): " << ghosts
              << " / " << delete_count << " (" << std::fixed << std::setprecision(4)
              << (static_cast<double>(ghosts) / static_cast<double>(delete_count)) * 100.0
              << "%)\n";

    // 4. Empirical FPR on disjoint keys after deletions
    std::mt19937_64 rng_disjoint(4321);
    size_t false_positives = 0;
    uint64_t definite_absent_key = 0;
    bool found_absent_key = false;

    for (size_t i = 0; i < test_queries; ++i)
    {
        const uint64_t query_key = rng_disjoint();
        if (filter.contains(query_key))
        {
            false_positives++;
        }
        else if (!found_absent_key)
        {
            definite_absent_key = query_key;
            found_absent_key = true;
        }
    }

    const double empirical_fpr =
        static_cast<double>(false_positives) / static_cast<double>(test_queries);
    std::cout << "[INFO] Empirical FPR after deletions: " << (empirical_fpr * 100.0)
              << "% (False Positives: " << false_positives << ")\n";

    // 5. Removing an absent key must return false
    if (found_absent_key && filter.remove(definite_absent_key))
    {
        std::cerr << "[FAIL] remove() returned true on an absent key!\n";
        std::exit(1);
    }

    // 6. Duplicate insertions + counter saturation edge cases
    filter.clear();
    constexpr uint64_t dup_key = 0xDEADBEEFCAFEBABEULL;
    filter.insert(dup_key);
    filter.insert(dup_key);
    if (!filter.remove(dup_key) || !filter.contains(dup_key))
    {
        std::cerr << "[FAIL] Duplicate-insert + single-remove failed!\n";
        std::exit(1);
    }
    if (!filter.remove(dup_key))
    {
        std::cerr << "[FAIL] Second remove() on duplicate key failed!\n";
        std::exit(1);
    }

    constexpr uint64_t sat_key = 0x0123456789ABCDEFULL;
    for (int i = 0; i < 20; ++i)
    {
        filter.insert(sat_key);
    }
    if (!filter.remove(sat_key) || !filter.contains(sat_key))
    {
        std::cerr << "[FAIL] Sticky counter saturation invariant violated!\n";
        std::exit(1);
    }
    std::cout << "[PASS] Duplicate insertion, absent removal, and saturation checks passed.\n\n";
}

int main()
{
    verify_basic_amq<amq::StandardBloomFilter>("Standard Bloom Filter", 100'000, 0.01, 500'000);
    verify_basic_amq<amq::CountingBloomFilter>("Counting Bloom Filter", 50'000, 0.01, 200'000);
    verify_deletable_amq<amq::CountingBloomFilter>("Counting Bloom Filter", 50'000, 0.01, 200'000);

    std::cout << "All AMQ verification checks passed successfully!\n";
    return 0;
}
