"""Доля успешных запусков при разных допусках для парной серии GKLS."""
import matplotlib.pyplot as plt
from summary import DATA, ROOT, read

rows = read(DATA / "report_paired/5d_100000_single.csv", 5, 5)
fig, ax = plt.subplots(figsize=(7, 3.1), layout="constrained")
ax.set_xscale("log")
ax.set_xlim(1e-5, 5)
ax.set_ylim(0, 104)
ax.set_xlabel(r"Допуск $\varepsilon$ по евклидову расстоянию")
ax.set_ylabel("Успешные запуски, %")
ax.grid(axis="y", color="#dce1e6")
ax.axvline(1e-3, color="#666666", lw=1, ls=":")
for stage, label, color, style in [
    ("before", "Отжиг", "#a13c12", "--"),
    ("after", "Отжиг и локальный поиск", "#006566", "-"),
]:
    values = sorted(r[stage]["l2"] for r in rows)
    ax.step([1e-6, *values, 5], [100 * i / len(rows) for i in range(len(rows) + 1)] + [100],
            where="post", label=label, color=color, ls=style, lw=2)
    rate = 100 * sum(x < 1e-3 for x in values) / len(values)
    ax.plot(1e-3, rate, "o", color=color)
    ax.annotate(f"{rate:g} %".replace(".", ","), (1e-3, rate), xytext=(-7, 5),
                textcoords="offset points", ha="right", color=color, weight="bold")
ax.legend(loc="lower right", frameon=False)
fig.savefig(ROOT / "latex-report/pictures/accuracy.pdf")
