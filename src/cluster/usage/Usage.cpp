/**************************************************************\
Edition:
##  @date 17/10/2026 by @author Tsukini

File Name:
##  @file Usage.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Demo.hpp"
#include <functional>
#include <sys/stat.h>
#include <sys/file.h>
#include <algorithm>
#include <cctype>
#include <unistd.h>
#include <fstream>
#include <fcntl.h>
#include <cstdlib>
#include <atomic>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <ctime>

#define PRICES_FILE "prices.json"
#define REFERENCE_PRICE 4.0 // $ / M: the input price one weighted token is (Claude Opus 5.6)
#define SEEN_DAYS 30     // the ids of the messages kept: a resumed or forked conversation copies its old ones into a new file
#define ACCOUNT_URL "https://api.anthropic.com/api/oauth/usage"

/* tools */
_cold static std::filesystem::path prices_file_(void)
{
    return cluster::data_dir() / PRICES_FILE;
}

_cold static std::mutex& prices_mutex_(void)
{
    static std::mutex mutex;
    return mutex;
}

_cold static cluster::Price priced_(const double input, const double output, const std::string& source, const double read = -1.0)
{
    // Anthropic: the cache written 1.25x (5 min) / 2x (1 h), read 0.1x unless the model has its own price
    return {input, output, input * 1.25, input * 2.0, read >= 0.0 ? read : input * 0.1, source};
}

// The public prices by model name (a prefix, the longest first): USD by million tokens, the cache read has its own price by model
struct ListPrice {
    const char* prefix;
    double input;
    double output;
    double read;
};

// Haiku 5.5: a request of more than 100k input tokens (cache included) costs 5 times more, such requests summed under this mark
static constexpr const char* LONG_PROMPT = " >100k";

_cold static const ListPrice* list_price_(const std::string& model)
{
    static const ListPrice long_haiku = {"claude-haiku-5-5", 0.5, 2.5, 0.05};
    static const std::vector<ListPrice> table = {
        {"claude-fable-5-2", 8.0, 40.0, 0.2}, {"claude-mythos-5-2", 8.0, 40.0, 0.2}, {"claude-fable-5-1", 10.0, 50.0, 0.25},
        {"claude-mythos-5-1", 10.0, 50.0, 0.25}, {"claude-fable-5", 10.0, 50.0, 1.0}, {"claude-mythos-5", 10.0, 50.0, 1.0},
        {"claude-opus-5-6", 4.0, 20.0, 0.2}, {"claude-opus-5-5", 4.0, 20.0, 0.2}, {"claude-opus-5", 5.0, 25.0, 0.5},
        {"claude-opus-4-8", 5.0, 25.0, 0.5}, {"claude-opus-4-7", 5.0, 25.0, 0.5}, {"claude-opus-4-6", 5.0, 25.0, 0.5},
        {"claude-opus-4-5", 5.0, 25.0, 0.5}, {"claude-opus-4", 15.0, 75.0, 1.5}, {"claude-sonnet-5-6", 2.0, 10.0, 0.1},
        {"claude-sonnet-5-5", 2.0, 10.0, 0.1}, {"claude-sonnet-5", 2.0, 10.0, 0.2}, {"claude-sonnet-4", 3.0, 15.0, 0.3},
        {"claude-haiku-5", 0.1, 0.5, 0.01}, {"claude-haiku-4", 1.0, 5.0, 0.1}, {"claude-3-7-sonnet", 3.0, 15.0, 0.3},
        {"claude-3-5-sonnet", 3.0, 15.0, 0.3}, {"claude-3-5-haiku", 0.8, 4.0, 0.08}, {"claude-3-opus", 15.0, 75.0, 1.5},
        {"claude-3-haiku", 0.25, 1.25, 0.03}};
    if (model.starts_with(long_haiku.prefix) && model.ends_with(LONG_PROMPT)) return &long_haiku;
    for (const ListPrice& price: table)
        if (model.starts_with(price.prefix)) return &price;
    return nullptr;
}

_cold std::int64_t cluster::iso_time(const std::string& text)
{
    // "2026-10-11T21:02:04.502Z" -> unix seconds (0: not a date)
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6) return 0;
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = second;
    return static_cast<std::int64_t>(::timegm(&tm));
}

_cold static std::int64_t count_of_(const cluster::Json& object, const char* key)
{
    // a number of a file of another tool: of another kind or out of any real count, nothing (value() throws on a text, a huge one would overflow the sums)
    if (!object.is_object() || !object.contains(key) || !object[key].is_number()) return 0;
    const double value = object[key].get<double>();
    return value >= 0.0 && value < 1e15 ? static_cast<std::int64_t>(value) : 0;
}

_cold static cluster::Usage usage_of_(const cluster::Json& usage)
{
    cluster::Usage result;
    result.input = count_of_(usage, "input_tokens");
    result.output = count_of_(usage, "output_tokens");
    result.cacheRead = count_of_(usage, "cache_read_input_tokens");
    result.cacheCreation = count_of_(usage, "cache_creation_input_tokens");
    if (usage.is_object() && usage.contains("cache_creation")) result.cacheCreation1h = count_of_(usage["cache_creation"], "ephemeral_1h_input_tokens");
    if (usage.is_object() && usage.contains("output_tokens_details")) result.thinking = count_of_(usage["output_tokens_details"], "thinking_tokens");
    return result;
}

_cold static void sum_json_(cluster::Json& json, const cluster::UsageSum& sum)
{
    json = {{"input", sum.input}, {"cache_write", sum.cacheWrite}, {"cache_write_1h", sum.cacheWrite1h}, {"cache_read", sum.cacheRead}, {"output", sum.output},
        {"thinking", sum.thinking}, {"turns", sum.turns}};
}

// tokens of each kind times their price, $ per million tokens
_cold static double priced_cost_(const cluster::Price& price, const cluster::Usage& usage)
{
    const double write5m = static_cast<double>(std::max<std::int64_t>(0, usage.cacheCreation - usage.cacheCreation1h));
    return (static_cast<double>(usage.input) * price.input + static_cast<double>(usage.output) * price.output + write5m * price.cacheWrite5m
        + static_cast<double>(usage.cacheCreation1h) * price.cacheWrite1h + static_cast<double>(usage.cacheRead) * price.cacheRead) / 1000000.0;
}

