#include "dp_incremental_adapter.h"

#include "DP_flyby_2impulse_user_function.h"
#include "GTOC4_Problem.h"
#include "GTOC11_problem.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace multiflyby {
namespace {

using StateLayer = std::vector<state_flyby_lambert>;

std::shared_ptr<StateLayer> makeInitialLayer(const std::vector<int>& sequence) {
    auto layer = std::make_shared<StateLayer>();
    const std::vector<double> times = possible_t_values(sequence, 0, *layer);
    layer->reserve(times.size());
    for (double epoch : times) {
        state_flyby_lambert state;
        state.t = epoch;
        layer->push_back(state);
    }
    return layer;
}

std::shared_ptr<StateLayer> computeNextLayer(
    const std::vector<int>& sequence,
    int stage,
    StateLayer& previousLayer,
    double maxDvThreshold,
    IncrementalDPStats& stats) {

    auto nextLayer = std::make_shared<StateLayer>();
    ++stats.stageLayersComputed;
    if (previousLayer.empty()) return nextLayer;

    const std::vector<double> timeValues = possible_t_values(sequence, stage, previousLayer);
    const int departureId = sequence[static_cast<std::size_t>(stage - 1)];
    const int currentId = sequence[static_cast<std::size_t>(stage)];

    // A DP original agrupa estados da etapa anterior pelo mesmo tempo.
    // A camada anterior ja esta ordenada por t, como no codigo de referencia.
    for (double stateTime : timeValues) {
        double previousTime = -1.0e16;
        std::vector<state_flyby_lambert*> previousStatesAtTime;

        auto flushPreviousTimeGroup = [&]() {
            if (previousStatesAtTime.empty()) return;

            state_flyby_lambert minimumState;
            double minimumTotalDv = maxDvThreshold;
            minimumState.total_dv = minimumTotalDv;

            for (state_flyby_lambert* previousState : previousStatesAtTime) {
                if (previousState->total_dv < minimumTotalDv) {
                    double arrivalRv[6]{};
                    double legDv = 0.0;
                    double totalDv = 0.0;
                    ++stats.transitionEvaluations;
                    compute_rv_dv(sequence, *previousState,
                                  departureId, currentId, stateTime,
                                  arrivalRv, legDv, totalDv);

                    if (std::isfinite(totalDv) && totalDv < minimumTotalDv) {
                        minimumTotalDv = totalDv;
                        minimumState.t = stateTime;
                        minimumState.t_last = previousState->t;
                        std::copy(arrivalRv, arrivalRv + 6, minimumState.rv);
                        minimumState.total_dv = totalDv;
                        // O estado apontado fica imutavel e vivo porque o workspace
                        // mantem shared_ptr para todas as camadas anteriores.
                        minimumState.pre_state = previousState;
                    }
                }
            }

            if (minimumState.total_dv < maxDvThreshold) nextLayer->push_back(minimumState);
            previousStatesAtTime.clear();
        };

        for (std::size_t j = 0; j <= previousLayer.size(); ++j) {
            if (j == previousLayer.size() ||
                std::fabs(previousLayer[j].t - previousTime) > 1.0e-5) {
                flushPreviousTimeGroup();
                if (j == previousLayer.size()) break;
                previousTime = previousLayer[j].t;
            }

            if (check_t(previousLayer[j].t, stateTime, departureId, currentId)) {
                previousStatesAtTime.push_back(&previousLayer[j]);
            }
        }
    }
    return nextLayer;
}

IncrementalDPResult extractResult(
    const std::vector<int>& sequence,
    const StateLayer& lastLayer) {
    IncrementalDPResult output;
    if (lastLayer.empty()) {
        output.status = -1;
        return output;
    }

    const auto minimum = std::min_element(lastLayer.begin(), lastLayer.end(),
        [](const state_flyby_lambert& a, const state_flyby_lambert& b) {
            return a.total_dv < b.total_dv;
        });
    if (minimum == lastLayer.end() || !std::isfinite(minimum->total_dv)) {
        output.status = -1;
        return output;
    }

    const std::size_t numberOfStages = sequence.size();
    output.path.resize(numberOfStages);
    output.totalDeltaVMps = minimum->total_dv;
    state_flyby_lambert current = *minimum;

    for (std::size_t reverseStage = numberOfStages; reverseStage-- > 0;) {
        const int bodyId = sequence[reverseStage];
        if (reverseStage > 0) {
            if (current.pre_state == nullptr) {
                output.path.clear();
                output.status = -1;
                return output;
            }
            const double legDv = current.total_dv - current.pre_state->total_dv;
            output.path[reverseStage] = output_unit_flyby_lambert(
                current.t, current.rv, legDv, current.total_dv, bodyId);
            current = *current.pre_state;
        } else {
            output.path[reverseStage] = output_unit_flyby_lambert(
                current.t, current.rv, current.total_dv, current.total_dv, bodyId);
        }
    }

    output.status = 1;
    return output;
}

class TerminalFlagGuard {
public:
    explicit TerminalFlagGuard(bool desired)
        : previous_(dp_metaheuristic_apply_terminal_rendezvous) {
        dp_metaheuristic_apply_terminal_rendezvous = desired;
    }
    ~TerminalFlagGuard() { dp_metaheuristic_apply_terminal_rendezvous = previous_; }
    TerminalFlagGuard(const TerminalFlagGuard&) = delete;
    TerminalFlagGuard& operator=(const TerminalFlagGuard&) = delete;
private:
    bool previous_;
};

} // namespace

