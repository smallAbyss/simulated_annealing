#pragma once

#include <algorithm>
#include <exception>
#include <omp.h>
#include <utility>
#include "SA.h"

enum class ExchangeStrategy { BestWins, WorstReplacement, Probabilistic, Stagnation };

struct ExchangeConfig {
    ExchangeStrategy strategy = ExchangeStrategy::BestWins;
    double migration_probability = 0.2;
    unsigned stagnation_steps = 5000;
};

class CooperativeSA : public SA {
    using Point = MathVec<double>;
    using Energy = std::function<double(const Point&)>;

    static constexpr double T_0 = 5.0;
    static constexpr double T_end = 0.001;

    struct Chain {
        Point current;
        Point best;
        double e_cur = 0.0;
        double e_best = 0.0;
        double temperature = T_0;
        unsigned last_progress = 0;
        std::mt19937 generator;
        std::uniform_real_distribution<double> uniform{0.0, 1.0};

        double random() { return uniform(generator); }

        bool accepts(double energy) {
            const double delta = energy - e_cur;
            return delta <= 0 || std::exp(-delta / temperature) > random();
        }
    };

    Point left_border;
    Point right_border;
    Energy calc_energy;
    int chain_count;
    unsigned exchange_interval;
    ExchangeConfig exchange;

    void exchangeStates(std::vector<Chain>& chains, int winner, unsigned done) {
        const auto& best = chains[winner];
        auto copyRecord = [&best](Chain& recipient) {
            recipient.current = best.best;
            recipient.best = best.best;
            recipient.e_cur = recipient.e_best = best.e_best;
        };

        switch (exchange.strategy) {
        case ExchangeStrategy::BestWins:
            for (auto& chain : chains) copyRecord(chain);
            break;
        case ExchangeStrategy::WorstReplacement: {
            auto worst = std::max_element(chains.begin(), chains.end(),
                [](const Chain& a, const Chain& b) { return a.e_cur < b.e_cur; });
            copyRecord(*worst);
            break;
        }
        case ExchangeStrategy::Probabilistic: {
            struct State {
                Point point;
                double energy;
            };
            std::vector<State> before;
            before.reserve(chains.size());
            for (const auto& chain : chains) before.push_back({chain.current, chain.e_cur});

            for (size_t id = 0; id < chains.size(); ++id) {
                auto& chain = chains[id];
                const auto& donor = before[id == 0 ? chains.size() - 1 : id - 1];
                if (chain.random() < exchange.migration_probability && chain.accepts(donor.energy)) {
                    chain.current = donor.point;
                    chain.e_cur = donor.energy;
                }
            }
            break;
        }
        case ExchangeStrategy::Stagnation: {
            auto isStagnant = [&](const Chain& chain) {
                return done - chain.last_progress >= exchange.stagnation_steps;
            };
            const Chain* donor = nullptr;
            for (const auto& chain : chains) {
                if (!isStagnant(chain) && (!donor || chain.e_cur < donor->e_cur))
                    donor = &chain;
            }
            if (!donor) break;

            for (auto& chain : chains) {
                if (isStagnant(chain)) {
                    chain.current = donor->current;
                    chain.e_cur = donor->e_cur;
                    chain.last_progress = done;
                }
            }
            break;
        }
        }
    }