_cold cluster::Price cluster::weights_of(const std::string& model)
{
    const ListPrice* listed = list_price_(model);
    cluster::Price price = listed ? priced_(listed->input, listed->output, "table", listed->read) : priced_(REFERENCE_PRICE, 5.0 * REFERENCE_PRICE, "table");
    for (double* part: {&price.input, &price.output, &price.cacheWrite5m, &price.cacheWrite1h, &price.cacheRead})
        *part /= REFERENCE_PRICE;
    return price;
}

_cold double cluster::weighted_tokens(const cluster::Usage& usage, const std::string& model) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return priced_cost_(cluster::weights_of(model), usage) * 1000000.0;
}

_cold double cluster::counted_tokens(const cluster::UsageSum& sum, const std::string& model)
{
    return cluster::weighted_tokens({sum.input, sum.output, sum.cacheRead, sum.cacheWrite, sum.cacheWrite1h, sum.thinking}, model);
}

_cold double cluster::saved_percent(const std::int64_t saved, const std::int64_t used)
{
    if (saved <= 0) return 0.0;
    return 100.0 * static_cast<double>(saved) / static_cast<double>(saved + std::max<std::int64_t>(0, used));
}

_cold std::string cluster::percent_label(const double percent)
{
    char text[32];
    if (!std::isfinite(percent)) return "?";
    if (percent <= 0.0) return "0%";
    if (percent < 0.1) return "<0.1%";
    if (percent < 10.0) std::snprintf(text, sizeof(text), "%.1f%%", percent);
    else if (percent < 100.0 && percent >= 99.5) std::snprintf(text, sizeof(text), "%.1f%%", std::min(percent, 99.9)); // never "100%" for less
    else std::snprintf(text, sizeof(text), "%.0f%%", percent);
    return text;
}

_cold double cluster::limit_value(const double percent)
{
    if (!std::isfinite(percent) || percent <= 0.0) return 0.0;
    const double rounded = std::round(percent * 100.0) / 100.0;
    if (rounded <= 0.0) return percent; // some, under what two decimals hold: kept as read, never turned into nothing
    return percent < 100.0 ? std::min(rounded, 99.99) : rounded;
}

_cold std::string cluster::limit_label(const double percent)
{
    char text[32];
    if (!std::isfinite(percent)) return "?";
    if (percent <= 0.0) return "0%";
    if (percent < 0.005) return "<0.01%";
    std::snprintf(text, sizeof(text), "%.2f", std::max(0.01, cluster::limit_value(percent)));
    std::string out = text;
    out.erase(out.find_last_not_of('0') + 1); // no decimal the source never told: 70.1%, not 70.10%
    if (out.ends_with('.')) out.pop_back();
    return out + "%";
}

_cold std::string cluster::day_clock(const std::int64_t at, const std::int64_t now)
{
    const std::time_t t = static_cast<std::time_t>(at);
    const std::time_t today = static_cast<std::time_t>(now);
    std::tm tm{};
    std::tm ref{};
    ::localtime_r(&t, &tm);
    ::localtime_r(&today, &ref);
    const bool same = tm.tm_year == ref.tm_year && tm.tm_yday == ref.tm_yday;
    const bool near = std::abs(at - now) < 6 * 86400; // a week day alone: never the one of next week taken for this one
    char text[32];
    std::strftime(text, sizeof(text), same ? "%H:%M" : near ? "%a %H:%M" : "%d %b %H:%M", &tm);
    return text;
}

_cold void cluster::window_seen(std::vector<cluster::UsageWindow>& windows, const cluster::UsageWindow& seen)
{
    for (cluster::UsageWindow& w: windows) {
        if (w.name != seen.name) continue;
        if (seen.at < w.at || (seen.reset > 0 && seen.reset < w.reset)) return; // an older read, or of a window already over
        // the part of Claude Code in it follows the new value (the same period), unknown for a new one
        if (w.code >= 0.0 && w.used > 0.0 && (seen.reset == 0 || seen.reset == w.reset)) w.code = std::min(seen.used, w.code / w.used * seen.used);
        else w.code = seen.code;
        w.used = seen.used;
        if (seen.reset > 0) w.reset = seen.reset;
        w.at = seen.at;
        return;
    }
    windows.push_back(seen);
}

_cold std::vector<cluster::UsageWindow> cluster::windows_merge(std::vector<cluster::UsageWindow> account, const std::int64_t at,
    const std::vector<cluster::UsageWindow>& before, const std::int64_t now)
{
    for (cluster::UsageWindow& w: account)
        w.at = at;
    for (const cluster::UsageWindow& old: before) {
        const bool told = std::ranges::any_of(account, [&old](const cluster::UsageWindow& w) {return w.name == old.name;});
        if (old.at > at && (told || old.reset > now)) cluster::window_seen(account, old);
    }
    return account;
}

_cold void cluster::windows_expire(std::vector<cluster::UsageWindow>& windows, const std::int64_t now)
{
    for (cluster::UsageWindow& w: windows) {
        if (w.reset <= 0 || w.reset > now) continue;
        if (w.used > 0.0) w.used = 0.0;
        if (w.code > 0.0) w.code = 0.0;
        w.reset = 0;
    }
}

_cold std::int64_t cluster::window_length(const std::string& name)
{
    if (name == "5h") return 5 * 3600;
    return name == "7d" || name.starts_with("7d ") ? 7 * 86400 : 0;
}

_cold bool cluster::window_counts(const std::string& window, const std::string& model)
{
    if (cluster::vendor_of_model(model) != "anthropic") return false;
    return !window.starts_with("7d ") || model.find(window.substr(3)) != std::string::npos;
}

_cold int cluster::window_pick(const std::vector<cluster::BurnWindow>& windows, const std::string& wanted, const std::int64_t now)
{
    for (const std::string& name: {wanted, std::string("5h"), std::string("7d"), std::string("7d opus"), std::string("7d sonnet")})
        for (std::size_t i = 0; i < windows.size(); ++i)
            if (windows[i].name == name && windows[i].scale > 0.0 && windows[i].reset > now) return static_cast<int>(i);
    return -1;
}

namespace {

std::mutex note_mutex_;
std::string note_;

} // namespace

_cold void cluster::percent_note_set(const std::string& note)
{
    const std::lock_guard<std::mutex> lock(note_mutex_);
    note_ = note;
}

_cold std::string cluster::percent_note(void)
{
    const std::lock_guard<std::mutex> lock(note_mutex_);
    return note_;
}

// a session's share of a window, by the tokens it counted against what the account used: an estimate, marked
_cold static std::string estimate_(const double percent)
{
    const std::string label = cluster::percent_label(percent);
    return percent > 0.0 && std::isdigit(static_cast<unsigned char>(label.front())) ? "~" + label : label;
}

