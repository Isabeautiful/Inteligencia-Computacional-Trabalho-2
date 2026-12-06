#include "metaheuristic.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <stdexcept>
#include <unordered_set>

namespace multiflyby {
namespace {

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    const std::size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(middle), values.end());
    const double upper = values[middle];
    if (values.size() % 2 != 0) return upper;
    const auto lower = std::max_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(middle));
    return 0.5 * (*lower + upper);
}

bool contains(const std::vector<int>& values, int id) {
    return std::find(values.begin(), values.end(), id) != values.end();
}

bool hasUniqueAsteroids(const std::vector<int>& sequence) {
    if (sequence.empty()) return false;
    std::unordered_set<int> unique(sequence.begin(), sequence.end());
    return unique.size() == sequence.size();
}

std::string moveCode(MoveType type) {
    switch (type) {
        case MoveType::Swap: return "S";
        case MoveType::Relocate: return "R";
        case MoveType::TwoOpt: return "O";
        case MoveType::Replace: return "P";
        case MoveType::Insert: return "I";
    }
    return "?";
}

} // namespace

HybridTabuSA::HybridTabuSA(Config config, DPEvaluator evaluator, NeighborProvider neighbors)
    : config_(std::move(config)), evaluator_(std::move(evaluator)),
      neighbors_(std::move(neighbors)), seed_(config_.randomSeed) {
    if (!evaluator_) throw std::invalid_argument("A funcao avaliadora da DP nao foi definida.");
    if (config_.asteroidCount < 1 || config_.iterations < 1 || config_.neighborsPerIteration < 1 ||
        config_.beamWidth < 1 || config_.beamCandidateSamples < 1 || config_.beamRestarts < 1 ||
        config_.tabuTenure < 1 || config_.stagnationLimit < 1 || config_.reheatingStagnation < 1 ||
        config_.initialTemperature < 0.0 || config_.targetInitialAcceptance <= 0.0 ||
        config_.targetInitialAcceptance >= 1.0 || config_.coolingRate <= 0.0 ||
        config_.coolingRate >= 1.0 || config_.minimumTemperature <= 0.0 ||
        config_.maximumTemperature < config_.minimumTemperature ||
        config_.reheatingFraction <= 0.0 || config_.reheatingFraction > 1.0) {
        throw std::invalid_argument("Parametros invalidos da Busca Tabu/SA + Beam Search.");
    }
}

std::string HybridTabuSA::sequenceKey(const std::vector<int>& sequence, bool terminalRendezvous) {
    std::string key = terminalRendezvous ? "T|" : "P|";
    key.reserve(sequence.size() * 9 + 2);
    for (int id : sequence) {
        key += std::to_string(id);
        key.push_back(',');
    }
    return key;
}

Evaluation HybridTabuSA::evaluate(const std::vector<int>& sequence, bool terminalRendezvous) {
    if (sequence.size() < 2 || !hasUniqueAsteroids(sequence)) return Evaluation{};
    const std::string key = sequenceKey(sequence, terminalRendezvous);
    const auto found = cache_.find(key);
    if (found != cache_.end()) {
        ++cacheHits_;
        return found->second;
    }

    ++dpEvaluations_;
    Evaluation value = evaluator_(sequence, terminalRendezvous);
    if (!value.feasible || !std::isfinite(value.totalDeltaVMps) || value.totalDeltaVMps < 0.0) {
        value.feasible = false;
        value.totalDeltaVMps = std::numeric_limits<double>::infinity();
        value.stages.clear();
    }
    cache_.emplace(key, value);
    return value;
}

bool HybridTabuSA::better(const Evaluation& a, const Evaluation& b) {
    if (a.feasible != b.feasible) return a.feasible;
    if (!a.feasible) return false;
    return a.totalDeltaVMps + 1.0e-9 < b.totalDeltaVMps;
}

