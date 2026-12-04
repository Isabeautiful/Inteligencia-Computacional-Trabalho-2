#pragma once
#include <vector>
#include "DP_flyby_2impulse.h"
extern int problem_case;
extern bool dp_metaheuristic_apply_terminal_rendezvous;
extern bool dp_metaheuristic_windows;
extern double dp_metaheuristic_time_start, dp_metaheuristic_time_end;
extern double dp_metaheuristic_max_leg_seconds, dp_metaheuristic_time_origin, dp_metaheuristic_stage_gap;
extern int dp_metaheuristic_grid_points;
std::vector<double> possible_t_values(const std::vector<int>&, int, std::vector<state_flyby_lambert>&);
void compute_rv_dv(std::vector<int>, state_flyby_lambert&, int, int, double, double*, double&, double&);
bool check_t(double, double, int, int);
