/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Burn.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cmath>

#define SAME_PERIOD 600     // s: two resets closer than this are one period (the account and a turn round it apart)
#define STALE 1200          // s: a last reading older than this tells no pace
#define HISTORY_AGE 28800   // s: kept
#define HISTORY_MAX 512

namespace {

// % of the window per hour and its range; measured false: too little to tell
struct Rate {
    bool measured = false;
    double low = 0.0;
    double mid = 0.0;
    double high = 0.0;
};

} // namespace

/* tools */
// The median slope of the pairs of readings of the last `minutes` (longer while they moved under 5 points): one odd reading never sets it
_cold static Rate rate_(const std::vector<cluster::Reading>& history, const int minutes, const std::int64_t now)
{
    const cluster::Reading& last = history.back();
    if (now - last.at > STALE) return {};
    const std::int64_t base = static_cast<std::int64_t>(std::max(1, minutes)) * 60;
    std::int64_t stretch = base;
    std::size_t first = 0;
    double moved = 0.0; // points
    while (true) {
        // from the newest reading before the stretch: its start
        for (first = 0; first + 1 < history.size() && history[first + 1].at <= last.at - stretch; ++first);
        if (first + 1 < history.size() && history[first].at < last.at - 4 * base - SAME_PERIOD) ++first; // a hole (PC off): not from there
        moved = (last.used - history[first].used) * 100.0;
        if (moved <= 0.0 || moved >= 5.0 || stretch >= 4 * base) break; // nothing moved: idle, never older activity
        stretch *= 2;
    }
    const std::int64_t span = last.at - history[first].at;
    if (span < 1500 && !(moved >= 3.0 && span >= 600)) return {};
    const std::int64_t apart = std::max<std::int64_t>(600, span / 4);
    std::vector<double> slopes;
    bool whole = true;
    for (std::size_t i = first; i < history.size(); ++i) {
        whole = whole && std::abs(history[i].used * 100.0 - std::round(history[i].used * 100.0)) < 1e-6;
        for (std::size_t j = i + 1; j < history.size(); ++j)
            if (history[j].at - history[i].at >= apart)
                slopes.push_back((history[j].used - history[i].used) * 360000.0 / static_cast<double>(history[j].at - history[i].at));
    }
    if (slopes.empty()) return {};
    std::ranges::sort(slopes);
    const double mid = std::max(0.0, (slopes[(slopes.size() - 1) / 2] + slopes[slopes.size() / 2]) / 2.0);
    const double error = (whole ? 1.0 : 0.1) * 3600.0 / static_cast<double>(span); // the rounding of the readings
    return {true, std::max(0.0, mid - error), mid, mid + error};
}

_cold static std::string pace_(const cluster::Json& w)
{
    // "~8.8%/h", a range when it is one: "7.5-10%/h"
    const std::string low = cluster::percent_label(w.value("low", 0.0));
    const std::string high = cluster::percent_label(w.value("high", 0.0));
    if (low == high || w.value("low", 0.0) <= 0.0) return "~" + cluster::percent_label(w.value("per_h", 0.0)) + "/h";
    return low.substr(0, low.size() - 1) + "-" + high + "/h";
}

_cold static std::string out_(const cluster::Json& w, const std::int64_t today)
{
    // "20:46-21:58", "from 20:46" (the slowest pace holds to the reset), "~21:15" (no range)
    const std::string early = cluster::day_clock(w.value("out", std::int64_t{0}), today);
    const std::int64_t late = w.value("out_late", std::int64_t{0});
    if (late <= 0) return "from " + early;
    const std::string last = cluster::day_clock(late, today);
    return early == last ? "~" + early : early + "-" + last;
}

_cold void cluster::reading_add(std::vector<cluster::Reading>& history, const cluster::Reading& seen)
{
    if (seen.used < 0.0 || seen.at <= 0) return;
    if (!history.empty()) {
        const cluster::Reading& last = history.back();
        if (seen.at <= last.at) return;
        if (seen.reset > 0 && last.reset > 0 && std::abs(seen.reset - last.reset) > SAME_PERIOD) {
            if (seen.reset < last.reset) return; // of a window already over
            history.clear();
        } else if (seen.used == last.used && seen.at - last.at < 60) return;
    }
    history.push_back(seen);
    std::erase_if(history, [&seen](const cluster::Reading& r) {return r.at < seen.at - HISTORY_AGE;});
    if (history.size() > HISTORY_MAX) history.erase(history.begin(), history.end() - HISTORY_MAX);
}

_cold double cluster::recent_scale(const std::vector<cluster::Reading>& history)
{
    const cluster::Reading* last = nullptr;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        if (it->counted < 0.0) continue;
        if (!last) last = &*it;
        else if (last->used - it->used >= 0.03) return std::max(0.0, last->counted - it->counted) / ((last->used - it->used) * 100.0);
    }
    return 0.0;
}

