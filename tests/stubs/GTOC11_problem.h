#pragma once
#include <vector>
constexpr double step_t_GTOC11 = 32.0*86400.0;
constexpr double GTOC11_MJD_End = 103044.0;
constexpr double GTOC11_MJD_Init = 95739.0;
constexpr double GTOC11_Year2Day = 365.25;
constexpr int GTOC11_Num_Asteroid = 83453;
void read_data_GTOC11();
void GTOC11_sequence_process();
