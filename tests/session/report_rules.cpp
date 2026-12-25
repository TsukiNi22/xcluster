/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file report_rules.cpp

File Description:
##  Tests of the rules of what a session reports to the one who started it
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* cluster */
#include "cluster/manager/Report.hpp"   // cluster::report_parent

/* used */
#include <cstdio>                       // std::printf
#include <vector>                       // std::vector

//----------------------------------------------------------------//
/* FUNCTION */

static int failed = 0;

static void check(const bool ok, const char* what)
{
    if (ok) return;
    ++failed;
    std::printf("FAIL %s\n", what);
}

int main(void)
{
    cluster::ReportTurn step;
    step.spontaneous = true;
    step.waiting = true;
    cluster::ReportTurn end = step;
    end.waiting = false;
    cluster::ReportTurn owed = step;
    owed.owed = true;
    cluster::ReportTurn error = step;
    error.error = true;
    cluster::ReportTurn exited;
    exited.exited = true;
    cluster::ReportTurn typed;

    // a job of three steps then its end: the parent woken once by default, four times with all, never with none
    const std::vector<cluster::ReportTurn> job = {step, step, step, end};
    const std::vector<std::pair<std::string, int>> counts = {{"none", 0}, {"end", 1}, {"session", 1}, {"all", 4}};
    for (const auto& [rule, expected]: counts) {
        int told = 0;
        for (const cluster::ReportTurn& turn: job)
            told += cluster::report_parent(rule, turn) ? 1 : 0;
        check(told == expected, rule.c_str());
    }
    check(cluster::report_parent("none", owed), "an answer owed passes in none");
    check(cluster::report_parent("none", error), "an error passes in none");
    check(cluster::report_parent("none", exited), "a stop passes in none");
    check(!cluster::report_parent("all", typed), "a turn of the user is never told");

    check(cluster::report_effective("", "session", "all", false) == "session", "default rule");
    check(cluster::report_effective("all", "session", "end", false) == "end", "capped");
    check(cluster::report_effective("none", "session", "all", true) == "all", "everything");
    check(cluster::report_effective("junk", "junk", "junk", false) == "session", "unknown values");

    check(cluster::report_mask("steps,errors") == 3, "mask");
    check(cluster::report_mask("all") == 7, "mask all");
    check(cluster::report_mask("none") == 0, "mask none");
    check(cluster::report_mask("often") == -1, "mask unknown");
    check(cluster::report_subscriber(cluster::REPORT_STEPS, step), "subscribed to the steps");
    check(!cluster::report_subscriber(cluster::REPORT_STEPS, end), "not to the ends");
    check(cluster::report_subscriber(cluster::REPORT_ERRORS, exited), "subscribed to the errors");

    if (failed == 0) std::printf("report rules: ok\n");
    return failed == 0 ? 0 : 1;
}