Evaluation HybridTabuSA::evaluateComplete(const std::vector<int>& sequence,
                                           const Evaluation& incumbentBest) {
    if (sequence.size() < 2 || !hasUniqueAsteroids(sequence)) return Evaluation{};

    // Filtro barato: se o prefixo (sem rendezvous) ja foi avaliado, o seu custo
    // acumulado e uma cota inferior do custo total da rota completa. Como os ΔV
    // das etapas sao nao negativos, nao vale chamar a DP terminal quando a cota
    // ja nao pode superar o melhor resultado conhecido.
    if (config_.useCachedPrefixLowerBound && sequence.size() >= 3 && incumbentBest.feasible) {
        std::vector<int> prefix(sequence.begin(), sequence.end() - 1);
        const auto it = cache_.find(sequenceKey(prefix, false));
        if (it != cache_.end()) {
            ++cacheHits_;
            if (!it->second.feasible) {
                ++prefixBoundPrunes_;
                return Evaluation{};
            }
            if (it->second.totalDeltaVMps >= incumbentBest.totalDeltaVMps - 1.0e-8) {
                ++prefixBoundPrunes_;
                return Evaluation{};
            }
        }
    }
    return evaluate(sequence, true);
}

std::vector<int> HybridTabuSA::sampleAvailableCandidates(const std::vector<int>& sequence,
                                                          const std::vector<int>& asteroidPool,
                                                          std::mt19937_64& rng,
                                                          int sampleCount) const {
    std::vector<int> candidates;
    if (sampleCount <= 0 || asteroidPool.empty()) return candidates;
    candidates.reserve(static_cast<std::size_t>(sampleCount));
    std::unordered_set<int> sampled;
    const std::size_t maxAllowed = std::min<std::size_t>(asteroidPool.size(), static_cast<std::size_t>(sampleCount));
    std::uniform_int_distribution<std::size_t> pick(0, asteroidPool.size() - 1);
    const std::size_t maxAttempts = std::max<std::size_t>(100, static_cast<std::size_t>(sampleCount) * 35);

    for (std::size_t attempt = 0; attempt < maxAttempts && candidates.size() < maxAllowed; ++attempt) {
        const int id = asteroidPool[pick(rng)];
        if (!contains(sequence, id) && sampled.insert(id).second) candidates.push_back(id);
    }
    if (candidates.size() < maxAllowed) {
        std::vector<int> fallback;
        fallback.reserve(asteroidPool.size());
        for (int id : asteroidPool) {
            if (!contains(sequence, id) && sampled.insert(id).second) fallback.push_back(id);
        }
        std::shuffle(fallback.begin(), fallback.end(), rng);
        for (int id : fallback) {
            candidates.push_back(id);
            if (candidates.size() >= maxAllowed) break;
        }
    }
    return candidates;
}

std::vector<int> HybridTabuSA::sampleCandidatesNear(const std::vector<int>& sequence,
                                                     int anchorId,
                                                     const std::vector<int>& asteroidPool,
                                                     std::mt19937_64& rng,
                                                     int sampleCount) const {
    if (!neighbors_ || sampleCount <= 0)
        return sampleAvailableCandidates(sequence, asteroidPool, rng, sampleCount);

    const std::vector<int>& near = neighbors_(anchorId);
    std::vector<int> available;
    available.reserve(near.size());
    for (int id : near) if (!contains(sequence, id)) available.push_back(id);
    std::shuffle(available.begin(), available.end(), rng);

    std::uniform_real_distribution<double> unit(0.0, 1.0);
    const double exact = config_.neighborBias * static_cast<double>(sampleCount);
    int wanted = static_cast<int>(std::floor(exact));
    if (unit(rng) < exact - std::floor(exact)) ++wanted;
    wanted = std::min<int>(wanted, static_cast<int>(available.size()));

    std::vector<int> out(available.begin(), available.begin() + wanted);
    std::unordered_set<int> used(out.begin(), out.end());
    if (static_cast<int>(out.size()) < sampleCount) {
        const auto extra = sampleAvailableCandidates(sequence, asteroidPool, rng, sampleCount);
        for (int id : extra) {
            if (static_cast<int>(out.size()) >= sampleCount) break;
            if (used.insert(id).second) out.push_back(id);
        }
    }
    return out;
}

