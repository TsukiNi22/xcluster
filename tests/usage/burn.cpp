/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file burn.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include <iostream>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include <cmath>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL usage/burn.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static constexpr std::int64_t NOW = 1800000000;
static constexpr std::int64_t RESET = NOW + 6 * 86400;

// The readings of one window: <minutes before NOW, used %>
static cluster::Readings readings_(const std::vector<std::pair<int, double>>& points, const std::int64_t reset = RESET, const std::string& name = "7d")
{
    cluster::Readings readings;
    for (const auto &[before, used]: points)
        cluster::reading_add(readings[name], {NOW - before * 60, used / 100.0, reset});
    return readings;
}

static cluster::Json window_(const std::vector<std::pair<int, double>>& points, const std::int64_t reset = RESET, const std::int64_t now = NOW)
{
    const cluster::Json burn = cluster::burn_compute(0.0, 30, readings_(points, reset), now);
    return burn["windows"].empty() ? cluster::Json::object() : burn["windows"][0];
}

int burn_checks(void)
{
    // The measured case: 57 % then 64 % 48 minutes later = 8.75 % / h (the token count told 35), run out in 3.6 h to 4.8 h
    const cluster::Json real = window_({{48, 57.0}, {0, 64.0}});
    CHECK(!real.value("measuring", true) && std::abs(real.value("per_h", 0.0) - 8.75) < 1e-6);
    CHECK(std::abs(real.value("low", 0.0) - 7.5) < 1e-6 && std::abs(real.value("high", 0.0) - 10.0) < 1e-6);
    CHECK(std::abs(real.value("out", std::int64_t{0}) - (NOW + 12960)) <= 1 && std::abs(real.value("out_late", std::int64_t{0}) - (NOW + 17280)) <= 1);
    CHECK(cluster::burn_text(cluster::burn_compute(0.0, 30, readings_({{48, 57.0}, {0, 64.0}}), NOW), false, NOW).starts_with("7d 7.5-10%/h, out "));

    // a reading alone, two too close: no number
    CHECK(window_({{0, 64.0}}).value("measuring", false));
    CHECK(window_({{5, 63.0}, {0, 64.0}}).value("measuring", false));
    CHECK(cluster::burn_text(cluster::burn_compute(0.0, 30, readings_({{0, 64.0}}), NOW), false, NOW) == "7d measuring…");

    // a new period in the middle: what was before it is dropped
    cluster::Readings reset = readings_({{60, 90.0}, {50, 95.0}}, NOW - 40 * 60);
    cluster::reading_add(reset["7d"], {NOW - 30 * 60, 0.02, RESET});
    cluster::reading_add(reset["7d"], {NOW, 0.07, RESET});
    CHECK(reset["7d"].size() == 2);
    CHECK(std::abs(cluster::burn_compute(0.0, 30, reset, NOW)["windows"][0].value("per_h", 0.0) - 10.0) < 1e-6);
    cluster::reading_add(reset["7d"], {NOW + 60, 0.99, NOW - 40 * 60}); // of the window already over: ignored
    CHECK(reset["7d"].size() == 2);

    // a last reading too old tells no pace; a window past its reset is not told
    CHECK(window_({{80, 57.0}, {40, 64.0}}).value("measuring", false));
    CHECK(cluster::burn_compute(0.0, 30, readings_({{40, 57.0}, {0, 64.0}}, NOW - 1), NOW)["windows"].empty());

    // one odd reading does not set the slope
    const double odd = window_({{40, 50.0}, {30, 51.0}, {20, 72.0}, {10, 53.0}, {0, 54.0}}).value("per_h", 0.0);
    CHECK(odd > 4.0 && odd < 9.0);

    // idle: nothing moved, lasts until its reset
    const cluster::Json idle = window_({{30, 64.0}, {15, 64.0}, {0, 64.0}});
    CHECK(!idle.value("measuring", true) && idle.value("per_h", 1.0) == 0.0 && idle.value("holds", false));
    CHECK(cluster::burn_text(cluster::burn_compute(0.0, 30, readings_({{30, 64.0}, {0, 64.0}}), NOW), false, NOW).starts_with("7d idle, lasts until its reset "));
    // the reset before the run-out: no run-out told
    const cluster::Json held = window_({{48, 57.0}, {0, 64.0}}, NOW + 3600);
    CHECK(held.value("holds", false) && held.value("out", std::int64_t{1}) == 0);

    // no readings, or an API key: the money of the last minutes
    CHECK(cluster::burn_text(cluster::burn_compute(0.5, 30, {}, NOW), false, NOW) == "~$1.00/h, ~$24/day");
    CHECK(cluster::burn_text(cluster::Json(), false, NOW).empty());
    // the limit reached: said with when it is back, never "idle, lasts until its reset"
    const cluster::Json full = cluster::burn_compute(0.0, 30, readings_({{30, 100.0}, {0, 100.0}}), NOW);
    CHECK(cluster::burn_text(full, false, NOW).starts_with("7d limit reached, back "));
    const std::vector<std::pair<std::string, std::string>> none = cluster::burn_rows(full, false, NOW);
    CHECK(none.size() == 2 && none[0].second == "limit reached" && none[1].first == "  back");

    // the rows of a narrow panel: short, the run-out and the reset apart
    const std::vector<std::pair<std::string, std::string>> rows = cluster::burn_rows(cluster::burn_compute(0.0, 30, readings_({{48, 57.0}, {0, 64.0}}), NOW), false, NOW);
    CHECK(rows.size() == 3 && rows[0].first == "burn 7d" && rows[1].first == "  out" && rows[2].first == "  reset");
    for (const auto &[left, right]: rows)
        CHECK(left.size() + 1 + right.size() <= 36);
    CHECK(cluster::burn_rows(cluster::burn_compute(0.5, 30, {}, NOW), false, NOW).size() == 2);
    CHECK(cluster::burn_rows(cluster::Json(), false, NOW).empty());

    // each model weighed by its own price: Sonnet 5.6 counts half of Opus 5.6, its cache read 0.025
    cluster::Usage mega{1000000, 1000000, 1000000, 1000000, 0, 0};
    CHECK(std::abs(cluster::weighted_tokens(mega, "claude-opus-5-6") - (1.0 + 5.0 + 0.05 + 1.25) * 1e6) < 1.0);
    CHECK(std::abs(cluster::weighted_tokens(mega, "claude-sonnet-5-6") - (0.5 + 2.5 + 0.025 + 0.625) * 1e6) < 1.0);

    // the sum of the counted shares is the counted share of the sum: never above what was spent
    cluster::UsageSum one;
    one.input = 1000;
    one.output = 2000;
    one.counted = cluster::counted_tokens(one, "claude-sonnet-5-6");
    cluster::UsageSum two = one;
    cluster::add_usage(two, one);
    CHECK(std::abs(two.counted - 2.0 * one.counted) < 1e-6 && std::abs(two.counted - cluster::counted_tokens(two, "claude-sonnet-5-6")) < 1e-6);

    // what a point cost lately: the counted tokens between two readings over their move, nothing when they moved too little
    const std::vector<cluster::Reading> paid = {{NOW - 3600, 0.50, RESET, 1.0e6}, {NOW - 1800, 0.60, RESET, 3.0e6}, {NOW, 0.64, RESET, 4.0e6}};
    CHECK(std::abs(cluster::recent_scale(paid) - 1.0e6 / 4.0) < 1.0);
    CHECK(cluster::recent_scale({{NOW - 600, 0.63, RESET, 1.0e6}, {NOW, 0.64, RESET, 2.0e6}}) == 0.0);
    CHECK(cluster::recent_scale({{NOW - 600, 0.50, RESET}, {NOW, 0.64, RESET}}) == 0.0);

    // a total grown by turns counted twice: brought back to the ledger, once
    CHECK(cluster::repaired_cost(604.0, 251.0, 608.0) == 251.0);
    CHECK(cluster::repaired_cost(251.0, 251.0, 608.0) == 251.0);
    CHECK(cluster::repaired_cost(40.0, 30.0, 0.0) == 40.0);
    return failures;
}