    void runBlock(Chain& chain, int id, unsigned done, unsigned count, double alpha) {
        Point candidate(left_border.size());

        for (unsigned offset = 0; offset < count; ++offset) {
            chain.temperature *= alpha;

            // performing a step
            const double stepScale = 0.2 * std::sqrt(chain.temperature / T_0);
            for (size_t i = 0; i < candidate.size(); ++i) {
                const double width = right_border[i] - left_border[i];
                const double x = chain.current[i] + (2 * chain.random() - 1) * stepScale * width;

                // отражения, если вышли за границу, triangle wave
                double t = std::fmod(x - left_border[i], 2 * width);
                if (t < 0) t += 2 * width;
                candidate[i] = left_border[i] + (t <= width ? t : 2 * width - t);
            }

            // acceptance
            const double e_cand = calc_energy(candidate);
            const bool accepted = chain.accepts(e_cand);
            const bool new_best = accepted && e_cand < chain.e_best;
            if (accepted) {
                chain.current = candidate;
                chain.e_cur = e_cand;
            }
            if (new_best) {
                chain.best = candidate;
                chain.e_best = e_cand;
                chain.last_progress = done + offset + 1;
            }
            if (observer)
                observer->onStep({done + offset + 1, chain.temperature, chain.e_cur,
                                  e_cand, chain.e_best, accepted, new_best,
                                  chain.current, candidate, id});
        }
    }

public:
    // Energy evaluations and observer step handlers may be called concurrently.
    CooperativeSA(Point left, Point right, Energy energy, int chains, unsigned interval,
                  ExchangeConfig exchange_config = {})
        : SA(0), left_border(std::move(left)), right_border(std::move(right)),
          calc_energy(std::move(energy)),
          chain_count(chains),
          exchange_interval(interval), exchange(exchange_config)
    {
        if (chains <= 0 || interval == 0)
            throw std::invalid_argument("Cooperative SA requires positive chains and exchange interval");
        if (exchange.strategy == ExchangeStrategy::Probabilistic &&
            !(exchange.migration_probability >= 0 && exchange.migration_probability <= 1))
            throw std::invalid_argument("Migration probability must be between 0 and 1");
        if (exchange.strategy == ExchangeStrategy::Stagnation && exchange.stagnation_steps == 0)
            throw std::invalid_argument("Stagnation steps must be positive");
        if (left_border.size() == 0 || left_border.size() != right_border.size())
            throw std::invalid_argument("Cooperative SA requires matching nonempty bounds");
        for (size_t i = 0; i < left_border.size(); ++i) {
            const double width = right_border[i] - left_border[i];
            if (width <= 0 || !std::isfinite(2 * width))
                throw std::invalid_argument("Cooperative SA requires finite, increasing bounds");
        }
    }

    static double coolingFactor(unsigned k_max) {
        return std::pow(T_end / T_0, 1.0 / k_max);
    }

    Point run(unsigned k_max) {
        if (k_max == 0)
            throw std::invalid_argument("Cooperative SA requires positive kmax");
        const double alpha = coolingFactor(k_max);

        //  random_device - source of random numbers
        std::vector<Chain> chains(chain_count);
        std::vector<std::exception_ptr> errors(chain_count);
        std::random_device basic_seed;
        if (observer) observer->onChainsBegin(chain_count);

        // setUp start-point for all chains chains
        for (int id = 0; id < chain_count; ++id) {
            auto& chain = chains[id];
            std::seed_seq seeds{basic_seed(), static_cast<unsigned>(id)};
            chain.generator.seed(seeds);

            chain.current = Point(left_border.size());
            for (size_t i = 0; i < left_border.size(); ++i)
                chain.current[i] = left_border[i] + chain.random() * (right_border[i] - left_border[i]);
            chain.best = chain.current;
            chain.e_best = chain.e_cur = calc_energy(chain.current);
            if (observer) observer->onChainStart(id, chain.current, chain.e_cur, k_max);
        }

        int winner = 0;
        std::exception_ptr failure;
        const int threads = std::min(chain_count, omp_get_max_threads());
        #pragma omp parallel num_threads(threads)
        {
            for (unsigned done = 0; done  < k_max;) {
                const unsigned count = std::min(exchange_interval, k_max - done);
                #pragma omp for schedule(static)
                for (int id = 0; id < chain_count; ++id) {
                    try {
                        runBlock(chains[id], id, done, count, alpha);
                    } catch (...) {
                        errors[id] = std::current_exception();
                    }
                }

                done += count;
                #pragma omp single
                {
                    winner = 0;
                    for (int id = 0; id < chain_count; ++id) {
                        if (errors[id]) {
                            failure = errors[id];
                            break;
                        }
                        if (chains[id].e_best < chains[winner].e_best) winner = id;
                    }
                    if (!failure && done < k_max &&
                        (chain_count > 1 || exchange.strategy == ExchangeStrategy::BestWins)) {
                        try {
                            exchangeStates(chains, winner, done);
                        } catch (...) {
                            failure = std::current_exception();
                        }
                    }
                }
                if (failure) break;
            }
        }
        if (failure) std::rethrow_exception(failure);
        return chains[winner].best;
    }
};
