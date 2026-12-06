cmake_minimum_required(VERSION 3.16)
project(MultiFlyby_TabuSA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Núcleo independente: testes dos operadores sem compilar o motor orbital.
add_library(metaheuristic_core src/metaheuristic.cpp)
target_include_directories(metaheuristic_core PUBLIC src)

add_executable(test_metaheuristic tests/test_metaheuristic.cpp)
target_link_libraries(test_metaheuristic PRIVATE metaheuristic_core)

add_executable(test_incremental_dp
    tests/test_incremental_dp.cpp
    src/dp_incremental_adapter.cpp
)
target_include_directories(test_incremental_dp PRIVATE tests/stubs src)

enable_testing()
add_test(NAME metaheuristic_unit COMMAND test_metaheuristic)
add_test(NAME incremental_dp_cache COMMAND test_incremental_dp)

set(DP_ENGINE_SOURCES
    dp_engine/src/DP_flyby_2impulse.cpp
    dp_engine/src/DP_flyby_2impulse_user_function.cpp
    dp_engine/src/GTOC4_Problem.cpp
    dp_engine/src/GTOC11_problem.cpp
    dp_engine/include/Lambert.cpp
    dp_engine/include/OrbitFun.cpp
)
set(DP_INCLUDE_DIRS src dp_engine/src dp_engine/include)

add_executable(metaheuristic
    src/main_metaheuristic.cpp
    src/metaheuristic.cpp
    src/dp_incremental_adapter.cpp
    ${DP_ENGINE_SOURCES}
)
target_include_directories(metaheuristic PRIVATE ${DP_INCLUDE_DIRS})

add_executable(article_sequence_benchmark
    experiments/benchmark_article_sequence.cpp
    ${DP_ENGINE_SOURCES}
)
target_include_directories(article_sequence_benchmark PRIVATE ${DP_INCLUDE_DIRS})

add_executable(validate_incremental_dp
    experiments/validate_incremental_dp.cpp
    src/dp_incremental_adapter.cpp
    ${DP_ENGINE_SOURCES}
)
target_include_directories(validate_incremental_dp PRIVATE ${DP_INCLUDE_DIRS})

add_executable(anchor_reference_sequence
    experiments/anchor_reference_sequence.cpp
    ${DP_ENGINE_SOURCES}
)
target_include_directories(anchor_reference_sequence PRIVATE ${DP_INCLUDE_DIRS})

if(MSVC)
    foreach(target metaheuristic_core test_metaheuristic test_incremental_dp
                   metaheuristic article_sequence_benchmark validate_incremental_dp anchor_reference_sequence)
        target_compile_options(${target} PRIVATE /W4)
    endforeach()
else()
    foreach(target metaheuristic_core test_metaheuristic test_incremental_dp
                   metaheuristic article_sequence_benchmark validate_incremental_dp anchor_reference_sequence)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
endif()
