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
#include <type_traits>

#include "cxxopts.hpp"

#include "SA.h"
#include "BestWinsSA.h"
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


    

const size_t STARTS_NUM = 1;
// const int MAX_TASK_NUM = 100;

using Log = Logger<MathVec<double>>;

struct BestWinsConfig {
    bool enabled = false;
    int chains = 4;
    int exchange_interval = 1000;
};

void writeExperimentMetadata(const LoggerConfig& cfg, const BestWinsConfig& best_wins) {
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

    if (best_wins.enabled) {
        out << ",\n  \"algorithm\": \"Best-wins\""
            << ",\n  \"chains\": " << best_wins.chains
            << ",\n  \"exchange_interval\": " << best_wins.exchange_interval
            << ",\n  \"effective_alpha_in_BestWinsSA\": " << BestWinsSA::coolingFactor(KMAX);
    } else if (std::is_same_v<SA_CLASS, MultiDimSA>) {
        out << ",\n  \"algorithm\": \"MultiDimSA\"";
        if (KMAX > 0)
            out << ",\n  \"effective_alpha_in_MultiDimSA\": " << MultiDimSA::coolingFactor(KMAX);
    }

    out << ",\n  \"dim\": " << DIM
        << ",\n  \"trace_enabled\": " << cfg.trace_steps
        << ",\n  \"trace_stride\": " << cfg.trace_stride << "\n}\n";
    out.close();
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

double task_run(int task_num, unsigned Kmax, Log& log, int run_id, const BestWinsConfig& best_wins) {
    cout << task_num << "\n";

    // setUp task
    vector<double> low_bounds, upper_bounds;
    TGKLSProblem task(task_num, DIM);
    task.GetBounds(low_bounds, upper_bounds);
    MathVec<double> lowBound(low_bounds), upperBound(upper_bounds);

    std::function<double(const MathVec<double>&)> EnergyCalc =
        [&task](const MathVec<double>& x) { return task.ComputeFunction({ x.GetRawVector() }); };

    log.beginTask(task_num, best_wins.enabled ? run_id : 1);
    auto run = [&](auto& sa) {
        sa.setObserver(&log);
        return sa.run(Kmax);
    };

    MathVec<double> sa_ans;
    if (best_wins.enabled) {
        BestWinsSA sa(lowBound, upperBound, EnergyCalc, best_wins.chains, best_wins.exchange_interval);
        sa_ans = run(sa);
    } else {
        SA_CLASS sa(Kmax, lowBound, upperBound, EnergyCalc);
        sa_ans = run(sa);
    }

    return log.endTask(sa_ans, EnergyCalc(sa_ans),
                       task.GetOptimumPoint(), task.GetOptimumValue());
}

int main(int argc, char** argv) {
    BestWinsConfig best_wins;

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
            ("best-wins", "Кооперативный отжиг Best-wins")
            ("chains", "Число цепочек Best-wins (по умолчанию 4)", cxxopts::value<int>(best_wins.chains))
            ("exchange-interval", "Шагов между обменами (по умолчанию 1000)",
                cxxopts::value<int>(best_wins.exchange_interval))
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

        best_wins.enabled = result.count("best-wins") != 0;
        if (best_wins.enabled &&
            (KMAX == 0 || best_wins.chains <= 0 || best_wins.exchange_interval <= 0)) {
            std::cerr << "Best-wins требует положительных --kmax, --chains и --exchange-interval\n";
            return 1;
        }

        std::cout << "KMAX = " << KMAX << "\n"
                  << "RUN_ALL_TASK = " << std::boolalpha << RUN_ALL_TASK << "\n"
                  << "ALPHA_TEMP = " << ALPHA_TEMP << "\n\n";

    } catch (const cxxopts::exceptions::exception& e) {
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
        writeExperimentMetadata(cfg, best_wins);
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }

    if (RUN_ALL_TASK)
        for (int i = 1; i < 101; ++i) {
            double dif = 12;    
            for (int j = 0; j < STARTS_NUM; ++j) {
                double dif_tmp = task_run(i, KMAX, log, j + 1, best_wins);
                dif = dif < dif_tmp ? dif : dif_tmp;
            }
            // cout << "\nBest dif: " << dif << endl;
        }
    else {
        for (int i = 0; i < STARTS_NUM; i++)
            task_run(TASK_NUM, KMAX, log, i + 1, best_wins);
    }
}