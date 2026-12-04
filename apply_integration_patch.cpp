#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

std::string readFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Nao foi possivel abrir: " + path.string());
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("Nao foi possivel gravar: " + path.string());
    output << content;
    if (!output) throw std::runtime_error("Falha ao gravar: " + path.string());
}

void replaceOnce(std::string& content, const std::string& oldText,
                 const std::string& newText, const std::string& label) {
    // Verifica primeiro o texto novo, pois ele pode conter o texto antigo como substring.
    if (content.find(newText) != std::string::npos) return;
    const std::size_t position = content.find(oldText);
    if (position == std::string::npos) {
        throw std::runtime_error("Trecho nao encontrado: " + label);
    }
    if (content.find(oldText, position + oldText.size()) != std::string::npos)
        throw std::runtime_error("Trecho ambiguo: " + label);
    content.replace(position, oldText.size(), newText);
}

void addInclude(std::string& content, const std::string& includeLine, const std::string& label) {
    if (content.find(includeLine) != std::string::npos) return;
    const std::size_t firstLineEnd = content.find('\n');
    if (firstLineEnd == std::string::npos) throw std::runtime_error("Nao foi possivel inserir include: " + label);
    content.insert(firstLineEnd + 1, includeLine + "\n");
}


void insertAfterMarkerIfMissing(std::string& content,
                                const std::string& marker,
                                const std::string& requiredText,
                                const std::string& code,
                                const std::string& label) {
    if (content.find(requiredText) != std::string::npos) return;
    const std::size_t position = content.find(marker);
    if (position == std::string::npos)
        throw std::runtime_error("Ponto de insercao nao encontrado: " + label);
    content.insert(position + marker.size(), "\n" + code);
}

void insertAfterProblemCaseDeclaration(std::string& content,
                                       const std::string& requiredText,
                                       const std::string& code,
                                       const std::string& label) {
    // Localiza a declaracao sem depender do comentario, da acentuacao ou dos espacos.
    if (content.find(requiredText) != std::string::npos) return;
    const std::size_t declaration = content.find("int problem_case");
    if (declaration == std::string::npos)
        throw std::runtime_error("Declaracao 'int problem_case' nao encontrada: " + label);
    const std::size_t semicolon = content.find(';', declaration);
    if (semicolon == std::string::npos)
        throw std::runtime_error("Fim da declaracao problem_case nao encontrado: " + label);
    std::size_t lineEnd = content.find('\n', semicolon);
    if (lineEnd == std::string::npos) lineEnd = semicolon;
    content.insert(lineEnd + 1, code + "\n");
}

void insertAfterFunctionOpening(std::string& content,
                                const std::string& functionMarker,
                                const std::string& code,
                                const std::string& label) {
    if (content.find(code) != std::string::npos) return; // patch idempotente
    const std::size_t marker = content.find(functionMarker);
    if (marker == std::string::npos) throw std::runtime_error("Funcao nao encontrada: " + label);
    const std::size_t openingBrace = content.find('{', marker + functionMarker.size());
    if (openingBrace == std::string::npos) throw std::runtime_error("Abertura da funcao nao encontrada: " + label);
    const std::size_t checkLimit = std::min(content.size(), openingBrace + 5000);
    const std::string bodyPrefix = content.substr(openingBrace + 1, checkLimit - openingBrace - 1);
    if (bodyPrefix.find("if (dp_metaheuristic_windows)") != std::string::npos) return;
    content.insert(openingBrace + 1, "\n" + code + "\n");
}

void replaceAll(std::string& content, const std::string& oldText,
                const std::string& newText, const std::string& label,
                std::size_t minimumExpected) {
    if (content.find(oldText) == std::string::npos) {
        if (content.find(newText) != std::string::npos) return;
        throw std::runtime_error("Trecho nao encontrado: " + label);
    }
    std::size_t count = 0;
    std::size_t pos = 0;
    while ((pos = content.find(oldText, pos)) != std::string::npos) {
        content.replace(pos, oldText.size(), newText);
        pos += newText.size();
        ++count;
    }
    if (count < minimumExpected) throw std::runtime_error("Menos ocorrencias que o esperado: " + label);
}

