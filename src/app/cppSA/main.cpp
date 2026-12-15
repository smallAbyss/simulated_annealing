#include <iostream>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <fstream>
#include <random>
#include <iomanip>
#include <limits>
#include <locale>
#include <optional>
#include <type_traits>

#include "cxxopts.hpp"
#include "hooke_jeeves.h"

#include "SA.h"
#include "CooperativeSA.h"
#include "OMP_SA.h"
#include "le_OMP_SA.h"

#include "Hill/HillProblem.hpp"
#include "GKLS/GKLSConstrainedProblem.hpp"
#include "Shekel/ShekelProblem.hpp"
#include "Grishagin/GrishaginConstrainedProblem.hpp"
#include "Grishagin/grishagin_function.hpp"
#include "GKLS/GKLSProblem.hpp"

using namespace std;

// # define SA_CLASS le_OMP_SA
# define SA_CLASS MultiDimSA
int TASK_NUM = 52;

int DIM = 0;
bool RUN_ALL_TASK = false; 


    

const size_t STARTS_NUM = 5;
// const int MAX_TASK_NUM = 100;

using Log = Logger<MathVec<double>>;

struct CooperativeConfig {
    bool enabled = false;
    int chains = 4;
    int exchange_interval = 1000;
    int stagnation_steps = 5000;
    ExchangeConfig exchange;
};

void writeExperimentMetadata(const LoggerConfig& cfg, const CooperativeConfig& cooperative,
                             bool refine_locally) {
    const auto path = std::filesystem::path(cfg.dir) / "experiment.json";
    std::ofstream out(path);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10) << std::boolalpha
        << "{\n"
        << "  \"mode\": \"" << (RUN_ALL_TASK ? "all_tasks" : "single_task") << "\",\n"
        << "  \"task_start\": " << (RUN_ALL_TASK ? 1 : TASK_NUM) << ",\n"
        << "  \"task_end\": " << (RUN_ALL_TASK ? 100 : TASK_NUM) << ",\n"
        << "  \"runs_per_task\": " << STARTS_NUM << ",\n"
        << "  \"kmax\": " << KMAX << ",\n"
        << "  \"alpha_temp_argument\": ";
    if (std::isfinite(ALPHA_TEMP))
        out << ALPHA_TEMP;
    else
        out << "null";

    if (cooperative.enabled) {
        const auto strategy = cooperative.exchange.strategy;
        const char* algorithm = "Best-wins";
        switch (strategy) {
        case ExchangeStrategy::BestWins: break;
        case ExchangeStrategy::WorstReplacement: algorithm = "Worst replacement"; break;
        case ExchangeStrategy::Probabilistic: algorithm = "Probabilistic migration"; break;
        case ExchangeStrategy::Stagnation: algorithm = "Stagnation-based migration"; break;
        }
        out << ",\n  \"algorithm\": \"" << algorithm << '"'
            << ",\n  \"chains\": " << cooperative.chains
            << ",\n  \"exchange_interval\": " << cooperative.exchange_interval;
        const char* alpha_key = strategy == ExchangeStrategy::BestWins
            ? "effective_alpha_in_BestWinsSA" : "effective_alpha_in_CooperativeSA";
        out << ",\n  \"" << alpha_key << "\": " << CooperativeSA::coolingFactor(KMAX);
        if (strategy == ExchangeStrategy::Probabilistic)
            out << ",\n  \"migration_probability\": " << cooperative.exchange.migration_probability;
        if (strategy == ExchangeStrategy::Stagnation)
            out << ",\n  \"stagnation_steps\": " << cooperative.exchange.stagnation_steps;
    } else if (std::is_same_v<SA_CLASS, MultiDimSA>) {
        out << ",\n  \"algorithm\": \"MultiDimSA\"";
        if (KMAX > 0)
            out << ",\n  \"effective_alpha_in_MultiDimSA\": " << MultiDimSA::coolingFactor(KMAX);
    }

    out << ",\n  \"dim\": " << DIM
        << ",\n  \"local_search\": \"" << (refine_locally ? "Hooke-Jeeves" : "disabled") << '"'
        << ",\n  \"trace_enabled\": " << cfg.trace_steps
        << ",\n  \"trace_stride\": " << cfg.trace_stride << "\n}\n";
    out.close();
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

