#include "metaheuristic.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <random>
#include <stdexcept>
#include <unordered_set>

namespace multiflyby {

HybridTabuSA::HybridTabuSA(Config config, DPEvaluator evaluator)
    : config_(std::move(config)), evaluator_(std::move(evaluator)),
      seed_(config_.randomSeed) {
    if (!evaluator_) {
        throw std::invalid_argument("A funcao avaliadora da Programacao Dinamica nao foi definida.");
    }
    if (config_.asteroidCount < 1 || config_.iterations < 1 ||
        config_.neighborsPerIteration < 1 || config_.greedyCandidateSamples < 1 ||
        config_.greedyRestarts < 1 || config_.tabuTenure < 1 ||
        config_.initialTemperature <= 0.0 || config_.coolingRate <= 0.0 ||
        config_.coolingRate >= 1.0) {
        throw std::invalid_argument("Parametros invalidos da Busca Tabu/SA.");
    }
}

std::string HybridTabuSA::sequenceKey(const std::vector<int>& sequence) {
    std::string key;
    key.reserve(sequence.size() * 8);
    for (int id : sequence) {
        key += std::to_string(id);
        key.push_back(',');
    }
    return key;
}

Evaluation HybridTabuSA::evaluate(const std::vector<int>& sequence) {
    const std::string key = sequenceKey(sequence);
    const auto found = cache_.find(key);
    if (found != cache_.end()) {
        ++cacheHits_;
        return found->second;
    }

    ++dpEvaluations_;
    Evaluation value = evaluator_(sequence);
    if (!value.feasible || !std::isfinite(value.totalDeltaVMps)) {
        value.feasible = false;
        value.totalDeltaVMps = std::numeric_limits<double>::infinity();
    }
    cache_.emplace(key, value);
    return value;
}

bool HybridTabuSA::better(const Evaluation& a, const Evaluation& b) {
    if (a.feasible != b.feasible) return a.feasible;
    if (!a.feasible) return false;
    return a.totalDeltaVMps < b.totalDeltaVMps;
}

bool HybridTabuSA::buildGreedy(int initialBodyId,
                               const std::vector<int>& asteroidPool,
                               std::mt19937_64& rng,
                               std::vector<int>& sequence,
                               Evaluation& evaluation) {
    sequence.clear();
    sequence.push_back(initialBodyId);
    evaluation = Evaluation{};

    std::unordered_set<int> alreadyUsed;
    alreadyUsed.insert(initialBodyId);

    for (int step = 0; step < config_.asteroidCount; ++step) {
        std::vector<int> candidates;
        candidates.reserve(static_cast<std::size_t>(config_.greedyCandidateSamples));
        std::unordered_set<int> sampled;

        // Amostragem sem reposicao: evita percorrer e embaralhar os 83 mil IDs do GTOC11.
        const std::size_t maxAttempts = asteroidPool.size() * 3 + 10;
        std::uniform_int_distribution<std::size_t> pick(0, asteroidPool.size() - 1);
        for (std::size_t attempt = 0;
             attempt < maxAttempts &&
             candidates.size() < static_cast<std::size_t>(config_.greedyCandidateSamples) &&
             sampled.size() < asteroidPool.size(); ++attempt) {
            const int id = asteroidPool[pick(rng)];
            if (alreadyUsed.count(id) == 0 && sampled.insert(id).second) {
                candidates.push_back(id);
            }
        }

        // Se a amostra aleatoria nao encontrou candidatos suficientes, completa-a linearmente.
        if (candidates.empty()) {
            for (int id : asteroidPool) {
                if (alreadyUsed.count(id) == 0) {
                    candidates.push_back(id);
                    if (candidates.size() >= static_cast<std::size_t>(config_.greedyCandidateSamples)) break;
                }
            }
        }

        bool foundFeasible = false;
        int chosenId = -1;
        Evaluation chosenEvaluation;
        for (int candidateId : candidates) {
            std::vector<int> partial = sequence;
            partial.push_back(candidateId);
            const Evaluation candidateEvaluation = evaluate(partial);
            if (candidateEvaluation.feasible &&
                (!foundFeasible || better(candidateEvaluation, chosenEvaluation))) {
                foundFeasible = true;
                chosenId = candidateId;
                chosenEvaluation = candidateEvaluation;
            }
        }

        if (!foundFeasible) {
            return false;
        }

        sequence.push_back(chosenId);
        alreadyUsed.insert(chosenId);
        evaluation = chosenEvaluation;
    }

    // Garante que a solucao completa foi avaliada pela DP.
    evaluation = evaluate(sequence);
    return evaluation.feasible;
}

HybridTabuSA::Move HybridTabuSA::makeMove(std::size_t sequenceSize,
                                         std::mt19937_64& rng,
                                         int forcedType) const {
    if (sequenceSize < 3) {
        throw std::invalid_argument("Sao necessarios pelo menos dois asteroides alem do corpo inicial.");
    }

    std::uniform_int_distribution<int> indexPick(1, static_cast<int>(sequenceSize) - 1);
    int i = indexPick(rng);
    int j = indexPick(rng);
    while (j == i) j = indexPick(rng);

    std::uniform_int_distribution<int> typePick(0, 2);
    const int type = forcedType >= 0 ? forcedType : typePick(rng);
    // Swap e 2-opt usam indices ordenados; relocate preserva a direcao aleatoria.
    if (type != static_cast<int>(MoveType::Relocate) && i > j) std::swap(i, j);

    Move move;
    move.type = static_cast<MoveType>(type);
    move.i = i;
    move.j = j;

    if (move.type == MoveType::Swap) {
        move.tabuKey = "S:" + std::to_string(i) + ":" + std::to_string(j);
        move.inverseTabuKey = move.tabuKey;
    } else if (move.type == MoveType::Relocate) {
        move.tabuKey = "R:" + std::to_string(i) + ":" + std::to_string(j);
        move.inverseTabuKey = "R:" + std::to_string(j) + ":" + std::to_string(i);
    } else {
        move.tabuKey = "O:" + std::to_string(i) + ":" + std::to_string(j);
        move.inverseTabuKey = move.tabuKey;
    }
    return move;
}

void HybridTabuSA::applyMove(std::vector<int>& sequence, const Move& move) {
    switch (move.type) {
    case MoveType::Swap:
        std::swap(sequence[static_cast<std::size_t>(move.i)],
                  sequence[static_cast<std::size_t>(move.j)]);
        break;
    case MoveType::Relocate: {
        const int value = sequence[static_cast<std::size_t>(move.i)];
        sequence.erase(sequence.begin() + move.i);
        sequence.insert(sequence.begin() + move.j, value);
        break;
    }
    case MoveType::TwoOpt:
        std::reverse(sequence.begin() + move.i, sequence.begin() + move.j + 1);
        break;
    }
}

bool HybridTabuSA::isTabu(const std::string& key) const {
    return std::find(tabuQueue_.begin(), tabuQueue_.end(), key) != tabuQueue_.end();
}

void HybridTabuSA::rememberTabu(const Move& move) {
    tabuQueue_.push_back(move.tabuKey);
    if (move.inverseTabuKey != move.tabuKey) {
        tabuQueue_.push_back(move.inverseTabuKey);
    }
    const std::size_t maxEntries = static_cast<std::size_t>(config_.tabuTenure) * 2;
    while (tabuQueue_.size() > maxEntries) {
        tabuQueue_.erase(tabuQueue_.begin());
    }
}

SearchResult HybridTabuSA::run(int initialBodyId, const std::vector<int>& asteroidPool) {
    if (asteroidPool.empty()) {
        throw std::invalid_argument("A lista de asteroides candidatos esta vazia.");
    }
    if (static_cast<std::size_t>(config_.asteroidCount) > asteroidPool.size()) {
        throw std::invalid_argument("A quantidade solicitada excede a quantidade de asteroides candidatos.");
    }

    dpEvaluations_ = 0;
    cacheHits_ = 0;
    cache_.clear();
    tabuQueue_.clear();
    history_.clear();

    std::mt19937_64 rng(seed_);
    std::vector<int> currentSequence;
    Evaluation currentEvaluation;
    bool initialFound = false;

    // Diversas construcoes gulosas independentes aumentam a chance de selecionar
    // subconjuntos diferentes, ja que os tres operadores da busca preservam o conjunto.
    for (int restart = 0; restart < config_.greedyRestarts; ++restart) {
        if (buildGreedy(initialBodyId, asteroidPool, rng,
                        currentSequence, currentEvaluation)) {
            initialFound = true;
            break;
        }
    }

    SearchResult output;
    if (!initialFound) {
        output.dpEvaluations = dpEvaluations_;
        output.cacheHits = cacheHits_;
        return output;
    }

    // Com apenas um asteroide, nao existe movimento entre dois indices de visita.
    // A construcao gulosa ja fornece a solucao completa para esse caso.
    if (currentSequence.size() < 3) {
        output.success = true;
        output.sequence = std::move(currentSequence);
        output.evaluation = std::move(currentEvaluation);
        output.dpEvaluations = dpEvaluations_;
        output.cacheHits = cacheHits_;
        return output;
    }

    std::vector<int> bestSequence = currentSequence;
    Evaluation bestEvaluation = currentEvaluation;
    double temperature = config_.initialTemperature;
    int iterationsWithoutBest = 0;

    std::uniform_real_distribution<double> unitRandom(0.0, 1.0);

    for (int iteration = 1; iteration <= config_.iterations; ++iteration) {
        bool haveNeighbor = false;
        bool selectedAspiration = false;
        Move selectedMove;
        std::vector<int> selectedSequence;
        Evaluation selectedEvaluation;

        // Quando ha estagnacao, os operadores passam a ser alternados (swap, relocate, 2-opt).
        int forcedOperator = -1;
        if (iterationsWithoutBest >= config_.stagnationLimit) {
            forcedOperator = ((iterationsWithoutBest / config_.stagnationLimit) - 1) % 3;
        }

        for (int sample = 0; sample < config_.neighborsPerIteration; ++sample) {
            Move move = makeMove(currentSequence.size(), rng, forcedOperator);
            std::vector<int> neighbor = currentSequence;
            applyMove(neighbor, move);

            const Evaluation neighborEvaluation = evaluate(neighbor);
            if (!neighborEvaluation.feasible) continue;

            const bool aspiration = better(neighborEvaluation, bestEvaluation);
            const bool tabu = isTabu(move.tabuKey);
            if (tabu && !aspiration) continue;

            if (!haveNeighbor || better(neighborEvaluation, selectedEvaluation)) {
                haveNeighbor = true;
                selectedMove = std::move(move);
                selectedSequence = std::move(neighbor);
                selectedEvaluation = neighborEvaluation;
                selectedAspiration = aspiration;
            }
        }

        bool accepted = false;
        if (haveNeighbor) {
            const double delta = selectedEvaluation.totalDeltaVMps - currentEvaluation.totalDeltaVMps;
            if (delta <= 0.0) {
                accepted = true;
            } else {
                const double probability = std::exp(-delta / temperature);
                accepted = unitRandom(rng) < probability;
            }

            if (accepted) {
                currentSequence = std::move(selectedSequence);
                currentEvaluation = selectedEvaluation;
                rememberTabu(selectedMove);

                if (better(currentEvaluation, bestEvaluation)) {
                    bestSequence = currentSequence;
                    bestEvaluation = currentEvaluation;
                    iterationsWithoutBest = 0;
                } else {
                    ++iterationsWithoutBest;
                }
            } else {
                ++iterationsWithoutBest;
            }
        } else {
            ++iterationsWithoutBest;
        }

        IterationInfo info;
        info.iteration = iteration;
        info.temperature = temperature;
        info.currentDeltaVMps = currentEvaluation.totalDeltaVMps;
        info.bestDeltaVMps = bestEvaluation.totalDeltaVMps;
        info.accepted = accepted;
        info.aspirationUsed = accepted && selectedAspiration;
        info.dpEvaluations = dpEvaluations_;
        history_.push_back(info);

        temperature *= config_.coolingRate;
        if (temperature < 1.0e-8) temperature = 1.0e-8;
    }

    output.success = true;
    output.sequence = std::move(bestSequence);
    output.evaluation = std::move(bestEvaluation);
    output.history = history_;
    output.dpEvaluations = dpEvaluations_;
    output.cacheHits = cacheHits_;
    return output;
}

void writeMetricsCsv(const std::string& path,
                     const std::vector<IterationInfo>& history) {
    std::ofstream file(path);
    if (!file) throw std::runtime_error("Nao foi possivel criar: " + path);

    file << "iteration,temperature,current_delta_v_m_s,best_delta_v_m_s,accepted,aspiration,dp_evaluations\n";
    file << std::setprecision(12);
    for (const auto& row : history) {
        file << row.iteration << ',' << row.temperature << ','
             << row.currentDeltaVMps << ',' << row.bestDeltaVMps << ','
             << (row.accepted ? 1 : 0) << ','
             << (row.aspirationUsed ? 1 : 0) << ','
             << row.dpEvaluations << '\n';
    }
}

void writeSolutionTxt(const std::string& path,
                      const std::string& problemName,
                      const SearchResult& result,
                      std::size_t totalDPEvaluations) {
    std::ofstream file(path);
    if (!file) throw std::runtime_error("Nao foi possivel criar: " + path);

    file << "Problem: " << problemName << '\n';
    file << "Feasible: " << (result.success ? "yes" : "no") << '\n';
    file << "Visited asteroids: "
         << (result.success && !result.sequence.empty() ? result.sequence.size() - 1 : 0) << '\n';
    if (!result.success) return;

    file << std::setprecision(12);
    file << "Total Delta-V (m/s): " << result.evaluation.totalDeltaVMps << '\n';
    file << "DP evaluations (including final refinement): " << totalDPEvaluations << '\n';
    file << "Sequence: ";
    for (std::size_t i = 0; i < result.sequence.size(); ++i) {
        if (i) file << " -> ";
        file << result.sequence[i];
    }
    file << "\n\nStage,Asteroid_ID,Epoch_seconds,DeltaV_m_s,Cumulative_DeltaV_m_s\n";
    for (std::size_t i = 0; i < result.evaluation.stages.size(); ++i) {
        const auto& stage = result.evaluation.stages[i];
        file << i << ',' << stage.asteroidId << ',' << stage.epochSeconds << ','
             << stage.deltaVMps << ',' << stage.cumulativeDeltaVMps << '\n';
    }
}

} // namespace multiflyby