_cold std::string cluster::tokens_label(const cluster::Usage& usage, const double scale, const bool narrow, const std::string& format, const double spent,
    const std::string& window, const bool split, const std::string& model)
{
    const double priced = cluster::weighted_tokens(usage, model);
    const std::string weighted = cluster::human_tokens(static_cast<std::int64_t>(std::llround(priced)));
    const std::string raw = format == "weighted" && split ? "~" + weighted : cluster::human_tokens(usage.total());
    if (usage.total() <= 0) return cluster::human_tokens(usage.total());
    if (scale <= 0.0) return format == "both" ? cluster::human_tokens(usage.total()) : raw;
    // unsplit and nothing told of what the window saw: the share of a total counted all as input would be a guess
    if (!split && spent < 0.0) return raw;
    const std::string percent = estimate_((spent >= 0.0 ? spent : priced) / scale) + (window.empty() ? "" : " " + window);
    if (narrow || format != "both" || !split) return raw + " (" + percent + ")";
    return raw + " (" + weighted + " / " + percent + ")";
}

_cold std::string cluster::tokens_tooltip(const cluster::Usage& usage, const double scale5h, const double scale7d, const double spent5h, const double spent7d,
    const std::string& model)
{
    const std::function<std::string(const std::int64_t)> exact = [](const std::int64_t n) {
        std::string digits = std::to_string(n);
        for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3)
            digits.insert(static_cast<std::size_t>(at), ",");
        return digits;
    };
    const double priced = cluster::weighted_tokens(usage, model);
    std::string out = exact(usage.total()) + " tokens · weighted " + exact(static_cast<std::int64_t>(std::llround(priced)))
        + " (at API prices, as input tokens at $4 / M: the plan's real weights are not published)";
    if (scale5h > 0.0) out += " · " + estimate_((spent5h >= 0.0 ? spent5h : priced) / scale5h)
        + (spent5h >= 0.0 ? " of the 5 h window spent in it" : " of a 5 h window");
    if (scale7d > 0.0) out += " · " + estimate_((spent7d >= 0.0 ? spent7d : priced) / scale7d)
        + (spent7d >= 0.0 ? " of the weekly window spent in it" : " of the week");
    return out;
}

_cold void cluster::add_usage(cluster::UsageSum& to, const cluster::UsageSum& from)
{
    to.input += from.input;
    to.cacheWrite += from.cacheWrite;
    to.cacheWrite1h += from.cacheWrite1h;
    to.cacheRead += from.cacheRead;
    to.output += from.output;
    to.thinking += from.thinking;
    to.tokens += from.tokens;
    to.cache += from.cache;
    to.turns += from.turns;
    to.counted += from.counted;
}

_cold static cluster::UsageSum sum_of_(const cluster::Json& json)
{
    cluster::UsageSum sum;
    if (!json.is_object()) return sum;
    sum.input = json.value("input", std::int64_t{0});
    sum.cacheWrite = json.value("cache_write", std::int64_t{0});
    sum.cacheWrite1h = json.value("cache_write_1h", std::int64_t{0});
    sum.cacheRead = json.value("cache_read", std::int64_t{0});
    sum.output = json.value("output", std::int64_t{0});
    sum.thinking = json.value("thinking", std::int64_t{0});
    sum.turns = json.value("turns", 0);
    sum.tokens = sum.input + sum.cacheWrite + sum.output;
    sum.cache = sum.cacheRead;
    return sum;
}

/* prices */
_cold std::optional<cluster::Price> cluster::price_of(const cluster::Config& config, const std::string& model)
{
    // the config first ([usage.prices] model = input, or [input, output]), then the public list, last the one learned from the
    // cost Claude Code told (a model the list does not name)
    const ListPrice* listed = list_price_(model);
    for (const auto &[name, price]: config.usage.prices)
        if (model == name || model.starts_with(name))
            return priced_(price.first, price.second > 0.0 ? price.second : price.first * 5.0, "config", listed ? price.first * listed->read / listed->input : -1.0);
    if (listed) return priced_(listed->input, listed->output, "table", listed->read);
    std::lock_guard<std::mutex> lock(prices_mutex_());
    if (const std::optional<cluster::Json> learned = cluster::read_json(prices_file_()); learned && learned->is_object() && learned->contains(model)
        && (*learned)[model].is_object() && (*learned)[model].value("input", 0.0) > 0.0)
        return priced_((*learned)[model].value("input", 0.0), (*learned)[model].value("input", 0.0) * 5.0, "learned");
    return std::nullopt;
}

_cold std::optional<double> cluster::cost_of(const cluster::Config& config, const std::string& model, const cluster::Usage& usage)
{
    const std::optional<cluster::Price> price = cluster::price_of(config, model);
    if (!price) return std::nullopt;
    return priced_cost_(*price, usage);
}

_cold std::vector<std::pair<std::string, double>> cluster::cost_parts(const cluster::Config& config, const std::string& model, const cluster::Usage& usage)
{
    std::vector<std::pair<std::string, double>> out;
    const std::optional<cluster::Price> price = cluster::price_of(config, model);
    if (!price) return out;
    const double write5m = static_cast<double>(std::max<std::int64_t>(0, usage.cacheCreation - usage.cacheCreation1h));
    for (const auto &[name, micro]: std::vector<std::pair<std::string, double>>{{"input", static_cast<double>(usage.input) * price->input},
            {"output", static_cast<double>(usage.output) * price->output},
            {"cache write", write5m * price->cacheWrite5m + static_cast<double>(usage.cacheCreation1h) * price->cacheWrite1h},
            {"cache read", static_cast<double>(usage.cacheRead) * price->cacheRead}})
        if (micro > 0) out.emplace_back(name, micro / 1000000.0);
    return out;
}

_cold static std::vector<std::pair<std::string, cluster::Usage>> segments_(const cluster::Metrics& metrics, const std::string& model)
{
    std::vector<std::pair<std::string, cluster::Usage>> segments = metrics.earlier;
    cluster::Usage rest = metrics.current;
    for (const auto &[name, usage]: metrics.earlier) {
        rest.input -= usage.input;
        rest.output -= usage.output;
        rest.cacheRead -= usage.cacheRead;
        rest.cacheCreation -= usage.cacheCreation;
        rest.cacheCreation1h -= usage.cacheCreation1h;
        rest.thinking -= usage.thinking;
    }
    segments.emplace_back(model, rest);
    segments.insert(segments.end(), metrics.agents.begin(), metrics.agents.end());
    return segments;
}

