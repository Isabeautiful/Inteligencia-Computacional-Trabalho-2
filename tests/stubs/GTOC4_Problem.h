#pragma once
#include <vector>
constexpr double step_t = 32.0*86400.0;
constexpr double Year_GTOC4 = 365.25;
constexpr double g0_GTOC4 = 9.80665;
void read_asteroid_data_GTOC4();
void GTOC4_sequence_process();
const std::vector<double>& GTOC4_get_result_T();
const std::vector<int>& GTOC4_get_result_sequence();
