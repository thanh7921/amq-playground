#!/usr/bin/env python3

import argparse
import json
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


def parse_name(name: str):
    n = int(name.split("/")[-1])
    filt = next(
        (
            lbl
            for key, lbl in [
                ("Standard", "Standard BF"),
                ("Blocked", "Blocked BF"),
                ("Counting", "Counting BF"),
                ("Dynamic", "Dynamic BF"),
                ("Scalable", "Scalable BF"),
            ]
            if key in name
        ),
        None,
    )
    op = next(
        (
            lbl
            for key, lbl in [
                ("LookupHit", "LookupHit"),
                ("LookupMiss", "LookupMiss"),
                ("Insert", "Insert"),
                ("Remove", "Remove"),
            ]
            if key in name
        ),
        None,
    )
    if filt is None or op is None:
        raise ValueError(f"Unrecognized benchmark name: {name}")
    return filt, op, n


def load_json(path: Path):
    data = json.loads(path.read_text())
    grouped = defaultdict(lambda: defaultdict(list))
    available_keys = set()
    for row in data["benchmarks"]:
        if row.get("run_type", "iteration") != "iteration":
            continue
        filt, op, n = parse_name(row.get("run_name", row["name"]))
        grouped[(filt, op)][n].append(row)
        available_keys.update(row.keys())
    return data["context"], grouped, available_keys


def add_cache_lines(ax, fpr=0.01):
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
            fontsize=7.0,
            color="0.35",
        )


def plot_op_pmu(grouped, available_keys, op: str, title_label: str, outdir: Path):
    llc_key = (
        "LLC-LOAD-MISSES" if "LLC-LOAD-MISSES" in available_keys else "CACHE-MISSES"
    )
    metrics = [
        ("CYCLES", "Cycles / op"),
        ("L1-DCACHE-LOAD-MISSES", "L1d load misses / op"),
        (llc_key, f"{llc_key} / op"),
        ("BRANCH-MISSES", "Branch misses / op"),
    ]
    metrics = [(k, lbl) for k, lbl in metrics if k in available_keys]
    if not metrics:
        print(f"[WARN] No PMU counter keys found in JSON for {op}; skipping.")
        return

    divisor_is_n = op in ("Insert", "Remove")
    fig, axes = plt.subplots(2, 2, figsize=(10.5, 7.2))
    axes = axes.ravel()

    for ax, (key, ylabel) in zip(axes, metrics):
        any_data = False
        for filt, (color, marker) in STYLES.items():
            pts = grouped.get((filt, op))
            if not pts:
                continue
            ns = sorted(pts.keys())
            med, lo, hi = [], [], []
            for n in ns:
                scale = float(n) if divisor_is_n else 1.0
                vals = [r[key] / scale for r in pts[n] if key in r]
                if not vals:
                    continue
                med.append(np.median(vals))
                lo.append(np.min(vals))
                hi.append(np.max(vals))
            if not med:
                continue
            any_data = True
            ax.plot(
                ns[: len(med)],
                med,
                label=filt,
                color=color,
                marker=marker,
                markersize=4,
                linewidth=1.6,
            )
            ax.fill_between(ns[: len(med)], lo, hi, color=color, alpha=0.14)
        if any_data:
            add_cache_lines(ax)
        ax.set_xscale("log", base=2)
        ax.set_xlabel("Cardinality $n$ (items)")
        ax.set_ylabel(ylabel)
        ax.set_title(ylabel)
        ax.grid(True, which="both", linestyle=":", alpha=0.45)

    for ax in axes[len(metrics) :]:
        ax.axis("off")

    fig.suptitle(f"Hardware PMU Counters — {title_label}", y=1.02, fontsize=12)
    handles, labels = axes[0].get_legend_handles_labels()
    if handles:
        fig.legend(
            handles,
            labels,
            loc="upper center",
            ncol=5,
            frameon=False,
            bbox_to_anchor=(0.5, 0.995),
        )
    fig.tight_layout(rect=[0, 0, 1, 0.955])
    slug = op.lower()
    fig.savefig(outdir / f"tier1_pmu_{slug}.pdf", bbox_inches="tight")
    fig.savefig(outdir / f"tier1_pmu_{slug}.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("json_path", type=Path)
    parser.add_argument("--outdir", type=Path, default=Path("graphics"))
    args = parser.parse_args()
    args.outdir.mkdir(parents=True, exist_ok=True)

    ctx, grouped, keys = load_json(args.json_path)
    print(
        f"Loaded {args.json_path} | context={ctx.get('governor')}, "
        f"no_turbo={ctx.get('no_turbo')}, pinned_cpu={ctx.get('pinned_cpu')}"
    )
    for op, label in [
        ("LookupMiss", "Negative Lookup (Miss)"),
        ("LookupHit", "Positive Lookup (Hit)"),
        ("Insert", "Insert"),
    ]:
        plot_op_pmu(grouped, keys, op, label, args.outdir)
    print(f"Saved PMU plots to {args.outdir}/")


if __name__ == "__main__":
    main()
