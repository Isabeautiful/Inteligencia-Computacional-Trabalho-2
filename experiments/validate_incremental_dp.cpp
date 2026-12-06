#include "dp_incremental_adapter.h"

#include "DP_flyby_2impulse.h"
#include "DP_flyby_2impulse_user_function.h"
#include "GTOC4_Problem.h"
#include "GTOC11_problem.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> values;
    std::stringstream stream(line);
    std::string value;
    while (std::getline(stream, value, ',')) values.push_back(value);
    return values;
}

std::map<std::string, std::string> readBatchSummary(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Nao foi possivel abrir " + path);
    std::string headerLine, valueLine;
    if (!std::getline(input, headerLine) || !std::getline(input, valueLine))
        throw std::runtime_error("batch_summary.csv vazio ou incompleto.");
    const auto headers = splitCsv(headerLine);
    const auto values = splitCsv(valueLine);
    if (headers.size() != values.size())
        throw std::runtime_error("Numero de colunas inesperado em batch_summary.csv.");
    std::map<std::string, std::string> result;
    for (std::size_t i = 0; i < headers.size(); ++i) result[headers[i]] = values[i];
    return result;
}

std::vector<int> readSequence(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Nao foi possivel abrir " + path);
    std::string line;
    while (std::getline(input, line)) {
        const std::string marker = "Sequence: ";
        const auto position = line.find(marker);
        if (position == std::string::npos) continue;
        std::string encoded = line.substr(position + marker.size());
        std::vector<int> sequence;
        std::size_t start = 0;
        while (start < encoded.size()) {
            const std::size_t arrow = encoded.find("->", start);
            const std::string part = encoded.substr(start, arrow == std::string::npos ? std::string::npos : arrow - start);
            std::size_t consumed = 0;
            const int id = std::stoi(part, &consumed);
            sequence.push_back(id);
            if (arrow == std::string::npos) break;
            start = arrow + 2;
        }
        if (!sequence.empty()) return sequence;
    }
    throw std::runtime_error("Linha Sequence: nao encontrada em best_solution.txt.");
}