bool HybridTabuSA::buildBeam(int initialBodyId,
                              const std::vector<int>& asteroidPool,
                              std::mt19937_64& rng,
                              const Evaluation& incumbentBest,
                              std::vector<int>& sequence,
                              Evaluation& evaluation) {
    std::vector<BeamNode> beam(1);
    beam.front().sequence = {initialBodyId};

    for (int depth = 0; depth < config_.asteroidCount; ++depth) {
        std::vector<BeamNode> expanded;
        std::unordered_set<std::string> seen;

        for (const BeamNode& parent : beam) {
            const std::vector<int> candidates = sampleCandidatesNear(
                parent.sequence, parent.sequence.back(), asteroidPool, rng, config_.beamCandidateSamples);
            for (int candidate : candidates) {
                BeamNode node;
                node.sequence = parent.sequence;
                node.sequence.push_back(candidate);
                const bool terminal = (depth + 1 == config_.asteroidCount);
                if (terminal) {
                    node.evaluation = evaluateComplete(node.sequence, incumbentBest.feasible ? incumbentBest : Evaluation{});
                } else {
                    node.evaluation = evaluate(node.sequence, false);
                }
                if (!node.evaluation.feasible) continue;
                const std::string key = sequenceKey(node.sequence, terminal);
                if (seen.insert(key).second) expanded.push_back(std::move(node));
            }
        }

        if (expanded.empty()) return false;
        std::sort(expanded.begin(), expanded.end(), [](const BeamNode& a, const BeamNode& b) {
            return a.evaluation.totalDeltaVMps < b.evaluation.totalDeltaVMps;
        });

        // Preserva diversidade: evita preencher toda a largura do feixe com
        // rotas que terminam no mesmo asteroide. Se necessario, completa depois.
        std::vector<BeamNode> selected;
        selected.reserve(static_cast<std::size_t>(config_.beamWidth));
        std::unordered_set<int> endpoints;
        std::unordered_set<std::string> selectedKeys;
        for (const BeamNode& node : expanded) {
            const int endpoint = node.sequence.back();
            if (endpoints.insert(endpoint).second) {
                selectedKeys.insert(sequenceKey(node.sequence, depth + 1 == config_.asteroidCount));
                selected.push_back(node);
                if (static_cast<int>(selected.size()) >= config_.beamWidth) break;
            }
        }
        if (static_cast<int>(selected.size()) < config_.beamWidth) {
            for (const BeamNode& node : expanded) {
                const std::string key = sequenceKey(node.sequence, depth + 1 == config_.asteroidCount);
                if (selectedKeys.insert(key).second) {
                    selected.push_back(node);
                    if (static_cast<int>(selected.size()) >= config_.beamWidth) break;
                }
            }
        }
        beam = std::move(selected);
    }

    if (beam.empty()) return false;
    const auto best = std::min_element(beam.begin(), beam.end(), [](const BeamNode& a, const BeamNode& b) {
        return a.evaluation.totalDeltaVMps < b.evaluation.totalDeltaVMps;
    });
    sequence = best->sequence;
    evaluation = best->evaluation;
    return evaluation.feasible;
}

