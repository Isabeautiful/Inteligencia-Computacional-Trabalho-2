cmake_minimum_required(VERSION 3.16)
project(MultiFlyby_TabooSA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(metaheuristic
    src/main_metaheuristic.cpp
    src/metaheuristic.cpp
    code/src/DP_flyby_2impulse.cpp
    code/src/DP_flyby_2impulse_user_function.cpp
    code/src/GTOC4_Problem.cpp
    code/src/GTOC11_problem.cpp
    code/include/Lambert.cpp
    code/include/OrbitFun.cpp
)

target_include_directories(metaheuristic PRIVATE
    src
    code/src
    code/include
)

if (MSVC)
    target_compile_options(metaheuristic PRIVATE /W4)
else()
    target_compile_options(metaheuristic PRIVATE -Wall -Wextra -Wpedantic)
endif()
