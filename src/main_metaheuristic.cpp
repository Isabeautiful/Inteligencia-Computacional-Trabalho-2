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
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using multiflyby::Evaluation;
using multiflyby::HybridTabuSA;
using multiflyby::SearchResult;

namespace {

constexpr double MAX_DV_THRESHOLD = 1.0e8;
constexpr const char* ALGORITHM_VERSION = "3.1-incremental-prefix-dp-beam-tabu-sa";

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
        dp_metaheuristic_grid_points = 7;

        const double stageGap = std::min(
            0.5 * maxLegSeconds,
            (missionEnd - missionStart) / (2.0 * static_cast<double>(asteroidCount)));
        dp_metaheuristic_stage_gap = stageGap;

        const fs::path outputDirectory = fs::path("results") / "raw" / ("results_" + problemName + "_k" + std::to_string(asteroidCount));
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
                   "dp_grid_points\n";
        summary << std::setprecision(12);

        for (int trial = 1; trial <= trials; ++trial) {
            const auto trialStart = std::chrono::steady_clock::now();
            // Sementes deterministicas e independentes entre execucoes.
            const unsigned long long seed = baseSeed + static_cast<unsigned long long>(trial - 1) * 104729ULL;
            dp_metaheuristic_time_origin = missionStart + originPick(masterRng);

            multiflyby::Config config;
            config.asteroidCount = asteroidCount;
            config.iterations = iterations;
            config.neighborsPerIteration = 8;
            config.beamWidth = 4;
            config.beamCandidateSamples = 10;
            config.beamRestarts = 3;
            config.tabuTenure = 14;
            config.stagnationLimit = 12;
            config.reheatingStagnation = 12;
            config.initialTemperature = 0.0;
            config.targetInitialAcceptance = 0.60;
            config.coolingRate = 0.94;
            config.minimumTemperature = 10.0;
            config.maximumTemperature = 18000.0;
            config.reheatingFraction = 0.55;
            config.useCachedPrefixLowerBound = true;
            config.randomSeed = seed;

            multiflyby::IncrementalDPCache incrementalDPCache;
            HybridTabuSA optimizer(config, [&incrementalDPCache](const std::vector<int>& sequence, bool terminalRendezvous) {
                return evaluateWithDP(sequence, false, terminalRendezvous, &incrementalDPCache);
            });

            std::cout << "\n[" << problemName << "] Execucao " << trial << "/" << trials
                      << " | alvos=" << asteroidCount << " | iteracoes=" << iterations
                      << " | semente=" << seed << '\n';
            SearchResult current = optimizer.run(initialBodyId, asteroidPool);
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
                    << dp_metaheuristic_grid_points << '\n';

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
                 "temperature_calibration_samples,temperature_positive_delta_samples,temperature_was_clamped\n";
        batch << std::setprecision(12) << ALGORITHM_VERSION << ',' << problemName << ',' << asteroidCount << ','
              << flybys << ',' << trials << ',' << iterations << ',' << baseSeed << ',' << globalBestOrigin << ','
              << previousGrid << ',' << feasibleTrials << ','
              << globalBest.evaluation.totalDeltaVMps << ',' << totalDPSequenceEvaluations << ',' << totalCacheHits << ','
              << totalPrefixPrunes << ',' << totalDPStageLayers << ',' << totalDPTransitionEvaluations << ','
              << totalDPPrefixLayersReused << ',' << totalDPPrefixCacheHits << ','
              << totalDPPrefixCacheEvictions << ',' << totalSeconds << ','
              << globalBest.successfulBeamRestarts << ',' << globalBest.rawCalibratedTemperatureMps << ','
              << globalBest.calibratedInitialTemperatureMps << ',' << globalBest.temperatureCalibrationSamples << ','
              << globalBest.temperaturePositiveDeltaSamples << ',' << (globalBest.temperatureWasClamped ? 1 : 0) << '\n';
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
