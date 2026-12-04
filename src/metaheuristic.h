#ifndef MULTIFLYBY_METAHEURISTIC_H
#define MULTIFLYBY_METAHEURISTIC_H

#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <random>
#include <string>
#include <unordered_map>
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

// terminalRendezvous=false avalia um prefixo intermediario; true aplica
// a condicao terminal de rendezvous ao ultimo corpo da sequencia.
using DPEvaluator = std::function<Evaluation(const std::vector<int>&, bool terminalRendezvous)>;

enum class MoveType { Swap = 0, Relocate = 1, TwoOpt = 2, Replace = 3, Insert = 4 };

struct Config {
    int asteroidCount = 5;                 // Alvos depois do corpo inicial, incluindo rendezvous.
    int iterations = 200;
    int neighborsPerIteration = 8;

    // Construcao inicial por Beam Search estocastica.
    int beamWidth = 4;
    int beamCandidateSamples = 10;
    int beamRestarts = 3;

    int tabuTenure = 14;
    int stagnationLimit = 12;
    int reheatingStagnation = 12;

    // SA: T0=0 ativa calibracao automatica. Os limites sao configuraveis.
    double initialTemperature = 0.0;
    double targetInitialAcceptance = 0.60;
    double coolingRate = 0.94;
    double minimumTemperature = 10.0;
    double maximumTemperature = 18000.0;
    double reheatingFraction = 0.55;

    // A poda por prefixo so usa custos de prefixos ja calculados pela DP.
    // Assim, a poda nao faz uma chamada DP extra e usa uma cota inferior valida:
    // o custo acumulado de um prefixo nao pode diminuir ao adicionar novas etapas.
    bool useCachedPrefixLowerBound = true;

    unsigned long long randomSeed = 42;
};

struct IterationInfo {
    int iteration = 0;
    double temperature = 0.0;
    double currentDeltaVMps = std::numeric_limits<double>::infinity();
    double bestDeltaVMps = std::numeric_limits<double>::infinity();
    bool accepted = false;
    bool aspirationUsed = false;
    bool acceptedWorse = false;
    bool reheated = false;
    std::size_t dpEvaluations = 0;
    std::size_t cacheHits = 0;
    std::size_t neighborsGenerated = 0;
    std::size_t neighborsFeasible = 0;
    std::size_t prefixBoundPrunes = 0;
    std::size_t tabuBlocked = 0;
    std::array<std::size_t, 5> movesGeneratedByType{}; // Swap, Relocate, 2-opt, Replace, Insert
    int acceptedMoveType = -1;
};

struct SearchResult {
    bool success = false;
    std::vector<int> sequence;
    Evaluation evaluation;
    std::vector<IterationInfo> history;

    std::size_t dpEvaluations = 0;
    std::size_t cacheHits = 0;
    std::size_t prefixBoundPrunes = 0;
    std::size_t duplicateNeighborsSkipped = 0;
    std::size_t generatedNeighbors = 0;
    std::size_t feasibleNeighbors = 0;
    std::size_t acceptedWorseMoves = 0;
    std::size_t reheatingEvents = 0;

    double rawCalibratedTemperatureMps = 0.0;
    double calibratedInitialTemperatureMps = 0.0;
    std::size_t temperatureCalibrationSamples = 0;
    std::size_t temperaturePositiveDeltaSamples = 0;
    bool temperatureWasClamped = false;
    int successfulBeamRestarts = 0;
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
        int replacementAsteroidId = -1;
        bool valid = false;
        std::string tabuKey;
        std::string inverseTabuKey;
    };

    struct BeamNode {
        std::vector<int> sequence;
        Evaluation evaluation;
    };

    Config config_;
    DPEvaluator evaluator_;
    unsigned long long seed_;
    std::vector<std::string> tabuQueue_;
    std::vector<IterationInfo> history_;
    std::size_t dpEvaluations_ = 0;
    std::size_t cacheHits_ = 0;
    std::size_t prefixBoundPrunes_ = 0;
    std::size_t duplicateNeighborsSkipped_ = 0;
    std::size_t generatedNeighbors_ = 0;
    std::size_t feasibleNeighbors_ = 0;
    std::size_t acceptedWorseMoves_ = 0;
    std::size_t reheatingEvents_ = 0;
    std::unordered_map<std::string, Evaluation> cache_;

    Evaluation evaluate(const std::vector<int>& sequence, bool terminalRendezvous);
    Evaluation evaluateComplete(const std::vector<int>& sequence,
                                const Evaluation& incumbentBest);
    bool buildBeam(int initialBodyId,
                   const std::vector<int>& asteroidPool,
                   std::mt19937_64& rng,
                   const Evaluation& incumbentBest,
                   std::vector<int>& sequence,
                   Evaluation& evaluation);
    std::vector<int> sampleAvailableCandidates(const std::vector<int>& sequence,
                                               const std::vector<int>& asteroidPool,
                                               std::mt19937_64& rng,
                                               int sampleCount) const;
    Move makeMove(const std::vector<int>& sequence,
                  const std::vector<int>& asteroidPool,
                  std::mt19937_64& rng,
                  int forcedType = -1) const;
    static void applyMove(std::vector<int>& sequence, const Move& move);
    static std::string sequenceKey(const std::vector<int>& sequence, bool terminalRendezvous);
    static bool better(const Evaluation& a, const Evaluation& b);
    bool isTabu(const std::string& key) const;
    void rememberTabu(const Move& move);
    double calibrateTemperature(const std::vector<int>& sequence,
                                const std::vector<int>& asteroidPool,
                                const Evaluation& current,
                                std::mt19937_64& rng,
                                double& rawTemperature,
                                std::size_t& samplesUsed,
                                std::size_t& positiveDeltaSamples);
};

void writeMetricsCsv(const std::string& path, const std::vector<IterationInfo>& history);
void writeSolutionTxt(const std::string& path,
                      const std::string& problemName,
                      const SearchResult& result,
                      std::size_t totalDPEvaluations);

} // namespace multiflyby

#endif