HybridTabuSA::Move HybridTabuSA::makeMove(const std::vector<int>& sequence,
                                          const std::vector<int>& asteroidPool,
                                          std::mt19937_64& rng,
                                          int forcedType) const {
    Move move;
    if (sequence.size() < 2 || asteroidPool.size() <= sequence.size() - 1) return move;

    // Posicao em [1, lastPos], com preferencia pelas ultimas etapas da rota.
    const auto pickPosition = [&](int lastPos) {
        int low = 1;
        if (lastPos > 3 && std::uniform_real_distribution<double>(0.0, 1.0)(rng) < config_.tailBias)
            low = std::max(1, lastPos - static_cast<int>(std::ceil(config_.tailFraction * lastPos)) + 1);
        return std::uniform_int_distribution<int>(low, lastPos)(rng);
    };

    int type = forcedType;
    if (type < 0) {
        // Pesos: substituicao/insercao recebem metade dos movimentos para
        // continuar explorando asteroides que ainda nao estao na rota.
        std::discrete_distribution<int> pick({15.0, 12.0, 10.0, 38.0, 25.0});
        type = pick(rng);
    }
    if (sequence.size() < 3 && type <= static_cast<int>(MoveType::TwoOpt))
        type = (rng() % 2ULL == 0ULL) ? static_cast<int>(MoveType::Replace) : static_cast<int>(MoveType::Insert);

    if (type == static_cast<int>(MoveType::Replace) || type == static_cast<int>(MoveType::Insert)) {
        const int lastPos = static_cast<int>(sequence.size()) - 1;
        move.type = static_cast<MoveType>(type);
        move.i = pickPosition(lastPos);
        if (move.type == MoveType::Insert) {
            move.j = pickPosition(lastPos);
        } else {
            move.j = move.i;
        }
        const auto candidates = sampleCandidatesNear(
            sequence, sequence[static_cast<std::size_t>(move.i - 1)], asteroidPool, rng, 1);
        if (candidates.empty()) return Move{};
        move.replacementAsteroidId = candidates.front();
        const int oldId = sequence[static_cast<std::size_t>(move.i)];
        move.tabuKey = moveCode(move.type) + ":" + std::to_string(oldId) + ":" +
                       std::to_string(move.replacementAsteroidId) + ":" + std::to_string(move.j);
        move.inverseTabuKey = moveCode(move.type) + ":" + std::to_string(move.replacementAsteroidId) + ":" +
                              std::to_string(oldId) + ":" + std::to_string(move.i);
        move.valid = true;
        return move;
    }

    const int lastIndex = static_cast<int>(sequence.size()) - 1;
    int i = pickPosition(lastIndex);
    int j = pickPosition(lastIndex);
    while (j == i) j = pickPosition(lastIndex);
    move.type = static_cast<MoveType>(type);
    if (move.type != MoveType::Relocate && i > j) std::swap(i, j);
    move.i = i;
    move.j = j;

    if (move.type == MoveType::Swap) {
        int a = sequence[static_cast<std::size_t>(i)];
        int b = sequence[static_cast<std::size_t>(j)];
        if (a > b) std::swap(a, b);
        move.tabuKey = "S:" + std::to_string(a) + ":" + std::to_string(b);
        move.inverseTabuKey = move.tabuKey;
    } else if (move.type == MoveType::Relocate) {
        const int id = sequence[static_cast<std::size_t>(i)];
        move.tabuKey = "R:" + std::to_string(id) + ":" + std::to_string(j);
        move.inverseTabuKey = "R:" + std::to_string(id) + ":" + std::to_string(i);
    } else {
        move.tabuKey = "O:" + std::to_string(sequence[static_cast<std::size_t>(i)]) + ":" +
                       std::to_string(sequence[static_cast<std::size_t>(j)]);
        move.inverseTabuKey = move.tabuKey;
    }
    move.valid = true;
    return move;
}

void HybridTabuSA::applyMove(std::vector<int>& sequence, const Move& move) {
    if (!move.valid) return;
    switch (move.type) {
        case MoveType::Swap:
            std::swap(sequence[static_cast<std::size_t>(move.i)], sequence[static_cast<std::size_t>(move.j)]);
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
        case MoveType::Replace:
            sequence[static_cast<std::size_t>(move.i)] = move.replacementAsteroidId;
            break;
        case MoveType::Insert: {
            const int newId = move.replacementAsteroidId;
            sequence.erase(sequence.begin() + move.i);
            sequence.insert(sequence.begin() + move.j, newId);
            break;
        }
    }
}

bool HybridTabuSA::isTabu(const std::string& key) const {
    return std::find(tabuQueue_.begin(), tabuQueue_.end(), key) != tabuQueue_.end();
}

void HybridTabuSA::rememberTabu(const Move& move) {
    tabuQueue_.push_back(move.tabuKey);
    if (move.inverseTabuKey != move.tabuKey) tabuQueue_.push_back(move.inverseTabuKey);
    const std::size_t maxEntries = static_cast<std::size_t>(config_.tabuTenure) * 2;
    while (tabuQueue_.size() > maxEntries) tabuQueue_.erase(tabuQueue_.begin());
}

