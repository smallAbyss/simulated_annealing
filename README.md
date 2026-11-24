# Simulated annealing for searching Global optimum


## Fast start
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build 
./build/sa
```

## Statistic

- Count succesfull-solved tasks
    - `python scripts/python/stat-collect.py ./data/stats/ans.csv`

- Draw a a function 
    - `python scripts/python/draw-func.py data/grids/gkls_1.csv`

- Collect points for grids
    - `./build/grid 1 100 1000 1000 ./data/grids`
    - `./build/grid <from> <to>  <grid_height> <grid_width> <out_folder>`

## Experiment data and offline HTML reports

Each experiment is written to its own directory. When `--out-dir` is omitted,
the executable automatically creates a timestamped directory under
`data/experiments/`, so a new run does not replace a previous experiment. You
can also name the directory explicitly:

```bash
# All 100 tasks, 10 runs per task, no detailed step logs
./build/sa --run-all --kmax 1000000 --out-dir ./data/experiments/all_1m

# Ten runs of task 42; sparse step logs are saved for every run
./build/sa --task 42 --kmax 1000000 --out-dir ./data/experiments/task_42_1m

# Install the report generator dependency once
python -m pip install -r scripts/python/requirements-report.txt

# Generate an offline HTML report
python scripts/python/report.py ./data/experiments/all_1m
python scripts/python/report.py ./data/experiments/task_42_1m
```

Open `report/index.html` in a browser. The report works offline; keep its
`assets/` directory beside `index.html` and `tasks/`. Each task has a separate
detail page under `report/tasks/`.

### Experiment directory layout

```text
experiment_name/
├── ans.csv             # one row per run; run_id is the final column
├── experiment.json     # run mode and configured parameters
├── steps/              # written only in single-task mode
│   ├── task_42_run_1.csv
│   └── task_42_run_2.csv
└── report/
    ├── index.html
    ├── assets/
    │   ├── plotly.min.js
    │   ├── report.css
    │   ├── index.js
    │   └── task.js
    └── tasks/
```

`trace_stride` remains 10000 to keep logs small: the initial state, first
iteration, and then each 10000th iteration are written. Mass runs (`--run-all`)
do not write step traces; single-task mode writes one trace per run. The
reported `E_cur` is the current-state energy after the accept/reject decision,
while `E_cand` is the candidate energy and `E_best` is the best energy found so
far.

The HTML report provides filters for energy and point-distance thresholds,
selectable L1/L2/L-infinity norms, a run table, per-task summaries, and detail
pages with interactive Plotly energy/temperature plots and the first/last saved
trace rows. The generator uses Plotly for Python and copies Plotly.js into
`report/assets/`, so the generated report works offline. Keep the whole `report/`
folder together when moving or archiving it. No Streamlit, pandas, NumPy, or web
server is required to view the report.

The older command-line scripts now use the same point-distance calculations:

```bash
python scripts/python/stat-collect.py ./data/experiments/all_1m/ans.csv
python scripts/python/tmp-mult.py ./data/experiments/all_1m/ans.csv --norm l2
```

Both accept a single run per task or repeated runs. Point distances compare
signed coordinates directly, e.g. `abs(sa[i] - opt[i])`; mirrored points are
not treated as equal. Existing summary CSV files without `run_id` remain
supported, with run ids inferred from row order within each task. Old
`steps_task_N.csv` files are also read, but they cannot be reliably associated
with one of several repeated runs because the previous logger overwrote them.

The executable writes `ans.csv` and `experiment.json` into the experiment
directory. When passing `--out-dir` explicitly, use a new directory for each
experiment: reusing an existing output directory replaces its summary and
metadata (and run-specific trace files may be overwritten).

**Cooling schedule note:** in the current `MultiDimSA::run()` implementation,
`ALPHA` is recalculated from `T_end`, `T_0` and `KMAX`, overriding the value
provided through `--alpha`. `experiment.json` records both the CLI argument
and the effective value used by this implementation. This report tooling does
not change the annealing schedule itself.
