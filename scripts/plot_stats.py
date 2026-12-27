#!/usr/bin/env python3

import argparse
import csv
from collections import defaultdict
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

STYLES = {
    "Standard BF": ("#1f77b4", "o"),
    "Blocked BF": ("#2ca02c", "s"),
    "Counting BF": ("#d62728", "^"),
    "Scalable BF": ("#9467bd", "D"),
    "Dynamic BF": ("#ff7f0e", "v"),
}


def load_csv(path: Path):
    rows = defaultdict(lambda: defaultdict(list))  # rows[sweep][filter] -> [dict]
    with path.open() as f:
        for r in csv.DictReader(f):
            rows[r["sweep"]][r["filter"]].append(
                {
                    "n": int(r["n"]),
                    "initial_cap": int(r["initial_cap"]),
                    "target_fpr": float(r["target_fpr"]),
                    "bits_per_item": float(r["bits_per_item"]),
                    "k": int(r["k"]),
                    "slices": int(r["slices"]),
                    "empirical_fpr": float(r["empirical_fpr"]),
                    "theoretical_fpr": float(r["theoretical_fpr"]),
                }
            )
    return rows


def plot_target_fpr(data, outdir: Path):
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.5, 4.0))
    all_eps = sorted({r["target_fpr"] for pts in data.values() for r in pts})
    ax1.plot(all_eps, all_eps, "k--", linewidth=1.0, label="Target FPR ($y = x$)")

    for filt, (color, marker) in STYLES.items():
        pts = sorted(data.get(filt, []), key=lambda r: r["target_fpr"])
        if not pts:
            continue
        xs = [r["target_fpr"] for r in pts]
        ax1.plot(
            xs,
            [r["empirical_fpr"] for r in pts],
            label=filt,
            color=color,
            marker=marker,
            markersize=4.5,
            linewidth=1.6,
        )
        ax2.plot(
            xs,
            [r["bits_per_item"] for r in pts],
            label=filt,
            color=color,
            marker=marker,
            markersize=4.5,
            linewidth=1.6,
        )

    for ax in (ax1, ax2):
        ax.set_xscale("log")
        ax.invert_xaxis()  # Easier to read: stricter FPR going left -> right
        ax.set_xlabel("Target FPR $\\varepsilon$ (stricter $\\rightarrow$)")
        ax.grid(True, which="both", linestyle=":", alpha=0.45)

    ax1.set_yscale("log")
    ax1.set_ylabel("Empirical FPR")
    ax1.set_title("Achieved vs. Target FPR ($n = 10^5$)")
    ax2.set_ylabel("Allocated bits / element")
    ax2.set_title("Memory Cost vs. Target FPR ($n = 10^5$)")

    handles, labels = ax1.get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        ncol=5,
        frameon=False,
        bbox_to_anchor=(0.5, 1.05),
    )
    fig.tight_layout(rect=[0, 0, 1, 0.94])
    fig.savefig(outdir / "tier1_fpr_vs_target.pdf", bbox_inches="tight")
    fig.savefig(outdir / "tier1_fpr_vs_target.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_growth(data, outdir: Path):
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.5, 4.0))
    ax1.axhline(
        1.0, color="k", linestyle="--", linewidth=1.0, label="Target bound (1%)"
    )

    for filt, (color, marker) in STYLES.items():
        pts = sorted(data.get(filt, []), key=lambda r: r["n"])
        if not pts:
            continue
        ns = [r["n"] for r in pts]
        ax1.plot(
            ns,
            [r["empirical_fpr"] * 100.0 for r in pts],
            label=filt,
            color=color,
            marker=marker,
            markersize=4.5,
            linewidth=1.6,
        )
        if filt == "Dynamic BF":
            ax1.plot(
                ns,
                [r["theoretical_fpr"] * 100.0 for r in pts],
                color=color,
                linestyle=":",
                linewidth=1.2,
                label="DBF model $1-(1-\\varepsilon_0)^c$",
            )
        ax2.plot(
            ns,
            [r["bits_per_item"] for r in pts],
            label=filt,
            color=color,
            marker=marker,
            markersize=4.5,
            linewidth=1.6,
        )

    for ax in (ax1, ax2):
        ax.set_xscale("log", base=2)
        ax.set_xlabel("Cardinality $n$ (items)")
        ax.grid(True, which="both", linestyle=":", alpha=0.45)

    ax1.set_ylabel("FPR (%)")
    ax1.set_title("FPR Under Growth ($n_0 = 4{,}096,\\ \\varepsilon = 1\\%$)")
    ax2.set_ylabel("Allocated bits / element")
    ax2.set_title("Memory Footprint Under Growth")

    handles, labels = ax1.get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        ncol=4,
        frameon=False,
        bbox_to_anchor=(0.5, 1.07),
    )
    fig.tight_layout(rect=[0, 0, 1, 0.91])
    fig.savefig(outdir / "tier1_growth_fpr_mem.pdf", bbox_inches="tight")
    fig.savefig(outdir / "tier1_growth_fpr_mem.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_overflow(data, outdir: Path):
    fig, ax = plt.subplots(figsize=(6.4, 3.8))
    ax.axvline(
        1.0,
        color="0.4",
        linestyle="--",
        linewidth=1.0,
        label="Nominal capacity ($1\\times$)",
    )
    ax.axhline(1.0, color="k", linestyle=":", linewidth=1.0, label="Target FPR (1%)")

    for filt, (color, marker) in STYLES.items():
        pts = sorted(data.get(filt, []), key=lambda r: r["n"])
        if not pts:
            continue
        loads = [r["n"] / r["initial_cap"] for r in pts]
        ax.plot(
            loads,
            [r["empirical_fpr"] * 100.0 for r in pts],
            label=filt,
            color=color,
            marker=marker,
            markersize=5,
            linewidth=1.6,
        )
        if filt == "Standard BF":
            ax.plot(
                loads,
                [r["theoretical_fpr"] * 100.0 for r in pts],
                color=color,
                linestyle=":",
                linewidth=1.2,
                label="Std. BF theory",
            )

    ax.set_xlabel("Relative load ($n / n_0$)")
    ax.set_ylabel("Empirical FPR (%)")
    ax.set_title(
        "FPR Degradation Beyond Fixed Capacity ($n_0 = 10^5,\\ \\varepsilon = 1\\%$)"
    )
    ax.grid(True, linestyle=":", alpha=0.45)
    ax.legend(frameon=False, fontsize=8.5)
    fig.tight_layout()
    fig.savefig(outdir / "tier1_overflow.pdf", bbox_inches="tight")
    fig.savefig(outdir / "tier1_overflow.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("csv_path", type=Path)
    parser.add_argument("--outdir", type=Path, default=Path("graphics"))
    args = parser.parse_args()
    args.outdir.mkdir(parents=True, exist_ok=True)

    rows = load_csv(args.csv_path)
    plot_target_fpr(rows["target_fpr"], args.outdir)
    plot_growth(rows["growth"], args.outdir)
    plot_overflow(rows["overflow"], args.outdir)
    print(f"Saved stats plots to {args.outdir}/")


if __name__ == "__main__":
    main()