double task_run(int task_num, unsigned Kmax, Log& log, int run_id, const CooperativeConfig& cooperative,
                bool refine_locally) {
    cout << task_num << "\n";

    // setUp task
    vector<double> low_bounds, upper_bounds;
    TGKLSProblem task(task_num, DIM);
    task.GetBounds(low_bounds, upper_bounds);
    MathVec<double> lowBound(low_bounds), upperBound(upper_bounds);

    const auto objective = [&task](const std::vector<double>& x) {
        return task.ComputeFunction(x);
    };
    const auto energy = [&objective](const MathVec<double>& x) {
        return objective(x.GetRawVector());
    };

    log.beginTask(task_num, run_id);
    auto run = [&](auto& sa) {
        sa.setObserver(&log);
        return sa.run(Kmax);
    };

    MathVec<double> sa_ans;
    if (cooperative.enabled) {
        CooperativeSA sa(lowBound, upperBound, energy, cooperative.chains,
                         cooperative.exchange_interval, cooperative.exchange);
        sa_ans = run(sa);
    } else {
        SA_CLASS sa(Kmax, lowBound, upperBound, energy);
        sa_ans = run(sa);
    }

    if (!refine_locally)
        return log.endTask(sa_ans, energy(sa_ans), task.GetOptimumPoint(), task.GetOptimumValue());

    std::optional<double> energy_before;
    const auto local = hooke_jeeves::minimize(
        [&](const hooke_jeeves::Point& x) {
            const double value = objective(x);
            // Hooke-Jeeves evaluates its starting point first.
            if (!energy_before) energy_before = value;
            return value;
        }, sa_ans.GetRawVector(), {}, {low_bounds, upper_bounds});

    const double original_energy = energy_before.value();
    double final_energy = original_energy;
    if (std::isfinite(local.value) && local.value < original_energy) {
        sa_ans = MathVec<double>(local.point);
        final_energy = local.value;
    }
    return log.endTask(sa_ans, final_energy, task.GetOptimumPoint(), task.GetOptimumValue(),
                       LocalSearchStats{original_energy, local.evaluations});
}