int main() {
    try {
        const fs::path root = fs::current_path();
        const fs::path code = root / "code";
        const std::map<std::string, fs::path> files = {
            {"dp_header", code / "src" / "DP_flyby_2impulse.h"},
            {"dp_source", code / "src" / "DP_flyby_2impulse.cpp"},
            {"user_header", code / "src" / "DP_flyby_2impulse_user_function.h"},
            {"user_source", code / "src" / "DP_flyby_2impulse_user_function.cpp"},
            {"gtoc11_source", code / "src" / "GTOC11_problem.cpp"}
        };
        for (const auto& entry : files) {
            if (!fs::exists(entry.second))
                throw std::runtime_error("Arquivo ausente: " + entry.second.string() +
                    ". Execute o utilitario na raiz do repositorio original.");
        }

        std::map<std::string, std::string> content;
        for (const auto& entry : files) content[entry.first] = readFile(entry.second);

        // 1) Includes e parametro para ativar/desativar o refinamento final da DP.
        addInclude(content["dp_header"], "#include <algorithm>", "DP header");
        addInclude(content["dp_header"], "#include <cstring>", "DP header");
        replaceOnce(content["dp_header"], "bool if_first = false",
                    "bool if_first = false, bool refine_solution = true",
                    "parametro refine_solution no cabecalho DP");
        replaceOnce(content["dp_source"], "bool if_first)",
                    "bool if_first, bool refine_solution)",
                    "parametro refine_solution na implementacao DP");
        replaceOnce(content["dp_source"], "if (step_t > 100.0)",
                    "if (refine_solution && step_t > 100.0)",
                    "condicao de refinamento final");
        replaceOnce(content["dp_source"], "step_t / 2.0, t_range / 2.0, false);",
                    "step_t / 2.0, t_range / 2.0, false, refine_solution);",
                    "propagacao de refine_solution na recursao");

        // 2) Flags globais para janelas temporais gerais e rendezvous terminal.
        // Cada simbolo e inserido separadamente para suportar tanto um clone limpo
        // quanto um clone que ja recebeu uma versao anterior do patch.
        const std::string headerMarker = "extern int problem_case;";
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern bool dp_metaheuristic_apply_terminal_rendezvous;",
            "extern bool dp_metaheuristic_apply_terminal_rendezvous;", "declaracao do rendezvous terminal");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern bool dp_metaheuristic_windows;",
            "extern bool dp_metaheuristic_windows;", "declaracao das janelas genericas");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern double dp_metaheuristic_time_start;",
            "extern double dp_metaheuristic_time_start;", "declaracao do inicio da missao");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern double dp_metaheuristic_time_end;",
            "extern double dp_metaheuristic_time_end;", "declaracao do fim da missao");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern double dp_metaheuristic_max_leg_seconds;",
            "extern double dp_metaheuristic_max_leg_seconds;", "declaracao da duracao maxima de trecho");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern int dp_metaheuristic_grid_points;",
            "extern int dp_metaheuristic_grid_points;", "declaracao da malha temporal");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern double dp_metaheuristic_time_origin;",
            "extern double dp_metaheuristic_time_origin;", "declaracao da origem temporal");
        insertAfterMarkerIfMissing(content["user_header"], headerMarker,
            "extern double dp_metaheuristic_stage_gap;",
            "extern double dp_metaheuristic_stage_gap;", "declaracao do intervalo entre etapas");

        addInclude(content["user_source"], "#include <algorithm>", "DP user source");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "bool dp_metaheuristic_apply_terminal_rendezvous = true;",
            "bool dp_metaheuristic_apply_terminal_rendezvous = true;", "definicao do rendezvous terminal");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "bool dp_metaheuristic_windows = false;",
            "bool dp_metaheuristic_windows = false;", "definicao das janelas genericas");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "double dp_metaheuristic_time_start = 0.0;",
            "double dp_metaheuristic_time_start = 0.0;", "definicao do inicio da missao");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "double dp_metaheuristic_time_end = 0.0;",
            "double dp_metaheuristic_time_end = 0.0;", "definicao do fim da missao");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "double dp_metaheuristic_max_leg_seconds = 0.0;",
            "double dp_metaheuristic_max_leg_seconds = 0.0;", "definicao da duracao maxima de trecho");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "int dp_metaheuristic_grid_points = 9;",
            "int dp_metaheuristic_grid_points = 9;", "definicao da malha temporal");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "double dp_metaheuristic_time_origin = 0.0;",
            "double dp_metaheuristic_time_origin = 0.0;", "definicao da origem temporal");
        insertAfterProblemCaseDeclaration(content["user_source"],
            "double dp_metaheuristic_stage_gap = 0.0;",
            "double dp_metaheuristic_stage_gap = 0.0;", "definicao do intervalo entre etapas");

        // Insere o modo de janelas apos a abertura da funcao, sem depender de comentarios
        // em chines, acentuacao, indentacao ou terminadores de linha.
        insertAfterFunctionOpening(content["user_source"],
            "vector<double> possible_t_values(",
R"(    if (dp_metaheuristic_windows) {
        if (sequence.size() < 2 || stage < 0 || stage >= static_cast<int>(sequence.size())) return {};
        const int points = std::max(3, dp_metaheuristic_grid_points);
        const double step = (problem_case == 4) ? step_t : step_t_GTOC11;
        const double center = dp_metaheuristic_time_origin + static_cast<double>(stage) * dp_metaheuristic_stage_gap;
        double lower = dp_metaheuristic_time_start;
        double upper = dp_metaheuristic_time_end;
        if (!last_layer_state.empty()) {
            lower = std::max(lower, last_layer_state.front().t + 86400.0);
            upper = std::min(upper, last_layer_state.back().t + dp_metaheuristic_max_leg_seconds);
        }
        std::vector<double> times;
        const int left = points / 2;
        const int right = points - left;
        for (int offset = -left; offset < right; ++offset) {
            const double t = center + static_cast<double>(offset) * step;
            if (t >= lower && t <= upper) times.push_back(t);
        }
        return times;
    })", "janelas genericas em possible_t_values");

        insertAfterFunctionOpening(content["user_source"],
            "bool check_t(double last_state_t, double state_t, int ID_departue, int ID_now)",
R"(    if (dp_metaheuristic_windows) {
        if (state_t < dp_metaheuristic_time_start || state_t > dp_metaheuristic_time_end) return false;
        if (last_state_t > -1.0e6) {
            const double transferTime = state_t - last_state_t;
            if (transferTime < 86400.0 || transferTime > dp_metaheuristic_max_leg_seconds) return false;
        }
        return true;
    })", "janelas genericas em check_t");

        // Prefixos avaliados pelo guloso sao flybys intermediarios. Somente a sequencia
        // completa recebe a condicao terminal de rendezvous.
        replaceAll(content["user_source"], "if (sequence.back() == id_now)",
                   "if (dp_metaheuristic_apply_terminal_rendezvous && sequence.back() == id_now)",
                   "condicao do rendezvous final", 2);

        // Corrige include ausente no fonte original do GTOC11 (uso de memcpy).
        addInclude(content["gtoc11_source"], "#include <cstring>", "GTOC11_problem.cpp");

        // Backups antes da primeira gravacao; os originais permanecem recuperaveis.
        for (const auto& entry : files) {
            const fs::path backup = entry.second.string() + ".pre_tabu_sa.bak";
            if (!fs::exists(backup)) writeFile(backup, readFile(entry.second));
        }
        for (const auto& entry : files) writeFile(entry.second, content[entry.first]);

        std::cout << "Integracao corrigida aplicada. Foram configurados: variaveis das janelas, janelas gerais, "
                     "rendezvous terminal, refinamento opcional e include cstring.\n";
        std::cout << "Backups .pre_tabu_sa.bak foram preservados.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Erro na integracao: " << error.what() << '\n';
        std::cerr << "Nenhum arquivo sera alterado se alguma validacao falhar.\n";
        return 1;
    }
}