_cold std::optional<double> cluster::turn_cost(const cluster::Config& config, const cluster::Metrics& metrics, const std::string& model)
{
    double total = 0.0;
    for (const auto &[name, usage]: segments_(metrics, model)) {
        const std::optional<double> cost = cluster::cost_of(config, name, usage);
        if (!cost) return std::nullopt;
        total += *cost;
    }
    return total;
}

_cold std::vector<std::pair<std::string, double>> cluster::turn_parts(const cluster::Config& config, const cluster::Metrics& metrics, const std::string& model)
{
    std::vector<std::pair<std::string, double>> parts;
    for (const auto &[name, usage]: segments_(metrics, model))
        for (const auto &[part, cost]: cluster::cost_parts(config, name, usage)) {
            const auto found = std::find_if(parts.begin(), parts.end(), [&part](const std::pair<std::string, double>& p) {return p.first == part;});
            if (found == parts.end()) parts.emplace_back(part, cost);
            else found->second += cost;
        }
    return parts;
}

_cold cluster::Usage cluster::live_total(const cluster::Metrics& metrics)
{
    cluster::Usage total = metrics.total;
    total.input += metrics.current.input;
    total.output += metrics.current.output;
    total.cacheRead += metrics.current.cacheRead;
    total.cacheCreation += metrics.current.cacheCreation;
    total.cacheCreation1h += metrics.current.cacheCreation1h;
    total.thinking += metrics.current.thinking;
    return total;
}

_cold std::optional<double> cluster::running_cost(const cluster::Config& config, const cluster::Snapshot& snap)
{
    const cluster::Metrics& m = snap.metrics;
    const std::string provider = snap.spec.backend.substr(0, snap.spec.backend.find('/'));
    if (!m.costKnown || m.current.total() <= 0 || (provider != "claude" && !provider.starts_with("anthropic"))) return std::nullopt;
    return cluster::turn_cost(config, m, snap.modelUsed.empty() ? snap.spec.model : snap.modelUsed);
}

_cold void cluster::price_learn(const std::string& model, const cluster::Usage& usage, const double cost)
{
    // the input price implied by the cost (output 5x, the cache 1.25x / 2x / 0.1x): kept as a weighted mean over the turns
    if (model.empty() || cost <= 0.0 || list_price_(model)) return; // a listed model: its price is known
    const double write5m = static_cast<double>(std::max<std::int64_t>(0, usage.cacheCreation - usage.cacheCreation1h));
    const double units = static_cast<double>(usage.input) + write5m * 1.25 + static_cast<double>(usage.cacheCreation1h) * 2.0 + static_cast<double>(usage.cacheRead) * 0.1
        + static_cast<double>(usage.output) * 5.0;
    if (units <= 0.0) return;
    const double input = cost / units * 1000000.0;
    if (input < 0.01 || input > 500.0) return; // not a price (a cost of several turns at once, a rounding)
    std::lock_guard<std::mutex> lock(prices_mutex_());
    cluster::Json learned = cluster::read_json(prices_file_()).value_or(cluster::Json::object());
    if (!learned.is_object()) learned = cluster::Json::object();
    const double weight = learned[model].is_object() ? learned[model].value("weight", 0.0) : 0.0;
    const double known = learned[model].is_object() ? learned[model].value("input", 0.0) : 0.0;
    const double total = weight + units;
    learned[model] = {{"input", (known * weight + input * units) / total}, {"weight", std::min(total, 1e9)}, {"at", cluster::now()}};
    cluster::write_json(prices_file_(), learned);
}

_cold double cluster::resumed_baseline(const double told, const double kept, const double estimate)
{
    const bool again = kept > 0.0 && told >= kept; // the total of before may be in this one
    if (estimate < 0.0) return again ? kept : 0.0;
    // far above what the turn can have cost: it holds the conversation too (what was kept, when it explains the rest)
    if (told > 10.0 * estimate + 2.0) return again && told - kept <= 10.0 * estimate + 2.0 ? kept : told - estimate;
    return again && std::abs(told - kept - estimate) < std::abs(told - estimate) ? kept : 0.0;
}

_cold double cluster::repaired_cost(const double total, const double ledger, const double excess) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    // repaired once: what is left is under the ledger plus half the excess, never taken off again
    return excess > 0.0 && total >= ledger + excess / 2.0 ? std::max(ledger, total - excess) : total;
}

_cold std::string cluster::vendor_of_model(const std::string& model)
{
    if (model.empty() || model == "<synthetic>") return "";
    return model.starts_with("claude") ? "anthropic" : "other";
}

_cold std::string cluster::usage_detail(const cluster::Usage& usage)
{
    std::string text = "in " + cluster::human_tokens(usage.input) + " · cache w " + cluster::human_tokens(usage.cacheCreation)
        + (usage.cacheCreation1h > 0 && usage.cacheCreation1h == usage.cacheCreation ? " (1h)" : usage.cacheCreation1h > 0 ? " (" + cluster::human_tokens(usage.cacheCreation1h) + " 1h)" : "")
        + " · cache r " + cluster::human_tokens(usage.cacheRead) + " · out " + cluster::human_tokens(usage.output);
    if (usage.thinking > 0) text += " · think " + cluster::human_tokens(usage.thinking);
    return text;
}

_cold std::pair<std::string, std::string> cluster::usage_detail2(const cluster::Usage& usage)
{
    const std::string first = "in " + cluster::human_tokens(usage.input) + " · cache w " + cluster::human_tokens(usage.cacheCreation)
        + (usage.cacheCreation1h > 0 && usage.cacheCreation1h == usage.cacheCreation ? " (1h)" : usage.cacheCreation1h > 0 ? " (" + cluster::human_tokens(usage.cacheCreation1h) + " 1h)" : "");
    std::string second = "cache r " + cluster::human_tokens(usage.cacheRead) + " · out " + cluster::human_tokens(usage.output);
    if (usage.thinking > 0) second += " · think " + cluster::human_tokens(usage.thinking);
    return {first, second};
}

_cold std::string cluster::day_of(const std::int64_t time)
{
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm local{};
    ::localtime_r(&t, &local);
    std::array<char, 16> text{};
    std::strftime(text.data(), text.size(), "%Y-%m-%d", &local);
    return text.data();
}

