#include "DP_flyby_2impulse.h"
#include "DP_flyby_2impulse_user_function.h"
#include "GTOC4_Problem.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

int main() {
    try {
        const std::filesystem::path outputDirectory = "results/raw";
        std::filesystem::create_directories(outputDirectory);
        // Reproduz a sequencia GTOC4 fixa ja cadastrada no repositorio original.
        // Ela e a referencia impulsiva mais proxima do Caso 1 do artigo:
        // 48 flybys e 1 rendezvous, com otimizacao temporal pela DP bi-impulsiva.
        read_asteroid_data_GTOC4();
        GTOC4_sequence_process();
        problem_case = 4;
        dp_metaheuristic_windows = false;
        dp_metaheuristic_apply_terminal_rendezvous = true;

        const std::vector<int>& sequence = GTOC4_get_result_sequence();
        if (sequence.size() < 3) {
            throw std::runtime_error("A sequencia GTOC4 de referencia nao foi carregada corretamente.");
        }

        double totalDv = 0.0;
        std::vector<output_unit_flyby_lambert> path;
        const auto start = std::chrono::steady_clock::now();
        const int status = DP_flyby_Lambert_iter(
            sequence, totalDv, path, false,
            (outputDirectory / "article_sequence_reproduction.txt").string(),
            1.0e8, step_t, step_t * 12.0, true, true);
        const double runtime = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();

        if (status != 1 || path.size() != sequence.size() || !std::isfinite(totalDv)) {
            std::cerr << "A DP nao conseguiu reproduzir a sequencia fixa. Status=" << status
                      << ", etapas=" << path.size() << "/" << sequence.size() << '\n';
            return 2;
        }

        // Mesma equacao de foguete ideal utilizada no codigo GTOC4.
        constexpr double initialMassKg = 1500.0;
        constexpr double specificImpulseSeconds = 3000.0;
        const double finalMassKg = initialMassKg * std::exp(
            -totalDv / (g0_GTOC4 * specificImpulseSeconds));
        const std::size_t asteroidTargets = sequence.size() - 1;
        const std::size_t rendezvous = 1;
        const std::size_t flybys = asteroidTargets - rendezvous;
        constexpr double articleDeltaVMps = 25210.4;
        constexpr double articleFinalMassKg = 636.7;

        std::ofstream csv(outputDirectory / "article_sequence_reproduction.csv");
        if (!csv) throw std::runtime_error("Nao foi possivel criar article_sequence_reproduction.csv.");
        const bool routeLengthMatchesArticle = (flybys == 48 && rendezvous == 1);
        csv << "benchmark,asteroid_targets_including_rendezvous,flybys,rendezvous,total_dv_m_s,"
               "final_mass_kg,runtime_seconds,article_case1_dv_m_s,article_case1_mass_kg,"
               "dv_difference_from_article_m_s,mass_difference_from_article_kg,"
               "route_length_matches_article_case1,status\n";
        csv << std::setprecision(12)
            << "repository_fixed_gtoc4_sequence," << asteroidTargets << ',' << flybys << ',' << rendezvous << ','
            << totalDv << ',' << finalMassKg << ',' << runtime << ',' << articleDeltaVMps << ','
            << articleFinalMassKg << ',' << (totalDv - articleDeltaVMps) << ','
            << (finalMassKg - articleFinalMassKg) << ',' << (routeLengthMatchesArticle ? 1 : 0) << ",success\n";
        csv.close();

        std::cout << "\nBenchmark da sequencia fixa GTOC4 do repositorio\n"
                  << "  alvos asteroidais incluindo rendezvous: " << asteroidTargets << '\n'
                  << "  flybys antes do rendezvous: " << flybys << '\n'
                  << "  quantidade igual ao Caso 1 do artigo (48 flybys): " << (routeLengthMatchesArticle ? "sim" : "nao") << '\n'
                  << "  rendezvous terminal: " << rendezvous << '\n'
                  << "  Delta-V pela DP local: " << totalDv << " m/s\n"
                  << "  massa final equivalente: " << finalMassKg << " kg\n"
                  << "  tempo local: " << runtime << " s\n"
                  << "\nReferencia artigo Zhang et al. (2026), Caso 1: 48 flybys, 1 rendezvous, "
                     "Delta-V 25210.4 m/s, massa final 636.7 kg.\n"
                  << "  diferenca Delta-V: " << (totalDv - articleDeltaVMps) << " m/s\n"
                  << "  diferenca massa: " << (finalMassKg - articleFinalMassKg) << " kg\n"
                  << "Arquivos: article_sequence_reproduction.csv e article_sequence_reproduction.txt\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Erro no benchmark da sequencia: " << error.what() << '\n';
        return 1;
    }
}
