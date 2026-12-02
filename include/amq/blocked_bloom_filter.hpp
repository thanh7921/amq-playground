#pragma once

#include "amq/concept.hpp"
#include "amq/hash.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace amq
{

class BlockedBloomFilter
{
public:
    static constexpr size_t BLOCK_BITS = 512;
    static constexpr size_t WORDS_PER_BLOCK = BLOCK_BITS / 64;
    static constexpr size_t MAX_HASHES = 64;

    BlockedBloomFilter(size_t expected_items, double target_fpr)
    {
        assert(expected_items > 0 && "expected_items must be > 0");
        assert(target_fpr > 0.0 && target_fpr < 1.0 && "target_fpr must be in (0, 1)");

        const auto [blocks, hashes] = compute_layout(expected_items, target_fpr);
        num_blocks_ = blocks;
        num_hashes_ = hashes;
        blocks_.resize(num_blocks_);
    }

    void insert(uint64_t key) noexcept
    {
        const HashTrio hashes = HashTrio::create(key);
        Block &block = blocks_[fast_range64(hashes.h1, num_blocks_)];
        for (size_t i = 0; i < num_hashes_; ++i)
        {
            const size_t bit_pos = static_cast<size_t>(hashes.nth_intra_hash(i) & (BLOCK_BITS - 1));
            block.set_bit(bit_pos);
        }
    }

    [[nodiscard]] bool contains(uint64_t key) const noexcept
    {
        const HashTrio hashes = HashTrio::create(key);
        const Block &block = blocks_[fast_range64(hashes.h1, num_blocks_)];
        for (size_t i = 0; i < num_hashes_; ++i)
        {
            const size_t bit_pos = static_cast<size_t>(hashes.nth_intra_hash(i) & (BLOCK_BITS - 1));
            if (!block.test_bit(bit_pos))
            {
                return false;  // Early exit on first unset bit
            }
        }
        return true;
    }

    void clear() noexcept
    {
        for (auto &block : blocks_)
        {
            block.words.fill(0ULL);
        }
    }

    [[nodiscard]] size_t size_in_bytes() const noexcept { return blocks_.size() * sizeof(Block); }

    [[nodiscard]] size_t num_hashes() const noexcept { return num_hashes_; }

    [[nodiscard]] size_t num_bits() const noexcept { return blocks_.size() * BLOCK_BITS; }

    [[nodiscard]] size_t num_blocks() const noexcept { return num_blocks_; }

private:
    struct alignas(64) Block
    {
        std::array<uint64_t, WORDS_PER_BLOCK> words{};

        inline void set_bit(size_t bit_pos) noexcept
        {
            words[bit_pos >> 6] |= (1ULL << (bit_pos & 63));
        }

        [[nodiscard]] inline bool test_bit(size_t bit_pos) const noexcept
        {
            return (words[bit_pos >> 6] & (1ULL << (bit_pos & 63))) != 0ULL;
        }
    };

    static_assert(sizeof(Block) == 64 && alignof(Block) == 64);

    // Evaluates Poisson-averaged FPR for a given block count and hash count.
    // Sums outward from the Poisson mode in log-space to avoid overflow/underflow.
    [[nodiscard]] static double expected_fpr(size_t num_blocks, size_t expected_items, size_t k,
                                             double target_fpr) noexcept
    {
        const double log_zero_prob = std::log(511.0 / 512.0);
        auto cond_fpr = [k, log_zero_prob](size_t items_in_block) noexcept -> double
        {
            if (items_in_block == 0)
            {
                return 0.0;
            }
            const double p_zero = std::exp(static_cast<double>(items_in_block)
                                           * static_cast<double>(k) * log_zero_prob);
            return std::pow(1.0 - p_zero, static_cast<double>(k));
        };

        if (num_blocks == 1)
        {
            return cond_fpr(expected_items);
        }

        const double lambda = static_cast<double>(expected_items) / static_cast<double>(num_blocks);
        const size_t mode = static_cast<size_t>(std::floor(lambda));
        if (lambda > 65536.0)
        {
            return cond_fpr(mode);
        }

        const double pmf_mode =
            (mode == 0) ? std::exp(-lambda)
                        : std::exp(-lambda + static_cast<double>(mode) * std::log(lambda)
                                   - std::lgamma(static_cast<double>(mode) + 1.0));

        const double pmf_tol = std::min(1e-15, target_fpr * 1e-6);
        double fpr = pmf_mode * cond_fpr(mode);

        double pmf = pmf_mode;
        for (size_t x = mode + 1; pmf > pmf_tol; ++x)
        {
            pmf *= lambda / static_cast<double>(x);
            fpr += pmf * cond_fpr(x);
        }

        // x == 0 has conditional FPR 0, so stop at x == 1
        pmf = pmf_mode;
        for (size_t x = mode; x > 1 && pmf > pmf_tol; --x)
        {
            pmf *= static_cast<double>(x) / lambda;
            fpr += pmf * cond_fpr(x - 1);
        }

        return fpr;
    }

    // Finds the FPR-minimizing k in [1, MAX_HASHES] for a candidate block count.
    [[nodiscard]] static std::pair<size_t, double>
    best_k_for_blocks(size_t num_blocks, size_t expected_items, double target_fpr) noexcept
    {
        if (num_blocks == 1)
        {
            const size_t k_target = std::clamp<size_t>(
                static_cast<size_t>(std::ceil(-std::log2(target_fpr))), 1, MAX_HASHES);
            const double fpr_target = expected_fpr(1, expected_items, k_target, target_fpr);
            if (fpr_target <= target_fpr)
            {
                return {k_target, fpr_target};
            }
        }

        size_t lo = 1;
        size_t hi = MAX_HASHES;
        while (lo < hi)
        {
            const size_t mid = lo + (hi - lo) / 2;
            const double fpr_mid = expected_fpr(num_blocks, expected_items, mid, target_fpr);
            const double fpr_next = expected_fpr(num_blocks, expected_items, mid + 1, target_fpr);
            if (fpr_mid <= fpr_next)
            {
                hi = mid;
            }
            else
            {
                lo = mid + 1;
            }
        }
        return {lo, expected_fpr(num_blocks, expected_items, lo, target_fpr)};
    }

    // Returns minimum {num_blocks, num_hashes} satisfying Poisson-compensated target_fpr.
    [[nodiscard]] static std::pair<size_t, size_t> compute_layout(size_t expected_items,
                                                                  double target_fpr) noexcept
    {
        if (const auto [k1, fpr1] = best_k_for_blocks(1, expected_items, target_fpr);
            fpr1 <= target_fpr)
        {
            return {1, k1};
        }

        constexpr double ln2 = std::numbers::ln2;
        constexpr double ln2_sq = ln2 * ln2;
        const double m_std = -static_cast<double>(expected_items) * std::log(target_fpr) / ln2_sq;
        const size_t blocks_std = std::max<size_t>(
            2, (static_cast<size_t>(std::ceil(m_std)) + BLOCK_BITS - 1) / BLOCK_BITS);

        size_t lo = std::max<size_t>(2, blocks_std / 2);
        while (lo > 2 && best_k_for_blocks(lo, expected_items, target_fpr).second <= target_fpr)
        {
            lo /= 2;
        }

        size_t hi = blocks_std;
        const size_t base = std::max<size_t>(hi, expected_items);
        const size_t max_blocks = (base > std::numeric_limits<size_t>::max() / 1024ULL)
                                      ? std::numeric_limits<size_t>::max()
                                      : base * 1024ULL;
        while (hi < max_blocks
               && best_k_for_blocks(hi, expected_items, target_fpr).second > target_fpr)
        {
            hi = (hi <= max_blocks / 2) ? (hi * 2) : max_blocks;
        }

        size_t best_blocks = hi;
        size_t best_k = best_k_for_blocks(hi, expected_items, target_fpr).first;

        while (lo <= hi)
        {
            const size_t mid = lo + (hi - lo) / 2;
            const auto [k, fpr] = best_k_for_blocks(mid, expected_items, target_fpr);
            if (fpr <= target_fpr)
            {
                best_blocks = mid;
                best_k = k;
                hi = mid - 1;
            }
            else
            {
                lo = mid + 1;
            }
        }

        return {best_blocks, best_k};
    }

    size_t num_blocks_;
    size_t num_hashes_;
    std::vector<Block> blocks_;
};

static_assert(AMQFilter<BlockedBloomFilter>);

}  // namespace amq