int main(int argc, char** argv) {
    CooperativeConfig cooperative;
    std::string strategy_name;
    bool refine_locally = true;

    // KMAX = 0; // значение по умолчанию
    // RUN_ALL_TASK = false;
    // ALPHA_TEMP = 1.0;
    
    try {
        cxxopts::Options options("SA", "Парсер аргументов");

        options.add_options()
            ("k,kmax", "Максимальное значение KMAX", cxxopts::value<unsigned>(KMAX))
            ("d,dim", "Размерность GKLS (по умолчанию 0, укажите явно)", cxxopts::value<int>(DIM))
            ("t,task", "Task number", cxxopts::value<int>(TASK_NUM))
            ("run-all", "Флаг RUN_ALL_TASK (включён, если указан)")
            ("a,alpha", "Значение ALPHA_TEMP", cxxopts::value<double>(ALPHA_TEMP))
            ("no-local-search", "Отключить уточнение методом Хука — Дживса")
            ("best-wins", "Кооперативный отжиг Best-wins")
            ("exchange-strategy", "best-wins | worst-replacement | probabilistic | stagnation",
                cxxopts::value<std::string>(strategy_name))
            ("migration-probability", "Вероятность попытки миграции (по умолчанию 0.2)",
                cxxopts::value<double>(cooperative.exchange.migration_probability))
            ("stagnation-steps", "Шагов без личного рекорда (по умолчанию 5000)",
                cxxopts::value<int>(cooperative.stagnation_steps))
            ("chains", "Число цепочек (по умолчанию 4)", cxxopts::value<int>(cooperative.chains))
            ("exchange-interval", "Шагов между обменами (по умолчанию 1000)",
                cxxopts::value<int>(cooperative.exchange_interval))
            ("h,help", "Показать помощь");

        auto result = options.parse(argc, argv);

        if (result.count("help")) {
            std::cout << options.help() << std::endl;
            return 0;
        }

        if (DIM < 2 || DIM >= NUM_RND) {
            std::cerr << "Укажите --dim от 2 до " << NUM_RND - 1 << '\n';
            return 1;
        }

        // RUN_ALL_TASK - флаг: если опция присутствовала, ставим true
        if (result.count("run-all")) {
            RUN_ALL_TASK = true;
        }

        refine_locally = result.count("no-local-search") == 0;
        const bool best_wins = result.count("best-wins") != 0;
        const bool explicit_strategy = result.count("exchange-strategy") != 0;
        cooperative.enabled = best_wins || explicit_strategy;
        if (best_wins && explicit_strategy && strategy_name != "best-wins")
            throw std::invalid_argument("--best-wins совместим только с --exchange-strategy best-wins");

        auto& exchange = cooperative.exchange;
        if (explicit_strategy) {
            if (strategy_name == "best-wins") exchange.strategy = ExchangeStrategy::BestWins;
            else if (strategy_name == "worst-replacement") exchange.strategy = ExchangeStrategy::WorstReplacement;
            else if (strategy_name == "probabilistic") exchange.strategy = ExchangeStrategy::Probabilistic;
            else if (strategy_name == "stagnation") exchange.strategy = ExchangeStrategy::Stagnation;
            else throw std::invalid_argument("Неизвестная стратегия обмена: " + strategy_name);
        }
        if (result.count("migration-probability") &&
            (!cooperative.enabled || exchange.strategy != ExchangeStrategy::Probabilistic))
            throw std::invalid_argument("--migration-probability требует стратегию probabilistic");
        if (result.count("stagnation-steps") &&
            (!cooperative.enabled || exchange.strategy != ExchangeStrategy::Stagnation))
            throw std::invalid_argument("--stagnation-steps требует стратегию stagnation");
        if (exchange.strategy == ExchangeStrategy::Probabilistic &&
            !(exchange.migration_probability >= 0 && exchange.migration_probability <= 1))
            throw std::invalid_argument("--migration-probability должна быть от 0 до 1");
        if (exchange.strategy == ExchangeStrategy::Stagnation && cooperative.stagnation_steps <= 0)
            throw std::invalid_argument("--stagnation-steps должен быть положительным");
        exchange.stagnation_steps = cooperative.stagnation_steps;

        if (cooperative.enabled &&
            (KMAX == 0 || cooperative.chains <= 0 || cooperative.exchange_interval <= 0))
            throw std::invalid_argument("Кооперативный отжиг требует положительных --kmax, --chains и --exchange-interval");

        std::cout << "KMAX = " << KMAX << "\n"
                  << "RUN_ALL_TASK = " << std::boolalpha << RUN_ALL_TASK << "\n"
                  << "ALPHA_TEMP = " << ALPHA_TEMP << "\n\n";

    } catch (const std::exception& e) {
        std::cerr << "Ошибка парсинга: " << e.what() << std::endl;
        return 1;
    }

    LoggerConfig cfg;
    cfg.dir          = "./data/tmp_run";
    cfg.trace_steps  = true; //!RUN_ALL_TASK;   // step-by-step only for a single task
    cfg.trace_stride = 10000;             // 1 = every iteration
    cfg.echo_console = !RUN_ALL_TASK;
    Log log(cfg);
    try {
        writeExperimentMetadata(cfg, cooperative, refine_locally);
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }

    if (RUN_ALL_TASK)
        for (int i = 1; i < 101; ++i) {
            double dif = 12;    
            for (int j = 0; j < STARTS_NUM; ++j) {
                double dif_tmp = task_run(i, KMAX, log, j + 1, cooperative, refine_locally);
                dif = dif < dif_tmp ? dif : dif_tmp;
            }
            // cout << "\nBest dif: " << dif << endl;
        }
    else {
        for (int i = 0; i < STARTS_NUM; i++)
            task_run(TASK_NUM, KMAX, log, i + 1, cooperative, refine_locally);
    }
}
