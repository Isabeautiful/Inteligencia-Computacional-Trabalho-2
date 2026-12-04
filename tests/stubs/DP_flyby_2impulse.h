#pragma once
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

class state_flyby_lambert {
public:
    double t = -1.0e16;
    double t_last = -1.0e16;
    double rv[6]{};
    double total_dv = 0.0;
    state_flyby_lambert* pre_state = nullptr;
    state_flyby_lambert() { std::fill(rv, rv + 6, 1.0e16); }
};

struct output_unit_flyby_lambert {
    double t = 0.0;
    double rv[6]{};
    double dv = 0.0;
    double total_dv = 0.0;
    int id = -1;
    output_unit_flyby_lambert() = default;
    output_unit_flyby_lambert(double tIn, const double* rvIn, double dvIn, double totalIn, int idIn)
        : t(tIn), dv(dvIn), total_dv(totalIn), id(idIn) {
        std::copy(rvIn, rvIn + 6, rv);
    }
};

int DP_flyby_Lambert_iter(const std::vector<int>&, double&, std::vector<output_unit_flyby_lambert>&,
                          bool=false, std::string="", double=1e9, double=32*86400.0,
                          double=100*86400.0, bool=false, bool=true);
