#include <iostream>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <fstream>
#include <random>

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

const int DIM = 2;
bool RUN_ALL_TASK = false; 


    

const size_t STARTS_NUM = 1;
// const int MAX_TASK_NUM = 100;

using Log = Logger<MathVec<double>>;

struct BestWinsConfig {
    bool enabled = false;
    int chains = 4;
    int exchange_interval = 1000;
};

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