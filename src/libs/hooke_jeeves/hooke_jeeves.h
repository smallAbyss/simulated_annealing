#ifndef HOOKE_JEEVES_H
#define HOOKE_JEEVES_H

#include <cstddef>
#include <functional>
#include <vector>

namespace hooke_jeeves {

using Point = std::vector<double>;
using Objective = std::function<double(const Point&)>;

struct Options {
    double initial_step = 0.02;
    double tolerance = 0.0001;
    double step_multiplier = 2.0;
    std::size_t max_evaluations = 100000;
};

struct Bounds {
    Point lower;
    Point upper;
};

struct Result {
    Point point;
    double value;
    std::size_t evaluations;
};

// Empty bounds mean an unbounded search. Otherwise the start must lie in the box.
// The objective can return +infinity for additional constraints. If no finite
// objective value is found, the result contains the starting point and +infinity.
Result minimize(const Objective& objective, const Point& start,
                const Options& options = Options{}, const Bounds& bounds = Bounds{});

} // namespace hooke_jeeves

#endif
