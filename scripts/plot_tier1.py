#!/usr/bin/env python3

import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def parse_benchmark_name(name: str):
    """Map Google Benchmark run_name -> (filter, op, n)."""
    # Examples:
    #   AMQFixture<amq::StandardBloomFilter>/Standard_LookupHit/4096
    #   BM_Insert<amq::CountingBloomFilter>/4096
    #   DynamicFixture/Dynamic_LookupMiss/32768
    #   BM_ScalableInsert/65536
    parts = name.split("/")
    n = int(parts[-1])

    filter_map = [
        ("Standard", "Standard BF"),
        ("Blocked", "Blocked BF"),
        ("Counting", "Counting BF"),
        ("Dynamic", "Dynamic BF"),
        ("Scalable", "Scalable BF"),
    ]
    op_map = [
        ("LookupHit", "LookupHit"),
        ("LookupMiss", "LookupMiss"),
        ("Insert", "Insert"),
        ("Remove", "Remove"),
    ]
    filt = next((label for key, label in filter_map if key in name), None)
    op = next((label for key, label in op_map if key in name), None)
    if filt is None or op is None:
        raise ValueError(f"Unrecognized benchmark name: {name}")
    return filt, op, n


def load_gb_json(path: Path):
    data = json.loads(path.read_text())
    grouped = defaultdict(lambda: defaultdict(list))  # (filt, op)[n] -> [dict]
    for row in data["benchmarks"]:
        if row.get("run_type", "iteration") != "iteration":
            continue
        rname = row.get("run_name", row["name"])
        filt, op, n = parse_benchmark_name(rname)
        grouped[(filt, op)][n].append(row)
    return data["context"], grouped


def add_cache_lines(ax, fpr=0.01):
    # Bits per item for standard BF at target fpr
    bpi = -np.log(fpr) / (np.log(2) ** 2)
    for label, cache_bytes, ls in [
        ("L2 (256 KiB, BF)", 256 * 1024, ":"),
        ("L3 (3 MiB, BF)", 3 * 1024 * 1024, "--"),
    ]:
        max_n = (cache_bytes * 8) / bpi
        ax.axvline(max_n, color="0.45", linestyle=ls, linewidth=1.0, zorder=0)
        ax.text(
            max_n * 0.96,
            0.97,
            label,
            rotation=90,
            va="top",
            ha="right",
            transform=ax.get_xaxis_transform(),
            fontsize=7.5,
            color="0.35",
        )


def plot_throughput(grouped, outdir: Path):
    styles = {
        "Standard BF": ("#1f77b4", "o"),
        "Blocked BF": ("#2ca02c", "s"),
        "Counting BF": ("#d62728", "^"),
        "Scalable BF": ("#9467bd", "D"),
        "Dynamic BF": ("#ff7f0e", "v"),
    }
    panels = [
        ("Insert", "Insert"),
        ("LookupHit", "Positive Lookup (Hit)"),
        ("LookupMiss", "Negative Lookup (Miss)"),
    ]

    fig, axes = plt.subplots(1, 3, figsize=(13.0, 4.0), sharey=False)
    for ax, (op, title) in zip(axes, panels):
        for filt, (color, marker) in styles.items():
            pts = grouped.get((filt, op))
            if not pts:
                continue
            ns = sorted(pts.keys())
            med, lo, hi = [], [], []
            for n in ns:
                vals = [r["items_per_second"] / 1e6 for r in pts[n]]  # M ops/s
                med.append(np.median(vals))
                lo.append(np.min(vals))
                hi.append(np.max(vals))
            ax.plot(
                ns,
                med,
                label=filt,
                color=color,
                marker=marker,
                markersize=4,
                linewidth=1.6,
            )
            ax.fill_between(ns, lo, hi, color=color, alpha=0.15)
        add_cache_lines(ax)
        ax.set_xscale("log", base=2)
        ax.set_xlabel("Cardinality $n$ (items)")
        ax.set_title(title)
        ax.grid(True, which="both", linestyle=":", alpha=0.45)

    axes[0].set_ylabel("Throughput (M ops/s)")
    handles, labels = axes[2].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        ncol=5,
        frameon=False,
        bbox_to_anchor=(0.5, 1.04),
    )
    fig.tight_layout(rect=[0, 0, 1, 0.94])
    fig.savefig(outdir / "tier1_throughput.pdf", bbox_inches="tight")
    fig.savefig(outdir / "tier1_throughput.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_memory(grouped, outdir: Path):
    styles = {
        "Standard BF": ("#1f77b4", "o"),
        "Blocked BF": ("#2ca02c", "s"),
        "Counting BF": ("#d62728", "^"),
        "Scalable BF": ("#9467bd", "D"),
        "Dynamic BF": ("#ff7f0e", "v"),
    }
    fig, ax = plt.subplots(figsize=(6.4, 3.8))
    plotted = False
    for filt, (color, marker) in styles.items():
        pts = grouped.get((filt, "LookupMiss"))
        if not pts:
            continue
        ns = sorted(pts.keys())
        bpis = [pts[n][0]["bits_per_item"] for n in ns if "bits_per_item" in pts[n][0]]
        if not bpis:
            continue
        plotted = True
        ax.plot(
            ns[: len(bpis)],
            bpis,
            label=filt,
            color=color,
            marker=marker,
            markersize=4.5,
            linewidth=1.6,
        )
    if plotted:
        ax.set_xscale("log", base=2)
        ax.set_xlabel("Cardinality $n$ (items)")
        ax.set_ylabel("Allocated bits / element")
        ax.set_title("Memory Footprint vs. Cardinality ($\\varepsilon = 1\\%$)")
        ax.grid(True, which="both", linestyle=":", alpha=0.45)
        ax.legend(frameon=False, ncol=2)
        fig.tight_layout()
        fig.savefig(outdir / "tier1_memory.pdf", bbox_inches="tight")
        fig.savefig(outdir / "tier1_memory.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("json_path", type=Path)
    parser.add_argument("--outdir", type=Path, default=Path("graphics"))
    args = parser.parse_args()
    args.outdir.mkdir(parents=True, exist_ok=True)

    ctx, grouped = load_gb_json(args.json_path)
    print(
        f"Loaded {args.json_path} | cpu_scaling={ctx.get('cpu_scaling_enabled')} "
        f"| mhz={ctx.get('mhz_per_cpu')}"
    )
    plot_throughput(grouped, args.outdir)
    plot_memory(grouped, args.outdir)
    print(f"Saved plots to {args.outdir}/")


if __name__ == "__main__":
    main()
