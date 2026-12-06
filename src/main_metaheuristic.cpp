#include "metaheuristic.h"
#include "dp_incremental_adapter.h"

#include "DP_flyby_2impulse.h"
#include "DP_flyby_2impulse_user_function.h"
#include "GTOC4_Problem.h"
#include "GTOC11_problem.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using multiflyby::Evaluation;
using multiflyby::HybridTabuSA;
using multiflyby::SearchResult;

namespace {

constexpr double MAX_DV_THRESHOLD = 1.0e8;
constexpr const char* ALGORITHM_VERSION = "3.2-incremental-prefix-dp-beam-tabu-sa";

Evaluation evaluateWithDP(const std::vector<int>& sequence,
                          bool refineSolution,
                          bool terminalRendezvous,
                          multiflyby::IncrementalDPCache* incrementalCache = nullptr) {
    dp_metaheuristic_apply_terminal_rendezvous = terminalRendezvous;
    Evaluation evaluation;
    if (sequence.size() < 2) return evaluation;

    double totalDV = std::numeric_limits<double>::infinity();
    std::vector<output_unit_flyby_lambert> path;
    int status = -1;

    if (!refineSolution && incrementalCache != nullptr) {
        const multiflyby::IncrementalDPResult incremental =
            multiflyby::evaluateDPIncremental(sequence, terminalRendezvous,
                                              *incrementalCache, MAX_DV_THRESHOLD);
        status = incremental.status;
        totalDV = incremental.totalDeltaVMps;
        path = incremental.path;
    } else {
        const double timeStep = (problem_case == 4) ? step_t : step_t_GTOC11;
        const double timeRange = timeStep * ((problem_case == 4) ? 12.0 : 6.0);
        status = DP_flyby_Lambert_iter(
            sequence, totalDV, path, false, "", MAX_DV_THRESHOLD,
            timeStep, timeRange, true, refineSolution);
    }

    if (status != 1 || path.size() != sequence.size() || !std::isfinite(totalDV)) return evaluation;

    evaluation.feasible = true;
    evaluation.totalDeltaVMps = totalDV;
    evaluation.stages.reserve(path.size());
    for (const auto& unit : path) {
        multiflyby::StageInfo stage;
        stage.asteroidId = unit.id;
        stage.epochSeconds = unit.t;
        stage.deltaVMps = unit.dv;
        stage.cumulativeDeltaVMps = unit.total_dv;
        evaluation.stages.push_back(stage);
    }
    return evaluation;
}

// Indice de vizinhanca orbital. Mede a "distancia" entre orbitas como
//   |da|/a_medio + |de| + inclinacao relativa entre os planos orbitais (rad),
// que e o que mais pesa no DeltaV para ir de um asteroide a outro. Os K mais
// proximos de cada asteroide sao calculados sob demanda e guardados em cache.
class NeighborIndex {
public:
    NeighborIndex(int problem, const std::vector<int>& pool, std::size_t k)
        : problem_(problem), k_(k), pool_(pool) {
        elements_.resize(pool.size());
        for (std::size_t n = 0; n < pool.size(); ++n) elements_[n] = elementsOf(pool[n]);
    }

    const std::vector<int>& near(int id) {
        const auto found = cache_.find(id);
        if (found != cache_.end()) return found->second;
        const Orbit ref = elementsOf(id);
        std::vector<std::pair<double, int>> scored;
        scored.reserve(pool_.size());
        for (std::size_t n = 0; n < pool_.size(); ++n) {
            if (pool_[n] == id) continue;
            scored.emplace_back(distance(ref, elements_[n]), pool_[n]);
        }
        const std::size_t keep = std::min(k_, scored.size());
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(keep), scored.end());
        std::vector<int> ids(keep);
        for (std::size_t n = 0; n < keep; ++n) ids[n] = scored[n].second;
        return cache_.emplace(id, std::move(ids)).first->second;
    }

private:
    struct Orbit { double a, e, inc, raan; };