/* codex */
_cold std::filesystem::path cluster::codex_rollout(const std::filesystem::path& home, const std::string& thread)
{
    std::filesystem::path found;
    std::filesystem::file_time_type newest{};
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(home / "sessions", std::filesystem::directory_options::skip_permission_denied, error), end;
        !error && it != end; it.increment(error)) {
        const std::string name = it->path().filename().string();
        if (!name.starts_with("rollout-") || !name.ends_with(".jsonl") || name.find(thread) == std::string::npos) continue;
        std::error_code ignored;
        const std::filesystem::file_time_type time = it->last_write_time(ignored);
        if (found.empty() || time > newest) {
            found = it->path();
            newest = time;
        }
    }
    return found;
}

_cold std::optional<cluster::CodexReport> cluster::codex_report(const std::string& lines)
{
    // the last token_count of each kind: its info (context, window) and its rate limits (windows by their length in minutes)
    cluster::CodexReport report;
    bool context = false;
    bool limits = false;
    for (std::size_t end = lines.size(); end > 0 && (!context || !limits);) {
        const std::size_t before = lines.rfind('\n', end - 1);
        const std::size_t start = before == std::string::npos ? 0 : before + 1;
        const std::string line = lines.substr(start, end - start);
        end = before == std::string::npos ? 0 : before;
        if (line.find("\"token_count\"") == std::string::npos) continue;
        const cluster::Json event = cluster::json_parse(line, nullptr, false);
        if (!event.is_object() || !event.contains("payload") || !event["payload"].is_object()) continue;
        const cluster::Json& payload = event["payload"];
        const cluster::Json info = payload.value("info", cluster::Json());
        if (!context && info.is_object()) {
            const cluster::Json last = info.value("last_token_usage", cluster::Json());
            if (last.is_object() && last.contains("total_tokens") && last["total_tokens"].is_number()) report.contextUsed = last["total_tokens"].get<std::int64_t>();
            if (info.contains("model_context_window") && info["model_context_window"].is_number()) report.window = info["model_context_window"].get<std::int64_t>();
            if (const cluster::Json sum = info.value("total_token_usage", cluster::Json()); sum.is_object()) {
                const std::function<std::int64_t(const char*)> count = [&sum](const char* name) {
                    return sum.contains(name) && sum[name].is_number_integer() ? sum[name].get<std::int64_t>() : std::int64_t{0};
                };
                report.total = cluster::Usage{count("input_tokens"), count("output_tokens"), count("cached_input_tokens"), count("cache_write_input_tokens"),
                    0, count("reasoning_output_tokens")};
            }
            context = true;
        }
        const cluster::Json rates = payload.value("rate_limits", cluster::Json());
        if (!limits && rates.is_object()) {
            for (const char* key: {"primary", "secondary"}) {
                const cluster::Json window = rates.value(key, cluster::Json());
                if (!window.is_object() || !window.contains("used_percent") || !window["used_percent"].is_number()) continue;
                const std::int64_t minutes = window.contains("window_minutes") && window["window_minutes"].is_number() ? window["window_minutes"].get<std::int64_t>() : 0;
                const std::int64_t reset = window.contains("resets_at") && window["resets_at"].is_number() ? window["resets_at"].get<std::int64_t>() : 0;
                const double used = window["used_percent"].get<double>() / 100.0;
                if (minutes == 300) {
                    report.limit5h = used;
                    report.reset5h = reset;
                } else if (minutes == 10080) {
                    report.limit7d = used;
                    report.reset7d = reset;
                }
            }
            limits = true;
        }
    }
    return context || limits ? std::optional<cluster::CodexReport>(report) : std::nullopt;
}

/* the account */
_cold std::optional<cluster::Json> cluster::account_usage(void)
{
    if (cluster::demo_enabled()) return std::nullopt; // the demo touches no real login, no real account
    const char* test = std::getenv("XCLUSTER_ACCOUNT_URL");
    const std::string url = test != nullptr ? test : "";
    // the token of Claude Code (~/.claude/.credentials.json, the user's own file): given to its endpoint only, by a
    // header file (never on a command line), removed at once; expired: nothing (claude refreshes it when it runs)
    const std::optional<cluster::Json> credentials = cluster::read_json(cluster::expand_home("~/.claude/.credentials.json"));
    if (!credentials || !credentials->is_object() || !credentials->contains("claudeAiOauth") || !(*credentials)["claudeAiOauth"].is_object()) return std::nullopt;
    const cluster::Json& oauth = (*credentials)["claudeAiOauth"];
    // a file of another tool (a change of Claude Code): a field of another kind is no token, no date (value() throws on it, in the middle of the thread that reads the account)
    const std::string token = oauth.contains("accessToken") && oauth["accessToken"].is_string() ? oauth["accessToken"].get<std::string>() : std::string();
    const std::int64_t expires = count_of_(oauth, "expiresAt");
    if (token.empty() || token.size() > 4096 || (expires > 0 && expires / 1000 < cluster::now())) return std::nullopt;
    for (const char c: token)
        if (c < 0x21 || c > 0x7e) return std::nullopt; // a header: printable ASCII only
    const std::string target = url.starts_with("http://127.0.0.1:") ? url : ACCOUNT_URL; // a test endpoint on this computer only, else the real one
    static std::atomic<int> counter{0};
    // the header file a read cut short left behind (it holds the token): removed once no read can still use it
    std::error_code walk;
    for (std::filesystem::directory_iterator it(cluster::data_dir(), walk), end; !walk && it != end; it.increment(walk)) {
        std::error_code error;
        if (it->path().filename().string().starts_with("account-auth-")
            && std::filesystem::last_write_time(it->path(), error) < std::filesystem::file_time_type::clock::now() - std::chrono::minutes(2) && !error)
            std::filesystem::remove(it->path(), error);
    }
    const std::filesystem::path headers = cluster::data_dir() / ("account-auth-" + std::to_string(::getpid()) + "-" + std::to_string(++counter) + ".txt");
    {
        // made readable by this user only from its first byte (never the umask of the moment)
        const int fd = ::open(headers.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd < 0) return std::nullopt;
        const std::string line = "Authorization: Bearer " + token + "\n";
        const bool written = ::write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size());
        ::close(fd);
        if (!written) {
            std::error_code gone;
            std::filesystem::remove(headers, gone);
            return std::nullopt;
        }
    }
    const cluster::Captured got = cluster::capture({"curl", "-s", "-m", "15", "-H", "@" + headers.string(), "-H", "anthropic-beta: oauth-2025-04-20",
        "-H", "User-Agent: xcluster/" CLUSTER_VERSION, "-H", "Accept: application/json", target}, "", 20);
    std::error_code ignored;
    std::filesystem::remove(headers, ignored);
    if (got.code != 0 || got.out.empty()) return std::nullopt;
    const cluster::Json json = cluster::json_parse(got.out, nullptr, false);
    if (!json.is_object() || !json.contains("five_hour")) return std::nullopt;
    return std::optional<cluster::Json>(std::in_place, json); // a const Json converts two ways with libstdc++ 16
}

