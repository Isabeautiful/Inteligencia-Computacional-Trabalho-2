#include "metaheuristic.h"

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
using multiflyby::StageInfo;

namespace {

constexpr double MAX_DV_THRESHOLD = 1.0e8; // m/s; limite de poda da DP original.

Evaluation evaluateWithDP(const std::vector<int>& sequence, bool refineSolution) {
    Evaluation evaluation;
    if (sequence.size() < 2) return evaluation;

    double totalDV = std::numeric_limits<double>::infinity();
    std::vector<output_unit_flyby_lambert> path;

    // As chamadas durante a busca usam uma unica malha temporal. A melhor
    // sequencia e refinada uma vez ao final, para nao repetir refinamentos caros
    // em milhares de vizinhos.
    const double timeStep = (problem_case == 4) ? step_t : step_t_GTOC11;
    const double timeRange = timeStep * ((problem_case == 4) ? 12.0 : 6.0);

    const int status = DP_flyby_Lambert_iter(
        sequence, totalDV, path,
        false, "", MAX_DV_THRESHOLD,
        timeStep, timeRange, true, refineSolution);

    if (status != 1 || path.size() != sequence.size() || !std::isfinite(totalDV))
        return evaluation;

    evaluation.feasible = true;
    evaluation.totalDeltaVMps = totalDV;
    evaluation.stages.reserve(path.size());
    for (const auto& unit : path) {
        StageInfo stage;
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
        if (text[used] != '\0') throw std::invalid_argument("trailing characters");
        return value;
    } catch (const std::exception&) {
        throw std::invalid_argument("Valor invalido para " + name + ": " + text);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        // Uso: ./metaheuristic <4|11> <quantidade_ast> [execucoes] [iteracoes] [semente]
        const int problem = (argc > 1) ? parseInt(argv[1], "problema") : 4;
        const int asteroidCount = (argc > 2) ? parseInt(argv[2], "quantidade_ast") : 5;
        const int trials = (argc > 3) ? parseInt(argv[3], "execucoes") : 10;
        const int iterations = (argc > 4) ? parseInt(argv[4], "iteracoes") : 100;
        const unsigned long long baseSeed = (argc > 5)
            ? static_cast<unsigned long long>(std::stoull(argv[5])) : 42ULL;

        if (problem != 4 && problem != 11)
            throw std::invalid_argument("O problema deve ser 4 (GTOC4) ou 11 (GTOC11).");
        if (asteroidCount < 1 || trials < 1 || iterations < 1)
            throw std::invalid_argument("Quantidade de asteroides, execucoes e iteracoes devem ser positivas.");

        const int initialBodyId = (problem == 4) ? -3 : -2;
        std::vector<int> asteroidPool;
        double missionStart = 0.0;
        double missionEnd = 0.0;
        double maxLegSeconds = 0.0;
        const std::string problemName = (problem == 4) ? "GTOC4" : "GTOC11";

        if (problem == 4) {
            read_asteroid_data_GTOC4();
            GTOC4_sequence_process();
            const auto& referenceTimes = GTOC4_get_result_T();
            if (referenceTimes.empty())
                throw std::runtime_error("A sequencia de referencia GTOC4 nao foi carregada.");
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
            throw std::invalid_argument("A quantidade solicitada e maior que o conjunto de candidatos.");

        problem_case = problem;
        dp_metaheuristic_windows = true;
        dp_metaheuristic_time_start = missionStart;
        dp_metaheuristic_time_end = missionEnd;
        dp_metaheuristic_max_leg_seconds = maxLegSeconds;
        dp_metaheuristic_grid_points = 9; // malha reduzida durante a busca; DP refina a melhor rota ao final.

        // Cada etapa recebe uma janela centrada em uma epoca aproximada.
        // A DP ainda escolhe os instantes finais dentro dessas janelas.
        const double stageGap = std::min(
            0.5 * maxLegSeconds,
            (missionEnd - missionStart) / (2.0 * static_cast<double>(asteroidCount)));
        dp_metaheuristic_stage_gap = stageGap;

        fs::path outputDirectory = "results_" + problemName + "_k" + std::to_string(asteroidCount);
        fs::create_directories(outputDirectory);

        std::mt19937_64 masterRng(baseSeed);
        const double maxOriginOffset = std::max(
            0.0, missionEnd - missionStart - asteroidCount * stageGap);
        std::uniform_real_distribution<double> originPick(0.0, maxOriginOffset);

        bool haveGlobalBest = false;
        SearchResult globalBest;
        double globalBestOrigin = missionStart;
        std::size_t totalDPEvaluations = 0;
        int feasibleTrials = 0;

        std::ofstream summary(outputDirectory / "runs_summary.csv");
        if (!summary) throw std::runtime_error("Nao foi possivel criar o arquivo de resumo.");
        summary << "trial,seed,time_origin_seconds,feasible,visited_asteroids,best_delta_v_m_s,dp_evaluations,cache_hits,runtime_seconds\n";
        summary << std::setprecision(12);
        const auto totalStart = std::chrono::steady_clock::now();

        for (int trial = 1; trial <= trials; ++trial) {
            const auto trialStart = std::chrono::steady_clock::now();
            const unsigned long long seed = baseSeed + static_cast<unsigned long long>(trial) * 7919ULL;
            dp_metaheuristic_time_origin = missionStart + originPick(masterRng);

            multiflyby::Config config;
            config.asteroidCount = asteroidCount;
            config.iterations = iterations;
            config.neighborsPerIteration = 6;
            config.greedyCandidateSamples = 12;
            config.greedyRestarts = 3;
            config.tabuTenure = 12;
            config.stagnationLimit = 20;
            config.initialTemperature = 250.0;
            config.coolingRate = 0.97;
            config.randomSeed = seed;

            HybridTabuSA optimizer(config, [](const std::vector<int>& sequence) {
                return evaluateWithDP(sequence, false);
            });

            std::cout << "\n[" << problemName << "] Execucao " << trial << "/" << trials
                      << " | asteroides=" << asteroidCount
                      << " | iteracoes=" << iterations << '\n';
            SearchResult current = optimizer.run(initialBodyId, asteroidPool);
            const auto trialEnd = std::chrono::steady_clock::now();
            const double trialSeconds = std::chrono::duration<double>(trialEnd - trialStart).count();
            totalDPEvaluations += current.dpEvaluations;

            const auto metricPath = outputDirectory / ("trial_" + std::to_string(trial) + "_metrics.csv");
            multiflyby::writeMetricsCsv(metricPath.string(), current.history);

            const std::size_t visited = current.success && !current.sequence.empty()
                ? current.sequence.size() - 1 : 0;
            summary << trial << ',' << seed << ',' << dp_metaheuristic_time_origin << ','
                    << (current.success ? 1 : 0) << ',' << visited << ',';
            if (current.success) summary << current.evaluation.totalDeltaVMps;
            else summary << "inf";
            summary << ',' << current.dpEvaluations << ',' << current.cacheHits
                    << ',' << trialSeconds << '\n';

            if (current.success) {
                ++feasibleTrials;
                std::cout << "  viavel: ΔV=" << current.evaluation.totalDeltaVMps << " m/s"
                          << " | avaliacoes DP=" << current.dpEvaluations
                          << " | cache hits=" << current.cacheHits << '\n';
                if (!haveGlobalBest ||
                    current.evaluation.totalDeltaVMps < globalBest.evaluation.totalDeltaVMps) {
                    haveGlobalBest = true;
                    globalBest = std::move(current);
                    globalBestOrigin = dp_metaheuristic_time_origin;
                }
            } else {
                std::cout << "  nenhuma sequencia viavel foi encontrada nesta execucao.\n";
            }
        }
        summary.close();

        if (!haveGlobalBest) {
            std::cout << "\nNenhuma solucao viavel encontrada para k=" << asteroidCount
                      << ". Tente outro k, mais candidatos gulosos ou mais execucoes.\n";
            return 2;
        }

        // Refinamento final da melhor sequencia, reativando a DP iterativa original.
        dp_metaheuristic_time_origin = globalBestOrigin;
        Evaluation refined = evaluateWithDP(globalBest.sequence, true);
        ++totalDPEvaluations;
        if (refined.feasible) {
            globalBest.evaluation = std::move(refined);
        } else {
            std::cerr << "Aviso: o refinamento fino nao concluiu; sera mantida a avaliacao da malha inicial.\n";
        }

        multiflyby::writeSolutionTxt(
            (outputDirectory / "best_solution.txt").string(),
            problemName, globalBest, totalDPEvaluations);

        std::cout << "\nMelhor resultado de " << problemName << " para k=" << asteroidCount << ":\n";
        std::cout << "  asteroides visitados: " << globalBest.sequence.size() - 1 << '\n';
        std::cout << "  ΔV total: " << globalBest.evaluation.totalDeltaVMps << " m/s\n";
        std::cout << "  avaliacoes DP (inclui refinamento final): " << totalDPEvaluations << '\n';
        std::cout << "  arquivos: " << fs::absolute(outputDirectory).string() << '\n';
        const auto totalEnd = std::chrono::steady_clock::now();
        const double totalSeconds = std::chrono::duration<double>(totalEnd - totalStart).count();
        std::cout << "  execucoes viaveis: " << feasibleTrials << "/" << trials << '\n';
        std::cout << "  tempo total (inclui refinamento): " << totalSeconds << " s\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Erro: " << error.what() << '\n';
        std::cerr << "Uso: ./metaheuristic <4|11> <quantidade_ast> [execucoes=10] [iteracoes=100] [semente=42]\n";
        return 1;
    }
}