    Orbit elementsOf(int id) const {
        if (id >= 0) {
            if (problem_ == 4) return {asteroid_data[id][0], asteroid_data[id][1], asteroid_data[id][2], asteroid_data[id][3]};
            return {data_GTOC11[id][0], data_GTOC11[id][1], data_GTOC11[id][2], data_GTOC11[id][3]};
        }
        double coe[6] = {0, 0, 0, 0, 0, 0};  // corpo inicial (Terra)
        if (problem_ == 4) getcoe_Earth(coe, id, 0.0);
        else getcoe_GTOC11(coe, id, 0.0);                // devolve a em metros
        if (problem_ == 11) coe[0] /= GTOC11_AU;          // mesma unidade (UA) de data_GTOC11
        return {coe[0], coe[1], coe[2], coe[3]};
    }

    static double distance(const Orbit& x, const Orbit& y) {
        const double meanA = 0.5 * (x.a + y.a);
        const double c = std::cos(x.inc) * std::cos(y.inc) +
                         std::sin(x.inc) * std::sin(y.inc) * std::cos(x.raan - y.raan);
        const double relativeInclination = std::acos(std::clamp(c, -1.0, 1.0));
        return std::fabs(x.a - y.a) / meanA + std::fabs(x.e - y.e) + relativeInclination;
    }

    int problem_;
    std::size_t k_;
    const std::vector<int>& pool_;
    std::vector<Orbit> elements_;
    std::unordered_map<int, std::vector<int>> cache_;
};

