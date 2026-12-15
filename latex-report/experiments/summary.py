"""Пересчёт таблиц GKLS из CSV. Путь к парным сериям можно указать аргументом."""
import csv
import sys
from collections import Counter
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/python"))
from analysis.core import parse_point, point_distances

DATA = ROOT / "data/experiments"
EPS = (1e-1, 1e-2, 1e-3, 1e-4)


def read(path, dim, repeats):
    with path.open(encoding="utf-8-sig") as file:
        rows = list(csv.DictReader(file, delimiter=";"))
    expected = {(i, j) for i in range(1, 101) for j in range(1, repeats + 1)}
    assert len(rows) == len(expected)
    if path.parent.name == "ex-mult-5d-100k-5starts":
        # В старой сводке у всех пяти стартов run_id = 1.
        assert Counter(int(r["#"]) for r in rows) == {i: repeats for i in range(1, 101)}
    else:
        assert {(int(r["#"]), int(r["run_id"])) for r in rows} == expected
    for row in rows:
        opt = parse_point(row["OPT_Point"])
        for column, key in [("SA_Point", "after"), ("SA_Point_before_local", "before")]:
            if column not in row:
                continue
            x = parse_point(row[column])
            assert len(x) == len(opt) == dim and all(abs(a) <= 1 for a in x)
            row[key] = point_distances(x, opt)
            row[key]["old"] = sum(abs(abs(a) - abs(b)) for a, b in zip(x, opt))
        if row.get("SA_E_before_local"):
            assert float(row["SA_E"]) <= float(row["SA_E_before_local"])
            assert 0 < int(row["local_evaluations"]) <= 100000
    return rows


def show(name, rows, repeats):
    print(name)
    print("energy error < 0.001", sum(abs(float(r["SA_E"]) - float(r["OPT_E"])) < 1e-3
                                      for r in rows))
    for stage in ("before", "after"):
        if stage not in rows[0]:
            continue
        for norm in ("old", "l1", "l2", "linf"):
            distances = [r[stage][norm] for r in rows]
            counts = [sum(x < eps for x in distances) for eps in EPS]
            hits = Counter(r["#"] for r in rows if r[stage][norm] < 1e-3)
            print(stage, norm, counts, "any/all", len(hits),
                  sum(v == repeats for v in hits.values()), "median", f"{median(distances):.5g}")
    if name == "exp_5d_100k_nolocal":
        for r in rows:
            if r["after"]["old"] < 0.1 <= r["after"]["l1"]:
                print("false hit", r["#"], r["run_id"], r["after"])
    if "before" in rows[0]:
        calls = [int(r["local_evaluations"]) for r in rows]
        print("local min/median/max", min(calls), median(calls), max(calls))
        print("L2 transitions", Counter((r["before"]["l2"] < 1e-3, r["after"]["l2"] < 1e-3)
                                        for r in rows))
        print("min L2 after a miss", min((r["after"]["l2"] for r in rows
                                           if r["after"]["l2"] >= 1e-3), default=None))
        print("L2 from >= 0.01 to < 0.001", sum(r["before"]["l2"] >= 1e-2
                                              and r["after"]["l2"] < 1e-3 for r in rows))
        print("L2 increased", sum(r["after"]["l2"] > r["before"]["l2"] for r in rows))
        print("after per repeat", [sum(r["after"]["l2"] < 1e-3 for r in rows
                                        if int(r["run_id"]) == j) for j in range(1, repeats + 1)])


if __name__ == "__main__":
    for name in ("exp_5d_100k_nolocal", "exp_5d_100k"):
        show(name, read(DATA / name / "ans.csv", 5, 5), 5)
    for name in ("ex-mult-5d-500k", "ex-mult-5d-100k-5starts", "ex-bestwin-5d-100k-5c-1000exch"):
        rows = read(DATA / "old" / name / "ans.csv", 5, 5 if name.endswith("5starts") else 1)
        best = [min((r for r in rows if int(r["#"]) == i), key=lambda r: float(r["SA_E"]))
                for i in range(1, 101)]
        show(name, best, 1)
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else DATA / "report_paired"
    modes = ("multistart", "best-wins", "worst-replacement", "probabilistic", "stagnation")
    for dim in (2, 3, 5, 10):
        series = ["100000_single"]
        if dim in (5, 10):
            series += ["500000_single", *(f"100000_{mode}" for mode in modes)]
        for label in series:
            path = directory / f"{dim}d_{label}.csv"
            show(path.stem, read(path, dim, 5), 5)
