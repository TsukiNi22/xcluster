/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Shares.cpp

File Description:
##  Who spent what of a window of the account: by the rises of
##  its used part, each one shared between those who spent then
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/usage/Shares.hpp"
#include "cluster/base/Tools.hpp"
#include <sys/file.h>
#include <algorithm>
#include <optional>
#include <unistd.h>
#include <numeric>
#include <cstdlib>
#include <fcntl.h>
#include <cmath>

#define SAME_PERIOD 600     // s: two resets closer than this are one period (the account and a turn round it apart)
#define FALL 0.005          // the used part under the last one by more: reset (the account counts whole percents)
#define STEPS_MAX 1024

_cold cluster::ShareRead cluster::share_read(cluster::ShareWindow& window, const double used, const double code, const std::int64_t reset,
    const std::int64_t at, const std::int64_t start)
{
    // a value read before the one known: left (the sessions and the other cores tell theirs late)
    if (used < 0.0 || at <= 0 || at <= window.seen) return cluster::ShareRead::None;
    if (window.steps.empty()) { // nothing read before: what is used now is shared from the start of the window, an estimate
        window = {reset, at, {{start, at, used, code, true}}};
        return cluster::ShareRead::Added;
    }
    const bool moved = reset > 0 && window.reset > 0 && std::abs(reset - window.reset) > SAME_PERIOD;
    if (moved && reset < window.reset) return cluster::ShareRead::None; // of a period already over
    const cluster::ShareStep last = window.steps.back();
    if (moved || used < last.used - FALL) {
        // a period run to its end: counted from its own start; reset while it ran: from the reading before, nothing spent sooner
        const bool ran = window.reset > at;
        window = {reset > 0 ? reset : window.reset, at, {{ran ? std::max(window.seen, start) : start, at, used, code, false}}};
        return cluster::ShareRead::Restarted;
    }
    window.seen = at;
    if (reset > 0) window.reset = reset;
    if (used <= last.used + 1e-9) return cluster::ShareRead::None; // no rise: what is spent meanwhile goes to the next one
    window.steps.push_back({std::max(last.at, start), at, used, code, false});
    if (window.steps.size() > STEPS_MAX) window.steps.erase(window.steps.begin() + 1, window.steps.begin() + 2);
    return cluster::ShareRead::Added;
}

_cold cluster::ShareParts cluster::share_split(const cluster::ShareWindow& window, const std::vector<cluster::ShareSpent>& rows)
{
    cluster::ShareParts parts{std::vector<double>(rows.size(), 0.0), std::vector<bool>(rows.size(), false), 0.0, {}};
    double used = 0.0;
    double base = 0.0; // the part of Claude Code (the whole when not told): what the rows share
    for (std::size_t i = 0; i < window.steps.size(); ++i) {
        const cluster::ShareStep& step = window.steps[i];
        const double nextBase = std::clamp(step.code >= 0.0 ? step.code : step.used, 0.0, step.used);
        const double rise = std::max(0.0, step.used - used);
        const double shared = std::clamp(nextBase - base, 0.0, rise);
        used = std::max(used, step.used);
        base = std::max(base, nextBase);
        // each minute in one rise only: the minute of a reading goes with it
        const std::int64_t low = i == 0 ? (step.from + 59) / 60 * 60 : step.from / 60 * 60 + 60;
        const std::int64_t high = step.at / 60 * 60 + 60;
        std::vector<double> spent(rows.size(), 0.0);
        for (std::size_t r = 0; r < rows.size(); ++r)
            for (auto it = rows[r].lower_bound(low); it != rows[r].end() && it->first < high; ++it)
                spent[r] += it->second;
        const double whole = std::accumulate(spent.begin(), spent.end(), 0.0);
        parts.outside += rise - shared; // the chats and Cowork of the account
        if (whole <= 0.0) {
            parts.outside += shared; // nothing spent here: another computer
            continue;
        }
        std::vector<std::size_t> spenders;
        for (std::size_t r = 0; r < rows.size(); ++r) {
            if (spent[r] <= 0.0) continue;
            parts.rows[r] += shared * spent[r] / whole;
            if (step.estimated && shared > 0.0) parts.estimated[r] = true;
            if (shared > 0.0) spenders.push_back(r);
        }
        if (spenders.size() > 1) parts.mixed.insert(std::move(spenders));
    }
    return parts;
}