_cold static cluster::Json oauth_account_(void)
{
    // the login of Claude Code, read at each call: CLAUDE_CONFIG_DIR moves its file with it
    const char* folder = std::getenv("CLAUDE_CONFIG_DIR");
    std::optional<cluster::Json> state;
    if (folder != nullptr && *folder != '\0') state = cluster::read_json(cluster::expand_home(folder) / ".claude.json");
    if (!state) state = cluster::read_json(cluster::expand_home("~/.claude.json"));
    if (!state || !state->is_object() || !state->contains("oauthAccount") || !(*state)["oauthAccount"].is_object()) return cluster::Json::object();
    return (*state)["oauthAccount"];
}

_cold std::string cluster::account_key(void)
{
    const cluster::Json account = oauth_account_();
    const std::function<std::string(const char*)> text = [&account](const char* key) -> std::string {
        return account.contains(key) && account[key].is_string() ? account[key].get<std::string>() : std::string();
    };
    const std::string id = text("accountUuid");
    return id.empty() ? std::string() : id + "/" + text("organizationUuid");
}

_cold std::pair<std::string, std::string> cluster::account_active(void)
{
    // the account Claude Code is logged in with: a switch (claude /login with another one) changes its id
    const cluster::Json account = oauth_account_();
    if (account.empty()) return {};
    const std::function<std::string(const char*)> text = [&account](const char* key) -> std::string {
        return account.contains(key) && account[key].is_string() ? account[key].get<std::string>() : std::string();
    };
    std::string name = text("displayName");
    if (name.empty()) name = text("organizationName");
    if (!text("planDisplayName").empty()) name += (name.empty() ? "" : " · ") + text("planDisplayName");
    return {text("accountUuid"), name};
}

_cold cluster::Json cluster::account_login(void)
{
    const std::pair<std::string, std::string> active = cluster::account_active();
    const char* key = std::getenv("ANTHROPIC_API_KEY");
    const std::string auth = !active.first.empty() ? "subscription" : key != nullptr && *key != '\0' ? "api key" : "none";
    return {{"logged_in", !active.first.empty()}, {"auth", auth}, {"account", active.first}, {"name", active.second}};
}

_cold static std::string text_of_(const cluster::Json& object, const char* key)
{
    return object.is_object() && object.contains(key) && object[key].is_string() ? object[key].get<std::string>() : std::string();
}

_cold static std::filesystem::path account_cache_(void)
{
    // one copy for the user (every instance, every core): the cache folder, not the data of an instance
    const char* cache = std::getenv("XDG_CACHE_HOME");
    const std::filesystem::path root = cache != nullptr && cache[0] == '/' ? std::filesystem::path(cache) : cluster::expand_home("~/.cache");
    return root / "xcluster" / (std::getenv("XCLUSTER_ACCOUNT_URL") != nullptr ? "account-usage-test.json" : "account-usage.json");
}

_cold std::optional<cluster::Json> cluster::account_usage_shared(const int maxAge, std::int64_t* at)
{
    if (cluster::demo_enabled()) return std::nullopt;
    const std::filesystem::path path = account_cache_();
    const std::function<std::optional<cluster::Json>()> read = [&path]() -> std::optional<cluster::Json> {
        const std::optional<cluster::Json> copy = cluster::read_json(path);
        return copy && copy->is_object() ? copy : std::nullopt;
    };
    // the copy of another account than the one logged in now (a switch): never given, asked again at once
    const std::pair<std::string, std::string> active = cluster::account_active();
    const std::string login = cluster::account_key();
    const std::function<bool(const std::optional<cluster::Json>&)> other = [&active, &login](const std::optional<cluster::Json>& copy) {
        if (!copy || active.first.empty()) return false;
        if (!text_of_(*copy, "key").empty() && text_of_(*copy, "key") != login) return true; // the same account in another organization
        return !text_of_(*copy, "account").empty() && text_of_(*copy, "account") != active.first;
    };
    const std::function<std::optional<cluster::Json>(const std::optional<cluster::Json>&)> answer = [at, &other](const std::optional<cluster::Json>& copy) -> std::optional<cluster::Json> {
        if (!copy || other(copy) || !copy->contains("usage") || !(*copy)["usage"].is_object()) return std::nullopt;
        if (at != nullptr) *at = count_of_(*copy, "at");
        cluster::Json usage = (*copy)["usage"];
        usage["xcluster_account"] = text_of_(*copy, "account_name");
        usage["xcluster_account_id"] = text_of_(*copy, "account");
        return usage;
    };
    // a failed read counts too (tried): the account asked again only once maxAge has passed, never at every tick
    const std::function<bool(const std::optional<cluster::Json>&)> fresh = [maxAge, &other](const std::optional<cluster::Json>& copy) {
        return copy && !other(copy) && cluster::now() - std::max(count_of_(*copy, "at"), count_of_(*copy, "tried")) < maxAge;
    };
    std::optional<cluster::Json> copy = read();
    if (fresh(copy)) return answer(copy);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::filesystem::path lockPath = path.string() + ".lock";
    // held as long as this read of the account, whatever ends it: an exception must not keep the other cores of the user waiting for good
    struct Lock {
        const int fd;
        ~Lock()
        {
            if (this->fd >= 0) ::close(this->fd); // its flock with it
        }
    };
    const Lock lock{::open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600)};
    if (lock.fd < 0 || ::flock(lock.fd, LOCK_EX | LOCK_NB) != 0) return answer(copy); // another core reads the account now: its copy at the next tick
    copy = read(); // written meanwhile by the core that held the lock
    if (!fresh(copy)) {
        cluster::Json next = copy && !other(copy) ? *copy : cluster::Json::object(); // another account: nothing of it kept
        next["tried"] = cluster::now();
        if (!active.first.empty()) {
            next["account"] = active.first;
            next["account_name"] = active.second;
            next["key"] = login;
        }
        if (const std::optional<cluster::Json> json = cluster::account_usage()) {
            next["usage"] = *json;
            next["at"] = cluster::now();
        }
        try {
            cluster::write_json(path, next);
            ::chmod(path.c_str(), S_IRUSR | S_IWUSR);
        } catch (const utils::exception::IException&) {} // not kept: this core asks again past maxAge
        copy = next;
    }
    return answer(copy);
}

