cmake_minimum_required(VERSION 3.16)
project(MultiFlyby_Beam_TabuSA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Motor independente: permite validar os operadores sem compilar a DP orbital.
add_library(metaheuristic_core src/metaheuristic.cpp)
target_include_directories(metaheuristic_core PUBLIC src)

add_executable(test_metaheuristic tests/test_metaheuristic.cpp)
target_link_libraries(test_metaheuristic PRIVATE metaheuristic_core)

# Testa o cache de camadas da DP usando uma pequena avaliacao orbital simulada.
add_executable(test_incremental_dp
    tests/test_incremental_dp.cpp
    src/dp_incremental_adapter.cpp
)
target_include_directories(test_incremental_dp PRIVATE tests/stubs src)

enable_testing()
add_test(NAME metaheuristic_unit COMMAND test_metaheuristic)
add_test(NAME incremental_dp_cache COMMAND test_incremental_dp)

# O executavel completo pressupoe que este pacote esteja na raiz do repositorio original.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/code/src/DP_flyby_2impulse.cpp")
    add_executable(metaheuristic
        src/main_metaheuristic.cpp
        src/metaheuristic.cpp
        src/dp_incremental_adapter.cpp
        code/src/DP_flyby_2impulse.cpp
        code/src/DP_flyby_2impulse_user_function.cpp
        code/src/GTOC4_Problem.cpp
        code/src/GTOC11_problem.cpp
        code/include/Lambert.cpp
        code/include/OrbitFun.cpp
    )
    target_include_directories(metaheuristic PRIVATE src code/src code/include)

    # Reproduz a sequencia fixa GTOC4 do proprio repositorio para comparacao
    # direta da DP bi-impulsiva com o Caso 1 do artigo.
    add_executable(article_sequence_benchmark
        src/benchmark_article_sequence.cpp
        code/src/DP_flyby_2impulse.cpp
        code/src/DP_flyby_2impulse_user_function.cpp
        code/src/GTOC4_Problem.cpp
        code/src/GTOC11_problem.cpp
        code/include/Lambert.cpp
        code/include/OrbitFun.cpp
    )
    target_include_directories(article_sequence_benchmark PRIVATE code/src code/include)

    # Verifica a DP incremental contra a DP original usando a melhor sequencia
    # salva no results_GTOC*_k*/ do lote mais recente.
    add_executable(validate_incremental_dp
        src/validate_incremental_dp.cpp
        src/dp_incremental_adapter.cpp
        code/src/DP_flyby_2impulse.cpp
        code/src/DP_flyby_2impulse_user_function.cpp
        code/src/GTOC4_Problem.cpp
        code/src/GTOC11_problem.cpp
        code/include/Lambert.cpp
        code/include/OrbitFun.cpp
    )
    target_include_directories(validate_incremental_dp PRIVATE src code/src code/include)
endif()

if (MSVC)
    target_compile_options(metaheuristic_core PRIVATE /W4)
    target_compile_options(test_metaheuristic PRIVATE /W4)
    target_compile_options(test_incremental_dp PRIVATE /W4)
else()
    target_compile_options(metaheuristic_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(test_metaheuristic PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(test_incremental_dp PRIVATE -Wall -Wextra -Wpedantic)
    if (TARGET metaheuristic)
        target_compile_options(metaheuristic PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(article_sequence_benchmark PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(validate_incremental_dp PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