_cold bool cluster::share_estimated(const cluster::ShareParts& parts, const std::vector<std::size_t>& together)
{
    for (const std::size_t r: together)
        if (parts.estimated[r]) return true;
    return std::any_of(parts.mixed.begin(), parts.mixed.end(), [&together](const std::vector<std::size_t>& spenders) {
        const std::ptrdiff_t in = std::count_if(spenders.begin(), spenders.end(), [&together](const std::size_t r) {return std::ranges::find(together, r) != together.end();});
        return in > 0 && in < static_cast<std::ptrdiff_t>(spenders.size());
    });
}

_cold std::vector<double> cluster::share_round(const std::vector<double>& parts, const double unit)
{
    // largest remainder: the sum of the rounded parts is the rounded sum, never a part above the whole
    std::vector<double> out(parts.size(), 0.0);
    if (unit <= 0.0) return parts;
    const double total = std::round(std::accumulate(parts.begin(), parts.end(), 0.0) / unit);
    double given = 0.0;
    std::vector<std::pair<double, std::size_t>> rest;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const double whole = std::floor(parts[i] / unit + 1e-9);
        out[i] = whole;
        given += whole;
        rest.emplace_back(parts[i] / unit - whole, i);
    }
    std::stable_sort(rest.begin(), rest.end(), [](const std::pair<double, std::size_t>& a, const std::pair<double, std::size_t>& b) {return a.first > b.first;});
    for (std::size_t i = 0; i < rest.size() && given < total; ++i, given += 1.0)
        out[rest[i].second] += 1.0;
    for (std::size_t i = 0; i < parts.size(); ++i)
        out[i] = out[i] > 0.0 || parts[i] <= 1e-12 ? out[i] * unit : parts[i];
    return out;
}

_cold cluster::ShareWindow cluster::share_window(const cluster::Json& json)
{
    cluster::ShareWindow window;
    if (!json.is_object()) return window;
    window.reset = json.value("reset", std::int64_t{0});
    window.seen = json.value("seen", std::int64_t{0});
    for (const cluster::Json& s: json.value("steps", cluster::Json::array()))
        if (s.is_array() && s.size() == 5 && s[0].is_number() && s[1].is_number() && s[2].is_number() && s[3].is_number() && s[4].is_boolean())
            window.steps.push_back({s[0].get<std::int64_t>(), s[1].get<std::int64_t>(), s[2].get<double>(), s[3].get<double>(), s[4].get<bool>()});
    return window;
}

_cold cluster::Json cluster::share_json(const cluster::ShareWindow& window)
{
    cluster::Json steps = cluster::Json::array();
    for (const cluster::ShareStep& s: window.steps)
        steps.push_back({s.from, s.at, s.used, s.code, s.estimated});
    return {{"reset", window.reset}, {"seen", window.seen}, {"steps", steps}};
}

_cold cluster::Json cluster::share_file(const std::filesystem::path& path, const std::function<bool(cluster::Json&)>& change)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::filesystem::path lockPath = path.string() + ".lock";
    struct Lock {
        const int fd;
        ~Lock()
        {
            if (this->fd >= 0) ::close(this->fd); // its flock with it
        }
    };
    const Lock lock{::open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600)};
    if (lock.fd >= 0) (void)::flock(lock.fd, LOCK_EX); // held a few ms by each
    std::optional<cluster::Json> saved = cluster::read_json(path);
    cluster::Json json = saved && saved->is_object() ? *saved : cluster::Json::object();
    if (change && change(json)) {
        try {
            cluster::write_json(path, json);
        } catch (const utils::exception::IException&) {} // not kept: the next reading writes it
    }
    return json;
}
