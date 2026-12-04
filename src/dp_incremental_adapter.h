#ifndef MULTIFLYBY_DP_INCREMENTAL_ADAPTER_H
#define MULTIFLYBY_DP_INCREMENTAL_ADAPTER_H

#include <cstddef>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "DP_flyby_2impulse.h"

namespace multiflyby {

struct IncrementalDPStats {
    std::size_t stageLayersComputed = 0;
    std::size_t transitionEvaluations = 0;
    std::size_t prefixLayersReused = 0;
    std::size_t prefixCacheHits = 0;
    std::size_t prefixCacheEntries = 0;
    std::size_t prefixCacheEvictions = 0;
};

struct IncrementalDPResult {
    int status = -1;
    double totalDeltaVMps = 0.0;
    std::vector<output_unit_flyby_lambert> path;
};

// Cache de camadas da DP por prefixo exato da sequencia.
// Cada camada e mantida em shared_ptr porque state_flyby_lambert::pre_state
// aponta para estados da camada imediatamente anterior.
class IncrementalDPCache {
public:
    struct Workspace {
        std::vector<int> prefixSequence;
        std::vector<std::shared_ptr<std::vector<state_flyby_lambert>>> layers;
    };

    explicit IncrementalDPCache(std::size_t maxEntries = 4096) : maxEntries_(maxEntries) {}
    void clear();
    const IncrementalDPStats& stats() const noexcept { return stats_; }

private:
    friend IncrementalDPResult evaluateDPIncremental(
        const std::vector<int>&, bool, IncrementalDPCache&, double);

    static std::string keyOf(const std::vector<int>& sequence, std::size_t length);
    void storeSnapshot(const std::string& key, const std::shared_ptr<Workspace>& snapshot);
    std::unordered_map<std::string, std::shared_ptr<Workspace>> prefixCache_;
    std::deque<std::string> insertionOrder_;
    std::size_t maxEntries_;
    IncrementalDPStats stats_;
};

// Avalia uma sequencia usando as camadas de prefixos ja calculadas nesta cache.
// terminalRendezvous=true aplica a condicao terminal somente na ultima etapa.
// A cache deve ser criada e usada dentro de uma execucao com a mesma instancia,
// origem temporal, malha e limites de DP. Nao compartilhe entre trials distintos.
IncrementalDPResult evaluateDPIncremental(
    const std::vector<int>& sequence,
    bool terminalRendezvous,
    IncrementalDPCache& cache,
    double maxDvThreshold = 1.0e8);

} // namespace multiflyby

#endif
