/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file change_cost.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#include "cluster/session/ChangeCost.hpp"
#include <functional>
#include <iostream>
#include <string>

int change_cost_checks(void); // the checks of the cost rule, run by unit_tests

int change_cost_checks(void)
{
    int failed = 0;
    const std::function<void(bool, const std::string&)> check = [&failed](const bool ok, const std::string& what) {
        std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
        failed += ok ? 0 : 1;
    };

    check(cluster::change_cost(0, true, 100000, true).tokens == 0, "cost: an empty context is free");
    check(cluster::change_cost(90000, true, 0, false).tokens == 0, "      nothing that changes its cached prefix is free");
    check(cluster::change_cost(90000, true, 120000, false).tokens == 0, "      a size over what it holds is free");
    check(cluster::change_cost(130000, false, 120000, false).tokens == 130000, "      a size under what it holds costs it, cache cold too");
    check(cluster::change_cost(90000, true, 0, true).tokens == 90000, "      its tools changed while cached: written again");
    check(cluster::change_cost(90000, false, 0, true).tokens == 0, "      the same, its cache expired: free");
    return failed;
}