double HybridTabuSA::calibrateTemperature(const std::vector<int>& sequence,
                                           const std::vector<int>& asteroidPool,
                                           const Evaluation& current,
                                           std::mt19937_64& rng,
                                           double& rawTemperature,
                                           std::size_t& samplesUsed,
                                           std::size_t& positiveDeltaSamples) {
    samplesUsed = 0;
    positiveDeltaSamples = 0;
    if (config_.initialTemperature > 0.0) {
        rawTemperature = config_.initialTemperature;
        return std::clamp(config_.initialTemperature, config_.minimumTemperature, config_.maximumTemperature);
    }

    std::vector<double> positiveDeltas;
    const int samples = std::max(16, config_.neighborsPerIteration * 3);
    for (int sample = 0; sample < samples; ++sample) {
        ++samplesUsed;
        Move move = makeMove(sequence, asteroidPool, rng);
        if (!move.valid) continue;
        std::vector<int> neighbor = sequence;
        applyMove(neighbor, move);
        if (!hasUniqueAsteroids(neighbor)) continue;
        // A calibracao precisa observar deltas reais, inclusive vizinhos piores.
        // Nao aplicar a poda pelo incumbent aqui: ela censuraria justamente os
        // aumentos de custo usados para estimar T0.
        const Evaluation value = evaluateComplete(neighbor, Evaluation{});
        if (!value.feasible) continue;
        const double delta = value.totalDeltaVMps - current.totalDeltaVMps;
        if (delta > 1.0e-8 && std::isfinite(delta)) positiveDeltas.push_back(delta);
    }

    positiveDeltaSamples = positiveDeltas.size();
    if (positiveDeltas.empty()) {
        rawTemperature = std::max(config_.minimumTemperature, current.totalDeltaVMps * 0.03);
    } else {
        const double typicalIncrease = median(positiveDeltas);
        rawTemperature = typicalIncrease / (-std::log(config_.targetInitialAcceptance));
    }
    return std::clamp(rawTemperature, config_.minimumTemperature, config_.maximumTemperature);
}

