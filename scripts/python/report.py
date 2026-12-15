#!/usr/bin/env python3
"""Generate an offline HTML report for a cppSA experiment.

Usage:
    python scripts/python/report.py data/tmp_run
    python scripts/python/report.py data/experiments/experiment_001 --out-dir report
"""

from __future__ import annotations

import argparse
import json
import math
import shutil
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from string import Template
from typing import Any

from analysis.core import find_traces, load_results

try:
    import plotly.graph_objects as go
    from plotly.offline import get_plotlyjs
except ImportError:  # Give the CLI a helpful error instead of an import traceback.
    go = None
    get_plotlyjs = None

DEFAULT_EPSILON = 1e-3
TEMPLATE_DIR = Path(__file__).with_name("report_templates")


def _html_escape(value: Any) -> str:
    """Escape values inserted into HTML text or attributes."""
    return (str(value).replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;").replace('"', "&quot;").replace("'", "&#39;"))


def _format_number(value: Any, digits: int = 6) -> str:
    if value is None:
        return "—"
    try:
        number = float(value)
    except (TypeError, ValueError):
        return str(value)
    return f"{number:.{digits}g}" if math.isfinite(number) else "—"


def _json_for_script(value: Any) -> str:
    """Serialize JSON safely for an HTML script element."""
    return (json.dumps(value, ensure_ascii=False, separators=(",", ":"))
            .replace("&", "\\u0026").replace("<", "\\u003c")
            .replace(">", "\\u003e").replace("\u2028", "\\u2028")
            .replace("\u2029", "\\u2029"))


def _render_template(name: str, **values: str) -> str:
    template_path = TEMPLATE_DIR / name
    return Template(template_path.read_text(encoding="utf-8")).substitute(values)


def _read_metadata(experiment_dir: Path) -> dict[str, Any]:
    path = experiment_dir / "experiment.json"
    if not path.is_file():
        return {}
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return {}
    return value if isinstance(value, dict) else {}


def _metadata_html(metadata: dict[str, Any]) -> str:
    fields = (
        ("KMAX", "kmax"),
        ("DIM", "dim"),
        ("Режим", "mode"),
        ("Алгоритм", "algorithm"),
        ("Локальный поиск", "local_search"),
        ("Цепочек", "chains"),
        ("Интервал обмена", "exchange_interval"),
        ("Вероятность попытки миграции", "migration_probability"),
        ("Порог стагнации", "stagnation_steps"),
        ("Запусков на задачу", "runs_per_task"),
        ("--alpha", "alpha_temp_argument"),
        ("effective α", "effective_alpha_in_MultiDimSA"),
        ("effective α", "effective_alpha_in_BestWinsSA"),
        ("effective α", "effective_alpha_in_CooperativeSA"),
        ("trace_stride", "trace_stride"),
    )
    tags = [
        f'<span class="tag">{_html_escape(label)}: {_html_escape(metadata[key])}</span>'
        for label, key in fields if key in metadata
    ]
    if not tags:
        tags.append('<span class="tag">Параметры эксперимента не найдены</span>')

    if "effective_alpha_in_MultiDimSA" in metadata and "alpha_temp_argument" in metadata:
        tags.append(
            '<p class="note">В этой версии MultiDimSA значение --alpha сохраняется как аргумент запуска, '
            'но фактический коэффициент охлаждения пересчитывается внутри алгоритма из T₀, T_end и KMAX.</p>'
        )
    return " ".join(tags)


def _warnings_html(warnings: list[str]) -> str:
    blocks = [f'<div class="warning">{_html_escape(item)}</div>' for item in warnings[:20]]
    if len(warnings) > 20:
        blocks.append(
            f'<p class="note">И ещё {len(warnings) - 20} предупреждений. '
            'Полный список записан в report_warnings.txt.</p>'
        )
    return "\n".join(blocks)


def _plot_layout(title: str, yaxis_title: str) -> dict[str, Any]:
    return {
        "template": "none",
        "title": {"text": title, "x": 0.02, "xanchor": "left", "font": {"size": 15}},
        "font": {"family": "Arial, sans-serif", "size": 12, "color": "#172033"},
        "paper_bgcolor": "#ffffff",
        "plot_bgcolor": "#ffffff",
        "height": 330,
        "margin": {"l": 64, "r": 24, "t": 52, "b": 58},
        "hovermode": "x unified",
        "legend": {"orientation": "h", "y": -0.24},
        "xaxis": {
            "title": "Номер сохранённой итерации k",
            "showgrid": True,
            "gridcolor": "#e8edf4",
            "zeroline": False,
        },
        "yaxis": {
            "title": yaxis_title,
            "showgrid": True,
            "gridcolor": "#e8edf4",
            "zeroline": False,
        },
    }


def _build_figure(rows: list[dict[str, Any]], series: tuple[tuple[str, str], ...],
                  title: str, yaxis_title: str) -> dict[str, Any]:
    """Build a Plotly figure and return its JSON representation."""
    if go is None:
        raise RuntimeError("Plotly is required. Install it with: python -m pip install -r scripts/python/requirements-report.txt")

    figure = go.Figure()
    x_values = [row["k"] for row in rows]
    for key, label in series:
        y_values = [row.get(key) for row in rows]
        if not any(value is not None for value in y_values):
            continue
        figure.add_trace(go.Scatter(
            x=x_values,
            y=y_values,
            name=label,
            mode="lines+markers",
            connectgaps=False,
            marker={"size": 4},
            line={"width": 2},
            hovertemplate=f"k=%{{x}}<br>{label}=%{{y}}<extra></extra>",
        ))

    figure.update_layout(**_plot_layout(title, yaxis_title))
    return json.loads(figure.to_json())


def _trace_payload(trace: dict[str, Any]) -> dict[str, Any]:
    rows = trace["rows"]
    split_rows = len(rows) > 20
    return {
        "task": trace["task"],
        "run_id": trace["run_id"],
        "chain": trace["chain"],
        "legacy": trace["legacy"],
        "filename": trace["filename"],
        "row_count": len(rows),
        "accepted_count": sum(row["accepted"] is True for row in rows),
        "new_best_count": sum(row["new_best"] is True for row in rows),
        "energy_figure": _build_figure(
            rows,
            (("E_cur", "E_cur"), ("E_cand", "E_cand"), ("E_best", "E_best")),
            "Энергия по сохранённым итерациям",
            "Значение функции",
        ),
        "temperature_figure": _build_figure(
            rows,
            (("T", "T"),),
            "Температура",
            "Температура T",
        ),
        "first_rows": rows[:10] if split_rows else rows,
        "last_rows": rows[-10:] if split_rows else [],
    }


def _index_html(runs: list[dict[str, Any]], metadata: dict[str, Any], warnings: list[str],
                generated_at: str, epsilon: float) -> str:
    return _render_template(
        "index.html",
        generated_at=_html_escape(generated_at),
        metadata_html=_metadata_html(metadata),
        warnings_html=_warnings_html(warnings),
        epsilon=f"{epsilon:.12g}",
        payload=_json_for_script({"runs": runs}),
    )


def _task_html(task: int, runs: list[dict[str, Any]], traces: list[dict[str, Any]],
               generated_at: str) -> str:
    run_options = "\n".join(
        f'<option value="{_html_escape(run["run_id"])}">'
        f'Run {_html_escape(run["run_id"])} · dif={_html_escape(_format_number(run["dif"]))}'
        "</option>"
        for run in runs
    )

    exact_count = sum(not trace["legacy"] for trace in traces)
    legacy_count = sum(trace["legacy"] for trace in traces)
    if not exact_count and legacy_count:
        trace_note = (
            '<div class="warning">Обнаружены старые файлы steps_task_N.csv без идентификатора запуска. '
            'В прежнем формате файл перезаписывался, поэтому его нельзя достоверно сопоставить '
            'с конкретной строкой ans.csv.</div>'
        )
    elif not traces:
        trace_note = (
            '<div class="warning">Трассы шагов в этой папке не найдены. Это нормально для массового режима, '
            'в котором подробное логирование отключено.</div>'
        )
    else:
        trace_note = ""

    payload = {
        "runs": runs,
        "traces": [_trace_payload(trace) for trace in traces],
    }
    return _render_template(
        "task.html",
        task=str(task),
        generated_at=_html_escape(generated_at),
        run_count=str(len(runs)),
        run_options=run_options,
        trace_note=trace_note,
        payload=_json_for_script(payload),
    )


def _write_assets(output_dir: Path) -> None:
    assets_dir = output_dir / "assets"
    assets_dir.mkdir(parents=True, exist_ok=True)

    for name in ("report.css", "index.js", "task.js"):
        shutil.copy2(TEMPLATE_DIR / name, assets_dir / name)

    if get_plotlyjs is None:
        raise RuntimeError("Plotly is required. Install it with: python -m pip install -r scripts/python/requirements-report.txt")
    (assets_dir / "plotly.min.js").write_text(get_plotlyjs(), encoding="utf-8")


def generate_report(experiment_dir: Path, output_dir: Path,
                    eps: float = DEFAULT_EPSILON) -> tuple[int, int]:
    """Generate the index and per-task pages. Returns (run_count, task_count)."""
    if go is None or get_plotlyjs is None:
        raise RuntimeError("Plotly is required. Install it with: python -m pip install -r scripts/python/requirements-report.txt")

    runs, warnings = load_results(experiment_dir / "ans.csv")
    if not runs:
        raise ValueError(f"No valid result rows found in {experiment_dir / 'ans.csv'}")

    metadata = _read_metadata(experiment_dir)
    traces, trace_warnings = find_traces(experiment_dir)
    warnings.extend(trace_warnings)

    # Mass-run experiments explicitly disable traces. Ignore stale files if a
    # directory was reused or old files were copied into the experiment.
    if metadata.get("trace_enabled") is False:
        traces = []
    elif "trace_enabled" in metadata:
        traces = [trace for trace in traces if not trace["legacy"]]

    generated_at = datetime.now().astimezone().strftime("%Y-%m-%d %H:%M:%S %Z")
    output_dir.mkdir(parents=True, exist_ok=True)

    # Remove stale pages/assets from a previous report generation.
    for name in ("tasks", "assets"):
        path = output_dir / name
        if path.is_dir():
            shutil.rmtree(path)

    task_dir = output_dir / "tasks"
    task_dir.mkdir(parents=True, exist_ok=True)
    _write_assets(output_dir)

    (output_dir / "index.html").write_text(
        _index_html(runs, metadata, warnings, generated_at, eps),
        encoding="utf-8",
    )

    runs_by_task: defaultdict[int, list[dict[str, Any]]] = defaultdict(list)
    traces_by_task: defaultdict[int, list[dict[str, Any]]] = defaultdict(list)
    for run in runs:
        runs_by_task[run["task"]].append(run)
    for trace in traces:
        traces_by_task[trace["task"]].append(trace)

    for task, task_runs in sorted(runs_by_task.items()):
        page = _task_html(task, task_runs, traces_by_task.get(task, []), generated_at)
        (task_dir / f"task_{task}.html").write_text(page, encoding="utf-8")

    warnings_path = output_dir / "report_warnings.txt"
    if warnings:
        warnings_path.write_text("\n".join(warnings) + "\n", encoding="utf-8")
    elif warnings_path.exists():
        warnings_path.unlink()

    return len(runs), len(runs_by_task)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "experiment_dir", nargs="?", type=Path, default=Path("data/tmp_run"),
        help="directory containing ans.csv and optional steps/ (default: data/tmp_run)",
    )
    parser.add_argument(
        "--out-dir", type=Path, default=None,
        help="report output directory (default: <experiment_dir>/report)",
    )
    parser.add_argument(
        "--epsilon", type=float, default=DEFAULT_EPSILON,
        help="initial threshold for energy and point distance (default: 1e-3)",
    )
    args = parser.parse_args()
    if not math.isfinite(args.epsilon) or args.epsilon <= 0:
        parser.error("--epsilon must be a finite positive number")

    experiment_dir = args.experiment_dir.resolve()
    output_dir = args.out_dir.resolve() if args.out_dir else experiment_dir / "report"
    try:
        run_count, task_count = generate_report(experiment_dir, output_dir, args.epsilon)
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"Error: {error}\n")

    print(f"Report generated: {output_dir / 'index.html'}")
    print(f"Tasks: {task_count}; runs: {run_count}")
    print("Open index.html in a browser. The report works offline when the entire report folder is kept together.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
