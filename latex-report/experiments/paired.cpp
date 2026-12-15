// Парные измерения для отчёта. Вызов из корня проекта приведён в run.sh.
#include "MultiDimSA.h"
#include "CooperativeSA.h"
#include "GKLS/GKLSProblem.hpp"
#include "hooke_jeeves.h"

using Point = MathVec<double>;

void writePoint(const vector<double>& point) {
    for (size_t i = 0; i < point.size(); ++i) {
        if (i) cout << ", ";
        cout << point[i];
    }
}

int main(int argc, char** argv) {
    if (argc != 4) return 1;
    const int dim = stoi(argv[1]);
    const unsigned steps = stoul(argv[2]);
    const string method = argv[3];
    ExchangeConfig config;
    if (method == "worst-replacement") config.strategy = ExchangeStrategy::WorstReplacement;
    else if (method == "probabilistic") config.strategy = ExchangeStrategy::Probabilistic;
    else if (method == "stagnation") config.strategy = ExchangeStrategy::Stagnation;
    else if (method != "best-wins" && method != "multistart" && method != "single") return 1;

    // Обмена после последнего шага в CooperativeSA нет.
    const unsigned interval = method == "multistart" ? steps : 1000;
    cout << setprecision(17)
         << "#;run_id;OPT_Point;OPT_E;SA_Point_before_local;SA_E_before_local;"
            "SA_Point;SA_E;local_evaluations\n";
    for (int id = 1; id <= 100; ++id) {
        TGKLSProblem task(id, dim);
        vector<double> lower, upper;
        task.GetBounds(lower, upper);
        auto objective = [&](const vector<double>& x) { return task.ComputeFunction(x); };
        auto energy = [&](const Point& x) { return objective(x.GetRawVector()); };
        for (int run = 1; run <= 5; ++run) {
            Point best = method == "single"
                ? MultiDimSA(steps, lower, upper, energy).run(steps)
                : CooperativeSA(lower, upper, energy, 5, interval, config).run(steps);
            const auto& start = best.GetRawVector();
            const auto local = hooke_jeeves::minimize(objective, start, {}, {lower, upper});
            const double before = energy(best);
            const bool improved = isfinite(local.value) && local.value < before;
            cout << id << ';' << run << ';';
            writePoint(task.GetOptimumPoint());
            cout << ';' << task.GetOptimumValue() << ';';
            writePoint(start);
            cout << ';' << before << ';';
            writePoint(improved ? local.point : start);
            cout << ';' << (improved ? local.value : before) << ';' << local.evaluations << endl;
        }
    }
    return cout ? 0 : 1;
}
