#pragma once

#include "amq/bloom_filter.hpp"
#include "amq/concept.hpp"
#include "amq/hash.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace amq
{

// Dynamic Bloom Filter (Guo et al., INFOCOM 2006 / IEEE TKDE 2010).
// Scales dynamically by appending homogeneous StandardBloomFilter slices
// of fixed capacity c and fixed per-slice FPR p_0.
// After s slices, overall FPR scales as ~ 1 - (1 - p_0)^s and lookups are O(s).
class DynamicBloomFilter
{
public:
    DynamicBloomFilter(size_t slice_capacity, double slice_fpr)
        : slice_capacity_(slice_capacity), slice_fpr_(slice_fpr), total_capacity_(slice_capacity)
    {
        assert(slice_capacity > 0 && "slice_capacity must be > 0");
        assert(slice_fpr > 0.0 && slice_fpr < 1.0 && "slice_fpr must be in (0, 1)");

        slices_.emplace_back(slice_capacity_, slice_fpr_);
    }

    void insert(uint64_t key)
    {
        if (active_count_ >= slice_capacity_)
        {
            add_slice();
        }
        slices_.back().insert(key);
        ++active_count_;
        ++total_items_;
    }

    // Probes slices oldest-to-newest (full slices first, partial tail slice last).
    [[nodiscard]] bool contains(uint64_t key) const noexcept
    {
        const HashPair hashes = HashPair::create(key);
        for (const auto &slice : slices_)
        {
            if (slice.contains_with_hash(hashes))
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
        total_capacity_ = slice_capacity_;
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

    [[nodiscard]] size_t slice_capacity() const noexcept { return slice_capacity_; }

    [[nodiscard]] size_t total_capacity() const noexcept { return total_capacity_; }

    [[nodiscard]] size_t total_items() const noexcept { return total_items_; }

    [[nodiscard]] double slice_fpr() const noexcept { return slice_fpr_; }

private:
    void add_slice()
    {
        slices_.emplace_back(slice_capacity_, slice_fpr_);
        active_count_ = 0;
        total_capacity_ = (total_capacity_ > std::numeric_limits<size_t>::max() - slice_capacity_)
                              ? std::numeric_limits<size_t>::max()
                              : total_capacity_ + slice_capacity_;
    }

    size_t slice_capacity_;
    double slice_fpr_;
    size_t total_capacity_;
    size_t active_count_ = 0;
    size_t total_items_ = 0;
    std::vector<StandardBloomFilter> slices_;
};

static_assert(AMQFilter<DynamicBloomFilter>);

}  // namespace amq