/* the transcripts of Claude Code */
_cold cluster::Transcripts::Transcripts(const std::vector<std::string>& roots, const std::filesystem::path& cache)
    : _cache(cache)
{
    std::string home = cluster::expand_home("~").lexically_normal().string();
    while (home.size() > 1 && home.back() == '/')
        home.pop_back();
    for (const std::string& root: roots) {
        if (cluster::trim(root).empty()) continue;
        const std::filesystem::path path = cluster::expand_home(cluster::trim(root));
        if (path.string() == home || path.string().starts_with(home + "/")) this->_roots.push_back(path); // the user's own files only
    }
}

_cold void cluster::Transcripts::load_(void)
{
    this->_loaded = true;
    const std::optional<cluster::Json> saved = cluster::read_json(this->_cache);
    // a cache of before the hours, or that kept its ids too short (old messages copied counted twice): everything read again (once)
    if (!saved || !saved->is_object() || !saved->contains("hours") || saved->value("seen_days", 0) < SEEN_DAYS) return;
    const std::int64_t oldest = cluster::now() - 8 * 86400;
    // the objects iterated held by name (items() on a temporary: a reference to nothing)
    const cluster::Json files = saved->value("files", cluster::Json::object());
    for (const auto &[path, item]: files.items()) {
        if (!item.is_object()) continue;
        File& file = this->_files[path];
        file.size = item.value("size", std::uintmax_t{0});
        file.offset = item.value("offset", std::uintmax_t{0});
        const cluster::Json days = item.value("days", cluster::Json::object());
        for (const auto &[day, models]: days.items())
            for (const auto &[model, sums]: models.items())
                file.days[day][model] = sum_of_(sums);
        const cluster::Json hours = item.value("hours", cluster::Json::object());
        for (const auto &[hour, models]: hours.items()) {
            const std::int64_t at = std::strtoll(hour.c_str(), nullptr, 10);
            if (at < oldest || !models.is_object()) continue;
            for (const auto &[model, sums]: models.items())
                file.hours[at][model] = sum_of_(sums);
        }
    }
    const cluster::Json recent = saved->value("recent", cluster::Json::object());
    for (const auto &[key, day]: recent.items())
        if (day.is_string()) this->_recent[key] = day.get<std::string>();
}

_cold void cluster::Transcripts::save_(void) const
{
    const std::int64_t oldest = cluster::now() - 8 * 86400;
    cluster::Json files = cluster::Json::object();
    for (const auto &[path, file]: this->_files) {
        cluster::Json days = cluster::Json::object();
        for (const auto &[day, models]: file.days)
            for (const auto &[model, sum]: models)
                sum_json_(days[day][model], sum);
        cluster::Json hours = cluster::Json::object();
        for (const auto &[hour, models]: file.hours)
            if (hour >= oldest)
                for (const auto &[model, sum]: models)
                    sum_json_(hours[std::to_string(hour)][model], sum);
        files[path] = {{"size", file.size}, {"offset", file.offset}, {"days", days}, {"hours", hours}};
    }
    cluster::write_json(this->_cache, {{"files", files}, {"recent", this->_recent}, {"scanned", this->_scanned}, {"hours", true}, {"seen_days", SEEN_DAYS}});
}

_cold void cluster::Transcripts::read_(const std::filesystem::path& path, File& file, std::map<std::string, std::string>& recent)
{
    // the lines after the offset: the answers of the model with their usage, once each (a message streamed is written
    // once per block of its content, with the same usage); a last line without its end: read next time
    std::ifstream in(path, std::ios::binary);
    if (!in) return;
    in.seekg(static_cast<std::streamoff>(file.offset));
    std::string line;
    std::uintmax_t at = file.offset;
    while (std::getline(in, line)) {
        if (in.eof() && !line.empty() && in.peek() == std::char_traits<char>::eof()) { // the last line, maybe cut: next time
            std::ifstream check(path, std::ios::binary | std::ios::ate);
            const std::uintmax_t end = static_cast<std::uintmax_t>(check.tellg());
            if (end > 0 && at + line.size() >= end) break;
        }
        at += line.size() + 1;
        file.offset = at; // up to here whatever comes next: a line never counted twice
        if (line.find("\"usage\"") == std::string::npos || line.find("\"assistant\"") == std::string::npos) continue;
        try { // a line of another shape (a file of another tool): that line skipped, the numbers of every other one kept
            const cluster::Json json = cluster::json_parse(line, nullptr, false);
            if (!json.is_object() || json.value("type", std::string()) != "assistant" || !json.contains("message") || !json["message"].is_object()) continue;
            const cluster::Json& message = json["message"];
            if (!message.contains("usage") || !message["usage"].is_object()) continue;
            const std::string model = message.value("model", std::string());
            if (cluster::vendor_of_model(model).empty()) continue;
            const std::string key = message.value("id", std::string()) + "|" + json.value("requestId", std::string());
            const std::int64_t time = cluster::iso_time(json.value("timestamp", std::string()));
            const std::string day = cluster::day_of(time > 0 ? time : cluster::now());
            if (key != "|" && recent.contains(key)) continue;
            recent[key] = day;
            const cluster::Usage usage = usage_of_(message["usage"]);
            // that price goes by request: only here are the requests apart (a finished turn of the ledger keeps the price Claude Code told)
            const bool wide = model.starts_with("claude-haiku-5-5") && usage.input + usage.cacheRead + usage.cacheCreation > 100000;
            const std::string priced = wide ? model + LONG_PROMPT : model;
            cluster::UsageSum one;
            one.input = usage.input;
            one.cacheWrite = usage.cacheCreation;
            one.cacheWrite1h = usage.cacheCreation1h;
            one.cacheRead = usage.cacheRead;
            one.output = usage.output;
            one.thinking = usage.thinking;
            one.tokens = usage.input + usage.cacheCreation + usage.output;
            one.cache = usage.cacheRead;
            one.turns = 1;
            cluster::add_usage(file.days[day][priced], one);
            if (time > 0 && time > cluster::now() - 8 * 86400) cluster::add_usage(file.hours[time / 60 * 60][priced], one); // the windows of the account
        } catch (const cluster::Json::exception& e) {
            cluster::debug("usage", path.string() + ": a line skipped: " + e.what());
        }
    }
}

