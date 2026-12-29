/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file shares.cpp

File Description:
##  Who spent what of a window: by the rises of its used part
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/usage/Shares.hpp"
#include <iostream>
#include <cstdint>
#include <string>
#include <vector>
#include <cmath>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL usage/shares.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)
#define NEAR(a, b) (std::abs((a) - (b)) < 1e-9)

static constexpr std::int64_t START = 1800000000;          // a whole minute
static constexpr std::int64_t RESET = START + 7 * 86400;

// what was spent: <minutes after START, counted tokens>
static cluster::ShareSpent spent_(const std::vector<std::pair<int, double>>& points)
{
    cluster::ShareSpent spent;
    for (const auto &[after, tokens]: points)
        spent[START + after * 60] += tokens;
    return spent;
}

static cluster::ShareRead read_(cluster::ShareWindow& window, const int after, const double used, const std::int64_t reset = RESET, const std::int64_t start = START)
{
    return cluster::share_read(window, used, -1.0, reset, START + after * 60, start);
}

int shares_checks(void)
{
    // A spends, the window is reset early, B spends: what A spent before is no part of the new window
    cluster::ShareWindow early;
    CHECK(read_(early, 10, 0.50) == cluster::ShareRead::Added);
    CHECK(read_(early, 20, 0.01) == cluster::ShareRead::Restarted);
    CHECK(read_(early, 30, 0.03) == cluster::ShareRead::Added);
    const cluster::ShareParts fresh = cluster::share_split(early, {spent_({{1, 100.0}}), spent_({{25, 50.0}})});
    CHECK(NEAR(fresh.rows[0], 0.0) && NEAR(fresh.rows[1], 0.02) && NEAR(fresh.outside, 0.01));

    // another account (its own window, counted from the change): nothing of before
    cluster::ShareWindow other;
    CHECK(read_(other, 30, 0.05, RESET, START + 20 * 60) == cluster::ShareRead::Added);
    const cluster::ShareParts changed = cluster::share_split(other, {spent_({{1, 100.0}}), spent_({{25, 50.0}})});
    CHECK(NEAR(changed.rows[0], 0.0) && NEAR(changed.rows[1], 0.05) && !changed.estimated[0] && changed.estimated[1]);

    // alone between two readings: exact; two at the same time: an estimate for each, not for both together
    cluster::ShareWindow mixed;
    (void)read_(mixed, 10, 0.10);
    (void)read_(mixed, 20, 0.11);
    (void)read_(mixed, 30, 0.13);
    const cluster::ShareParts alone = cluster::share_split(mixed, {spent_({{15, 10.0}}), spent_({{25, 10.0}})});
    CHECK(!cluster::share_estimated(alone, {0}) && !cluster::share_estimated(alone, {1}));
    const cluster::ShareParts both = cluster::share_split(mixed, {spent_({{15, 10.0}, {25, 10.0}}), spent_({{25, 10.0}}), {}});
    CHECK(cluster::share_estimated(both, {0}) && cluster::share_estimated(both, {1}));
    CHECK(!cluster::share_estimated(both, {0, 1}) && !cluster::share_estimated(both, {2}));

    // A and B spend, A stops, B goes on for ten rises: A moves at most once, then never
    cluster::ShareWindow going;
    (void)read_(going, 10, 0.10);
    std::vector<cluster::ShareSpent> rows = {spent_({{1, 10.0}, {11, 10.0}}), spent_({{1, 10.0}, {11, 10.0}})};
    (void)read_(going, 20, 0.11);
    const double kept = cluster::share_split(going, rows).rows[0];
    CHECK(NEAR(kept, 0.055));
    for (int i = 0; i < 10; ++i) {
        rows[1][START + (25 + 10 * i) * 60] = 1000.0;
        (void)read_(going, 30 + 10 * i, 0.12 + 0.01 * i);
        CHECK(NEAR(cluster::share_split(going, rows).rows[0], kept));
    }
    const cluster::ShareParts all = cluster::share_split(going, rows);
    CHECK(NEAR(all.rows[0] + all.rows[1] + all.outside, 0.21));

    // kept and read again (a restart of xcluster): the same numbers
    const cluster::ShareWindow back = cluster::share_window(cluster::share_json(going));
    CHECK(back.reset == going.reset && back.seen == going.seen && back.steps.size() == going.steps.size());
    CHECK(NEAR(cluster::share_split(back, rows).rows[0], kept));

    // the same reading told by another instance, then an older one: nothing counted twice
    const std::size_t steps = going.steps.size();
    CHECK(read_(going, 120, 0.21) == cluster::ShareRead::None && read_(going, 5, 0.90) == cluster::ShareRead::None && going.steps.size() == steps);
    CHECK(read_(going, 130, 0.50, RESET - 86400) == cluster::ShareRead::None && going.steps.size() == steps); // of a period already over

    // a period run to its end: the next one counted from its own start
    cluster::ShareWindow ran;
    (void)read_(ran, 10, 0.40, START + 1200);
    CHECK(cluster::share_read(ran, 0.02, -1.0, START + 86400, START + 1800, START + 1200) == cluster::ShareRead::Restarted);
    CHECK(cluster::share_start(ran) == START + 1200);

    // the rounded parts add up to the total, a tiny one stays told
    const std::vector<double> thirds = cluster::share_round({33.333, 33.333, 33.334}, 1.0);
    CHECK(NEAR(thirds[0] + thirds[1] + thirds[2], 100.0));
    const std::vector<double> tiny = cluster::share_round({0.04, 3.96}, 1.0);
    CHECK(tiny[0] > 0.0 && NEAR(tiny[1], 4.0));
    CHECK(NEAR(cluster::share_round({0.0, 2.0}, 1.0)[0], 0.0));
    return failures;
}