SearchResult HybridTabuSA::run(int initialBodyId, const std::vector<int>& asteroidPool) {
    if (asteroidPool.empty()) throw std::invalid_argument("A lista de asteroides candidatos esta vazia.");
    if (static_cast<std::size_t>(config_.asteroidCount) > asteroidPool.size())
        throw std::invalid_argument("A quantidade solicitada excede a quantidade de asteroides candidatos.");
    if (contains(asteroidPool, initialBodyId))
        throw std::invalid_argument("O corpo inicial nao pode estar dentro do pool de asteroides.");

    dpEvaluations_ = cacheHits_ = prefixBoundPrunes_ = duplicateNeighborsSkipped_ = 0;
    generatedNeighbors_ = feasibleNeighbors_ = acceptedWorseMoves_ = reheatingEvents_ = 0;
    cache_.clear();
    tabuQueue_.clear();
    history_.clear();

    std::mt19937_64 rng(seed_);
    std::vector<int> currentSequence;
    Evaluation currentEvaluation;
    bool initialFound = false;
    int successfulBeamRestarts = 0;

    // Executa e compara todos os reinicios Beam. A melhor rota completa e usada
    // como semente para a Busca Tabu + Simulated Annealing.
    for (int restart = 0; restart < config_.beamRestarts; ++restart) {
        std::vector<int> candidateSequence;
        Evaluation candidateEvaluation;
        const Evaluation incumbent = initialFound ? currentEvaluation : Evaluation{};
        if (!buildBeam(initialBodyId, asteroidPool, rng, incumbent, candidateSequence, candidateEvaluation)) continue;
        ++successfulBeamRestarts;
        if (!initialFound || better(candidateEvaluation, currentEvaluation)) {
            initialFound = true;
            currentSequence = std::move(candidateSequence);
            currentEvaluation = std::move(candidateEvaluation);
        }
    }

    SearchResult output;
    output.successfulBeamRestarts = successfulBeamRestarts;
    if (!initialFound) {
        output.dpEvaluations = dpEvaluations_;
        output.cacheHits = cacheHits_;
        output.prefixBoundPrunes = prefixBoundPrunes_;
        return output;
    }

    std::vector<int> bestSequence = currentSequence;
    Evaluation bestEvaluation = currentEvaluation;
    double rawTemperature = 0.0;
    std::size_t calibrationSamples = 0;
    std::size_t positiveDeltaSamples = 0;
    double temperature = calibrateTemperature(currentSequence, asteroidPool, currentEvaluation, rng,
                                               rawTemperature, calibrationSamples, positiveDeltaSamples);
    if (config_.maxTemperatureFraction > 0.0)
        temperature = std::min(temperature, std::max(config_.minimumTemperature,
                                config_.maxTemperatureFraction * currentEvaluation.totalDeltaVMps));
    output.rawCalibratedTemperatureMps = rawTemperature;
    output.calibratedInitialTemperatureMps = temperature;
    output.temperatureCalibrationSamples = calibrationSamples;
    output.temperaturePositiveDeltaSamples = positiveDeltaSamples;
    output.temperatureWasClamped = std::fabs(rawTemperature - temperature) > 1.0e-9;
    int iterationsWithoutBest = 0;
    int iterationsSinceReheat = 0;
    std::uniform_real_distribution<double> unitRandom(0.0, 1.0);

    for (int iteration = 1; iteration <= config_.iterations; ++iteration) {
        bool haveNeighbor = false;
        bool selectedAspiration = false;
        Move selectedMove;
        std::vector<int> selectedSequence;
        Evaluation selectedEvaluation;
        std::unordered_set<std::string> sampledSequences;

        int forcedOperator = -1;
        if (iterationsWithoutBest >= config_.stagnationLimit) {
            forcedOperator = (iteration / config_.stagnationLimit) % 5;
        }

        IterationInfo info;
        info.iteration = iteration;
        info.temperature = temperature;

        for (int sample = 0; sample < config_.neighborsPerIteration; ++sample) {
            Move move = makeMove(currentSequence, asteroidPool, rng, forcedOperator);
            if (!move.valid) continue;
            std::vector<int> neighbor = currentSequence;
            applyMove(neighbor, move);
            if (!hasUniqueAsteroids(neighbor)) continue;
            const std::string neighborKey = sequenceKey(neighbor, true);
            if (!sampledSequences.insert(neighborKey).second) {
                ++duplicateNeighborsSkipped_;
                continue;
            }

            ++generatedNeighbors_;
            ++info.neighborsGenerated;
            const std::size_t moveIndex = static_cast<std::size_t>(move.type);
            if (moveIndex < info.movesGeneratedByType.size()) ++info.movesGeneratedByType[moveIndex];
            const Evaluation neighborEvaluation = evaluateComplete(neighbor, bestEvaluation);
            if (!neighborEvaluation.feasible) continue;
            ++feasibleNeighbors_;
            ++info.neighborsFeasible;

            const bool aspiration = better(neighborEvaluation, bestEvaluation);
            const bool tabu = isTabu(move.tabuKey);
            if (tabu && !aspiration) {
                ++info.tabuBlocked;
                continue;
            }
            if (!haveNeighbor || better(neighborEvaluation, selectedEvaluation)) {
                haveNeighbor = true;
                selectedMove = std::move(move);
                selectedSequence = std::move(neighbor);
                selectedEvaluation = neighborEvaluation;
                selectedAspiration = aspiration;
            }
        }

        bool accepted = false;
        bool acceptedWorse = false;
        bool reheated = false;
        if (haveNeighbor) {
            const double delta = selectedEvaluation.totalDeltaVMps - currentEvaluation.totalDeltaVMps;
            if (delta <= 0.0) {
                accepted = true;
            } else {
                const double probability = std::exp(-delta / std::max(temperature, config_.minimumTemperature));
                accepted = unitRandom(rng) < probability;
                acceptedWorse = accepted;
            }
            if (accepted) {
                info.acceptedMoveType = static_cast<int>(selectedMove.type);
                currentSequence = std::move(selectedSequence);
                currentEvaluation = selectedEvaluation;
                rememberTabu(selectedMove);
                if (acceptedWorse) ++acceptedWorseMoves_;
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

        ++iterationsSinceReheat;
        if (iterationsWithoutBest >= config_.reheatingStagnation && iterationsSinceReheat >= config_.reheatingStagnation) {
            const double reheatedTemperature = output.calibratedInitialTemperatureMps * config_.reheatingFraction;
            temperature = std::max(temperature, reheatedTemperature);
            iterationsWithoutBest = 0;
            iterationsSinceReheat = 0;
            if (config_.returnToBestOnReheat) {
                currentSequence = bestSequence;
                currentEvaluation = bestEvaluation;
            }
            reheated = true;
            ++reheatingEvents_;
        }

        info.accepted = accepted;
        info.aspirationUsed = accepted && selectedAspiration;
        info.acceptedWorse = acceptedWorse;
        info.reheated = reheated;
        info.currentDeltaVMps = currentEvaluation.totalDeltaVMps;
        info.bestDeltaVMps = bestEvaluation.totalDeltaVMps;
        info.dpEvaluations = dpEvaluations_;
        info.cacheHits = cacheHits_;
        info.prefixBoundPrunes = prefixBoundPrunes_;
        history_.push_back(info);

        // Resfriamento geométrico entre iterações; quando ocorre estagnação, o
        // reaquecimento acima evita que SA fique praticamente congelado.
        temperature = std::max(config_.minimumTemperature, temperature * config_.coolingRate);
    }

    output.success = true;
    output.sequence = std::move(bestSequence);
    output.evaluation = std::move(bestEvaluation);
    output.history = history_;
    output.dpEvaluations = dpEvaluations_;
    output.cacheHits = cacheHits_;
    output.prefixBoundPrunes = prefixBoundPrunes_;
    output.duplicateNeighborsSkipped = duplicateNeighborsSkipped_;
    output.generatedNeighbors = generatedNeighbors_;
    output.feasibleNeighbors = feasibleNeighbors_;
    output.acceptedWorseMoves = acceptedWorseMoves_;
    output.reheatingEvents = reheatingEvents_;
    return output;
}

SearchResult HybridTabuSA::runRandomBaseline(int initialBodyId,
                                             const std::vector<int>& asteroidPool,
                                             std::size_t evaluationBudget) {
    if (asteroidPool.empty()) throw std::invalid_argument("A lista de asteroides candidatos esta vazia.");
    if (static_cast<std::size_t>(config_.asteroidCount) > asteroidPool.size())
        throw std::invalid_argument("A quantidade solicitada excede a quantidade de asteroides candidatos.");

    dpEvaluations_ = cacheHits_ = prefixBoundPrunes_ = duplicateNeighborsSkipped_ = 0;
    generatedNeighbors_ = feasibleNeighbors_ = acceptedWorseMoves_ = reheatingEvents_ = 0;
    cache_.clear();
    tabuQueue_.clear();
    history_.clear();

    std::mt19937_64 rng(seed_);
    SearchResult output;
    std::vector<int> bestSequence;
    Evaluation bestEvaluation;
    int routeIndex = 0;
    std::size_t stalledRoutes = 0;

    while (dpEvaluations_ < evaluationBudget && stalledRoutes < 2000) {
        std::vector<int> sequence = {initialBodyId};
        bool ok = true;
        Evaluation last;
        for (int depth = 0; depth < config_.asteroidCount && ok; ++depth) {
            const bool terminal = (depth + 1 == config_.asteroidCount);
            bool placed = false;
            // Ate 5 sorteios por etapa; sem heuristica de escolha (isto e o baseline).
            for (int attempt = 0; attempt < 5 && !placed; ++attempt) {
                const auto candidate = sampleCandidatesNear(sequence, sequence.back(), asteroidPool, rng, 1);
                if (candidate.empty()) break;
                std::vector<int> trial = sequence;
                trial.push_back(candidate.front());
                const Evaluation value = terminal ? evaluate(trial, true) : evaluate(trial, false);
                if (!value.feasible) continue;
                sequence = std::move(trial);
                last = value;
                placed = true;
            }
            ok = placed;
        }
        ++routeIndex;
        if (!ok) { ++stalledRoutes; continue; }
        stalledRoutes = 0;
        if (!bestEvaluation.feasible || better(last, bestEvaluation)) {
            bestEvaluation = last;
            bestSequence = sequence;
        }
        IterationInfo info;
        info.iteration = routeIndex;
        info.currentDeltaVMps = last.totalDeltaVMps;
        info.bestDeltaVMps = bestEvaluation.totalDeltaVMps;
        info.accepted = true;
        info.dpEvaluations = dpEvaluations_;
        info.cacheHits = cacheHits_;
        history_.push_back(info);
    }

    output.success = bestEvaluation.feasible;
    output.sequence = std::move(bestSequence);
    output.evaluation = std::move(bestEvaluation);
    output.history = history_;
    output.dpEvaluations = dpEvaluations_;
    output.cacheHits = cacheHits_;
    return output;
}

void writeMetricsCsv(const std::string& path, const std::vector<IterationInfo>& history) {
    std::ofstream file(path);
    if (!file) throw std::runtime_error("Nao foi possivel criar: " + path);
    file << "iteration,temperature_m_s,current_delta_v_m_s,best_delta_v_m_s,accepted,aspiration,accepted_worse,reheated,"
            "dp_evaluations,cache_hits,neighbors_generated,neighbors_feasible,prefix_bound_prunes,tabu_blocked,"
            "swap_generated,relocate_generated,two_opt_generated,replace_generated,insert_generated,accepted_move_type\n";
    file << std::setprecision(12);
    for (const auto& row : history) {
        file << row.iteration << ',' << row.temperature << ',' << row.currentDeltaVMps << ','
             << row.bestDeltaVMps << ',' << (row.accepted ? 1 : 0) << ','
             << (row.aspirationUsed ? 1 : 0) << ',' << (row.acceptedWorse ? 1 : 0) << ','
             << (row.reheated ? 1 : 0) << ',' << row.dpEvaluations << ',' << row.cacheHits << ','
             << row.neighborsGenerated << ',' << row.neighborsFeasible << ','
             << row.prefixBoundPrunes << ',' << row.tabuBlocked;
        for (const std::size_t count : row.movesGeneratedByType) file << ',' << count;
        file << ',' << row.acceptedMoveType << '\n';
    }
}

void writeSolutionTxt(const std::string& path,
                      const std::string& problemName,
                      const SearchResult& result,
                      std::size_t totalDPEvaluations) {
    std::ofstream file(path);
    if (!file) throw std::runtime_error("Nao foi possivel criar: " + path);
    file << "Problem: " << problemName << '\n';
    file << "Algorithm: Beam-Tabu-SA-v3.2\n";
    file << "Feasible: " << (result.success ? "yes" : "no") << '\n';
    const std::size_t targets = result.success && !result.sequence.empty() ? result.sequence.size() - 1 : 0;
    file << "Asteroid targets including rendezvous: " << targets << '\n';
    file << "Flybys before rendezvous: " << (targets > 0 ? targets - 1 : 0) << '\n';
    file << "Successful beam restarts: " << result.successfulBeamRestarts << '\n';
    file << "Raw calibrated initial temperature (m/s): " << result.rawCalibratedTemperatureMps << '\n';
    file << "Used initial temperature (m/s): " << result.calibratedInitialTemperatureMps << '\n';
    file << "Temperature calibration samples: " << result.temperatureCalibrationSamples << '\n';
    file << "Positive delta samples: " << result.temperaturePositiveDeltaSamples << '\n';
    file << "Temperature clamped: " << (result.temperatureWasClamped ? "yes" : "no") << '\n';
    file << "DP sequence evaluation calls (including final refinement): " << totalDPEvaluations << '\n';
    file << "DP cache hits: " << result.cacheHits << '\n';
    file << "Cached prefix lower-bound prunes: " << result.prefixBoundPrunes << '\n';
    file << "Duplicate neighbors skipped: " << result.duplicateNeighborsSkipped << '\n';
    file << "Generated neighbors: " << result.generatedNeighbors << '\n';
    file << "Feasible neighbors: " << result.feasibleNeighbors << '\n';
    file << "Accepted worse moves: " << result.acceptedWorseMoves << '\n';
    file << "Reheating events: " << result.reheatingEvents << '\n';
    if (!result.success) return;

    file << std::setprecision(12);
    file << "Total Delta-V (m/s): " << result.evaluation.totalDeltaVMps << '\n';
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