void IncrementalDPCache::clear() {
    prefixCache_.clear();
    insertionOrder_.clear();
    stats_ = IncrementalDPStats{};
}

void IncrementalDPCache::storeSnapshot(
    const std::string& key, const std::shared_ptr<Workspace>& snapshot) {
    // FIFO limita a memoria por execucao. Snapshots descendentes mantem seus
    // shared_ptrs das camadas ancestrais mesmo apos a entrada antiga ser removida.
    auto [it, inserted] = prefixCache_.emplace(key, snapshot);
    if (!inserted) it->second = snapshot;
    else insertionOrder_.push_back(key);
    while (prefixCache_.size() > maxEntries_ && !insertionOrder_.empty()) {
        std::string oldest = std::move(insertionOrder_.front());
        insertionOrder_.pop_front();
        if (prefixCache_.erase(oldest) > 0) ++stats_.prefixCacheEvictions;
    }
}

std::string IncrementalDPCache::keyOf(const std::vector<int>& sequence, std::size_t length) {
    std::string key;
    key.reserve(length * 12 + 1);
    for (std::size_t i = 0; i < length; ++i) {
        key += std::to_string(sequence[i]);
        key.push_back(',');
    }
    return key;
}

IncrementalDPResult evaluateDPIncremental(
    const std::vector<int>& sequence,
    bool terminalRendezvous,
    IncrementalDPCache& cache,
    double maxDvThreshold) {

    IncrementalDPResult invalid;
    if (sequence.size() < 2 || maxDvThreshold <= 0.0 ||
        !std::isfinite(maxDvThreshold)) return invalid;
    if (!dp_metaheuristic_windows)
        throw std::runtime_error("DP incremental exige dp_metaheuristic_windows=true.");

    const std::size_t prefixLengthNeeded = terminalRendezvous ? sequence.size() - 1 : sequence.size();
    std::shared_ptr<IncrementalDPCache::Workspace> workspace;
    std::size_t bestPrefixLength = 0;

    // Reaproveita o maior prefixo ja calculado. A cache e isolada por trial,
    // portanto origem temporal, malha e limites permanecem constantes.
    for (std::size_t length = prefixLengthNeeded; length >= 1; --length) {
        const std::string key = IncrementalDPCache::keyOf(sequence, length);
        const auto found = cache.prefixCache_.find(key);
        if (found != cache.prefixCache_.end()) {
            workspace = std::make_shared<IncrementalDPCache::Workspace>(*found->second);
            bestPrefixLength = length;
            ++cache.stats_.prefixCacheHits;
            cache.stats_.prefixLayersReused += workspace->layers.size();
            break;
        }
        if (length == 1) break; // evita underflow de size_t
    }

    if (!workspace) {
        auto initialWorkspace = std::make_shared<IncrementalDPCache::Workspace>();
        initialWorkspace->prefixSequence.push_back(sequence.front());
        {
            TerminalFlagGuard nonTerminal(false);
            initialWorkspace->layers.push_back(makeInitialLayer(sequence));
        }
        cache.storeSnapshot(IncrementalDPCache::keyOf(sequence, 1), initialWorkspace);
        // O workspace local e uma copia separada: snapshots no mapa nunca sao mutados.
        workspace = std::make_shared<IncrementalDPCache::Workspace>(*initialWorkspace);
        bestPrefixLength = 1;
        ++cache.stats_.stageLayersComputed;
    }

    // Constroi apenas as novas camadas do prefixo. As camadas antigas sao
    // imutaveis e permanecem vivas via shared_ptr, inclusive para pre_state.
    while (bestPrefixLength < prefixLengthNeeded) {
        const int stage = static_cast<int>(bestPrefixLength);
        std::shared_ptr<StateLayer> nextLayer;
        {
            TerminalFlagGuard nonTerminal(false);
            nextLayer = computeNextLayer(sequence, stage, *workspace->layers.back(),
                                         maxDvThreshold, cache.stats_);
        }
        if (nextLayer->empty()) {
            cache.stats_.prefixCacheEntries = cache.prefixCache_.size();
            return invalid;
        }
        workspace->prefixSequence.push_back(sequence[bestPrefixLength]);
        workspace->layers.push_back(nextLayer);
        ++bestPrefixLength;
        cache.storeSnapshot(IncrementalDPCache::keyOf(sequence, bestPrefixLength),
                            std::make_shared<IncrementalDPCache::Workspace>(*workspace));
    }

    IncrementalDPResult result;
    if (!terminalRendezvous) {
        result = extractResult(sequence, *workspace->layers.back());
    } else {
        const int terminalStage = static_cast<int>(sequence.size() - 1);
        std::shared_ptr<StateLayer> terminalLayer;
        {
            TerminalFlagGuard terminal(true);
            terminalLayer = computeNextLayer(sequence, terminalStage, *workspace->layers.back(),
                                              maxDvThreshold, cache.stats_);
        }
        result = extractResult(sequence, *terminalLayer);
    }

    cache.stats_.prefixCacheEntries = cache.prefixCache_.size();
    return result;
}

} // namespace multiflyby