int parseInt(const char* text, const std::string& name) {
    try {
        std::size_t used = 0;
        const int value = std::stoi(text, &used);
        if (text[used] != '\0') throw std::invalid_argument("caracteres extras");
        return value;
    } catch (const std::exception&) {
        throw std::invalid_argument("Valor invalido para " + name + ": " + text);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        // Uso preservado: ./metaheuristic <4|11> <alvos> [execucoes] [iteracoes] [semente]
        const int problem = (argc > 1) ? parseInt(argv[1], "problema") : 4;
        const int asteroidCount = (argc > 2) ? parseInt(argv[2], "quantidade_ast") : 5;
        const int trials = (argc > 3) ? parseInt(argv[3], "execucoes") : 30;
        const int iterations = (argc > 4) ? parseInt(argv[4], "iteracoes") : 100;
        const unsigned long long baseSeed = (argc > 5)
            ? static_cast<unsigned long long>(std::stoull(argv[5])) : 42ULL;
        // Opcoes novas (todas opcionais, na ordem):
        //   janela    = fixa | adaptativa   (padrao: adaptativa)
        //   algoritmo = hibrido | aleatorio (padrao: hibrido)
        //   grade     = pontos de tempo por etapa na busca (padrao: 7)
        const std::string windowMode = (argc > 6) ? argv[6] : "adaptativa";
        const std::string algorithm = (argc > 7) ? argv[7] : "hibrido";
        const int searchGridPoints = (argc > 8) ? parseInt(argv[8], "grade") : 7;
        if (windowMode != "fixa" && windowMode != "adaptativa")
            throw std::invalid_argument("janela deve ser 'fixa' ou 'adaptativa'.");
        if (algorithm != "hibrido" && algorithm != "aleatorio")
            throw std::invalid_argument("algoritmo deve ser 'hibrido' ou 'aleatorio'.");
        if (searchGridPoints < 3) throw std::invalid_argument("grade deve ser >= 3.");
        const int neighborhoodSize = (argc > 9) ? parseInt(argv[9], "vizinhanca") : 30;
        if (neighborhoodSize < 0) throw std::invalid_argument("vizinhanca deve ser >= 0 (0 = sem filtro).");
        // Parametros do Beam e do Tabu/SA (opcionais, argumentos 10 a 13).
        const int optBeamRestarts = (argc > 10) ? parseInt(argv[10], "beam_reinicios") : 3;
        const int optBeamWidth = (argc > 11) ? parseInt(argv[11], "beam_largura") : 4;
        const int optBeamSamples = (argc > 12) ? parseInt(argv[12], "beam_amostras") : 10;
        const int optNeighbors = (argc > 13) ? parseInt(argv[13], "vizinhos_por_iteracao") : 8;
        const std::string runLabel = algorithm + "_" + windowMode + (neighborhoodSize == 0 ? "_semvizinhos" : "");

        if (problem != 4 && problem != 11)
            throw std::invalid_argument("O problema deve ser 4 (GTOC4) ou 11 (GTOC11).");
        if (asteroidCount < 1 || trials < 1 || iterations < 1)
            throw std::invalid_argument("Quantidade de alvos, execucoes e iteracoes devem ser positivas.");

        const int initialBodyId = (problem == 4) ? -3 : -2;
        const std::string problemName = (problem == 4) ? "GTOC4" : "GTOC11";
        std::vector<int> asteroidPool;
        double missionStart = 0.0;
        double missionEnd = 0.0;
        double maxLegSeconds = 0.0;

        if (problem == 4) {
            read_asteroid_data_GTOC4();
            GTOC4_sequence_process();
            const auto& referenceTimes = GTOC4_get_result_T();
            if (referenceTimes.empty()) throw std::runtime_error("A sequencia de referencia GTOC4 nao foi carregada.");
            const double midpoint = 0.5 * (referenceTimes.front() + referenceTimes.back());
            missionStart = midpoint - 5.0 * Year_GTOC4 * 86400.0;
            missionEnd = midpoint + 5.0 * Year_GTOC4 * 86400.0;
            maxLegSeconds = Year_GTOC4 * 86400.0;
            asteroidPool.reserve(1436);
            for (int id = 0; id < 1436; ++id) asteroidPool.push_back(id);
        } else {
            read_data_GTOC11();
            GTOC11_sequence_process();
            missionStart = 0.0;
            missionEnd = (GTOC11_MJD_End - GTOC11_MJD_Init) * 86400.0;
            maxLegSeconds = 2.0 * GTOC11_Year2Day * 86400.0;
            asteroidPool.reserve(GTOC11_Num_Asteroid);
            for (int id = 0; id < GTOC11_Num_Asteroid; ++id) asteroidPool.push_back(id);
        }
        if (static_cast<std::size_t>(asteroidCount) > asteroidPool.size())
            throw std::invalid_argument("A quantidade solicitada excede o conjunto de candidatos.");

        problem_case = problem;
        dp_metaheuristic_windows = true;
        dp_metaheuristic_time_start = missionStart;
        dp_metaheuristic_time_end = missionEnd;
        dp_metaheuristic_max_leg_seconds = maxLegSeconds;
        // Malha barata e uniforme durante a busca; a melhor rota recebe refinamento adaptativo completo.
        dp_metaheuristic_grid_points = searchGridPoints;
        dp_metaheuristic_adaptive_windows = (windowMode == "adaptativa");
        dp_metaheuristic_total_stages = asteroidCount + 1;

        const double stageGap = std::min(
            0.5 * maxLegSeconds,
            (missionEnd - missionStart) / (2.0 * static_cast<double>(asteroidCount)));
        dp_metaheuristic_stage_gap = stageGap;

        const fs::path outputDirectory = fs::path("results") / "raw" / runLabel / ("results_" + problemName + "_k" + std::to_string(asteroidCount));
        fs::create_directories(outputDirectory);
        // Evita que uma execucao nova seja contaminada por CSVs de uma execucao antiga
        // com numero diferente de trials (principalmente trial_N_metrics.csv excedentes).
        fs::remove(outputDirectory / "batch_summary.csv");
        fs::remove(outputDirectory / "best_solution.txt");
        for (const auto& entry : fs::directory_iterator(outputDirectory)) {
            if (!entry.is_regular_file()) continue;
            const std::string name = entry.path().filename().string();
            if (name.rfind("trial_", 0) == 0 && name.size() >= 12 &&
                name.find("_metrics.csv") != std::string::npos) {
                fs::remove(entry.path());
            }
        }

        std::unique_ptr<NeighborIndex> neighborIndex;
        if (neighborhoodSize > 0)
            neighborIndex = std::make_unique<NeighborIndex>(problem, asteroidPool, static_cast<std::size_t>(neighborhoodSize));

        std::mt19937_64 masterRng(baseSeed);
        const double maxOriginOffset = std::max(
            0.0, missionEnd - missionStart - asteroidCount * stageGap);
        std::uniform_real_distribution<double> originPick(0.0, maxOriginOffset);

        bool haveGlobalBest = false;
        SearchResult globalBest;
        double globalBestOrigin = missionStart;
        std::size_t totalDPSequenceEvaluations = 0;
        std::size_t totalCacheHits = 0;
        std::size_t totalPrefixPrunes = 0;
        std::size_t totalDPStageLayers = 0;
        std::size_t totalDPTransitionEvaluations = 0;
        std::size_t totalDPPrefixLayersReused = 0;
        std::size_t totalDPPrefixCacheHits = 0;
        std::size_t totalDPPrefixCacheEvictions = 0;
        int feasibleTrials = 0;
        const auto totalStart = std::chrono::steady_clock::now();

        std::ofstream summary(outputDirectory / "runs_summary.csv");
        if (!summary) throw std::runtime_error("Nao foi possivel criar runs_summary.csv.");
        summary << "algorithm_version,trial,seed,time_origin_seconds,problem,k,flybys_before_rendezvous,feasible,"
                   "search_delta_v_m_s,dp_evaluations,cache_hits,prefix_bound_prunes,dp_stage_layers_computed,"
                   "dp_transition_evaluations,dp_prefix_layers_reused,dp_prefix_cache_hits,dp_prefix_cache_entries,dp_prefix_cache_evictions,"
                   "duplicate_neighbors_skipped,generated_neighbors,feasible_neighbors,accepted_worse_moves,"
                   "reheating_events,runtime_seconds,successful_beam_restarts,raw_temperature_m_s,used_temperature_m_s,"
                   "temperature_calibration_samples,temperature_positive_delta_samples,temperature_was_clamped,"
                   "beam_width,beam_candidate_samples,beam_restarts,neighbors_per_iteration,tabu_tenure,cooling_rate,"
                   "dp_grid_points,algorithm,window_mode\n";
        summary << std::setprecision(12);

        for (int trial = 1; trial <= trials; ++trial) {
            const auto trialStart = std::chrono::steady_clock::now();
            // Sementes deterministicas e independentes entre execucoes.
            const unsigned long long seed = baseSeed + static_cast<unsigned long long>(trial - 1) * 104729ULL;
            dp_metaheuristic_time_origin = missionStart + originPick(masterRng);

            multiflyby::Config config;
            config.asteroidCount = asteroidCount;
            config.iterations = iterations;
            config.neighborsPerIteration = optNeighbors;
            config.beamWidth = optBeamWidth;
            config.beamCandidateSamples = optBeamSamples;
            config.beamRestarts = optBeamRestarts;
            config.tabuTenure = 14;
            config.stagnationLimit = 12;
            config.reheatingStagnation = 12;
            config.initialTemperature = 0.0;
            config.targetInitialAcceptance = 0.60;
            config.coolingRate = 0.94;
            config.minimumTemperature = 10.0;
            // maximumTemperature: usa o padrao (sem clamp) definido em metaheuristic.h.
            config.reheatingFraction = 0.55;
            config.useCachedPrefixLowerBound = true;
            config.randomSeed = seed;

            multiflyby::IncrementalDPCache incrementalDPCache;
            multiflyby::NeighborProvider provider = nullptr;
            if (neighborIndex) provider = [&neighborIndex](int id) -> const std::vector<int>& { return neighborIndex->near(id); };
            HybridTabuSA optimizer(config, [&incrementalDPCache](const std::vector<int>& sequence, bool terminalRendezvous) {
                return evaluateWithDP(sequence, false, terminalRendezvous, &incrementalDPCache);
            }, provider);

            std::cout << "\n[" << problemName << "] Execucao " << trial << "/" << trials
                      << " | alvos=" << asteroidCount << " | iteracoes=" << iterations
                      << " | semente=" << seed << '\n';
            SearchResult current;
            if (algorithm == "hibrido") {
                current = optimizer.run(initialBodyId, asteroidPool);
            } else {
                // Mesmo orcamento (aprox.) de avaliacoes de sequencia que o hibrido gasta:
                // Beam + calibracao de T0 + vizinhos das iteracoes.
                const std::size_t budget =
                    static_cast<std::size_t>(config.beamRestarts) * static_cast<std::size_t>(asteroidCount) *
                        static_cast<std::size_t>(config.beamWidth) * static_cast<std::size_t>(config.beamCandidateSamples) +
                    static_cast<std::size_t>(iterations) * static_cast<std::size_t>(config.neighborsPerIteration) +
                    static_cast<std::size_t>(std::max(16, config.neighborsPerIteration * 3));
                current = optimizer.runRandomBaseline(initialBodyId, asteroidPool, budget);
            }
            const auto trialEnd = std::chrono::steady_clock::now();
            const double trialSeconds = std::chrono::duration<double>(trialEnd - trialStart).count();
            const multiflyby::IncrementalDPStats dpStats = incrementalDPCache.stats();
            totalDPSequenceEvaluations += current.dpEvaluations;
            totalCacheHits += current.cacheHits;
            totalPrefixPrunes += current.prefixBoundPrunes;
            totalDPStageLayers += dpStats.stageLayersComputed;
            totalDPTransitionEvaluations += dpStats.transitionEvaluations;
            totalDPPrefixLayersReused += dpStats.prefixLayersReused;
            totalDPPrefixCacheHits += dpStats.prefixCacheHits;
            totalDPPrefixCacheEvictions += dpStats.prefixCacheEvictions;

            multiflyby::writeMetricsCsv(
                (outputDirectory / ("trial_" + std::to_string(trial) + "_metrics.csv")).string(), current.history);

            const std::size_t targets = current.success && !current.sequence.empty() ? current.sequence.size() - 1 : 0;
            const std::size_t flybys = targets > 0 ? targets - 1 : 0;
            summary << ALGORITHM_VERSION << ',' << trial << ',' << seed << ',' << dp_metaheuristic_time_origin << ','
                    << problemName << ',' << asteroidCount << ',' << flybys << ',' << (current.success ? 1 : 0) << ',';
            if (current.success) summary << current.evaluation.totalDeltaVMps;
            else summary << "inf";
            summary << ',' << current.dpEvaluations << ',' << current.cacheHits << ',' << current.prefixBoundPrunes
                    << ',' << dpStats.stageLayersComputed << ',' << dpStats.transitionEvaluations
                    << ',' << dpStats.prefixLayersReused << ',' << dpStats.prefixCacheHits << ','
                    << dpStats.prefixCacheEntries << ',' << dpStats.prefixCacheEvictions << ','
                    << current.duplicateNeighborsSkipped << ','
                    << current.generatedNeighbors << ',' << current.feasibleNeighbors << ','
                    << current.acceptedWorseMoves << ',' << current.reheatingEvents
                    << ',' << trialSeconds << ',' << current.successfulBeamRestarts << ','
                    << current.rawCalibratedTemperatureMps << ',' << current.calibratedInitialTemperatureMps << ','
                    << current.temperatureCalibrationSamples << ',' << current.temperaturePositiveDeltaSamples << ','
                    << (current.temperatureWasClamped ? 1 : 0) << ','
                    << config.beamWidth << ',' << config.beamCandidateSamples << ',' << config.beamRestarts << ','
                    << config.neighborsPerIteration << ',' << config.tabuTenure << ',' << config.coolingRate << ','
                    << dp_metaheuristic_grid_points << ',' << algorithm << ',' << windowMode << '\n';

            if (current.success) {
                ++feasibleTrials;
                std::cout << "  viavel: ΔV busca=" << current.evaluation.totalDeltaVMps << " m/s"
                          << " | chamadas DP por sequencia=" << current.dpEvaluations
                          << " | transicoes DP calculadas=" << dpStats.transitionEvaluations
                          << " | camadas prefixo reutilizadas=" << dpStats.prefixLayersReused
                          << " | cache sequencias=" << current.cacheHits
                          << " | cache prefixos DP=" << dpStats.prefixCacheHits
                          << " | evicoes cache prefixos=" << dpStats.prefixCacheEvictions
                          << " | poda por cota=" << current.prefixBoundPrunes
                          << " | T0 usada=" << current.calibratedInitialTemperatureMps << " m/s\n";
                if (!haveGlobalBest || current.evaluation.totalDeltaVMps < globalBest.evaluation.totalDeltaVMps) {
                    haveGlobalBest = true;
                    globalBest = std::move(current);
                    globalBestOrigin = dp_metaheuristic_time_origin;
                }
            } else {
                std::cout << "  nenhuma sequencia viavel encontrada\n";
            }
        }
        summary.close();

        if (!haveGlobalBest) {
            std::cout << "\nNenhuma solucao viavel encontrada para k=" << asteroidCount << ".\n";
            return 2;
        }

        // Refinamento terminal adaptativo apenas da melhor sequencia do lote.
        dp_metaheuristic_time_origin = globalBestOrigin;
        const int previousGrid = dp_metaheuristic_grid_points;
        dp_metaheuristic_grid_points = 21;
        const Evaluation refined = evaluateWithDP(globalBest.sequence, true, true);
        ++totalDPSequenceEvaluations; // uma chamada de refinamento adaptativo sem cache incremental
        dp_metaheuristic_grid_points = previousGrid;
        if (refined.feasible) globalBest.evaluation = refined;
        else std::cerr << "Aviso: refinamento final nao concluiu; mantida avaliacao da malha de busca.\n";

        multiflyby::writeSolutionTxt(
            (outputDirectory / "best_solution.txt").string(), problemName, globalBest, totalDPSequenceEvaluations);

        const double totalSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - totalStart).count();
        const std::size_t targets = globalBest.sequence.size() - 1;
        const std::size_t flybys = targets > 0 ? targets - 1 : 0;
        std::ofstream batch(outputDirectory / "batch_summary.csv");
        if (!batch) throw std::runtime_error("Nao foi possivel criar batch_summary.csv.");
        batch << "algorithm_version,problem,k,flybys_before_rendezvous,trials,iterations,base_seed,best_time_origin_seconds,dp_grid_points,feasible_trials,"
                 "best_delta_v_refined_m_s,dp_sequence_evaluations_including_refinement,cache_hits,"
                 "prefix_bound_prunes,dp_stage_layers_computed_search,dp_transition_evaluations_search,"
                 "dp_prefix_layers_reused_search,dp_prefix_cache_hits_search,dp_prefix_cache_evictions_search,total_runtime_seconds,"
                 "successful_beam_restarts,raw_temperature_m_s,used_temperature_m_s,"
                 "temperature_calibration_samples,temperature_positive_delta_samples,temperature_was_clamped,algorithm,window_mode\n";
        batch << std::setprecision(12) << ALGORITHM_VERSION << ',' << problemName << ',' << asteroidCount << ','
              << flybys << ',' << trials << ',' << iterations << ',' << baseSeed << ',' << globalBestOrigin << ','
              << previousGrid << ',' << feasibleTrials << ','
              << globalBest.evaluation.totalDeltaVMps << ',' << totalDPSequenceEvaluations << ',' << totalCacheHits << ','
              << totalPrefixPrunes << ',' << totalDPStageLayers << ',' << totalDPTransitionEvaluations << ','
              << totalDPPrefixLayersReused << ',' << totalDPPrefixCacheHits << ','
              << totalDPPrefixCacheEvictions << ',' << totalSeconds << ','
              << globalBest.successfulBeamRestarts << ',' << globalBest.rawCalibratedTemperatureMps << ','
              << globalBest.calibratedInitialTemperatureMps << ',' << globalBest.temperatureCalibrationSamples << ','
              << globalBest.temperaturePositiveDeltaSamples << ',' << (globalBest.temperatureWasClamped ? 1 : 0) << ',' << algorithm << ',' << windowMode << '\n';
        batch.close();

        std::cout << "\nMelhor resultado " << problemName << " k=" << asteroidCount << ":\n"
                  << "  alvos incluindo rendezvous: " << targets << '\n'
                  << "  flybys antes do rendezvous: " << flybys << '\n'
                  << "  melhor ΔV refinado: " << globalBest.evaluation.totalDeltaVMps << " m/s\n"
                  << "  chamadas DP por sequencia (incl. refinamento): " << totalDPSequenceEvaluations
                  << " | transicoes DP calculadas na busca: " << totalDPTransitionEvaluations
                  << " | camadas DP reutilizadas: " << totalDPPrefixLayersReused
                  << " | cache hits: " << totalCacheHits
                  << " | podas por cota: " << totalPrefixPrunes << '\n'
                  << "  T0 bruta/usada: " << globalBest.rawCalibratedTemperatureMps << "/"
                  << globalBest.calibratedInitialTemperatureMps << " m/s"
                  << " | amostras positivas=" << globalBest.temperaturePositiveDeltaSamples
                  << " | limite aplicado=" << (globalBest.temperatureWasClamped ? "sim" : "nao") << '\n'
                  << "  viaveis: " << feasibleTrials << "/" << trials
                  << " | tempo total: " << totalSeconds << " s\n"
                  << "  resultados: " << fs::absolute(outputDirectory).string() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Erro: " << error.what() << '\n';
        std::cerr << "Uso: ./metaheuristic <4|11> <alvos> [execucoes=30] [iteracoes=100] [semente=42]\n";
        return 1;
    }
}
