"""Shared CSV loading and metrics for simulated-annealing experiments.

Uses only the Python standard library so reports can be generated without
installing pandas, NumPy, Streamlit, or a plotting package.
"""

from __future__ import annotations

import csv
import math
import re
from collections import defaultdict
from pathlib import Path
from typing import Any

_NUMBER_RE = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
_TRACE_RE = re.compile(
    r"^(?:steps_)?task_(?P<task>\d+)(?:_run_(?P<run>\d+))?(?:_chain_(?P<chain>\d+))?\.csv$",
    re.IGNORECASE,
)


def parse_point(value: Any) -> list[float] | None:
    """Parse a vector stored as comma-separated text in a CSV cell."""
    if value is None:
        return None
    numbers = _NUMBER_RE.findall(str(value))
    if not numbers:
        return None
    try:
        point = [float(item) for item in numbers]
    except ValueError:
        return None
    if not all(math.isfinite(item) for item in point):
        return None
    return point


def point_distances(sa: list[float] | None, opt: list[float] | None) -> dict[str, float | None]:
    """Return L1, L2 and L-infinity distances between two equally sized points."""
    result: dict[str, float | None] = {"l1": None, "l2": None, "linf": None}
    if not sa or not opt or len(sa) != len(opt):
        return result

    # Important: compare signed coordinates directly. abs(abs(a)-abs(b))
    # incorrectly treats mirrored points as equal.
    differences = [abs(a - b) for a, b in zip(sa, opt)]
    result["l1"] = sum(differences)
    result["l2"] = math.sqrt(sum(value * value for value in differences))
    result["linf"] = max(differences)
    return result


def _float_or_none(value: Any) -> float | None:
    try:
        result = float(str(value).strip())
    except (TypeError, ValueError):
        return None
    return result if math.isfinite(result) else None


def _first(row: dict[str, str], *names: str) -> str | None:
    for name in names:
        if name in row and row[name] is not None:
            return row[name].strip()
    return None


def load_results(summary_path: str | Path) -> tuple[list[dict[str, Any]], list[str]]:
    """Load ans.csv, support old files without run_id, and calculate metrics.

    Local-search columns are optional. If run_id is missing, infer it from
    the row order within each task.
    """
    path = Path(summary_path)
    if not path.is_file():
        raise FileNotFoundError(f"Summary CSV not found: {path}")

    warnings: list[str] = []
    runs: list[dict[str, Any]] = []
    inferred_ids: defaultdict[int, int] = defaultdict(int)

    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream, delimiter=";")
        if not reader.fieldnames:
            raise ValueError(f"Empty CSV or missing header: {path}")
        reader.fieldnames = [name.strip().lstrip("\ufeff") for name in reader.fieldnames]

        for line_number, original in enumerate(reader, start=2):
            row = {(key or "").strip(): (value or "").strip()
                   for key, value in original.items() if key is not None}
            task_text = _first(row, "#", "task", "TASK", "N")
            if not task_text:
                warnings.append(f"Line {line_number}: missing task number; row skipped")
                continue
            try:
                task = int(float(task_text))
            except ValueError:
                warnings.append(f"Line {line_number}: invalid task number {task_text!r}; row skipped")
                continue

            explicit_run = _first(row, "run_id", "run", "RUN")
            inferred_ids[task] += 1
            try:
                run_id = int(explicit_run) if explicit_run else inferred_ids[task]
            except ValueError:
                run_id = inferred_ids[task]
                warnings.append(f"Line {line_number}: invalid run_id; inferred {run_id}")

            sa_e = _float_or_none(_first(row, "SA_E", "sa_e"))
            opt_e = _float_or_none(_first(row, "OPT_E", "opt_e"))
            dif = _float_or_none(_first(row, "dif", "DIFF"))
            if dif is None and sa_e is not None and opt_e is not None:
                dif = abs(sa_e - opt_e)

            sa_point = parse_point(_first(row, "SA_Point", "sa_point"))
            opt_point = parse_point(_first(row, "OPT_Point", "opt_point"))
            distances = point_distances(sa_point, opt_point)
            if sa_point is None or opt_point is None:
                warnings.append(f"Line {line_number}: task {task}, run {run_id}: point could not be parsed")
            elif len(sa_point) != len(opt_point):
                warnings.append(
                    f"Line {line_number}: task {task}, run {run_id}: point dimensions differ "
                    f"({len(sa_point)} vs {len(opt_point)})"
                )

            runs.append({
                "task": task,
                "run_id": run_id,
                "sa_e": sa_e,
                "sa_e_before_local": _float_or_none(_first(row, "SA_E_before_local")),
                "local_evaluations": _float_or_none(_first(row, "local_evaluations")),
                "opt_e": opt_e,
                "dif": dif,
                "time_s": _float_or_none(_first(row, "time_s", "time")),
                "sa_point": sa_point,
                "opt_point": opt_point,
                "point_dist_l1": distances["l1"],
                "point_dist_l2": distances["l2"],
                "point_dist_linf": distances["linf"],
            })

    runs.sort(key=lambda item: (item["task"], item["run_id"]))
    return runs, warnings