void compareAndWrite(const std::vector<int>& sequence,
                     const multiflyby::IncrementalDPResult& incremental,
                     const int fullStatus,
                     const double fullDeltaV,
                     const std::vector<output_unit_flyby_lambert>& fullPath,
                     const multiflyby::IncrementalDPStats& cacheStats) {
    if (incremental.status != 1 || fullStatus != 1)
        throw std::runtime_error("Uma das avaliacoes DP nao encontrou solucao: incremental=" +
                                 std::to_string(incremental.status) + ", completa=" + std::to_string(fullStatus));
    if (incremental.path.size() != fullPath.size() || fullPath.size() != sequence.size())
        throw std::runtime_error("Os caminhos incremental e completo possuem comprimentos diferentes.");

    constexpr double deltaVTolerance = 1.0e-7;
    constexpr double epochToleranceSeconds = 1.0e-6;
    constexpr double stageCostTolerance = 1.0e-7;
    double maxEpochDifference = 0.0;
    double maxStageCostDifference = 0.0;
    for (std::size_t i = 0; i < fullPath.size(); ++i) {
        if (incremental.path[i].id != fullPath[i].id)
            throw std::runtime_error("IDs diferentes na etapa " + std::to_string(i));
        maxEpochDifference = std::max(maxEpochDifference,
            std::fabs(incremental.path[i].t - fullPath[i].t));
        maxStageCostDifference = std::max(maxStageCostDifference,
            std::fabs(incremental.path[i].total_dv - fullPath[i].total_dv));
    }
    const double deltaDifference = std::fabs(incremental.totalDeltaVMps - fullDeltaV);
    const bool equal = deltaDifference <= deltaVTolerance &&
                       maxEpochDifference <= epochToleranceSeconds &&
                       maxStageCostDifference <= stageCostTolerance;

    std::filesystem::create_directories("results/raw");
    std::ofstream output("results/raw/incremental_dp_validation.csv");
    if (!output) throw std::runtime_error("Nao foi possivel criar incremental_dp_validation.csv.");
    output << "sequence_length,flybys_before_rendezvous,delta_v_incremental_m_s,delta_v_full_m_s,"
              "delta_v_abs_difference_m_s,max_epoch_abs_difference_s,max_stage_cost_abs_difference_m_s,"
              "dp_transitions_incremental,prefix_layers_reused,prefix_cache_hits,prefix_cache_evictions,equivalent\n";
    output << std::setprecision(15) << sequence.size() << ',' << (sequence.size() - 2) << ','
           << incremental.totalDeltaVMps << ',' << fullDeltaV << ',' << deltaDifference << ','
           << maxEpochDifference << ',' << maxStageCostDifference << ',' << cacheStats.transitionEvaluations << ','
           << cacheStats.prefixLayersReused << ',' << cacheStats.prefixCacheHits << ','
           << cacheStats.prefixCacheEvictions << ',' << (equal ? 1 : 0) << '\n';
    output.close();

    std::cout << "Validacao da DP incremental versus DP completa\n"
              << "  alvos incluindo rendezvous: " << (sequence.size() - 1) << '\n'
              << "  flybys antes do rendezvous: " << (sequence.size() - 2) << '\n'
              << "  Delta-V incremental: " << incremental.totalDeltaVMps << " m/s\n"
              << "  Delta-V DP completa: " << fullDeltaV << " m/s\n"
              << "  diferenca absoluta: " << deltaDifference << " m/s\n"
              << "  maior diferenca de epoca: " << maxEpochDifference << " s\n"
              << "  transicoes calculadas incrementalmente: " << cacheStats.transitionEvaluations << '\n'
              << "  camadas de prefixo reutilizadas: " << cacheStats.prefixLayersReused << '\n'
              << "  cache hits de prefixo: " << cacheStats.prefixCacheHits << '\n'
              << "  eviccoes FIFO: " << cacheStats.prefixCacheEvictions << '\n'
              << "  equivalencia: " << (equal ? "SIM" : "NAO") << '\n'
              << "  arquivo: incremental_dp_validation.csv\n";
    if (!equal) throw std::runtime_error("DP incremental nao corresponde a DP completa dentro das tolerancias declaradas.");
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        const int problem = (argc > 1) ? std::stoi(argv[1]) : 4;
        const int kFromArg = (argc > 2) ? std::stoi(argv[2]) : 0;
        if (problem != 4 && problem != 11) throw std::invalid_argument("Use problema 4 ou 11.");
        const std::string problemName = (problem == 4) ? "GTOC4" : "GTOC11";
        // 3o argumento opcional: rotulo da execucao (padrao: hibrido_adaptativa).
        const std::string label = (argc > 3) ? argv[3] : "hibrido_adaptativa";
        const std::string resultDir = "results/raw/" + label + "/results_" + problemName + "_k" + std::to_string(kFromArg);
        const auto context = readBatchSummary(resultDir + "/batch_summary.csv");
        const std::vector<int> sequence = readSequence(resultDir + "/best_solution.txt");
        if (sequence.size() < 3) throw std::runtime_error("A sequencia precisa ter ao menos um flyby e um rendezvous.");
        if (kFromArg > 0 && sequence.size() - 1 != static_cast<std::size_t>(kFromArg))
            throw std::runtime_error("O k informado nao corresponde ao numero de alvos da sequencia salva.");

        double missionStart = 0.0, missionEnd = 0.0, maxLegSeconds = 0.0;
        double step = 0.0, timeRangeMultiplier = 0.0;
        const int initialBody = (problem == 4) ? -3 : -2;
        if (sequence.front() != initialBody)
            throw std::runtime_error("O corpo inicial da sequencia nao corresponde ao problema selecionado.");

        if (problem == 4) {
            read_asteroid_data_GTOC4();
            GTOC4_sequence_process();
            const auto& times = GTOC4_get_result_T();
            const double midpoint = 0.5 * (times.front() + times.back());
            missionStart = midpoint - 5.0 * Year_GTOC4 * 86400.0;
            missionEnd = midpoint + 5.0 * Year_GTOC4 * 86400.0;
            maxLegSeconds = Year_GTOC4 * 86400.0;
            step = step_t;
            timeRangeMultiplier = 12.0;
        } else {
            read_data_GTOC11();
            GTOC11_sequence_process();
            missionStart = 0.0;
            missionEnd = (GTOC11_MJD_End - GTOC11_MJD_Init) * 86400.0;
            maxLegSeconds = 2.0 * GTOC11_Year2Day * 86400.0;
            step = step_t_GTOC11;
            timeRangeMultiplier = 6.0;
        }

        problem_case = problem;
        dp_metaheuristic_windows = true;
        dp_metaheuristic_adaptive_windows = (label.find("adaptativa") != std::string::npos);
        dp_metaheuristic_apply_terminal_rendezvous = true;
        dp_metaheuristic_time_start = missionStart;
        dp_metaheuristic_time_end = missionEnd;
        dp_metaheuristic_max_leg_seconds = maxLegSeconds;
        dp_metaheuristic_time_origin = std::stod(context.at("best_time_origin_seconds"));
        dp_metaheuristic_grid_points = std::stoi(context.at("dp_grid_points"));
        dp_metaheuristic_stage_gap = std::min(
            0.5 * maxLegSeconds,
            (missionEnd - missionStart) / (2.0 * static_cast<double>(sequence.size() - 1)));

        std::vector<int> prefix(sequence.begin(), sequence.end() - 1);
        multiflyby::IncrementalDPCache cache;
        const auto prefixResult = multiflyby::evaluateDPIncremental(prefix, false, cache, 1.0e8);
        if (prefixResult.status != 1)
            throw std::runtime_error("O prefixo sem rendezvous nao ficou viavel na DP incremental.");
        const auto incremental = multiflyby::evaluateDPIncremental(sequence, true, cache, 1.0e8);

        double fullDeltaV = 0.0;
        std::vector<output_unit_flyby_lambert> fullPath;
        const int fullStatus = DP_flyby_Lambert_iter(
            sequence, fullDeltaV, fullPath, false, "", 1.0e8,
            step, step * timeRangeMultiplier, true, false);
        compareAndWrite(sequence, incremental, fullStatus, fullDeltaV, fullPath, cache.stats());
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Falha na validacao incremental: " << error.what() << '\n';
        std::cerr << "Uso: ./validate_incremental_dp <4|11> <k> (execute depois de uma metaheuristica bem-sucedida para esse k)\n";
        return 1;
    }
}
