#include "amq/blocked_bloom_filter.hpp"
#include "amq/bloom_filter.hpp"
#include "amq/counting_bloom_filter.hpp"
#include "amq/dynamic_bloom_filter.hpp"
#include "amq/scalable_bloom_filter.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace
{

constexpr std::size_t NEG_QUERIES_FPR_SWEEP = 2'000'000;
constexpr std::size_t NEG_QUERIES_GROWTH = 1'000'000;
constexpr std::size_t NEG_QUERIES_OVERFLOW = 500'000;

struct StatsRow
{
    std::string_view sweep;
    std::string_view filter;
    std::size_t n;
    std::size_t initial_cap;
    double target_fpr;
    std::size_t bytes;
    double bits_per_item;
    std::size_t k;
    std::size_t slices;
    std::size_t queries;
    std::size_t false_positives;
    double empirical_fpr;
    double theoretical_fpr;
};

void write_row(std::ostream &out, const StatsRow &r)
{
    out << r.sweep << ',' << r.filter << ',' << r.n << ',' << r.initial_cap << ','
        << std::scientific << std::setprecision(6) << r.target_fpr << ',' << r.bytes << ','
        << std::fixed << std::setprecision(4) << r.bits_per_item << ',' << r.k << ',' << r.slices
        << ',' << r.queries << ',' << r.false_positives << ',' << std::scientific
        << std::setprecision(6) << r.empirical_fpr << ',' << r.theoretical_fpr << '\n';
}

template <amq::AMQFilter Filter>
std::size_t count_false_positives(const Filter &filter, const std::vector<std::uint64_t> &absent,
                                  std::size_t num_queries)
{
    std::size_t fps = 0;
    for (std::size_t i = 0; i < num_queries; ++i)
    {
        if (filter.contains(absent[i]))
        {
            ++fps;
        }
    }
    return fps;
}

double std_bf_theoretical_fpr(std::size_t bits_or_slots, std::size_t k, std::size_t n)
{
    const double exponent =
        -(static_cast<double>(k) * static_cast<double>(n)) / static_cast<double>(bits_or_slots);
    const double p_zero = std::exp(exponent);
    return std::pow(1.0 - p_zero, static_cast<double>(k));
}

double sbf_cumulative_fpr_bound(double target_fpr, double ratio, std::size_t num_slices)
{
    const double base_fpr = target_fpr * (1.0 - ratio);
    double p_all_neg = 1.0;
    for (std::size_t i = 0; i < num_slices; ++i)
    {
        const double slice_fpr = base_fpr * std::pow(ratio, static_cast<double>(i));
        p_all_neg *= (1.0 - slice_fpr);
    }
    return 1.0 - p_all_neg;
}

std::vector<std::uint64_t> make_random_keys(std::size_t count, std::uint64_t seed)
{
    std::vector<std::uint64_t> keys;
    keys.reserve(count);
    std::mt19937_64 rng(seed);
    for (std::size_t i = 0; i < count; ++i)
    {
        keys.push_back(rng());
    }
    return keys;
}

template <amq::AMQFilter Filter>
void run_fixed_point(std::ostream &out, std::string_view sweep, std::string_view name,
                     std::size_t n, double target_fpr, const std::vector<std::uint64_t> &present,
                     const std::vector<std::uint64_t> &absent, std::size_t queries,
                     std::size_t initial_cap = 0)
{
    Filter f(initial_cap > 0 ? initial_cap : n, target_fpr);
    for (std::size_t i = 0; i < n; ++i)
    {
        f.insert(present[i]);
    }

    const std::size_t fps = count_false_positives(f, absent, queries);
    const std::size_t bytes = f.size_in_bytes();

    std::size_t k = 0;
    std::size_t slices = 1;
    double theo = target_fpr;

    if constexpr (requires { f.num_hashes(); })
    {
        k = f.num_hashes();
    }
    if constexpr (requires { f.num_slices(); })
    {
        slices = f.num_slices();
    }
    if constexpr (std::is_same_v<Filter, amq::StandardBloomFilter>)
    {
        theo = std_bf_theoretical_fpr(f.num_bits(), f.num_hashes(), n);
    }
    else if constexpr (std::is_same_v<Filter, amq::CountingBloomFilter>)
    {
        theo = std_bf_theoretical_fpr(f.num_slots(), f.num_hashes(), n);
    }
    else if constexpr (std::is_same_v<Filter, amq::ScalableBloomFilter>)
    {
        theo = sbf_cumulative_fpr_bound(target_fpr, f.tightening_ratio(), f.num_slices());
    }

    write_row(out, StatsRow{sweep, name, n, initial_cap > 0 ? initial_cap : n, target_fpr, bytes,
                            (static_cast<double>(bytes) * 8.0) / static_cast<double>(n), k, slices,
                            queries, fps, static_cast<double>(fps) / static_cast<double>(queries),
                            theo});
}

}  // namespace

