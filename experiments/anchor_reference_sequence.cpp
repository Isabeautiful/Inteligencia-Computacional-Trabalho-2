// Ancora de justica: avalia a sequencia GTOC4 de referencia (Zhong) usando
//   (A) a configuracao ORIGINAL da DP (janelas centradas na solucao de referencia) e
//   (B) a configuracao usada pela meta-heuristica (janelas genericas, grade
//       uniforme, origem de tempo sorteada).
// Se (B) der um DeltaV muito maior que (A) para a MESMA sequencia, o gap observado
// nos resultados da busca vem da janela de tempo da DP, e nao da meta-heuristica.
#include "DP_flyby_2impulse.h"
#include "DP_flyby_2impulse_user_function.h"
#include "GTOC4_Problem.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <cstdlib>
#include <vector>

namespace {
double evalDP(const std::vector<int>& seq, bool refine) {
    double total = std::numeric_limits<double>::infinity();
    std::vector<output_unit_flyby_lambert> path;
    dp_metaheuristic_apply_terminal_rendezvous = true;
    const int status = DP_flyby_Lambert_iter(seq, total, path, false, "", 1.0e12,
                                             step_t, step_t * 12.0, true, refine);
    if (status != 1 || path.size() != seq.size() || !std::isfinite(total))
        return std::numeric_limits<double>::infinity();
    return total;
}
}  // namespace

int main(int argc, char** argv) {
    const int origins = (argc > 1) ? std::atoi(argv[1]) : 5;
    try {
        read_asteroid_data_GTOC4();
        GTOC4_sequence_process();
        problem_case = 4;
        const std::vector<int> seq = GTOC4_get_result_sequence();
        const auto& T = GTOC4_get_result_T();
        const int k = static_cast<int>(seq.size()) - 1;

        std::filesystem::create_directories("results/raw");
        std::ofstream csv("results/raw/anchor_reference_sequence.csv");
        csv << "config,grid_points,origin_index,delta_v_m_s\n" << std::setprecision(12);

        dp_metaheuristic_windows = false;
        const double dvOriginal = evalDP(seq, true);
        csv << "original_dp,31,0," << dvOriginal << '\n';
        const double dvOriginalCoarse = evalDP(seq, false);
        csv << "original_dp_sem_refino,31,0," << dvOriginalCoarse << '\n';
        std::cout << "(A') DP original SEM refinamento: " << dvOriginalCoarse << " m/s\n";
        std::cout << "(A) DP original (31 pontos, janelas da referencia): " << dvOriginal << " m/s\n";

        const double mid = 0.5 * (T.front() + T.back());
        const double start = mid - 5.0 * Year_GTOC4 * 86400.0;
        const double end = mid + 5.0 * Year_GTOC4 * 86400.0;
        const double maxLeg = Year_GTOC4 * 86400.0;
        const double gap = std::min(0.5 * maxLeg, (end - start) / (2.0 * k));
        dp_metaheuristic_windows = true;
        dp_metaheuristic_time_start = start;
        dp_metaheuristic_time_end = end;
        dp_metaheuristic_max_leg_seconds = maxLeg;
        dp_metaheuristic_stage_gap = gap;

        // (C) Mesma sequencia, mas saindo na epoca de partida da referencia.
        for (bool adaptive : {false, true}) {
            dp_metaheuristic_adaptive_windows = adaptive;
            dp_metaheuristic_total_stages = adaptive ? k + 1 : 0;
            for (int grid : {7, 15, 31}) {
                dp_metaheuristic_time_origin = T.front() - 0.5 * grid * step_t;
                dp_metaheuristic_grid_points = grid;
                const double dv = evalDP(seq, false);
                csv << (adaptive ? "adaptativa_origem_ref," : "fixa_origem_ref,") << grid << ",0," << dv << '\n';
                std::cout << "(C) origem = partida da referencia, " << (adaptive ? "ADAPTATIVA" : "fixa      ")
                          << " grade=" << grid << ": " << dv << " m/s\n";
            }
        }
        for (bool adaptive : {false, true}) {
            dp_metaheuristic_adaptive_windows = adaptive;
            dp_metaheuristic_total_stages = adaptive ? k + 1 : 0;
            for (int grid : {7, 15, 21, 31}) {
                std::mt19937_64 r2(42);
                std::uniform_real_distribution<double> p2(0.0, std::max(0.0, end - start - k * gap));
                double best = std::numeric_limits<double>::infinity();
                for (int o = 0; o < origins; ++o) {
                    dp_metaheuristic_time_origin = start + p2(r2);
                    dp_metaheuristic_grid_points = grid;
                    const double dv = evalDP(seq, false);
                    csv << (adaptive ? "janela_adaptativa," : "janela_fixa,") << grid << ',' << o << ',' << dv << '\n';
                    best = std::min(best, dv);
                }
                std::cout << "(B) " << (adaptive ? "janela ADAPTATIVA" : "janela fixa       ")
                          << " grade=" << grid << " | melhor de " << origins << " origens: " << best << " m/s\n";
            }
        }
        std::cout << "\nCSV: results/raw/anchor_reference_sequence.csv\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << '\n';
        return 1;
    }
}
