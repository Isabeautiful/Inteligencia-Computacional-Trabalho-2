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

void ensureInclude(std::string& content, const std::string& includeLine) {
    if (content.find(includeLine) == std::string::npos) {
        content.insert(0, includeLine + "\n");
    }
}

void replaceOnce(std::string& content,
                 const std::string& oldText,
                 const std::string& newText,
                 const std::string& label) {
    const std::size_t position = content.find(oldText);
    if (position == std::string::npos) {
        if (content.find(newText) != std::string::npos) return; // ja aplicado
        throw std::runtime_error("Trecho nao encontrado: " + label);
    }
    if (content.find(oldText, position + oldText.size()) != std::string::npos)
        throw std::runtime_error("Trecho ambiguo: " + label);
    content.replace(position, oldText.size(), newText);
}

void replaceNth(std::string& content,
                const std::string& oldText,
                const std::string& newText,
                std::size_t occurrence,
                const std::string& label) {
    std::size_t position = 0;
    std::size_t foundPosition = std::string::npos;
    for (std::size_t i = 0; i < occurrence; ++i) {
        foundPosition = content.find(oldText, position);
        if (foundPosition == std::string::npos) {
            if (content.find(newText) != std::string::npos) return; // ja aplicado
            throw std::runtime_error("Ocorrencia esperada nao encontrada: " + label);
        }
        position = foundPosition + oldText.size();
    }
    content.replace(foundPosition, oldText.size(), newText);
}

// Insere codigo logo depois da chave que abre uma funcao. Nao depende dos
// comentarios em chines, da identacao ou do tipo de quebra de linha do arquivo.
void insertAtFunctionStart(std::string& content,
                           const std::string& functionPrefix,
                           const std::string& marker,
                           const std::string& codeToInsert,
                           const std::string& label) {
    if (content.find(marker) != std::string::npos) return; // ja aplicado

    const std::size_t functionPos = content.find(functionPrefix);
    if (functionPos == std::string::npos)
        throw std::runtime_error("Funcao nao encontrada: " + label);
    if (content.find(functionPrefix, functionPos + functionPrefix.size()) != std::string::npos)
        throw std::runtime_error("Mais de uma funcao compativel encontrada: " + label);

    const std::size_t openBrace = content.find('{', functionPos + functionPrefix.size());
    if (openBrace == std::string::npos)
        throw std::runtime_error("Chave de abertura nao encontrada: " + label);

    content.insert(openBrace + 1, "\n" + codeToInsert + "\n");
}