def load_trace_file(path: str | Path) -> dict[str, Any] | None:
    """Load a trace CSV; return None if its filename does not follow the schema."""
    path = Path(path)
    match = _TRACE_RE.match(path.name)
    if not match:
        return None

    task = int(match.group("task"))
    run_id_text = match.group("run")
    chain_text = match.group("chain")
    legacy = run_id_text is None
    run_id = int(run_id_text) if run_id_text is not None else None
    chain = int(chain_text) if chain_text is not None else 0

    rows: list[dict[str, Any]] = []
    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream, delimiter=";")
        if not reader.fieldnames:
            return None
        reader.fieldnames = [name.strip() for name in reader.fieldnames]
        for original in reader:
            row = {(key or "").strip(): (value or "").strip()
                   for key, value in original.items() if key is not None}
            k = _float_or_none(_first(row, "k", "K"))
            if k is None:
                continue
            point = parse_point(_first(row, "cur_point", "point"))
            rows.append({
                "k": int(k) if k.is_integer() else k,
                "T": _float_or_none(_first(row, "T", "temp")),
                "E_cur": _float_or_none(_first(row, "E_cur", "e_cur")),
                "E_cand": _float_or_none(_first(row, "E_cand", "e_cand")),
                "E_best": _float_or_none(_first(row, "E_best", "e_best")),
                "accepted": _parse_bool(_first(row, "accepted")),
                "new_best": _parse_bool(_first(row, "new_best")),
                "cur_point": point,
            })

    return {
        "task": task,
        "run_id": run_id,
        "chain": chain,
        "legacy": legacy,
        "filename": path.name,
        "rows": rows,
    }


def _parse_bool(value: str | None) -> bool | None:
    if value is None or value == "":
        return None
    lowered = value.strip().lower()
    if lowered in {"1", "true", "yes"}:
        return True
    if lowered in {"0", "false", "no"}:
        return False
    return None


def find_traces(experiment_dir: str | Path) -> tuple[list[dict[str, Any]], list[str]]:
    """Find current and legacy trace files in the experiment directory."""
    root = Path(experiment_dir)
    candidates: list[Path] = []
    steps_dir = root / "steps"
    if steps_dir.is_dir():
        candidates.extend(sorted(steps_dir.glob("*.csv")))
    candidates.extend(sorted(root.glob("steps_task_*.csv")))

    traces: list[dict[str, Any]] = []
    warnings: list[str] = []
    seen: set[Path] = set()
    for candidate in candidates:
        resolved = candidate.resolve()
        if resolved in seen:
            continue
        seen.add(resolved)
        try:
            trace = load_trace_file(candidate)
        except (OSError, csv.Error, UnicodeError) as error:
            warnings.append(f"Could not read trace {candidate.name}: {error}")
            continue
        if trace is not None:
            traces.append(trace)
    traces.sort(key=lambda item: (
        item["task"], item["run_id"] if item["run_id"] is not None else 10**12,
        item["chain"], item["filename"]
    ))
    return traces, warnings


def summarize(runs: list[dict[str, Any]], eps_energy: float, eps_point: float,
              norm: str = "l1") -> dict[str, Any]:
    """Compute overall and per-task success counts."""
    distance_key = {"l1": "point_dist_l1", "l2": "point_dist_l2", "linf": "point_dist_linf"}[norm]
    groups: defaultdict[int, list[dict[str, Any]]] = defaultdict(list)
    for run in runs:
        groups[run["task"]].append(run)

    energy_success = sum(run["dif"] is not None and run["dif"] < eps_energy for run in runs)
    point_success = sum(run[distance_key] is not None and run[distance_key] < eps_point for run in runs)
    any_energy = sum(any(r["dif"] is not None and r["dif"] < eps_energy for r in values)
                     for values in groups.values())
    all_energy = sum(bool(values) and all(r["dif"] is not None and r["dif"] < eps_energy for r in values)
                     for values in groups.values())
    any_point = sum(any(r[distance_key] is not None and r[distance_key] < eps_point for r in values)
                    for values in groups.values())
    all_point = sum(bool(values) and all(r[distance_key] is not None and r[distance_key] < eps_point for r in values)
                    for values in groups.values())

    return {
        "task_count": len(groups),
        "run_count": len(runs),
        "energy_success_runs": energy_success,
        "point_success_runs": point_success,
        "energy_any_tasks": any_energy,
        "energy_all_tasks": all_energy,
        "point_any_tasks": any_point,
        "point_all_tasks": all_point,
    }
