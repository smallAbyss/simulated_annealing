#!/usr/bin/env python3
"""Print threshold statistics for one or many cppSA runs.

The calculations are shared with report.py; distances use signed coordinate
subtraction and do not discard coordinate signs.
"""

from __future__ import annotations

import argparse
import csv
from pathlib import Path

from analysis.core import load_results, summarize

THRESHOLDS = [1e-1, 1e-2, 1e-3, 1e-4]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", nargs="?", default="data/tmp_run/ans.csv")
    parser.add_argument("--norm", choices=["l1", "l2", "linf"], default="l1")
    parser.add_argument("--out-dir", default=None)
    args = parser.parse_args()

    path = Path(args.path)
    try:
        runs, warnings = load_results(path)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Error: {error}\n")
    if not runs:
        parser.exit(1, "No valid result rows found.\n")

    grouped_task_count = len({run["task"] for run in runs})
    print(f"{path}: {grouped_task_count} tasks, {len(runs)} runs; point norm: {args.norm}\n")
    print("threshold | energy runs | energy any tasks | energy all tasks | point runs | point any tasks | point all tasks")
    print("-" * 112)
    for threshold in THRESHOLDS:
        stats = summarize(runs, threshold, threshold, args.norm)
        print(f"{threshold:<9g} | {stats['energy_success_runs']:>4}/{len(runs):<5} | "
              f"{stats['energy_any_tasks']:>4}/{stats['task_count']:<5} | "
              f"{stats['energy_all_tasks']:>4}/{stats['task_count']:<5} | "
              f"{stats['point_success_runs']:>4}/{len(runs):<5} | "
              f"{stats['point_any_tasks']:>4}/{stats['task_count']:<5} | "
              f"{stats['point_all_tasks']:>4}/{stats['task_count']:<5}")

    out_dir = Path(args.out_dir) if args.out_dir else path.parent
    out_dir.mkdir(parents=True, exist_ok=True)
    with (out_dir / "per_run_metrics.csv").open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream, delimiter=";")
        writer.writerow(["task", "run_id", "dif", "point_dist_l1", "point_dist_l2", "point_dist_linf", "time_s"])
        for r in runs:
            writer.writerow([r["task"], r["run_id"], r["dif"], r["point_dist_l1"],
                             r["point_dist_l2"], r["point_dist_linf"], r["time_s"]])

    for warning in warnings[:10]:
        print(f"warning: {warning}")
    if len(warnings) > 10:
        print(f"warning: and {len(warnings)-10} more")
    print(f"\nSaved: {out_dir / 'per_run_metrics.csv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
