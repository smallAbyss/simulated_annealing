"""Aggregations shared by the command-line analysis scripts."""

from __future__ import annotations

from collections import defaultdict
from typing import Any


def group_by_task(runs: list[dict[str, Any]]) -> dict[int, list[dict[str, Any]]]:
    groups: defaultdict[int, list[dict[str, Any]]] = defaultdict(list)
    for run in runs:
        groups[run["task"]].append(run)
    return dict(groups)


def _median(values: list[float]) -> float | None:
    if not values:
        return None
    values = sorted(values)
    middle = len(values) // 2
    if len(values) % 2:
        return values[middle]
    return (values[middle - 1] + values[middle]) / 2


def point_summary_by_task(runs: list[dict[str, Any]], norm: str = "l1") -> list[dict[str, Any]]:
    """Return run count and distance distribution for each task."""
    if norm not in {"l1", "l2", "linf"}:
        raise ValueError(f"Unsupported norm: {norm}")
    key = f"point_dist_{norm}"
    result = []
    for task, values in sorted(group_by_task(runs).items()):
        distances = [run[key] for run in values if run[key] is not None]
        result.append({
            "task": task,
            "runs": len(values),
            "valid_point_runs": len(distances),
            "min": min(distances) if distances else None,
            "median": _median(distances),
            "max": max(distances) if distances else None,
        })
    return result