_cold void cluster::Transcripts::scan(const std::atomic<bool>& stop)
{
    // the files listed first: nothing grown, gone or too old, nothing copied (what is known is large). Else a snapshot of it, the
    // files read without the lock (seconds the first time: the panels never wait), merged under it at the end
    std::vector<std::pair<std::filesystem::path, std::uintmax_t>> found;
    bool whole = true; // every folder walked to its end
    for (const std::filesystem::path& root: this->_roots) {
        std::error_code walk; // of the walk itself: its error alone ends it, not the one of a file in it (a dangling link)
        if (!std::filesystem::is_directory(root, walk)) continue;
        for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, walk), end; it != end && !stop; it.increment(walk)) {
            const std::filesystem::directory_entry& entry = *it;
            std::error_code error;
            if (!entry.is_regular_file(error) || entry.path().extension() != ".jsonl") continue;
            const std::uintmax_t size = entry.file_size(error);
            if (!error) found.emplace_back(entry.path(), size); // else gone meanwhile
        }
        if (walk) whole = false;
    }
    if (stop) return;
    const std::string old = cluster::day_of(cluster::now() - SEEN_DAYS * std::int64_t{24 * 3600});
    std::map<std::string, File> files;
    std::map<std::string, std::string> recent;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_loaded) this->load_();
        const bool grown = std::any_of(found.begin(), found.end(), [this](const std::pair<std::filesystem::path, std::uintmax_t>& f) {
            auto it = this->_files.find(f.first.string());
            return it == this->_files.end() || f.second != it->second.size || f.second != it->second.offset;
        });
        const bool expired = std::any_of(this->_recent.begin(), this->_recent.end(), [&old](const std::pair<const std::string, std::string>& r) {return r.second < old;});
        if (!grown && !expired && (!whole || found.size() == this->_files.size())) {
            this->_scanned = cluster::now();
            return;
        }
        files = this->_files;
        recent = this->_recent;
    }
    bool changed = false;
    std::set<std::string> seen;
    for (const auto &[at, size]: found) {
        if (stop) return;
        const std::string path = at.string();
        seen.insert(path);
        File& file = files[path];
        if (size < file.offset) file = File(); // written again from its start: read again
        if (size == file.size && size == file.offset) continue;
        file.size = size;
        changed = true;
        try { // what it could not read waits for the next scan: never the numbers of the others lost for it
            cluster::Transcripts::read_(at, file, recent);
        } catch (const std::exception& e) {
            cluster::debug("usage", path + " not read: " + e.what());
        }
    }
    for (auto it = files.begin(); it != files.end() && whole;) { // a transcript gone: its numbers too (not seen after a walk cut short: not gone)
        if (seen.contains(it->first)) ++it;
        else {
            it = files.erase(it);
            changed = true;
        }
    }
    for (auto it = recent.begin(); it != recent.end();) {
        if (it->second < old) {
            it = recent.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_files = std::move(files);
    this->_recent = std::move(recent);
    this->_scanned = cluster::now();
    if (changed) this->save_();
}

_cold std::map<std::string, std::map<std::string, cluster::UsageSum>> cluster::Transcripts::days(void) const
{
    std::map<std::string, std::map<std::string, cluster::UsageSum>> all;
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (const auto &[path, file]: this->_files)
        for (const auto &[day, models]: file.days)
            for (const auto &[model, sum]: models) {
                cluster::UsageSum& to = all[day][model];
                to.input += sum.input;
                to.cacheWrite += sum.cacheWrite;
                to.cacheWrite1h += sum.cacheWrite1h;
                to.cacheRead += sum.cacheRead;
                to.output += sum.output;
                to.thinking += sum.thinking;
                to.tokens += sum.tokens;
                to.cache += sum.cache;
                to.turns += sum.turns;
                to.counted += cluster::counted_tokens(sum, model); // the stored sums have the tokens only
            }
    return all;
}

_cold std::map<std::string, cluster::UsageSum> cluster::Transcripts::since(const std::int64_t from) const
{
    std::map<std::string, cluster::UsageSum> all;
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (const auto &[path, file]: this->_files)
        for (auto it = file.hours.lower_bound((from + 59) / 60 * 60); it != file.hours.end(); ++it) // nothing from before it
            for (const auto &[model, sum]: it->second) {
                cluster::add_usage(all[model], sum);
                all[model].counted += cluster::counted_tokens(sum, model); // the stored sums have the tokens only
            }
    return all;
}

_cold std::vector<cluster::Transcripts::Part> cluster::Transcripts::apart(const std::function<std::size_t(const std::string&)>& classOf,
    const std::size_t classes, const std::string& today, const std::string& week, const std::vector<std::int64_t>& starts) const
{
    std::vector<cluster::Transcripts::Part> parts(classes);
    for (cluster::Transcripts::Part& part: parts)
        part.since.resize(starts.size());
    const std::int64_t first = starts.empty() ? cluster::now() : *std::min_element(starts.begin(), starts.end());
    const std::function<void(std::map<std::string, cluster::UsageSum>&, const std::string&, const cluster::UsageSum&)> add =
        [](std::map<std::string, cluster::UsageSum>& to, const std::string& model, const cluster::UsageSum& sum) {
            cluster::add_usage(to[model], sum);
            to[model].counted += cluster::counted_tokens(sum, model); // the stored sums have the tokens only
        };
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (const auto &[path, file]: this->_files) {
        const std::size_t of = classOf(path);
        if (of >= classes) continue;
        cluster::Transcripts::Part& part = parts[of];
        for (const auto &[day, models]: file.days)
            for (const auto &[model, sum]: models) {
                add(part.total, model, sum);
                if (day >= week) add(part.week, model, sum);
                if (day == today) add(part.today, model, sum);
            }
        for (auto it = file.hours.lower_bound((first + 59) / 60 * 60); it != file.hours.end(); ++it)
            for (const auto &[model, sum]: it->second) {
                part.minutes[it->first][model] += cluster::counted_tokens(sum, model);
                for (std::size_t i = 0; i < starts.size(); ++i)
                    if (it->first >= (starts[i] + 59) / 60 * 60) add(part.since[i], model, sum);
            }
    }
    return parts;
}

_cold bool cluster::Transcripts::any(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return std::any_of(this->_files.begin(), this->_files.end(), [](const std::pair<const std::string, File>& item) {return !item.second.days.empty();});
}
