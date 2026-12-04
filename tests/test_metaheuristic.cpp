#include "metaheuristic.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_set>

using namespace multiflyby;

static Evaluation fakeDP(const std::vector<int>& sequence, bool terminal) {
    Evaluation e;
    if (sequence.size() < 2) return e;
    std::unordered_set<int> ids(sequence.begin(), sequence.end());
    if (ids.size() != sequence.size()) return e;
    e.feasible = true;
    double cost = 0.0;
    for (std::size_t i = 1; i < sequence.size(); ++i) {
        cost += 100.0 + std::abs(sequence[i] - sequence[i-1]) * 7.0;
        StageInfo s;
        s.asteroidId = sequence[i];
        s.epochSeconds = static_cast<double>(i) * 86400.0;
        s.deltaVMps = cost - (e.stages.empty() ? 0.0 : e.stages.back().cumulativeDeltaVMps);
        s.cumulativeDeltaVMps = cost;
        e.stages.push_back(s);
    }
    if (terminal) cost += 250.0;
    e.totalDeltaVMps = cost;
    return e;
}

int main() {
    Config cfg;
    cfg.asteroidCount = 4;
    cfg.iterations = 40;
    cfg.neighborsPerIteration = 10;
    cfg.beamWidth = 4;
    cfg.beamCandidateSamples = 12;
    cfg.beamRestarts = 3;
    cfg.randomSeed = 123456;

    std::vector<int> pool;
    for (int id = 1; id <= 80; ++id) pool.push_back(id);

    HybridTabuSA first(cfg, fakeDP);
    const SearchResult a = first.run(0, pool);
    assert(a.success);
    assert(a.sequence.size() == 5); // origem + 4 alvos
    std::unordered_set<int> unique(a.sequence.begin(), a.sequence.end());
    assert(unique.size() == a.sequence.size());
    assert(a.evaluation.feasible);
    assert(std::isfinite(a.evaluation.totalDeltaVMps));
    assert(a.history.size() == static_cast<std::size_t>(cfg.iterations));
    assert(a.dpEvaluations > 0);
    assert(a.successfulBeamRestarts > 0);

    HybridTabuSA second(cfg, fakeDP);
    const SearchResult b = second.run(0, pool);
    assert(b.success);
    assert(a.sequence == b.sequence);
    assert(std::abs(a.evaluation.totalDeltaVMps - b.evaluation.totalDeltaVMps) < 1.0e-9);

    std::cout << "OK: Beam Search + Tabu-SA; rota sem repeticoes; reproducibilidade confirmada.\n";
    std::cout << "DP calls=" << a.dpEvaluations << ", cache hits=" << a.cacheHits
              << ", prefix bound prunes=" << a.prefixBoundPrunes << '\n';
    return 0;
}
