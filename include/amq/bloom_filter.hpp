#pragma once

#include "amq/concept.hpp"
#include "amq/hash.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace amq
{

class StandardBloomFilter
{
public:
    StandardBloomFilter(size_t expected_items, double target_fpr)
    {
        assert(expected_items > 0 && "expected_items must be > 0");
        assert(target_fpr > 0.0 && target_fpr < 1.0 && "target_fpr must be in (0, 1)");

        // Optimal bits: m = - (n * ln(p)) / (ln(2)^2)
        constexpr double ln2 = std::numbers::ln2;
        constexpr double ln2_sq = ln2 * ln2;
        const double m = -static_cast<double>(expected_items) * std::log(target_fpr) / ln2_sq;
        num_bits_ = std::max<size_t>(64, static_cast<size_t>(std::ceil(m)));

        // Optimal hash count: k = (m / n) * ln(2)
        const double k =
            (static_cast<double>(num_bits_) / static_cast<double>(expected_items)) * ln2;
        num_hashes_ = std::max<size_t>(1, static_cast<size_t>(std::round(k)));

        // 64-bit word storage
        const size_t num_words = (num_bits_ + 63) / 64;
        bits_.resize(num_words, 0ULL);
        num_bits_ = num_words * 64;  // align to 64 bits
    }

    void insert(uint64_t key) noexcept { insert_with_hash(HashPair::create(key)); }

    [[nodiscard]] bool contains(uint64_t key) const noexcept
    {
        return contains_with_hash(HashPair::create(key));
    }

    void clear() noexcept { std::fill(bits_.begin(), bits_.end(), 0ULL); }

    [[nodiscard]] size_t size_in_bytes() const noexcept { return bits_.size() * sizeof(uint64_t); }

    [[nodiscard]] size_t num_hashes() const noexcept { return num_hashes_; }

    [[nodiscard]] size_t num_bits() const noexcept { return num_bits_; }

private:
    // need these to make being wrap by scalable and dynamic BF easier
    friend class ScalableBloomFilter;
    friend class DynamicBloomFilter;

    void insert_with_hash(HashPair hashes) noexcept
    {
        for (size_t i = 0; i < num_hashes_; ++i)
        {
            const size_t bit_idx = fast_range64(hashes.nth_hash(i), num_bits_);
            bits_[bit_idx >> 6] |= (1ULL << (bit_idx & 63));
        }
    }

    [[nodiscard]] bool contains_with_hash(HashPair hashes) const noexcept
    {
        for (size_t i = 0; i < num_hashes_; ++i)
        {
            const size_t bit_idx = fast_range64(hashes.nth_hash(i), num_bits_);
            if (!(bits_[bit_idx >> 6] & (1ULL << (bit_idx & 63))))
            {
                return false;  // Early exit on first unset bit
            }
        }
        return true;
    }

    size_t num_bits_;
    size_t num_hashes_;
    std::vector<uint64_t> bits_;
};

// Compile-time assertion that StandardBloomFilter satisfies the concept
static_assert(AMQFilter<StandardBloomFilter>);

}  // namespace amq