_cold cluster::Json cluster::burn_compute(const double usd, const int minutes, const cluster::Readings& readings, const std::int64_t now)
{
    const double hours = static_cast<double>(std::max(1, minutes)) / 60.0;
    cluster::Json out = {{"minutes", minutes}, {"usd_h", usd / hours}, {"usd_day", 24.0 * usd / hours}, {"windows", cluster::Json::array()}};
    for (const char* name: {"5h", "7d"}) { // one model's week: not the burn's
        const auto found = readings.find(name);
        if (found == readings.end() || found->second.empty()) continue;
        const cluster::Reading& last = found->second.back();
        if (last.reset > 0 && now >= last.reset) continue; // over: the next one not read yet
        const Rate rate = rate_(found->second, minutes, now);
        cluster::Json window = {{"name", name}, {"used", last.used}, {"reset", last.reset}, {"measuring", !rate.measured}};
        if (rate.measured) {
            const double left = std::max(0.0, 100.0 - 100.0 * last.used);
            const std::function<std::int64_t(const double)> at = [&last, left](const double perHour) {
                return perHour > 0.0 ? last.at + static_cast<std::int64_t>(left / perHour * 3600.0) : std::int64_t{0};
            };
            const bool holds = rate.mid <= 0.0 || (last.reset > 0 && at(rate.high) >= last.reset);
            const std::int64_t late = at(rate.low);
            window["per_h"] = rate.mid;
            window["low"] = rate.low;
            window["high"] = rate.high;
            window["out"] = holds ? 0 : at(rate.high);
            window["out_late"] = holds || (last.reset > 0 && late >= last.reset) ? 0 : late;
            window["holds"] = holds;
        }
        out["windows"].push_back(window);
    }
    return out;
}

_cold std::vector<std::pair<std::string, std::string>> cluster::burn_rows(const cluster::Json& burn, const bool api, const std::int64_t now)
{
    std::vector<std::pair<std::string, std::string>> rows;
    if (!burn.is_object()) return rows;
    const std::int64_t today = now > 0 ? now : cluster::now();
    char money[64];
    if (api || burn.value("windows", cluster::Json::array()).empty()) {
        if (burn.value("usd_h", 0.0) <= 0.0) return rows;
        std::snprintf(money, sizeof(money), "~$%.2f/h", burn.value("usd_h", 0.0));
        rows.emplace_back("burn", money);
        std::snprintf(money, sizeof(money), "~$%.0f", burn.value("usd_day", 0.0));
        rows.emplace_back("  per day", money);
        return rows;
    }
    for (const cluster::Json& w: burn["windows"]) {
        const std::string label = "burn " + w.value("name", std::string());
        const std::int64_t reset = w.value("reset", std::int64_t{0});
        if (w.value("used", 0.0) >= 1.0) { // nothing left: no pace, no forecast
            rows.emplace_back(label, "limit reached");
            if (reset > 0) rows.emplace_back("  back", cluster::day_clock(reset, today));
            continue;
        }
        if (w.value("measuring", false)) {
            rows.emplace_back(label, "measuring…");
            continue;
        }
        rows.emplace_back(label, w.value("per_h", 0.0) <= 0.0 ? std::string("idle") : pace_(w));
        if (w.value("holds", false)) { // the reset comes before it is empty: no run-out to tell
            rows.emplace_back("  lasts", reset > 0 ? "to reset " + cluster::day_clock(reset, today) : std::string("to its reset"));
        } else {
            rows.emplace_back("  out", out_(w, today));
            if (reset > 0) rows.emplace_back("  reset", cluster::day_clock(reset, today));
        }
    }
    return rows;
}

_cold std::string cluster::burn_text(const cluster::Json& burn, const bool api, const std::int64_t now)
{
    if (!burn.is_object()) return "";
    const std::int64_t today = now > 0 ? now : cluster::now();
    char money[64];
    if (api || burn.value("windows", cluster::Json::array()).empty()) {
        if (burn.value("usd_h", 0.0) <= 0.0) return "";
        std::snprintf(money, sizeof(money), "~$%.2f/h, ~$%.0f/day", burn.value("usd_h", 0.0), burn.value("usd_day", 0.0));
        return money;
    }
    std::string out;
    for (const cluster::Json& w: burn["windows"]) {
        const std::int64_t reset = w.value("reset", std::int64_t{0});
        const std::string told = reset > 0 ? " " + cluster::day_clock(reset, today) : std::string();
        std::string one = w.value("name", std::string()) + " ";
        if (w.value("used", 0.0) >= 1.0) one += "limit reached" + (reset > 0 ? ", back" + told : std::string());
        else if (w.value("measuring", false)) one += "measuring…";
        else {
            one += w.value("per_h", 0.0) <= 0.0 ? std::string("idle") : pace_(w);
            if (w.value("holds", false)) one += ", lasts until its reset" + told;
            else one += ", out " + out_(w, today) + (reset > 0 ? " (reset" + told + ")" : std::string());
        }
        out += (out.empty() ? "" : " · ") + one;
    }
    return out;
}
