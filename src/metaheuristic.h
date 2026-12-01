#ifndef MULTIFLYBY_METAHEURISTIC_H
#define MULTIFLYBY_METAHEURISTIC_H

#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <random>
#include <vector>

namespace multiflyby {

struct StageInfo {
    int asteroidId = -1;
    double epochSeconds = 0.0;
    double deltaVMps = 0.0;
    double cumulativeDeltaVMps = 0.0;
};

struct Evaluation {
    bool feasible = false;
    double totalDeltaVMps = std::numeric_limits<double>::infinity();
    std::vector<StageInfo> stages;
};

using DPEvaluator = std::function<Evaluation(const std::vector<int>&)>;

enum class MoveType { Swap = 0, Relocate = 1, TwoOpt = 2 };

struct Config {
    int asteroidCount = 5;             // Quantidade fixa de asteroides por execucao.
    int iterations = 200;
    int neighborsPerIteration = 20;    // Amostra de movimentos avaliados por iteracao.
    int greedyCandidateSamples = 24;   // Candidatos testados em cada passo guloso.
    int greedyRestarts = 3;
    int tabuTenure = 12;
    int stagnationLimit = 35;
    double initialTemperature = 250.0; // m/s; ajustar por testes preliminares.
    double coolingRate = 0.97;
    unsigned long long randomSeed = 42;
};

struct IterationInfo {
    int iteration = 0;
    double temperature = 0.0;
    double currentDeltaVMps = std::numeric_limits<double>::infinity();
    double bestDeltaVMps = std::numeric_limits<double>::infinity();
    bool accepted = false;
    bool aspirationUsed = false;
    std::size_t dpEvaluations = 0;
};

struct SearchResult {
    bool success = false;
    std::vector<int> sequence;
    Evaluation evaluation;
    std::vector<IterationInfo> history;
    std::size_t dpEvaluations = 0;
    std::size_t cacheHits = 0;
};

class HybridTabuSA {
public:
    HybridTabuSA(Config config, DPEvaluator evaluator);
    SearchResult run(int initialBodyId, const std::vector<int>& asteroidPool);

private:
    struct Move {
        MoveType type = MoveType::Swap;
        int i = 0;
        int j = 0;
        std::string tabuKey;
        std::string inverseTabuKey;
    };

    Config config_;
    DPEvaluator evaluator_;
    unsigned long long seed_;

    std::vector<std::string> tabuQueue_;
    std::vector<IterationInfo> history_;
    std::size_t dpEvaluations_ = 0;
    std::size_t cacheHits_ = 0;
    std::unordered_map<std::string, Evaluation> cache_;

    Evaluation evaluate(const std::vector<int>& sequence);
    bool buildGreedy(int initialBodyId,
                     const std::vector<int>& asteroidPool,
                     std::mt19937_64& rng,
                     std::vector<int>& sequence,
                     Evaluation& evaluation);
    Move makeMove(std::size_t sequenceSize,
                  std::mt19937_64& rng,
                  int forcedType = -1) const;
    static void applyMove(std::vector<int>& sequence, const Move& move);
    static std::string sequenceKey(const std::vector<int>& sequence);
    static bool better(const Evaluation& a, const Evaluation& b);
    bool isTabu(const std::string& key) const;
    void rememberTabu(const Move& move);
};

void writeMetricsCsv(const std::string& path,
                     const std::vector<IterationInfo>& history);

void writeSolutionTxt(const std::string& path,
                      const std::string& problemName,
                      const SearchResult& result,
                      std::size_t totalDPEvaluations);

} // namespace multiflyby

#endif