int main(int argc, char **argv)
{
    std::string out_path = "results/tier1_stats.csv";
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view arg(argv[i]);
        constexpr std::string_view prefix = "--output=";
        if (arg.starts_with(prefix))
        {
            out_path = std::string(arg.substr(prefix.size()));
        }
    }

    const std::filesystem::path p(out_path);
    if (p.has_parent_path())
    {
        std::filesystem::create_directories(p.parent_path());
    }

    std::ofstream out(p);
    if (!out)
    {
        std::cerr << "Failed to open output file: " << out_path << '\n';
        return 1;
    }

    out << "sweep,filter,n,initial_cap,target_fpr,bytes,bits_per_item,k,slices,queries,"
           "false_positives,empirical_fpr,theoretical_fpr\n";

    // Pre-generate shared key pools once
    constexpr std::size_t max_present = 4096ULL * ((1ULL << 9) - 1ULL);  // 2,093,056
    const auto present = make_random_keys(max_present, 202611);
    const auto absent = make_random_keys(NEG_QUERIES_FPR_SWEEP, 202699);

    // --------------------------------------------------------
    // 1. Target FPR sweep (fixed n = 100,000)
    // --------------------------------------------------------
    constexpr std::size_t fpr_n = 100'000;
    constexpr std::size_t sbf_init_cap = 4096;
    constexpr std::array<double, 9> target_fprs{0.1,   0.05,  0.02,   0.01,  0.005,
                                                0.002, 0.001, 0.0005, 0.0001};
    std::cout << "[1/3] Running target_fpr sweep...\n";
    for (double eps : target_fprs)
    {
        run_fixed_point<amq::StandardBloomFilter>(out, "target_fpr", "Standard BF", fpr_n, eps,
                                                  present, absent, NEG_QUERIES_FPR_SWEEP);
        run_fixed_point<amq::BlockedBloomFilter>(out, "target_fpr", "Blocked BF", fpr_n, eps,
                                                 present, absent, NEG_QUERIES_FPR_SWEEP);
        run_fixed_point<amq::CountingBloomFilter>(out, "target_fpr", "Counting BF", fpr_n, eps,
                                                  present, absent, NEG_QUERIES_FPR_SWEEP);
        run_fixed_point<amq::ScalableBloomFilter>(out, "target_fpr", "Scalable BF", fpr_n, eps,
                                                  present, absent, NEG_QUERIES_FPR_SWEEP,
                                                  sbf_init_cap);
    }

    // --------------------------------------------------------
    // 2. Growth sweep (n0 = 4,096, target_fpr = 0.01)
    //    Snapshots taken at exact full-slice boundaries.
    // --------------------------------------------------------
    constexpr std::size_t init_cap = 4096;
    constexpr double growth_eps = 0.01;
    std::cout << "[2/3] Running growth sweep...\n";

    // Dynamic BF: 1, 2, 4, 8, 16, 32, 64 full slices
    {
        amq::DynamicBloomFilter dbf(init_cap, growth_eps);
        constexpr std::array<std::size_t, 7> slice_counts{1, 2, 4, 8, 16, 32, 64};
        std::size_t inserted = 0;
        for (std::size_t target_slices : slice_counts)
        {
            const std::size_t target_n = target_slices * init_cap;
            while (inserted < target_n)
            {
                dbf.insert(present[inserted++]);
            }
            const std::size_t fps = count_false_positives(dbf, absent, NEG_QUERIES_GROWTH);
            const std::size_t bytes = dbf.size_in_bytes();
            const double theo =
                1.0 - std::pow(1.0 - growth_eps, static_cast<double>(dbf.num_slices()));
            write_row(out,
                      StatsRow{"growth", "Dynamic BF", target_n, init_cap, growth_eps, bytes,
                               (static_cast<double>(bytes) * 8.0) / static_cast<double>(target_n),
                               0, dbf.num_slices(), NEG_QUERIES_GROWTH, fps,
                               static_cast<double>(fps) / static_cast<double>(NEG_QUERIES_GROWTH),
                               theo});
        }
    }

    // Scalable BF: 1..9 full slices (n = 4,096 * (2^c - 1))
    {
        amq::ScalableBloomFilter sbf(init_cap, growth_eps);
        std::size_t inserted = 0;
        for (std::size_t c = 1; c <= 9; ++c)
        {
            const std::size_t target_n = init_cap * ((1ULL << c) - 1ULL);
            while (inserted < target_n)
            {
                sbf.insert(present[inserted++]);
            }
            const std::size_t fps = count_false_positives(sbf, absent, NEG_QUERIES_GROWTH);
            const std::size_t bytes = sbf.size_in_bytes();
            const double theo =
                sbf_cumulative_fpr_bound(growth_eps, sbf.tightening_ratio(), sbf.num_slices());
            write_row(out,
                      StatsRow{"growth", "Scalable BF", target_n, init_cap, growth_eps, bytes,
                               (static_cast<double>(bytes) * 8.0) / static_cast<double>(target_n),
                               0, sbf.num_slices(), NEG_QUERIES_GROWTH, fps,
                               static_cast<double>(fps) / static_cast<double>(NEG_QUERIES_GROWTH),
                               theo});
        }
    }

    // Oracle-sized references across matching scale range
    constexpr std::array<std::size_t, 8> oracle_ns{4096,   16384,  65536,   131072,
                                                   262144, 524288, 1048576, 2093056};
    for (std::size_t n : oracle_ns)
    {
        run_fixed_point<amq::StandardBloomFilter>(out, "growth", "Standard BF", n, growth_eps,
                                                  present, absent, NEG_QUERIES_GROWTH);
        run_fixed_point<amq::BlockedBloomFilter>(out, "growth", "Blocked BF", n, growth_eps,
                                                 present, absent, NEG_QUERIES_GROWTH);
        run_fixed_point<amq::CountingBloomFilter>(out, "growth", "Counting BF", n, growth_eps,
                                                  present, absent, NEG_QUERIES_GROWTH);
    }

    // --------------------------------------------------------
    // 3. Overflow saturation sweep (sized for n0 = 100,000, loaded up to 4x)
    // --------------------------------------------------------
    constexpr std::size_t base_n = 100'000;
    constexpr double base_eps = 0.01;
    constexpr std::array<double, 8> load_factors{0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0};
    std::cout << "[3/3] Running overflow sweep...\n";

    {
        amq::StandardBloomFilter sbf_fixed(base_n, base_eps);
        amq::BlockedBloomFilter bbf_fixed(base_n, base_eps);
        std::size_t inserted = 0;

        for (double lf : load_factors)
        {
            const auto target_n = static_cast<std::size_t>(static_cast<double>(base_n) * lf);
            while (inserted < target_n)
            {
                sbf_fixed.insert(present[inserted]);
                bbf_fixed.insert(present[inserted]);
                ++inserted;
            }

            {
                const std::size_t fps =
                    count_false_positives(sbf_fixed, absent, NEG_QUERIES_OVERFLOW);
                const double theo =
                    std_bf_theoretical_fpr(sbf_fixed.num_bits(), sbf_fixed.num_hashes(), target_n);
                write_row(out, StatsRow{"overflow", "Standard BF", target_n, base_n, base_eps,
                                        sbf_fixed.size_in_bytes(),
                                        (static_cast<double>(sbf_fixed.size_in_bytes()) * 8.0)
                                            / static_cast<double>(target_n),
                                        sbf_fixed.num_hashes(), 1, NEG_QUERIES_OVERFLOW, fps,
                                        static_cast<double>(fps)
                                            / static_cast<double>(NEG_QUERIES_OVERFLOW),
                                        theo});
            }
            {
                const std::size_t fps =
                    count_false_positives(bbf_fixed, absent, NEG_QUERIES_OVERFLOW);
                write_row(out, StatsRow{"overflow", "Blocked BF", target_n, base_n, base_eps,
                                        bbf_fixed.size_in_bytes(),
                                        (static_cast<double>(bbf_fixed.size_in_bytes()) * 8.0)
                                            / static_cast<double>(target_n),
                                        bbf_fixed.num_hashes(), 1, NEG_QUERIES_OVERFLOW, fps,
                                        static_cast<double>(fps)
                                            / static_cast<double>(NEG_QUERIES_OVERFLOW),
                                        base_eps});
            }
        }
    }

    std::cout << "Wrote stats to " << out_path << '\n';
    return 0;
}