int main() {
    try {
        const fs::path code = fs::current_path() / "code";
        const std::map<std::string, fs::path> files = {
            {"dp_header", code / "src" / "DP_flyby_2impulse.h"},
            {"dp_source", code / "src" / "DP_flyby_2impulse.cpp"},
            {"user_header", code / "src" / "DP_flyby_2impulse_user_function.h"},
            {"user_source", code / "src" / "DP_flyby_2impulse_user_function.cpp"}
        };
        for (const auto& entry : files) {
            if (!fs::exists(entry.second)) {
                throw std::runtime_error("Arquivo ausente: " + entry.second.string() +
                    ". Execute o programa na raiz do repositorio original.");
            }
        }

        // Todas as alteracoes sao feitas em memoria. Se a validacao falhar,
        // nenhum arquivo original sera gravado.
        std::map<std::string, std::string> content;
        for (const auto& entry : files) content[entry.first] = readFile(entry.second);

        // Cabecalhos necessarios para os tipos e algoritmos usados nos arquivos.
        ensureInclude(content["dp_header"], "#include <algorithm>");
        ensureInclude(content["dp_header"], "#include <cstring>");
        ensureInclude(content["user_source"], "#include <algorithm>");

        replaceOnce(content["user_header"],
            "extern int problem_case;",
            R"(extern int problem_case;

// Janelas temporais gerais usadas pela Busca Tabu/SA.
extern bool dp_metaheuristic_windows;
extern double dp_metaheuristic_time_start;
extern double dp_metaheuristic_time_end;
extern double dp_metaheuristic_time_origin;
extern double dp_metaheuristic_stage_gap;
extern double dp_metaheuristic_max_leg_seconds;
extern int dp_metaheuristic_grid_points;)",
            "declaracoes das janelas temporais");

        replaceOnce(content["user_source"],
            "int problem_case = 4;",
            R"(int problem_case = 4;

// Limites temporais gerais configurados pela metaheuristica.
bool dp_metaheuristic_windows = false;
double dp_metaheuristic_time_start = 0.0;
double dp_metaheuristic_time_end = 0.0;
double dp_metaheuristic_time_origin = 0.0;
double dp_metaheuristic_stage_gap = 0.0;
double dp_metaheuristic_max_leg_seconds = 0.0;
int dp_metaheuristic_grid_points = 9;)",
            "definicoes das janelas temporais");

        const std::string possibleCode = R"(    // METAHEURISTIC_GENERIC_WINDOWS: aceita qualquer sequencia de asteroides.
    if (dp_metaheuristic_windows) {
        if (sequence.size() < 2 || stage < 0 || stage >= static_cast<int>(sequence.size()))
            return {};

        const int numberOfPoints = std::max(3, dp_metaheuristic_grid_points);
        const double timeStep = (problem_case == 4) ? step_t : step_t_GTOC11;
        const double minTransfer = 1.0 * 86400.0;
        const double center = dp_metaheuristic_time_origin + stage * dp_metaheuristic_stage_gap;

        double lower = dp_metaheuristic_time_start;
        double upper = dp_metaheuristic_time_end;
        if (!last_layer_state.empty()) {
            lower = std::max(lower, last_layer_state.front().t + minTransfer);
            upper = std::min(upper, last_layer_state.back().t + dp_metaheuristic_max_leg_seconds);
        }

        std::vector<double> times;
        const int left = numberOfPoints / 2;
        const int right = numberOfPoints - left;
        for (int i = -left; i < right; ++i) {
            const double t = center + i * timeStep;
            if (t >= lower && t <= upper) times.push_back(t);
        }
        return times;
    })";
        insertAtFunctionStart(content["user_source"],
            "vector<double> possible_t_values(",
            "METAHEURISTIC_GENERIC_WINDOWS",
            possibleCode,
            "possible_t_values");

        const std::string checkCode = R"(    // METAHEURISTIC_GENERIC_CHECK: filtros temporais da Busca Tabu/SA.
    if (dp_metaheuristic_windows) {
        if (state_t < dp_metaheuristic_time_start || state_t > dp_metaheuristic_time_end)
            return false;
        if (last_state_t > -1.0e6) {
            const double transferTime = state_t - last_state_t;
            if (transferTime < 1.0 * 86400.0 ||
                transferTime > dp_metaheuristic_max_leg_seconds)
                return false;
        }
        return true;
    })";
        insertAtFunctionStart(content["user_source"],
            "bool check_t(",
            "METAHEURISTIC_GENERIC_CHECK",
            checkCode,
            "check_t");

        // O parametro refine_solution permite desativar o refinamento fino
        // durante a busca e ativa-lo apenas para a melhor sequencia ao final.
        replaceOnce(content["dp_header"],
            "bool if_first = false",
            "bool if_first = false, bool refine_solution = true",
            "parametro refine_solution no cabecalho da DP");
        replaceOnce(content["dp_source"],
            "bool if_first)",
            "bool if_first, bool refine_solution)",
            "parametro refine_solution na implementacao da DP");
        replaceOnce(content["dp_source"],
            "if (step_t > 100.0)",
            "if (refine_solution && step_t > 100.0)",
            "controle do refinamento da DP");
        replaceOnce(content["dp_source"],
            "step_t / 2.0, t_range / 2.0, false);",
            "step_t / 2.0, t_range / 2.0, false, refine_solution);",
            "propagacao do parametro refine_solution");

        // A versao iterativa e a segunda ocorrencia destes avisos no arquivo.
        replaceNth(content["dp_source"],
            "cout << \"No solution exists!\" << endl;",
            "if (if_display) cout << \"No solution exists!\" << endl;",
            2,
            "mensagem de DP inviavel na versao iterativa");
        replaceNth(content["dp_source"],
            "cout << \" Solution Not Complete!\" << endl;",
            "if (if_display) cout << \" Solution Not Complete!\" << endl;",
            2,
            "mensagem de DP incompleta na versao iterativa");

        // Grava backups antes de alterar os originais, somente apos validar tudo.
        for (const auto& entry : files) {
            const fs::path backup = entry.second.string() + ".pre_tabu_sa.bak";
            if (!fs::exists(backup)) writeFile(backup, readFile(entry.second));
        }
        for (const auto& entry : files) writeFile(entry.second, content[entry.first]);

        std::cout << "Integracao aplicada. Backups .pre_tabu_sa.bak foram preservados.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Erro na integracao: " << error.what() << '\n';
        std::cerr << "Nenhum dos quatro arquivos sera alterado se a validacao falhar.\n";
        return 1;
    }
}
