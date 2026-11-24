#!/usr/bin/env python3
"""Per-task statistics for experiments containing repeated runs.

Unlike the original tmp-mult.py, this also supports a single run per task and
uses the same point-distance implementation as stat-collect.py and report.py.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from analysis.core import load_results, summarize
from analysis.statistics import point_summary_by_task

DEFAULT_THRESHOLDS = [0.01, 0.005, 0.001]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", nargs="?", default="data/tmp_run/ans.csv")
    parser.add_argument("--norm", choices=["l1", "l2", "linf"], default="l1")
    parser.add_argument("--thresholds", default=",".join(map(str, DEFAULT_THRESHOLDS)))
    args = parser.parse_args()

    try:
        thresholds = [float(value.strip()) for value in args.thresholds.split(",") if value.strip()]
        if not thresholds or any(value <= 0 for value in thresholds):
            raise ValueError
    except ValueError:
        parser.error("--thresholds must be comma-separated positive numbers")

    try:
        runs, warnings = load_results(Path(args.path))
    except (OSError, ValueError) as error:
        parser.exit(1, f"Error: {error}\n")
    if not runs:
        parser.exit(1, "No valid result rows found.\n")

    key = f"point_dist_{args.norm}"
    per_task = point_summary_by_task(runs, args.norm)
    task_count = len(per_task)

    print(f"Per-task point statistics ({args.norm}); tasks={task_count}, runs={len(runs)}")
    print("task | runs | min distance | median distance | max distance | " + " | ".join(f"n<{t:g}" for t in thresholds))
    print("-" * (65 + 14 * len(thresholds)))
    for stats in per_task:
        values = [r for r in runs if r["task"] == stats["task"]]
        counts = [sum(r[key] is not None and r[key] < t for r in values) for t in thresholds]
        fmt = lambda x: "—" if x is None else f"{x:.6g}"
        print(f"{stats['task']:>4} | {stats['runs']:>4} | {fmt(stats['min']):>12} | "
              f"{fmt(stats['median']):>15} | {fmt(stats['max']):>12} | "
              + " | ".join(str(count) for count in counts))

    print("\nThreshold summary:")
    for threshold in thresholds:
        stats = summarize(runs, threshold, threshold, args.norm)
        run_count = stats["point_success_runs"]
        print(f"ε={threshold:g}: any run {stats['point_any_tasks']}/{task_count} tasks; "
              f"all runs {stats['point_all_tasks']}/{task_count} tasks; "
              f"successful runs {run_count}/{len(runs)}")
    for warning in warnings[:10]:
        print(f"warning: {warning}")
    if len(warnings) > 10:
        print(f"warning: and {len(warnings)-10} more")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
