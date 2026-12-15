// Adapted from Globalizer's LocalMethod by V. Sovrasov.
// Copyright (c) 2015 by UNN. All Rights Reserved. See LICENSE.

#include "hooke_jeeves.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace hooke_jeeves {

Result minimize(const Objective& objective, const Point& start,
                const Options& options, const Bounds& bounds)
{
    if (!objective || start.empty()) {
        throw std::invalid_argument("Provide an objective and a nonempty starting point");
    }
    if (!std::isfinite(options.initial_step) || options.initial_step <= 0 ||
        !std::isfinite(options.tolerance) || options.tolerance <= 0 ||
        !std::isfinite(options.step_multiplier) || options.step_multiplier <= 1 ||
        options.max_evaluations == 0) {
        throw std::invalid_argument("Invalid Hooke-Jeeves options");
    }

    const bool bounded = !bounds.lower.empty() || !bounds.upper.empty();
    if (bounded && (bounds.lower.size() != start.size() || bounds.upper.size() != start.size())) {
        throw std::invalid_argument("Bounds must match the dimension of the starting point");
    }
    const auto inside_bounds = [&](const Point& point) {
        for (std::size_t i = 0; i < point.size(); ++i) {
            if (!std::isfinite(point[i]) ||
                (bounded && !(bounds.lower[i] <= point[i] && point[i] <= bounds.upper[i]))) {
                return false;
            }
        }
        return true;
    };
    if (!inside_bounds(start)) {
        throw std::invalid_argument("The starting point must be finite and inside the bounds");
    }

    const double infinity = std::numeric_limits<double>::infinity();
    std::size_t evaluations = 0;
    const auto evaluate = [&](const Point& point) {
        if (evaluations >= options.max_evaluations || !inside_bounds(point)) {
            return infinity;
        }
        ++evaluations;
        const double value = objective(point);
        return std::isfinite(value) ? value : infinity;
    };

    Point best = start;
    double best_value = evaluate(best);
    Point candidate = best;
    double step = options.initial_step;
    bool try_pattern = false;

    while (evaluations < options.max_evaluations) {
        if (!try_pattern) {
            candidate = best;
        }
        double candidate_value = try_pattern ? evaluate(candidate) : best_value;

        for (std::size_t i = 0; i < candidate.size() && evaluations < options.max_evaluations; ++i) {
            const double coordinate = candidate[i];
            candidate[i] = coordinate + step;
            const double right_value = candidate[i] != coordinate ? evaluate(candidate) : infinity;
            if (right_value < candidate_value) {
                candidate_value = right_value;
                continue;
            }

            candidate[i] = coordinate - step;
            const double left_value = candidate[i] != coordinate ? evaluate(candidate) : infinity;
            if (left_value < candidate_value) {
                candidate_value = left_value;
            } else {
                candidate[i] = coordinate;
            }
        }

        if (candidate_value < best_value) {
            for (std::size_t i = 0; i < best.size(); ++i) {
                const double previous = best[i];
                best[i] = candidate[i];
                candidate[i] = std::fma(options.step_multiplier, best[i] - previous, best[i]);
            }
            best_value = candidate_value;
            try_pattern = true;
        } else if (try_pattern) {
            try_pattern = false;
        } else {
            const double reduced_step = step / options.step_multiplier;
            if (step <= options.tolerance || reduced_step >= step) {
                break;
            }
            step = reduced_step;
        }
    }

    return Result{std::move(best), best_value, evaluations};
}

} // namespace hooke_jeeves
