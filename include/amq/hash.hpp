#pragma once

#include <cstddef>
#include <cstdint>

#if !defined(__SIZEOF_INT128__) && defined(_MSC_VER)
#include <intrin.h>
#endif

namespace amq
{

// Fast, high-quality 64-bit integer mixer (SplitMix64)
[[nodiscard]] inline constexpr uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

// Lemire's FastRange: maps a uniform 64-bit hash to [0, range) without integer division.
[[nodiscard]] inline std::size_t fast_range64(uint64_t hash, std::size_t range) noexcept
{
#if defined(__SIZEOF_INT128__)
    __extension__ using uint128_t = unsigned __int128;
    return static_cast<std::size_t>((static_cast<uint128_t>(hash) * range) >> 64);
#elif defined(_MSC_VER) && defined(_M_X64)
    uint64_t high = 0;
    _umul128(hash, static_cast<uint64_t>(range), &high);
    return static_cast<std::size_t>(high);
#else
    const uint64_t r = static_cast<uint64_t>(range);
    const uint64_t lo0 = hash & 0xFFFFFFFFULL;
    const uint64_t hi0 = hash >> 32;
    const uint64_t lo1 = r & 0xFFFFFFFFULL;
    const uint64_t hi1 = r >> 32;
    const uint64_t p00 = lo0 * lo1;
    const uint64_t p01 = lo0 * hi1;
    const uint64_t p10 = hi0 * lo1;
    const uint64_t p11 = hi0 * hi1;
    const uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFFULL) + (p10 & 0xFFFFFFFFULL);
    return static_cast<std::size_t>(p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32));
#endif
}

// Kirsch-Mitzenmacher technique: generate k distinct hashes from two 64-bit values:
// g_i(x) = h1(x) + i * h2(x)
struct HashPair
{
    uint64_t h1;
    uint64_t h2;

    [[nodiscard]] static constexpr HashPair create(uint64_t key) noexcept
    {
        const uint64_t h1 = splitmix64(key);
        // Salt the second hash to keep it independent from h1
        const uint64_t h2 = splitmix64(key ^ 0x517cc1b727220a95ULL);
        // Keep h2 odd (coprime with any power-of-2 table size)
        return {h1, h2 | 1ULL};
    }

    [[nodiscard]] constexpr uint64_t nth_hash(std::size_t i) const noexcept { return h1 + i * h2; }
};

// Three independent 64-bit hashes for cache-blocked AMQs:
// h1 selects the block; (h2, h3) drive Kirsch-Mitzenmacher intra-block probing.
struct HashTrio
{
    uint64_t h1;
    uint64_t h2;
    uint64_t h3;

    [[nodiscard]] static constexpr HashTrio create(uint64_t key) noexcept
    {
        const uint64_t h1 = splitmix64(key);
        const uint64_t h2 = splitmix64(key ^ 0x517cc1b727220a95ULL);
        const uint64_t h3 = splitmix64(key ^ 0x2545f4914f6cdd1dULL);
        // Keep h3 odd (coprime with power-of-2 block sizes such as 512 bits)
        return {h1, h2, h3 | 1ULL};
    }

    [[nodiscard]] constexpr uint64_t nth_intra_hash(std::size_t i) const noexcept
    {
        return h2 + i * h3;
    }
};

}  // namespace amq
