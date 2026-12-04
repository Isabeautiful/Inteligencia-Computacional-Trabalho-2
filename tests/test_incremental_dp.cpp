#include "dp_incremental_adapter.h"

#include "DP_flyby_2impulse_user_function.h"

#include <cassert>
#include <cmath>
#include <iostream>

int problem_case = 4;
bool dp_metaheuristic_apply_terminal_rendezvous = true;
bool dp_metaheuristic_windows = true;
double dp_metaheuristic_time_start = 0.0;
double dp_metaheuristic_time_end = 1.0e9;
double dp_metaheuristic_max_leg_seconds = 1.0e9;
double dp_metaheuristic_time_origin = 1000.0;
double dp_metaheuristic_stage_gap = 1000.0;
int dp_metaheuristic_grid_points = 3;

std::vector<double> possible_t_values(const std::vector<int>&, int stage,
                                      std::vector<state_flyby_lambert>&) {
    const double center = 1000.0 * static_cast<double>(stage + 1);
    return {center, center + 10.0, center + 20.0};
}

bool check_t(double previousTime, double currentTime, int, int) {
    return previousTime < -1.0e6 || currentTime > previousTime;
}

void compute_rv_dv(std::vector<int>, state_flyby_lambert& previous,
                   int departureId, int currentId, double currentTime,
                   double* arrivalRv, double& dv, double& totalDv) {
    for (int i = 0; i < 6; ++i) arrivalRv[i] = 0.0;
    arrivalRv[0] = static_cast<double>(currentId);
    arrivalRv[3] = currentTime;
    dv = 100.0 + std::fabs(static_cast<double>(currentId - departureId));
    if (dp_metaheuristic_apply_terminal_rendezvous) dv += 50.0;
    totalDv = previous.total_dv + dv;
}

int main() {
    using multiflyby::IncrementalDPCache;
    using multiflyby::evaluateDPIncremental;

    IncrementalDPCache sharedCache(1); // cache pequena para exercitar a evicao FIFO
    const std::vector<int> routeA{-3, 10, 20};
    const std::vector<int> routeB{-3, 10, 30};

    const auto resultA = evaluateDPIncremental(routeA, true, sharedCache);
    assert(resultA.status == 1);
    assert(resultA.path.size() == routeA.size());

    const std::size_t transitionsBeforeB = sharedCache.stats().transitionEvaluations;
    const auto resultBIncremental = evaluateDPIncremental(routeB, true, sharedCache);
    const std::size_t transitionsForBIncremental =
        sharedCache.stats().transitionEvaluations - transitionsBeforeB;
    assert(resultBIncremental.status == 1);
    assert(sharedCache.stats().prefixCacheHits >= 1);
    assert(sharedCache.stats().prefixLayersReused >= 2);
    assert(sharedCache.stats().prefixCacheEvictions >= 1);

    IncrementalDPCache freshCache;
    const auto resultBFresh = evaluateDPIncremental(routeB, true, freshCache);
    assert(resultBFresh.status == 1);
    assert(std::fabs(resultBIncremental.totalDeltaVMps - resultBFresh.totalDeltaVMps) < 1.0e-9);
    assert(resultBIncremental.path.size() == resultBFresh.path.size());
    for (std::size_t i = 0; i < resultBIncremental.path.size(); ++i) {
        assert(resultBIncremental.path[i].id == resultBFresh.path[i].id);
        assert(std::fabs(resultBIncremental.path[i].total_dv - resultBFresh.path[i].total_dv) < 1.0e-9);
    }
    assert(transitionsForBIncremental < freshCache.stats().transitionEvaluations);

    std::cout << "Incremental DP cache test passed: prefix reuse preserved the same route cost.\n";
    return 0;
}
