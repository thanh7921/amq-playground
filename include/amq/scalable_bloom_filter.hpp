#pragma once

#include "amq/bloom_filter.hpp"
#include "amq/concept.hpp"
#include "amq/hash.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace amq
{

// Scalable Bloom Filter (Almeida et al., Information Processing Letters 2007).
// Maintains overall FPR <= target_fpr under unbounded growth via geometric
// capacity expansion (n_i = n_0 * s^i) and FPR tightening (p_i = P * (1 - r) * r^i).
class ScalableBloomFilter
{
public:
    static constexpr double DEFAULT_TIGHTENING_RATIO = 0.85;
    static constexpr size_t DEFAULT_GROWTH_FACTOR = 2;

    ScalableBloomFilter(size_t initial_capacity, double target_fpr,
                        double tightening_ratio = DEFAULT_TIGHTENING_RATIO,
                        size_t growth_factor = DEFAULT_GROWTH_FACTOR)
        : initial_capacity_(initial_capacity), target_fpr_(target_fpr),
          tightening_ratio_(tightening_ratio), growth_factor_(growth_factor),
          base_slice_fpr_(
              std::max(target_fpr * (1.0 - tightening_ratio), std::numeric_limits<double>::min())),
          active_capacity_(initial_capacity), total_capacity_(initial_capacity)
    {
        assert(initial_capacity > 0 && "initial_capacity must be > 0");
        assert(target_fpr > 0.0 && target_fpr < 1.0 && "target_fpr must be in (0, 1)");
        assert(tightening_ratio > 0.0 && tightening_ratio < 1.0
               && "tightening_ratio must be in (0, 1)");
        assert(growth_factor >= 2 && "growth_factor must be >= 2");

        slices_.emplace_back(initial_capacity_, base_slice_fpr_);
    }

    // Inserts directly into the active slice (O(k) without cross-slice pre-check).
    // Duplicate insertions count against the active slice's capacity.
    void insert(uint64_t key)
    {
        if (active_count_ >= active_capacity_)
        {
            add_slice();
        }
        slices_.back().insert(key);
        ++active_count_;
        ++total_items_;
    }

    // Probes slices newest-to-oldest (largest capacity first) for early hit exit.
    [[nodiscard]] bool contains(uint64_t key) const noexcept
    {
        const HashPair hashes = HashPair::create(key);
        for (auto it = slices_.rbegin(); it != slices_.rend(); ++it)
        {
            if (it->contains_with_hash(hashes))
            {
                return true;
            }
        }
        return false;
    }

    // Resets back to the initial single empty slice, keeping slice 0's backing buffer.
    void clear() noexcept
    {
        if (slices_.size() > 1)
        {
            slices_.erase(slices_.begin() + 1, slices_.end());
        }
        slices_.front().clear();
        active_capacity_ = initial_capacity_;
        total_capacity_ = initial_capacity_;
        active_count_ = 0;
        total_items_ = 0;
    }

    [[nodiscard]] size_t size_in_bytes() const noexcept
    {
        size_t total = 0;
        for (const auto &slice : slices_)
        {
            total += slice.size_in_bytes();
        }
        return total;
    }

    [[nodiscard]] size_t num_bits() const noexcept
    {
        size_t total = 0;
        for (const auto &slice : slices_)
        {
            total += slice.num_bits();
        }
        return total;
    }

    [[nodiscard]] size_t num_slices() const noexcept { return slices_.size(); }

    [[nodiscard]] size_t initial_capacity() const noexcept { return initial_capacity_; }

    [[nodiscard]] size_t current_capacity() const noexcept { return active_capacity_; }

    [[nodiscard]] size_t total_capacity() const noexcept { return total_capacity_; }

    [[nodiscard]] size_t total_items() const noexcept { return total_items_; }

    [[nodiscard]] double target_fpr() const noexcept { return target_fpr_; }

    [[nodiscard]] double tightening_ratio() const noexcept { return tightening_ratio_; }

    [[nodiscard]] size_t growth_factor() const noexcept { return growth_factor_; }

private:
    void add_slice()
    {
        const size_t next_capacity =
            (active_capacity_ > std::numeric_limits<size_t>::max() / growth_factor_)
                ? std::numeric_limits<size_t>::max()
                : active_capacity_ * growth_factor_;

        const double next_fpr = std::max(
            base_slice_fpr_ * std::pow(tightening_ratio_, static_cast<double>(slices_.size())),
            std::numeric_limits<double>::min());

        slices_.emplace_back(next_capacity, next_fpr);
        active_capacity_ = next_capacity;
        active_count_ = 0;

        total_capacity_ = (total_capacity_ > std::numeric_limits<size_t>::max() - next_capacity)
                              ? std::numeric_limits<size_t>::max()
                              : total_capacity_ + next_capacity;
    }

    size_t initial_capacity_;
    double target_fpr_;
    double tightening_ratio_;
    size_t growth_factor_;
    double base_slice_fpr_;
    size_t active_capacity_;
    size_t total_capacity_;
    size_t active_count_ = 0;
    size_t total_items_ = 0;
    std::vector<StandardBloomFilter> slices_;
};

static_assert(AMQFilter<ScalableBloomFilter>);

}  // namespace amq
