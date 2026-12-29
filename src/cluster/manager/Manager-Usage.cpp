/**************************************************************\
Edition:
##  @date 11/10/2026 by @author Tsukini

File Name:
##  @file Manager-Usage.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_type
#include "cluster/app/Supervisor.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/base/Shared.hpp"
#include "cluster/base/Tools.hpp"
#define _Exception
#define _Attribute
#include "cluster/agent/Auth.hpp"
#include <functional>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <ctime>
#include <set>
#include <map>

/* tools */
_cold static std::filesystem::path usage_file_(void)
{
    return cluster::data_dir() / "usage.jsonl";
}

_cold static std::filesystem::path limits_file_(void)
{
    return cluster::data_dir() / "limits.json";
}

_cold static std::filesystem::path shares_file_(void)
{
    // one history for every xcluster of this user, as the copy of the account: the same login, the same windows
    const char* cache = std::getenv("XDG_CACHE_HOME");
    const std::filesystem::path root = cache != nullptr && cache[0] == '/' ? std::filesystem::path(cache) : cluster::expand_home("~/.cache");
    return root / "xcluster" / (std::getenv("XCLUSTER_ACCOUNT_URL") != nullptr ? "usage-shares-test.json" : "usage-shares.json");
}

_cold static std::map<std::string, cluster::ShareWindow> shares_of_(const cluster::Json& file, const std::string& login)
{
    std::map<std::string, cluster::ShareWindow> shares;
    const cluster::Json accounts = file.value("accounts", cluster::Json::object());
    const cluster::Json windows = accounts.is_object() ? accounts.value(login, cluster::Json::object()) : cluster::Json::object();
    if (!windows.is_object()) return shares;
    for (const auto &[name, window]: windows.items())
        shares[name] = cluster::share_window(window);
    return shares;
}

_cold static std::int64_t midnight_(const std::int64_t now)
{
    // the start of the local day
    const std::time_t t = static_cast<std::time_t>(now);
    std::tm tm{};
    ::localtime_r(&t, &tm);
    tm.tm_hour = 0;
    tm.tm_min = 0;
    tm.tm_sec = 0;
    return static_cast<std::int64_t>(std::mktime(&tm));
}

_cold static std::string date_(const std::int64_t time, const char* format)
{
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm tm{};
    ::localtime_r(&t, &tm);
    std::ostringstream out;
    out << std::put_time(&tm, format);
    return out.str();
}

// a record of the ledger as a sum, weighed by the price of its model
_cold static cluster::UsageSum sum_of_(const cluster::UsageRecord& r)
{
    cluster::UsageSum s{};
    s.tokens = r.tokens;
    s.cache = r.cache;
    s.turns = 1;
    s.input = r.input;
    s.cacheWrite = r.cacheWrite;
    s.cacheWrite1h = r.cacheWrite1h;
    s.cacheRead = r.cacheRead;
    s.output = r.output;
    s.thinking = r.thinking;
    s.cost = r.costKnown ? r.cost : 0.0;
    s.costKnown = r.costKnown;
    cluster::UsageSum kinds = s;
    if (r.input + r.cacheWrite + r.cacheRead + r.output == 0) kinds.input = r.tokens; // a record of before: no kinds
    s.counted = cluster::counted_tokens(kinds, r.model);
    return s;
}

_cold static void add_sums_(cluster::UsageSum& to, const cluster::UsageSum& from)
{
    // every count and cost of one sum in another
    cluster::add_usage(to, from);
    to.cost += from.cost;
    to.costKnown = to.costKnown && from.costKnown;
}

_cold static cluster::UsageSum priced_(const cluster::Config& config, const std::string& model, cluster::UsageSum sum)
{
    // a sum of the transcripts with its cost by the price of its model (none: unknown)
    const std::optional<double> cost = cluster::cost_of(config, model, {sum.input, sum.output, sum.cacheRead, sum.cacheWrite, sum.cacheWrite1h, sum.thinking});
    sum.cost = cost.value_or(0.0);
    sum.costKnown = cost.has_value();
    return sum;
}

_cold static std::string sum_text_(const cluster::UsageSum& sum)
{
    // "1.2M tok · $3.21"; a cost partly unknown (a model without a price): "+?"; none known: "cost ?"
    if (sum.tokens + sum.cache == 0) return "-";
    const std::string tokens = cluster::human_tokens(sum.tokens) + " tok";
    if (sum.costKnown) return tokens + " · " + cluster::human_cost(sum.cost);
    return tokens + (sum.cost > 0.0 ? " · " + cluster::human_cost(sum.cost) + " +?" : " · cost ?");
}

_cold static cluster::Json sum_json_(const cluster::UsageSum& sum, const bool answers)
{
    // h: the transcripts know the answers of the model (several in one turn), only the ledger knows turns: each under its own name
    const char* count = answers ? "answers" : "turns";
    if (sum.input + sum.cacheWrite + sum.cacheRead + sum.output > 0)
        return {{"tokens", sum.tokens}, {"cache_read", sum.cache}, {"cost_usd", sum.costKnown || sum.cost > 0.0 ? cluster::Json(sum.cost) : cluster::Json("unknown")},
            {"cost_partial", !sum.costKnown}, {count, sum.turns}, {"input", sum.input}, {"cache_write", sum.cacheWrite}, {"cache_write_1h", sum.cacheWrite1h},
            {"output", sum.output}, {"thinking", sum.thinking}};
    return {{"tokens", sum.tokens}, {"cache_read", sum.cache}, {"cost_usd", sum.cost}, {"cost_complete", sum.costKnown}, {count, sum.turns}};
}

_cold static std::string left_text_(const double used, const std::int64_t reset, const char* format)
{
    // what is left of a window and when it is reset
    const std::string left = cluster::limit_label(std::max(0.0, 100.0 - used * 100.0));
    const std::string coming = cluster::left_time(reset);
    const std::string over = used > 1.0 ? " (over by " + cluster::limit_label((used - 1.0) * 100.0) + ")" : std::string(); // h: past its limit (the extra usage paid apart)
    return left + over + (reset > 0 ? " · " + date_(reset, format) : std::string()) + (coming.empty() ? "" : " (" + coming + ")");
}

_cold static cluster::UsageRecord record_of_(const cluster::Json& json)
{
    // a line of a ledger (usage.jsonl), its parts and tools apart
    cluster::UsageRecord record = {json.value("time", std::int64_t{0}), json.value("vendor", std::string()), json.value("model", std::string()), json.value("session", std::string()),
        json.value("tokens", std::int64_t{0}), json.value("cache", std::int64_t{0}), json.value("cost", 0.0), json.value("cost_known", true),
        json.value("input", std::int64_t{0}), json.value("cache_write", std::int64_t{0}), json.value("cache_write_1h", std::int64_t{0}), json.value("cache_read", std::int64_t{0}),
        json.value("output", std::int64_t{0}), json.value("thinking", std::int64_t{0}), json.value("dur_ms", std::int64_t{0}), json.value("origin", std::string()), {}, {}, 0};
    // before 3.21.4 the first turn of a resumed agent counted its whole conversation again: a cost far above what its tokens can
    // cost is read as their price (the file is left as it is)
    if (record.vendor == "anthropic" && record.costKnown && record.cost > 2.0 && record.input + record.output + record.cacheRead + record.cacheWrite > 0) {
        static const cluster::Config prices; // the public list, not [usage.prices]
        const cluster::Usage used{record.input, record.output, record.cacheRead, record.cacheWrite, record.cacheWrite1h, record.thinking};
        if (const std::optional<double> estimate = cluster::cost_of(prices, record.model, used); estimate && record.cost > 5.0 * *estimate + 2.0) record.cost = *estimate;
    }
    if (json.contains("agents") && json["agents"].is_object())
        for (const auto &[model, weighted]: json["agents"].items())
            if (weighted.is_number()) record.agents[model] = weighted.get<double>();
    return record;
}

_cold static std::vector<cluster::UsageRecord> ledger_of_(const std::filesystem::path& data)
{
    // the ledger of another xcluster of this computer (an independent instance, the main one): read again only when its file changed
    struct Read {
        std::filesystem::file_time_type time{};
        std::uintmax_t size = 0;
        std::vector<cluster::UsageRecord> records;
    };
    static std::mutex mutex;
    static std::map<std::filesystem::path, Read> cache;
    const std::filesystem::path file = data / "usage.jsonl";
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) return {};
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);
    const std::lock_guard<std::mutex> lock(mutex);
    if (const auto it = cache.find(file); it != cache.end() && it->second.size == size && it->second.time == time) return it->second.records;
    Read read{time, size, {}};
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_object()) read.records.push_back(record_of_(json));
    }
    cache[file] = read;
    return read.records;
}

/* ledger */
_cold std::vector<cluster::UsageRecord> cluster::Manager::running_(const std::string& vendor) const
{
    // the turns running of a vendor as records of now: not in the ledger yet
    std::vector<cluster::UsageRecord> running;
    for (const cluster::Snapshot& snap: this->listLight(true)) {
        const cluster::Metrics& m = snap.metrics;
        if (m.current.total() <= 0 || this->vendorOf(snap.spec.backend) != vendor) continue;
        const std::optional<double> cost = cluster::running_cost(this->config(), snap);
        cluster::UsageRecord record{};
        record.time = cluster::now();
        record.vendor = vendor;
        record.model = snap.modelUsed.empty() ? snap.spec.model : snap.modelUsed;
        record.session = snap.spec.id;
        record.tokens = m.current.input + m.current.cacheCreation + m.current.output;
        record.cache = m.current.cacheRead;
        record.cost = cost.value_or(0.0);
        record.costKnown = cost.has_value();
        record.input = m.current.input;
        record.cacheWrite = m.current.cacheCreation;
        record.cacheWrite1h = m.current.cacheCreation1h;
        record.cacheRead = m.current.cacheRead;
        record.output = m.current.output;
        record.thinking = m.current.thinking;
        running.push_back(std::move(record));
    }
    return running;
}

_cold void cluster::Manager::loadUsage_(void)
{
    std::ifstream file(usage_file_());
    std::string line;
    std::vector<cluster::UsageRecord> records;
    std::map<std::string, double> excess;

    while (std::getline(file, line)) {
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (!json.is_object()) continue;
        records.push_back(record_of_(json));
        cluster::UsageRecord& record = records.back();
        if (const double told = json.value("cost", 0.0); told > record.cost) excess[record.session] += told - record.cost;
        for (const char* key: {"ctx", "tools"}) {
            const cluster::Json map = json.value(key, cluster::Json::object());
            if (!map.is_object()) continue;
            for (const auto &[name, tokens]: map.items())
                if (tokens.is_number_integer()) (std::string(key) == "ctx" ? record.parts : record.tools)[name] = tokens.get<std::int64_t>();
        }
        record.compacted = json.value("compacted", std::int64_t{0});
        record.account = json.value("account", std::string());
        record.accountName = json.value("account_name", std::string());
        record.type = json.value("type", std::string());
    }
    std::stable_sort(records.begin(), records.end(), [](const cluster::UsageRecord& a, const cluster::UsageRecord& b) {return a.time < b.time;});
    std::map<std::string, cluster::UsageReport> limits;
    std::map<std::string, double> kept;
    cluster::Readings readings;
    std::string login;
    std::map<std::string, std::string> conversations; // a line each: <unix time> <conversation id> <session id>
    {
        std::ifstream in(cluster::data_dir() / "conversations.txt");
        std::int64_t at = 0;
        std::string conversation;
        std::string session;
        while (in >> at >> conversation >> session)
            conversations[conversation] = session;
    }
    if (const std::optional<cluster::Json> saved = cluster::read_json(limits_file_()); saved && saved->is_object()) {
        for (const auto &[vendor, item]: saved->items()) {
            cluster::UsageReport& report = limits[vendor];
            report.limit5h = item.value("limit_5h", -1.0);
            report.limit7d = item.value("limit_7d", -1.0);
            report.reset5h = item.value("reset_5h", std::int64_t{0});
            report.reset7d = item.value("reset_7d", std::int64_t{0});
            report.accountId = item.value("account_id", std::string());
            for (const cluster::Json& w: item.value("windows", cluster::Json::array())) {
                cluster::UsageWindow window;
                window.name = w.value("name", std::string());
                window.used = w.value("used", -1.0);
                window.code = w.value("code", -1.0);
                window.reset = w.value("reset", std::int64_t{0});
                window.at = w.value("at", std::int64_t{0});
                window.usedDollars = w.value("used_dollars", -1.0);
                window.limitDollars = w.value("limit_dollars", -1.0);
                window.locked = w.value("locked", std::string());
                report.windows.push_back(window);
            }
            if (!item.contains("windows")) { // a file of before: its two windows, as old as can be
                if (report.limit5h >= 0.0) report.windows.push_back({"5h", report.limit5h, -1.0, report.reset5h, -1.0, -1.0, "", 0});
                if (report.limit7d >= 0.0) report.windows.push_back({"7d", report.limit7d, -1.0, report.reset7d, -1.0, -1.0, "", 0});
            }
            if (vendor != "anthropic") continue;
            login = item.value("login", std::string());
            const cluster::Json scales = item.value("price_scales", cluster::Json::object()); // a scale of the weights before: measured again
            for (const auto &[name, scale]: scales.items())
                if (scale.is_number()) kept[name] = scale.get<double>();
            const cluster::Json told = item.value("readings", cluster::Json::object());
            for (const auto &[name, list]: told.items())
                for (const cluster::Json& r: list)
                    if (r.is_array() && r.size() == 4 && std::all_of(r.begin(), r.end(), [](const cluster::Json& v) {return v.is_number();}))
                        cluster::reading_add(readings[name], {r[0].get<std::int64_t>(), r[1].get<double>(), r[2].get<std::int64_t>(), r[3].get<double>()});
        }
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_usage = std::move(records);
    this->_limits = std::move(limits);
    this->_scaleKept = std::move(kept);
    this->_readings = std::move(readings);
    this->_login = std::move(login);
    this->_conversations = std::move(conversations);
    this->_costExcess = std::move(excess);
}

_cold void cluster::Manager::repairCost_(cluster::SessionSpec& spec) const
{
    const auto found = this->_costExcess.find(spec.id);
    if (found == this->_costExcess.end()) return;
    double ledger = 0.0;
    for (const cluster::UsageRecord& r: this->_usage)
        if (r.session == spec.id) ledger += r.cost;
    spec.cost = cluster::repaired_cost(spec.cost, ledger, found->second);
}

_cold void cluster::Manager::saveLimits_(void) const
{
    // the lock held; kept over the runs
    cluster::Json saved = cluster::Json::object();
    for (const auto &[vendor, report]: this->_limits) {
        cluster::Json windows = cluster::Json::array();
        for (const cluster::UsageWindow& w: report.windows)
            windows.push_back({{"name", w.name}, {"used", w.used}, {"code", w.code}, {"reset", w.reset}, {"at", w.at}, {"used_dollars", w.usedDollars},
                {"limit_dollars", w.limitDollars}, {"locked", w.locked}});
        saved[vendor] = {{"windows", windows}, {"account_id", report.accountId}};
    }
    if (saved.contains("anthropic")) {
        cluster::Json readings = cluster::Json::object();
        for (const auto &[name, history]: this->_readings)
            for (const cluster::Reading& r: history)
                readings[name].push_back({r.at, r.used, r.reset, r.counted});
        saved["anthropic"]["price_scales"] = this->_scaleKept;
        saved["anthropic"]["readings"] = readings;
    }
    if (!this->_login.empty()) saved["anthropic"]["login"] = this->_login;
    cluster::write_json(limits_file_(), saved);
}

_cold void cluster::Manager::recordUsage_(const std::string& session)
{
    const std::optional<cluster::Snapshot> snap = this->snapshot(session);
    if (!snap) return;
    const cluster::Metrics& m = snap->metrics;
    const std::string vendor = this->vendorOf(snap->spec.backend);
    cluster::UsageRecord record{cluster::now(), vendor, snap->modelUsed.empty() ? snap->spec.model : snap->modelUsed, session,
        m.last.input + m.last.cacheCreation + m.last.output, m.last.cacheRead, m.costKnown ? m.lastCost : 0.0, m.costKnown,
        m.last.input, m.last.cacheCreation, m.last.cacheCreation1h, m.last.cacheRead, m.last.output, m.last.thinking,
        snap->turnSince > 0 ? std::max<std::int64_t>(0, std::int64_t{cluster::now()} * 1000 - snap->turnSince) : 0, snap->turnOrigin, {}, {}, 0};
    // what the turn was for, what filled its context, what its tools brought (the statistics)
    for (const cluster::ContextPart& part: snap->context.parts)
        if (part.kind == "used" && part.tokens > 0) record.parts[part.id] = part.tokens;
    record.tools = snap->turnTools;
    record.compacted = snap->turnCompacted;
    if (record.compacted > 0) { // a free moment: what waits for its restart is taken with the compaction
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_stale.contains(session)) this->_restartIdle.insert(session);
    }
    record.type = cluster::context_type(snap->spec);
    // what its sub-agents used: not in the usage of its turn, part of what it spent of a window
    for (const auto &[model, used]: m.agentsLast)
        record.agents[model] += cluster::weighted_tokens(used, model);
    if (vendor == "anthropic") { // h: the account it ran on (a switch of login: the turns after it on the new one)
        const std::pair<std::string, std::string> account = cluster::account_active();
        record.account = account.first;
        record.accountName = account.second;
    }
    // the price of the model: learned from the cost Claude Code tells (exact for its own table)
    if (vendor == "anthropic" && m.costKnown && m.lastCost > 0.0) cluster::price_learn(record.model, m.last, m.lastCost);

    this->conversationSeen_(snap->spec.claudeId, session);
    std::lock_guard<std::mutex> lock(this->_mutex);
    // the limits its turns told: into the same windows as the account's, the newest read wins; an old one (no event in this turn:
    // the values of hours ago kept by the session) never given again, nor the ones of a turn started on the login before
    const bool login = vendor != "anthropic" || record.time - record.durMs / 1000 >= this->_loginSince;
    if (login && (m.limit5h >= 0.0 || m.limit7d >= 0.0) && m.limitAt > cluster::now() - std::max<std::int64_t>(900, record.durMs / 1000 + 60)) {
        cluster::UsageReport& limits = this->_limits[vendor];
        for (const auto &[window, used, reset]: {std::tuple<std::string, double, std::int64_t>{"5h", m.limit5h, m.reset5h}, {"7d", m.limit7d, m.reset7d}})
            if (used >= 0.0) {
                cluster::window_seen(limits.windows, {window, used, -1.0, reset, -1.0, -1.0, "", m.limitAt});
                // an early reset is seen in one source: the account's answers, a turn's only when those are off or old
                if (vendor != "anthropic") continue;
                // the rises come from one source, the account's answers: a turn's only when those are off, or old and it is not lower
                const auto kept = this->_shares.find(window);
                const bool higher = kept == this->_shares.end() || kept->second.steps.empty() || used >= kept->second.steps.back().used;
                if (!this->config().usage.account || (cluster::now() - limits.accountAt > 900 && higher)) this->shareRead_(window, used, -1.0, reset, m.limitAt);
                cluster::reading_add(this->_readings[window], {m.limitAt, used, reset});
            }
        this->saveLimits_();
        this->_scaleAt = 0; // the % of the token counts follow at the next tick
        for (const auto &[window, used, reset]: {std::tuple<std::string, double, std::int64_t>{"5 h", m.limit5h, m.reset5h}, {"7 d", m.limit7d, m.reset7d}}) {
            const int level = used >= 1.0 ? 100 : used >= 0.95 ? 95 : used >= 0.8 ? 80 : 0;
            int& told = this->_limitLevel[vendor + window];
            if (level <= told) {
                if (level < told) told = level; // reset: told again next time
                continue;
            }
            told = level;
            const std::string when = reset > 0 ? ", reset in " + cluster::human_age(cluster::now() + (cluster::now() - reset)) : std::string();
            cluster::guarded([this, vendor, window, level, when]() {
                (void)this->notify({"limit-" + vendor, vendor + " · " + window + " limit " + (level >= 100 ? "reached" : "close"),
                    std::to_string(level) + " % of the " + window + " window used" + when, level >= 100 ? cluster::Face::Idle : cluster::Face::Waiting, level >= 95, "dialog-warning"}, "limit");
            }).detach();
        }
    }
    if (record.tokens + record.cache == 0) return; // nothing used (an error before the agent answered)
    this->_usage.push_back(record);
    if (vendor == "anthropic") { // inside the windows open now (scaleTick_ counts them again)
        const std::lock_guard<std::mutex> shares(this->_percentMutex);
        for (const cluster::BurnWindow& w: this->_percent.windows)
            if (w.reset > record.time && cluster::window_counts(w.name, record.model)) this->_percent.spent[session][w.name] += cluster::weighted_tokens(m.last, record.model);
        for (const cluster::BurnWindow& w: this->_percent.windows)
            for (const auto &[model, weighted]: record.agents)
                if (w.reset > record.time && cluster::window_counts(w.name, model)) this->_percent.spent[session][w.name] += weighted;
    }
    std::ofstream(usage_file_(), std::ios::app) << cluster::Json{{"time", record.time}, {"vendor", record.vendor}, {"model", record.model},
        {"session", record.session}, {"tokens", record.tokens}, {"cache", record.cache}, {"cost", record.cost}, {"cost_known", record.costKnown},
        {"input", record.input}, {"cache_write", record.cacheWrite}, {"cache_write_1h", record.cacheWrite1h}, {"cache_read", record.cacheRead},
        {"output", record.output}, {"thinking", record.thinking}, {"dur_ms", record.durMs}, {"origin", record.origin}, {"ctx", record.parts}, {"tools", record.tools},
        {"compacted", record.compacted}, {"account", record.account}, {"account_name", record.accountName}, {"type", record.type}, {"agents", record.agents}}.dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
}

/* statistics */
_cold std::vector<cluster::UsageRecord> cluster::Manager::usageLedger(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_usage;
}

_cold void cluster::Manager::statsRecord(const std::string& kind, const cluster::Json& fields)
{
    // one event of the activity (stats.jsonl): a start, a sign of life, a tool, a permission decision, a limit, an error
    if (this->_replica) return;
    cluster::Json line = fields.is_object() ? fields : cluster::Json::object();
    line["t"] = cluster::now();
    line["kind"] = kind;
    std::lock_guard<std::mutex> lock(this->_statsMutex);
    std::ofstream(cluster::data_dir() / "stats.jsonl", std::ios::app) << line.dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
}

_cold std::vector<cluster::Json> cluster::Manager::statsEvents(const std::int64_t since) const
{
    std::lock_guard<std::mutex> lock(this->_statsMutex);
    std::vector<cluster::Json> events;
    std::ifstream file(cluster::data_dir() / "stats.jsonl");
    std::string line;
    while (std::getline(file, line)) {
        cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_object() && json.value("t", std::int64_t{0}) >= since) events.push_back(std::move(json));
    }
    return events;
}

/* reports */
_cold std::string cluster::Manager::vendorOf(const std::string& backend) const
{
    try {
        return this->_auth.resolve(backend).provider.name;
    } catch (const utils::exception::IException&) {
        return "";
    }
}

_cold static cluster::UsageSum sum_from_(const cluster::Json& json)
{
    cluster::UsageSum sum;
    if (!json.is_object()) return sum;
    sum.tokens = json.value("tokens", std::int64_t{0});
    sum.cache = json.value("cache_read", std::int64_t{0});
    sum.turns = json.value("answers", json.value("turns", 0));
    sum.costKnown = json.contains("cost_usd") && json["cost_usd"].is_number();
    sum.cost = sum.costKnown ? json["cost_usd"].get<double>() : 0.0;
    sum.input = json.value("input", std::int64_t{0});
    sum.cacheWrite = json.value("cache_write", std::int64_t{0});
    sum.cacheWrite1h = json.value("cache_write_1h", std::int64_t{0});
    sum.cacheRead = json.value("cache_read", std::int64_t{0});
    sum.output = json.value("output", std::int64_t{0});
    sum.thinking = json.value("thinking", std::int64_t{0});
    return sum;
}

_cold cluster::UsageReport cluster::Manager::usage(const std::string& vendor) const
{
    const std::int64_t now = cluster::now();
    if (this->_replica) { // an interface of the core: its report (asked every 2 s at most: the panels draw often)
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            auto cached = this->_usageCache.find(vendor);
            if (cached != this->_usageCache.end() && now - cached->second.first < 2) return cached->second.second;
        }
        cluster::UsageReport report;
        report.vendor = vendor;
        try {
            const cluster::Json data = this->call({{"cmd", "usage"}, {"vendor", vendor}});
            if (data.is_array() && !data.empty() && data[0].is_object()) {
                const cluster::Json& item = data[0];
                report.today = sum_from_(item.value("today", cluster::Json::object()));
                report.week = sum_from_(item.value("last_7_days", cluster::Json::object()));
                report.total = sum_from_(item.value("lifetime", cluster::Json::object()));
                report.source = item.value("source", std::string());
                report.accountAt = item.value("account_read_at", std::int64_t{0});
                if (item.contains("account") && item["account"].is_string()) report.account = item["account"].get<std::string>();
                std::tm tm{};
                if (std::sscanf(item.value("since", std::string()).c_str(), "%4d-%2d-%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) == 3) {
                    tm.tm_year -= 1900;
                    --tm.tm_mon;
                    tm.tm_isdst = -1;
                    report.since = static_cast<std::int64_t>(std::mktime(&tm));
                }
                if (item.contains("five_hour")) {
                    report.limit5h = item["five_hour"].value("used_percent", 0.0) / 100.0;
                    report.reset5h = item["five_hour"].value("resets_at", std::int64_t{0});
                }
                if (item.contains("seven_day")) {
                    report.limit7d = item["seven_day"].value("used_percent", 0.0) / 100.0;
                    report.reset7d = item["seven_day"].value("resets_at", std::int64_t{0});
                }
                for (const cluster::Json& w: item.value("windows", cluster::Json::array())) {
                    cluster::UsageWindow window;
                    window.name = w.value("name", std::string());
                    window.reset = w.value("resets_at", std::int64_t{0});
                    window.at = w.value("read_at", std::int64_t{0});
                    if (w.contains("used_percent")) window.used = (w.value("used_percent", 0.0) + w.value("overage_percent", 0.0)) / 100.0;
                    if (w.contains("limit_dollars")) {
                        window.usedDollars = w.value("used_dollars", 0.0);
                        window.limitDollars = w.value("limit_dollars", 0.0);
                    }
                    window.locked = w.value("locked", std::string());
                    report.windows.push_back(window);
                }
            }
        } catch (const utils::exception::IException&) {}
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_usageCache[vendor] = {now, report};
        return report;
    }
    const std::int64_t today = midnight_(now);
    const std::int64_t week = now - 7 * 24 * 3600;
    cluster::UsageReport report;

    // the transcripts of Claude Code (every session of this computer): the API's own numbers by day and model
    const bool transcripts = (vendor == "anthropic" || vendor == "other") && this->_transcripts.any();
    if (transcripts) {
        const std::string todayDay = cluster::day_of(now);
        const std::string weekDay = cluster::day_of(now - 6 * 24 * 3600);
        for (const auto &[day, models]: this->_transcripts.days())
            for (const auto &[model, sum]: models) {
                if (cluster::vendor_of_model(model) != vendor) continue;
                const cluster::UsageSum priced = priced_(this->config(), model, sum);
                add_sums_(report.total, priced);
                if (day >= weekDay) add_sums_(report.week, priced);
                if (day == todayDay) add_sums_(report.today, priced);
                if (report.since == 0 || cluster::day_of(report.since) > day) { // the first day
                    std::tm tm{};
                    if (std::sscanf(day.c_str(), "%4d-%2d-%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) == 3) {
                        tm.tm_year -= 1900;
                        --tm.tm_mon;
                        tm.tm_isdst = -1;
                        report.since = static_cast<std::int64_t>(std::mktime(&tm));
                    }
                }
            }
        report.source = "the transcripts of Claude Code (every session of this computer, by the API's numbers)";
    }
    // the ledger alone: the turns running are not in it yet (the transcripts get them as they go)
    const std::vector<cluster::UsageRecord> running = transcripts ? std::vector<cluster::UsageRecord>() : this->running_(vendor);
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto limits = this->_limits.find(vendor);
    if (limits != this->_limits.end()) {
        report.windows = limits->second.windows;
        report.accountAt = limits->second.accountAt;
        report.account = limits->second.account;
        report.accountId = limits->second.accountId;
    }
    report.vendor = vendor;
    if (!transcripts) {
        report.source = "the ledger of xcluster (its own sessions)";
        const std::function<void(const cluster::UsageRecord&)> count = [&report, week, today](const cluster::UsageRecord& record) {
            if (report.since == 0) report.since = record.time;
            const cluster::UsageSum s = sum_of_(record);
            add_sums_(report.total, s);
            if (record.time >= week) add_sums_(report.week, s);
            if (record.time >= today) add_sums_(report.today, s);
        };
        for (const cluster::UsageRecord& record: this->_usage)
            if (record.vendor == vendor) count(record);
        std::for_each(running.begin(), running.end(), count);
    }
    // a window over: nothing used of the new one yet, no reset known; 5h / 7d told apart are those windows
    cluster::windows_expire(report.windows, now);
    for (const cluster::UsageWindow& w: report.windows) {
        if (w.name == "5h" && w.used >= 0.0) {
            report.limit5h = w.used;
            report.reset5h = w.reset;
        } else if (w.name == "7d" && w.used >= 0.0) {
            report.limit7d = w.used;
            report.reset7d = w.reset;
        }
    }
    return report;
}

_cold std::vector<std::string> cluster::Manager::usageVendors(void) const
{
    std::set<std::string> vendors;
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (const cluster::UsageRecord& record: this->_usage)
        vendors.insert(record.vendor);
    for (const auto &[vendor, limits]: this->_limits)
        vendors.insert(vendor);
    return {vendors.begin(), vendors.end()};
}

_cold std::vector<std::pair<std::string, std::string>> cluster::Manager::usageLines(const cluster::Snapshot& snap) const
{
    // the vendor of the session over every session and run: today, 7 days, lifetime; its limits left; the budget left
    const cluster::UsageReport report = this->usage(this->vendorOf(snap.spec.backend));
    std::vector<std::pair<std::string, std::string>> lines = {{"vendor", report.vendor.empty() ? "?" : report.vendor}, {"today", sum_text_(report.today)}};
    const std::function<void(const cluster::UsageSum&)> detail = [&lines](const cluster::UsageSum& s) {
        if (s.input + s.cacheWrite + s.cacheRead + s.output == 0) return;
        cluster::Usage u;
        u.input = s.input;
        u.cacheCreation = s.cacheWrite;
        u.cacheCreation1h = s.cacheWrite1h;
        u.cacheRead = s.cacheRead;
        u.output = s.output;
        u.thinking = s.thinking;
        const std::pair<std::string, std::string> two = cluster::usage_detail2(u);
        lines.emplace_back(" ", two.first);
        lines.emplace_back(" ", two.second);
    };
    detail(report.today);
    lines.emplace_back("last 7 days", sum_text_(report.week)); // rolling: not the week of the subscription (7d left below)
    lines.emplace_back("lifetime", sum_text_(report.total));
    if (report.since > 0) lines.emplace_back("  since", date_(report.since, "%d/%m/%Y")); // the oldest record read
    detail(report.total);
    const std::function<std::string(const char*)> age = [&report](const char* name) -> std::string { // an old value says so
        for (const cluster::UsageWindow& w: report.windows)
            if (w.name == name && w.at > 0 && cluster::now() - w.at >= 900) return " · read " + cluster::human_age(w.at) + " ago";
        return "";
    };
    if (report.limit5h >= 0.0) lines.emplace_back("5h left", left_text_(report.limit5h, report.reset5h, "%H:%M") + age("5h"));
    if (report.limit7d >= 0.0) lines.emplace_back("7d left", left_text_(report.limit7d, report.reset7d, "%a %H:%M") + age("7d"));
    for (const cluster::UsageWindow& w: report.windows) { // the other windows of the account (a model's 7 d, the extra usage)
        if (w.name == "5h" || w.name == "7d") continue;
        if (w.limitDollars >= 0.0) lines.emplace_back(w.name, cluster::human_cost(std::max(0.0, w.usedDollars)) + " / " + cluster::human_cost(w.limitDollars));
        else if (w.used >= 0.0) {
            lines.emplace_back(w.name + " left", left_text_(w.used, w.reset, "%a %H:%M"));
        }
    }
    if (report.accountAt > 0) lines.emplace_back("account", (report.account.empty() ? "" : report.account + " · ") + "read " + cluster::human_age(report.accountAt));
    if (report.vendor == "anthropic") {
        const cluster::Json login = cluster::account_login();
        if (!login.value("logged_in", false)) lines.emplace_back("login", login.value("auth", std::string()) == "api key" ? "an API key (no account windows)"
            : "not logged in (claude /login)");
        if (login.value("auth", std::string()) == "subscription") lines.emplace_back("cost", "at API prices: not billed by the plan");
        for (const cluster::Json& a: this->usageByAccount(report.vendor))
            lines.emplace_back("· " + a.value("name", a.value("id", std::string())), "today " + cluster::human_tokens(a["today"].value("tokens", static_cast<std::int64_t>(0)))
                + " · 7 d " + cluster::human_tokens(a["week"].value("tokens", static_cast<std::int64_t>(0)))
                + (a["week"].contains("turns") ? " (" + std::to_string(a["week"].value("turns", 0)) + " turns)" : std::string()));
    }
    if (this->config().budget > 0.0 && snap.metrics.costKnown)
        lines.emplace_back("budget left", cluster::human_cost(std::max(0.0, this->config().budget - cluster::live_cost(this->config(), snap))));
    return lines;
}

_cold cluster::Json cluster::Manager::usageJson(const std::string& vendor) const
{
    cluster::Json data = cluster::Json::array();
    for (const std::string& name: vendor.empty() ? this->usageVendors() : std::vector<std::string>{vendor}) {
        const cluster::UsageReport report = this->usage(name);
        const bool answers = report.source.starts_with("the transcripts");
        cluster::Json item = {{"vendor", name}, {"today", sum_json_(report.today, answers)}, {"last_7_days", sum_json_(report.week, answers)},
            {"lifetime", sum_json_(report.total, answers)},
            {"since", report.since > 0 ? date_(report.since, "%Y-%m-%d") : std::string()}, {"source", report.source}};
        if (report.accountAt > 0) item["account_read_at"] = report.accountAt;
        if (!report.account.empty()) item["account"] = report.account;
        cluster::Json windows = cluster::Json::array();
        for (const cluster::UsageWindow& w: report.windows) {
            cluster::Json window = {{"name", w.name}, {"resets_at", w.reset}};
            if (w.at > 0) window["read_at"] = w.at; // when this value was read (the account or a turn)
            if (w.used >= 0.0) window["used_percent"] = cluster::limit_value(std::min(1.0, w.used) * 100.0); // h: held to 100, what is past it apart
            if (w.used > 1.0) window["overage_percent"] = cluster::limit_value((w.used - 1.0) * 100.0);
            if (w.limitDollars >= 0.0) window.update({{"used_dollars", w.usedDollars}, {"limit_dollars", w.limitDollars}});
            if (!w.locked.empty()) window["locked"] = w.locked;
            windows.push_back(window);
        }
        if (!windows.empty()) item["windows"] = windows;
        if (report.limit5h >= 0.0) item["five_hour"] = {{"used_percent", cluster::limit_value(std::min(1.0, report.limit5h) * 100.0)}, {"resets_at", report.reset5h}};
        if (report.limit7d >= 0.0) item["seven_day"] = {{"used_percent", cluster::limit_value(std::min(1.0, report.limit7d) * 100.0)}, {"resets_at", report.reset7d}};
        if (name == "anthropic") {
            item["login"] = cluster::account_login();
            item["by_account"] = this->usageByAccount(name);
        }
        data.push_back(item);
    }
    return data;
}

_cold cluster::Json cluster::Manager::usageByAccount(const std::string& vendor) const
{
    // h: the ledger by account (the turns tagged with the account logged in then): today, 7 days, lifetime - the newest account first
    struct Sum {std::string name; std::int64_t last = 0; cluster::Json today = {{"tokens", 0}, {"cost_usd", 0.0}, {"turns", 0}}; cluster::Json week = today; cluster::Json total = today;};
    std::map<std::string, Sum> sums;
    const std::int64_t now = cluster::now();
    std::time_t midnight = static_cast<std::time_t>(now);
    std::tm local{};
    localtime_r(&midnight, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    midnight = std::mktime(&local);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const cluster::UsageRecord& r: this->_usage) {
            if (r.vendor != vendor || r.account.empty()) continue;
            Sum& s = sums[r.account];
            if (!r.accountName.empty()) s.name = r.accountName;
            s.last = std::max(s.last, r.time);
            const std::function<void(cluster::Json&)> add = [&r](cluster::Json& into) {
                into["tokens"] = into["tokens"].get<std::int64_t>() + r.tokens;
                into["cache_read"] = into.value("cache_read", std::int64_t{0}) + r.cache;
                into["cost_usd"] = into["cost_usd"].get<double>() + r.cost;
                into["turns"] = into["turns"].get<int>() + 1;
            };
            add(s.total);
            if (r.time >= now - 7 * 24 * 3600) add(s.week);
            if (r.time >= static_cast<std::int64_t>(midnight)) add(s.today);
        }
    }
    std::vector<std::pair<std::string, Sum>> ordered(sums.begin(), sums.end());
    const std::string active = cluster::account_active().first;
    std::sort(ordered.begin(), ordered.end(), [&active](const std::pair<std::string, Sum>& a, const std::pair<std::string, Sum>& b) {
        return (a.first == active) != (b.first == active) ? a.first == active : a.second.last > b.second.last; // the active one first, then the latest used
    });
    cluster::Json out = cluster::Json::array();
    for (const auto &[id, s]: ordered)
        out.push_back({{"id", id}, {"name", s.name}, {"active", id == active}, {"today", s.today}, {"week", s.week}, {"lifetime", s.total}, {"last", s.last}});
    // what the sums of the vendor hold and no account: turns made outside xcluster or before the accounts were kept - shown, not hidden
    const cluster::UsageReport report = this->usage(vendor);
    cluster::Json rest = {{"id", ""}, {"name", "not attributed"}, {"active", false}, {"last", 0}};
    bool any = false;
    for (const auto &[key, sum]: {std::pair<const char*, const cluster::UsageSum&>{"today", report.today}, {"week", report.week}, {"lifetime", report.total}}) {
        std::int64_t tokens = sum.tokens;
        double cost = sum.cost;
        for (const cluster::Json& a: out) {
            tokens -= a[key].value("tokens", std::int64_t{0});
            cost -= a[key].value("cost_usd", 0.0);
        }
        rest[key] = {{"tokens", std::max<std::int64_t>(0, tokens)}, {"cost_usd", std::max(0.0, cost)}};
        any = any || tokens > 0;
    }
    if (any) out.push_back(rest);
    return out;
}

_cold static cluster::Json scope_json_(const std::string& name, const cluster::UsageSum& sum)
{
    // "tokens" the same everywhere: input + cache write + output, the cache read apart (all_tokens: with it)
    return {{"scope", name}, {"tokens", sum.tokens}, {"all_tokens", sum.tokens + sum.cache}, {"cache_read", sum.cache}, {"output", sum.output}, {"thinking", sum.thinking},
        {"counted", static_cast<std::int64_t>(sum.counted)}, {"cost_usd", sum.costKnown || sum.cost > 0.0 ? cluster::Json(sum.cost) : cluster::Json()},
        {"turns", sum.turns}};
}

namespace {

// a window of the account: what is used of it (code: the part of Claude Code, -1 not told: the whole account), counted from start
struct ScopeWindow {
    std::string name;
    double used = -1.0;
    double code = -1.0;
    std::int64_t start = 0;
    std::int64_t reset = 0;
};

} // namespace

_cold static std::vector<ScopeWindow> scope_windows_(const cluster::UsageReport& report, const std::int64_t now)
{
    std::vector<ScopeWindow> windows;
    for (const cluster::UsageWindow& w: report.windows) {
        if (w.used < 0.0 || w.reset <= now || w.limitDollars >= 0.0) continue;
        const std::int64_t length = w.name.starts_with("5") ? 5 * 3600 : w.name.starts_with("7") ? 7 * 86400 : 0;
        if (length > 0) windows.push_back({w.name, w.used, w.code, w.reset - length, w.reset});
    }
    if (windows.empty()) {
        if (report.limit5h >= 0.0 && report.reset5h > now) windows.push_back({"5h", report.limit5h, -1.0, report.reset5h - 5 * 3600, report.reset5h});
        if (report.limit7d >= 0.0 && report.reset7d > now) windows.push_back({"7d", report.limit7d, -1.0, report.reset7d - 7 * 86400, report.reset7d});
    }
    return windows;
}

_cold static std::vector<cluster::Json> state_specs_(const std::filesystem::path& data, const char* key)
{
    // the sessions an instance keeps (open, or closed in its trash), read from its saved state
    const std::optional<cluster::Json> state = cluster::read_json(data / "state.json");
    std::vector<cluster::Json> specs;
    if (!state || !state->is_object()) return specs;
    for (const cluster::Json& spec: state->value(key, cluster::Json::array()))
        if (spec.is_object()) specs.push_back(spec);
    return specs;
}

_cold cluster::Json cluster::Manager::usageShared_(const std::string& vendor, const std::string& session, const cluster::UsageReport& report) const
{
    const std::int64_t now = cluster::now();
    std::string asked;
    try {
        asked = session.empty() ? std::string() : this->resolve(session);
    } catch (const utils::exception::IException&) {
        asked = session; // closed: its conversations keep its id
    }
    const cluster::Json file = cluster::share_file(shares_file_(), nullptr); // the other instances write it too
    std::vector<ScopeWindow> windows = scope_windows_(report, now);
    std::map<std::string, cluster::ShareWindow> shares;
    std::map<std::string, std::string> owned;   // conversation -> session, of this instance
    std::int64_t since = 0;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (vendor == "anthropic") {
            shares = shares_of_(file, this->_login);
            since = this->_loginSince;
        }
        owned = this->_conversations;
    }
    // every conversation of xcluster: which instance, and whether its session is still open there
    struct Instance {
        std::string name;
        bool self = false;
        std::set<std::string> open;
    };
    std::vector<Instance> instances;
    std::map<std::string, std::pair<std::size_t, std::string>> conversations; // id -> instance, session
    std::error_code error;
    std::vector<std::pair<std::string, std::filesystem::path>> folders = cluster::instance_folders();
    if (std::none_of(folders.begin(), folders.end(), [&error](const std::pair<std::string, std::filesystem::path>& f) {return std::filesystem::equivalent(f.second, cluster::data_dir(), error);}))
        folders.emplace_back(cluster::data_dir().filename().string(), cluster::data_dir());
    for (const auto &[name, data]: folders) {
        const std::size_t at = instances.size();
        Instance it{name, std::filesystem::equivalent(data, cluster::data_dir(), error), {}};
        std::ifstream in(data / "conversations.txt");
        std::int64_t time = 0;
        std::string conversation;
        std::string id;
        while (in >> time >> conversation >> id)
            conversations[conversation] = {at, id};
        for (const char* key: {"trash", "sessions"})
            for (const cluster::Json& spec: state_specs_(data, key)) {
                const std::string kept = spec.value("id", std::string());
                if (std::string(key) == "sessions") it.open.insert(kept);
                if (const std::string c = spec.value("claude_id", std::string()); !c.empty()) conversations[c] = {at, kept};
            }
        if (it.self) { // from the memory: the sessions open now
            for (const auto &[c, s]: owned)
                conversations[c] = {at, s};
            for (const cluster::SessionSpec& spec: this->trash()) {
                it.open.erase(spec.id);
                if (!spec.claudeId.empty()) conversations[spec.claudeId] = {at, spec.id};
            }
            for (const cluster::Snapshot& snap: this->list(true)) {
                it.open.insert(snap.spec.id);
                if (!snap.spec.claudeId.empty()) conversations[snap.spec.claudeId] = {at, snap.spec.id};
            }
        }
        instances.push_back(std::move(it));
    }
    // a class per spender: 2i open sessions of instance i, 2i + 1 its closed ones, then outside xcluster, then the session asked
    const std::size_t n = instances.size();
    const std::size_t outside = 2 * n;
    const std::size_t mine = 2 * n + 1;
    std::size_t self = 0;
    for (std::size_t i = 0; i < n; ++i)
        if (instances[i].self) self = i;
    const std::function<std::size_t(const std::string&)> classOf = [&](const std::string& path) {
        const std::filesystem::path transcript(path);
        const bool agent = transcript.parent_path().filename() == "subagents"; // of the conversation its folder is named after
        const auto found = conversations.find((agent ? transcript.parent_path().parent_path().filename() : transcript.stem()).string());
        if (found == conversations.end()) return outside;
        const auto &[at, id] = found->second;
        if (!asked.empty() && id == asked && at == self) return mine;
        return 2 * at + (instances[at].open.contains(id) ? 0 : 1);
    };
    std::vector<std::int64_t> starts;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (ScopeWindow& w: windows) {
            if (vendor == "anthropic") w.start = this->windowFrom_(w.name, w.reset);
            starts.push_back(w.start);
        }
    }
    starts.push_back(this->_startedAt / 60 * 60); // by the minute: the turns of the starting one are of this run
    const std::vector<cluster::Transcripts::Part> parts = this->_transcripts.apart(classOf, 2 * n + 2, cluster::day_of(now),
        cluster::day_of(now - 6 * 24 * 3600), starts);
    const std::function<cluster::UsageSum(const std::vector<std::size_t>&, const std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)>&)> sum =
        [&](const std::vector<std::size_t>& classes, const std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)>& of) {
            cluster::UsageSum all{};
            all.costKnown = true;
            for (const std::size_t c: classes)
                for (const auto &[model, value]: of(parts[c]))
                    if (cluster::vendor_of_model(model) == vendor) add_sums_(all, priced_(this->config(), model, value));
            return all;
        };
    const std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)> today = [](const cluster::Transcripts::Part& p) -> const std::map<std::string, cluster::UsageSum>& {return p.today;};
    const std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)> week = [](const cluster::Transcripts::Part& p) -> const std::map<std::string, cluster::UsageSum>& {return p.week;};
    const std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)> total = [](const cluster::Transcripts::Part& p) -> const std::map<std::string, cluster::UsageSum>& {return p.total;};
    const std::function<std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)>(std::size_t)> sinceStart = [](const std::size_t i) {
        return std::function<const std::map<std::string, cluster::UsageSum>&(const cluster::Transcripts::Part&)>(
            [i](const cluster::Transcripts::Part& p) -> const std::map<std::string, cluster::UsageSum>& {return p.since[i];});
    };
    std::vector<std::size_t> everyClass(2 * n + 2);
    std::iota(everyClass.begin(), everyClass.end(), std::size_t{0});
    // the minutes each class spent in a window, of the models it counts
    const std::function<std::vector<cluster::ShareSpent>(const std::string&)> minutes = [&](const std::string& window) {
        std::vector<cluster::ShareSpent> spent(parts.size());
        for (std::size_t c = 0; c < parts.size(); ++c)
            for (const auto &[at, models]: parts[c].minutes)
                for (const auto &[model, counted]: models)
                    if (cluster::vendor_of_model(model) == vendor && cluster::window_counts(window, model)) spent[c][at] += counted;
        return spent;
    };
    // the rises of each window, the value read now in them (not kept yet: shared by what was spent since the last one)
    std::vector<cluster::ShareParts> split;
    std::vector<std::vector<cluster::ShareSpent>> spent;
    for (const ScopeWindow& w: windows) {
        cluster::ShareWindow window;
        if (const auto kept = shares.find(w.name); kept != shares.end() && std::abs(kept->second.reset - w.reset) <= 600) window = kept->second;
        (void)cluster::share_read(window, w.used, w.code, w.reset, std::max(now, window.seen + 1), std::max(w.start, since));
        spent.push_back(minutes(w.name));
        split.push_back(cluster::share_split(window, spent.back()));
    }
    // the share of some classes in a window: theirs against every other one, by the same rises
    const std::function<cluster::Json(const std::set<std::size_t>&, const std::int64_t)> percent = [&](const std::set<std::size_t>& classes, const std::int64_t from) {
        cluster::Json json = cluster::Json::object();
        for (std::size_t i = 0; i < windows.size(); ++i) {
            double value = 0.0;
            bool estimated = false;
            for (const std::size_t c: classes) {
                value += split[i].rows[c];
                estimated = estimated || split[i].estimated[c];
            }
            if (from > 0 && value > 0.0) { // a part in time of them (this run): as much of it as of what they spent in the window
                double all = 0.0;
                double after = 0.0;
                for (const std::size_t c: classes)
                    for (const auto &[at, counted]: spent[i][c]) {
                        all += counted;
                        if (at >= from) after += counted;
                    }
                value = all > 0.0 ? value * after / all : 0.0;
            }
            json[windows[i].name] = std::round(1000000.0 * value) / 10000.0;
            if (estimated) json[windows[i].name + " estimated"] = true;
        }
        return json;
    };
    cluster::Json rows = cluster::Json::array();
    std::vector<std::size_t> ofSelf = {2 * self, 2 * self + 1, mine};
    if (!asked.empty()) {
        cluster::Json row = scope_json_("this session", sum({mine}, total));
        if (const std::optional<cluster::Snapshot> open = this->snapshot(asked); open && open->metrics.costKnown) row["cost_usd"] = cluster::live_cost(this->config(), *open);
        row["window_percent"] = percent({mine}, 0);
        rows.push_back(row);
    }
    cluster::Json run = scope_json_("this run of xcluster", sum(ofSelf, sinceStart(windows.size())));
    run["since"] = this->_startedAt;
    run["window_percent"] = percent({ofSelf.begin(), ofSelf.end()}, this->_startedAt / 60 * 60);
    rows.push_back(run);
    cluster::Json instance = scope_json_("this instance (" + instances[self].name + ")", sum(ofSelf, total));
    instance["instance"] = instances[self].name;
    instance["window_percent"] = percent({ofSelf.begin(), ofSelf.end()}, 0);
    rows.push_back(instance);
    std::set<std::size_t> ofXcluster;
    for (const std::size_t c: everyClass)
        if (c != outside) ofXcluster.insert(c);
    cluster::Json every = scope_json_("xcluster, every instance (" + std::to_string(n) + ")", sum({ofXcluster.begin(), ofXcluster.end()}, total));
    every["window_percent"] = percent(ofXcluster, 0);
    rows.push_back(every);
    for (std::size_t i = 0; i < windows.size(); ++i) {
        cluster::Json window = scope_json_(windows[i].name + " window", sum(everyClass, sinceStart(i)));
        window["window_percent"] = {{windows[i].name, cluster::limit_value(100.0 * windows[i].used)}};   // the account, all apps (chats, Cowork too)
        window["account_all_apps"] = true;
        if (windows[i].code >= 0.0) window["claude_code_percent"] = 100.0 * windows[i].code;
        window["since"] = windows[i].start;
        window["resets_at"] = windows[i].reset;
        rows.push_back(window);
    }
    rows.push_back(scope_json_("today", report.today));
    rows.push_back(scope_json_("7 days", report.week));
    rows.push_back(scope_json_("lifetime", report.total));

    // the table: parts that add up to the whole, in tokens, cost and % - the open sessions of each instance, the closed ones,
    // Claude Code outside xcluster, and what nothing of this computer spent (% only)
    std::vector<std::pair<std::string, std::vector<std::size_t>>> lines;
    for (std::size_t i = 0; i < n; ++i)
        lines.push_back({instances[i].name, {2 * i}});
    std::vector<std::size_t> closed;
    for (std::size_t i = 0; i < n; ++i)
        closed.push_back(2 * i + 1);
    if (!asked.empty()) (instances[self].open.contains(asked) ? lines[self].second : closed).push_back(mine);
    lines.push_back({"closed and archived sessions", closed});
    lines.push_back({"Claude Code outside xcluster", {outside}});
    std::vector<std::vector<double>> shown(windows.size()); // window -> line -> %, the last one outside this computer
    for (std::size_t i = 0; i < windows.size(); ++i) {
        std::vector<double> values;
        for (const auto &[name, classes]: lines) {
            double value = 0.0;
            for (const std::size_t c: classes)
                value += split[i].rows[c];
            values.push_back(100.0 * value);
        }
        values.push_back(100.0 * split[i].outside);
        const double tenths = windows[i].used * 1000.0; // the precision the reading has: a tenth of a percent, a hundredth when it tells one
        shown[i] = cluster::share_round(values, std::abs(tenths - std::round(tenths)) < 1e-6 ? 0.1 : 0.01);
    }
    cluster::Json table = cluster::Json::array();
    for (std::size_t l = 0; l < lines.size(); ++l) {
        const auto &[name, classes] = lines[l];
        const cluster::UsageSum all = sum(classes, total);
        const bool instanceLine = l < n;
        if (all.turns == 0 && !(instanceLine && instances[l].self)) continue;
        cluster::Json line = {{"instance", name}, {"this", instanceLine && instances[l].self}, {"special", !instanceLine},
            {"today", sum(classes, today).tokens}, {"week", sum(classes, week).tokens}, {"tokens", all.tokens}, {"cache_read", all.cache},
            {"counted", static_cast<std::int64_t>(all.counted)}, {"cost_usd", all.costKnown || all.cost > 0.0 ? cluster::Json(all.cost) : cluster::Json()},
            {"turns", all.turns}, {"window_percent", cluster::Json::object()}, {"window_use", cluster::Json::object()}};
        for (std::size_t i = 0; i < windows.size(); ++i) {
            const cluster::UsageSum in = sum(classes, sinceStart(i)); // the same window as the %
            line["window_percent"][windows[i].name] = std::round(10000.0 * shown[i][l]) / 10000.0;
            line["window_use"][windows[i].name] = {{"tokens", in.tokens}, {"cost_usd", in.costKnown || in.cost > 0.0 ? cluster::Json(in.cost) : cluster::Json()}};
            for (const std::size_t c: classes)
                if (split[i].estimated[c]) line["estimated"][windows[i].name] = true;
        }
        table.push_back(line);
    }
    cluster::Json elsewhere = {{"instance", "outside this computer (% only)"}, {"this", false}, {"special", true}, {"percent_only", true},
        {"window_percent", cluster::Json::object()}};
    bool any = false;
    for (std::size_t i = 0; i < windows.size(); ++i) {
        elsewhere["window_percent"][windows[i].name] = std::round(10000.0 * shown[i].back()) / 10000.0;
        any = any || shown[i].back() > 0.0;
    }
    if (any) table.push_back(elsewhere);
    cluster::Json names = cluster::Json::array();
    cluster::Json account = cluster::Json::object();
    for (const ScopeWindow& w: windows) {
        names.push_back(w.name);
        account[w.name] = cluster::limit_value(100.0 * w.used);
    }
    return {{"rows", rows}, {"windows", names}, {"instances", table}, {"account_percent", account}, {"source", report.source},
        {"note", "the scopes of the first table are inside each other. A closed session spends nothing any more. Window %: each rise of the account shared between those who spent since the one before "
            "(~: nothing read before, estimated); tokens and cost beside it: the same window, since its reset. Tokens: input, cache written and output; "
            "cost: the API price (an estimate on a subscription)"}};
}

_cold cluster::Json cluster::Manager::usageScopes(const std::string& vendor, const std::string& session) const
{
    if (this->_replica) {
        const cluster::Json data = this->call({{"cmd", "usage"}, {"vendor", vendor}, {"session", session}});
        return data.is_array() && !data.empty() && data[0].is_object() ? data[0].value("scopes", cluster::Json::object()) : cluster::Json::object();
    }
    const std::int64_t now = cluster::now();
    const cluster::UsageReport report = this->usage(vendor);
    std::string id;
    try {
        id = session.empty() ? std::string() : this->resolve(session);
    } catch (const utils::exception::IException&) {
        id = session; // closed: its records keep its id
    }
    // from the transcripts when there are some: every part of every total from them, the window % by the rises of the account
    if ((vendor == "anthropic" || vendor == "other") && this->_transcripts.any()) return this->usageShared_(vendor, session, report);
    const std::vector<ScopeWindow> windows = scope_windows_(report, now);
    // what is spent: the tokens the limits count (the same measure in the ledger and in the transcripts)
    const std::function<double(const cluster::UsageSum&)> weight = [](const cluster::UsageSum& s) {return s.counted;};
    std::vector<cluster::UsageSum> inWindow(windows.size()); // the ledger of xcluster: its own sessions
    // this instance: its ledger and its turns running
    const std::vector<cluster::UsageRecord> running = this->running_(vendor);
    std::vector<cluster::UsageRecord> own;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        own = this->_usage;
    }
    own.insert(own.end(), running.begin(), running.end());
    cluster::UsageSum mine;
    cluster::UsageSum run;
    std::vector<cluster::UsageSum> mineIn(windows.size());
    std::vector<cluster::UsageSum> runIn(windows.size());
    for (const cluster::UsageRecord& r: own) {
        if (r.vendor != vendor) continue;
        const cluster::UsageSum s = sum_of_(r);
        const bool ofSession = !id.empty() && r.session == id;
        const bool ofRun = r.time >= this->_startedAt;
        if (ofSession) add_sums_(mine, s);
        if (ofRun) add_sums_(run, s);
        for (std::size_t i = 0; i < windows.size(); ++i) {
            if (r.time < windows[i].start) continue;
            add_sums_(inWindow[i], s);
            if (ofSession) add_sums_(mineIn[i], s);
            if (ofRun) add_sums_(runIn[i], s);
        }
    }
    // an open session: its cost as the side panel tells it
    if (const std::optional<cluster::Snapshot> open = id.empty() ? std::nullopt : this->snapshot(id); open && open->metrics.costKnown) {
        mine.cost = cluster::live_cost(this->config(), *open);
        mine.costKnown = true;
    }
    // the scopes inside each other: this session, in this run of xcluster (every session of this instance since its core started),
    // in this instance (every run of it), in every instance; their shares of the windows set below, all over the same whole
    cluster::Json rows = cluster::Json::array();
    if (!id.empty()) rows.push_back(scope_json_("this session", mine));
    cluster::Json row = scope_json_("this run of xcluster", run);
    row["since"] = this->_startedAt;
    rows.push_back(row);
    for (std::size_t i = 0; i < windows.size(); ++i) {
        cluster::Json window = scope_json_(windows[i].name + " window", inWindow[i]);
        window["window_percent"] = {{windows[i].name, cluster::limit_value(100.0 * windows[i].used)}};   // the account, all apps (chats, Cowork too)
        window["account_all_apps"] = true;
        if (windows[i].code >= 0.0) window["claude_code_percent"] = std::round(1000.0 * windows[i].code) / 10.0;
        window["resets_at"] = windows[i].reset;
        rows.push_back(window);
    }
    rows.push_back(scope_json_("today", report.today));
    rows.push_back(scope_json_("7 days", report.week));
    rows.push_back(scope_json_("lifetime", report.total));
    // every xcluster of this computer (the main one, the independent instances, stopped ones too): each its own ledger, this one from the memory
    struct Instance {
        std::string name;
        bool self = false;
        cluster::UsageSum today;
        cluster::UsageSum week;
        cluster::UsageSum total;
        std::vector<cluster::UsageSum> in;
    };
    std::vector<Instance> instances;
    cluster::UsageSum all;
    std::vector<cluster::UsageSum> allIn(windows.size());
    const std::int64_t midnight = midnight_(now);
    std::error_code error;
    for (const auto &[name, data]: cluster::instance_folders()) {
        const bool self = std::filesystem::equivalent(data, cluster::data_dir(), error);
        const std::vector<cluster::UsageRecord> records = self ? own : ledger_of_(data);
        Instance it{name, self, {}, {}, {}, std::vector<cluster::UsageSum>(windows.size())};
        for (const cluster::UsageRecord& r: records) {
            if (r.vendor != vendor) continue;
            const cluster::UsageSum s = sum_of_(r);
            add_sums_(it.total, s);
            if (r.time >= midnight) add_sums_(it.today, s);
            if (r.time >= now - 7 * 86400) add_sums_(it.week, s);
            for (std::size_t i = 0; i < windows.size(); ++i)
                if (r.time >= windows[i].start) add_sums_(it.in[i], s);
        }
        if (it.total.turns == 0 && !self) continue; // never used this vendor
        add_sums_(all, it.total);
        for (std::size_t i = 0; i < windows.size(); ++i)
            add_sums_(allIn[i], it.in[i]);
        instances.push_back(std::move(it));
    }
    // their share of each window: among everything spent in it (the transcripts, else every ledger), times what the account used of it
    const std::function<cluster::Json(const std::vector<cluster::UsageSum>&)> part = [&](const std::vector<cluster::UsageSum>& in) {
        cluster::Json json = cluster::Json::object();
        for (std::size_t i = 0; i < windows.size(); ++i) {
            // of the Claude Code part when the account tells it, else of the whole account (its chats and Cowork in: an estimate, said by "estimated")
            const double whole = std::max(weight(inWindow[i]), weight(allIn[i]));
            const double base = windows[i].code >= 0.0 ? windows[i].code : windows[i].used;
            json[windows[i].name] = whole > 0.0 ? cluster::Json(std::round(1000.0 * base * std::min(1.0, weight(in[i]) / whole)) / 10.0) : cluster::Json();
            if (windows[i].code < 0.0) json[windows[i].name + " estimated"] = true;
        }
        return json;
    };
    if (!id.empty()) rows[0]["window_percent"] = part(mineIn);
    rows[id.empty() ? 0 : 1]["window_percent"] = part(runIn);
    std::size_t at = id.empty() ? 1 : 2;
    for (const Instance& it: instances) {
        if (!it.self) continue;
        cluster::Json own = scope_json_("this instance (" + it.name + ")", it.total); // every session of it, every run (its ●line below)
        own["instance"] = it.name;
        own["window_percent"] = part(it.in);
        rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(at++), own);
    }
    cluster::Json every = scope_json_("xcluster, every instance (" + std::to_string(instances.size()) + ")", all);
    every["window_percent"] = part(allIn);
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(at), every);
    cluster::Json byInstance = cluster::Json::array();
    for (const Instance& it: instances) {
        cluster::Json line = {{"instance", it.name}, {"this", it.self}, {"today", it.today.tokens}, {"week", it.week.tokens},
            {"tokens", it.total.tokens}, {"cache_read", it.total.cache}, {"counted", static_cast<std::int64_t>(it.total.counted)},
            {"cost_usd", it.total.costKnown || it.total.cost > 0.0 ? cluster::Json(it.total.cost) : cluster::Json()}, {"turns", it.total.turns}};
        line["window_percent"] = part(it.in);
        byInstance.push_back(line);
    }
    cluster::Json names = cluster::Json::array();
    for (const ScopeWindow& w: windows)
        names.push_back(w.name);
    return {{"rows", rows}, {"windows", names}, {"instances", byInstance}, {"source", report.source},
        // short: /usage of 40 lines holds it with its table, only the rows of that table scrolling
        {"note", "the scopes are inside each other: this session (the one asking), in this run of xcluster (this instance since its core started), in this "
            "instance (every run: its ● line below), in every instance. Windows, today, 7 days, lifetime: from "
            + (report.source.empty() ? std::string("the ledger of xcluster") : report.source) + ". tokens: input, cache written and output (cache read apart: "
            "cache_read, all_tokens with it); answers: the model's, several in a turn; counted: each kind at its model's API price, as input tokens at $4 / M "
            "(an estimate: a plan's real weights are not published); cost: API price (estimate on a subscription); window %: share of the counted tokens "
            "spent in it, times what the account used of it (early reset or new login: from then). A closed session: its turns stay in its instance's row"}};
}

/* the sources read in the background */
_cold void cluster::Manager::scanTranscripts_(void)
{
    // asked by the tick and by each usage request: one start at a time. The thread clears the flag when it ends, maybe before it is stored here: without this lock a second caller
    // sees no thread, and one of the two assignments lands on a joinable one (std::terminate: the core gone); the join is short, the thread is at its end when the flag is false
    static std::mutex starting;
    const std::lock_guard<std::mutex> lock(starting);
    if (this->_replica || this->_usageStop || this->_usageBusy.exchange(true)) return;
    if (this->_scanThread.joinable()) this->_scanThread.join(); // the one before (done: _usageBusy was false)
    this->_scanThread = cluster::guarded([this]() {
        try {
            const std::function<std::int64_t()> count = [this]() {
                std::int64_t total = 0;
                for (const auto &[day, models]: this->_transcripts.days())
                    for (const auto &[model, sum]: models)
                        total += sum.tokens + sum.cache + sum.turns;
                return total;
            };
            const std::int64_t before = count();
            this->_transcripts.scan(this->_usageStop);
            if (count() != before) ++this->_version;
        } catch (const std::exception&) {}
        this->_usageBusy = false;
    });
}

_cold void cluster::Manager::loginWatch_(void)
{
    // the login is read from its file at each look: a change made while sessions run is seen at the next tick, across a restart too
    const std::string key = cluster::account_key();
    if (key.empty()) return;
    const std::pair<std::string, std::string> active = cluster::account_active();
    bool other = false; // no login kept yet (a data of before): the account of the windows tells
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto known = this->_limits.find("anthropic");
        other = this->_login.empty() && known != this->_limits.end() && !known->second.accountId.empty() && known->second.accountId != active.first;
    }
    const cluster::Json file = cluster::share_file(shares_file_(), [&key, other](cluster::Json& json) {
        const std::string before = json.value("login", std::string());
        if (before == key) return false;
        json["login"] = key;
        if (!before.empty() || other) json["since"] = cluster::now();
        return true;
    });
    const std::int64_t since = file.value("since", std::int64_t{0});
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_login == key && this->_loginSince == since) return;
    const bool changed = other || (!this->_login.empty() && this->_login != key);
    this->_login = key;
    this->_loginSince = since;
    this->_shares = shares_of_(file, key); // each account keeps its own
    if (changed) {
        cluster::UsageReport& limits = this->_limits["anthropic"];
        limits.windows.clear(); // of the account before: cleared until the new one is read
        limits.accountAt = 0;
        limits.account.clear();
        limits.accountId = active.first;
        limits.limit5h = -1.0;
        limits.limit7d = -1.0;
        this->_readings.clear();
        this->_scaleKept.clear(); // another plan maybe: measured again
        this->_accountTried = 0;
        this->_scaleAt = 0;
        ++this->_version;
        const std::string name = active.second;
        cluster::guarded([this, name]() {this->notice_("", "account switched to " + name + ": its own windows read again, counted from now");}).detach();
    }
    this->saveLimits_();
}

_cold void cluster::Manager::shareRead_(const std::string& name, const double used, const double code, const std::int64_t reset, const std::int64_t at)
{
    // the lock held; every core adds what it reads, the same reading of the account once
    const std::int64_t length = cluster::window_length(name);
    if (this->_login.empty() || length <= 0 || reset <= 0) return;
    cluster::ShareRead got = cluster::ShareRead::None;
    cluster::ShareWindow window;
    bool read = false;
    (void)cluster::share_file(shares_file_(), [&](cluster::Json& json) {
        if (json.value("login", std::string()) != this->_login) return false; // changed meanwhile: loginWatch_ first
        cluster::Json& kept = json["accounts"][this->_login][name];
        window = cluster::share_window(kept);
        got = cluster::share_read(window, used, code, reset, at, std::max(reset - length, json.value("since", std::int64_t{0})));
        read = true;
        const cluster::Json next = cluster::share_json(window);
        if (next == kept) return false;
        kept = next;
        return true;
    });
    if (!read) return;
    if (got == cluster::ShareRead::Restarted) { // reset early or a new period: its pace starts over
        this->_readings[name].clear();
        this->_scaleAt = 0;
    }
    this->_shares[name] = std::move(window);
}

_cold std::int64_t cluster::Manager::windowFrom_(const std::string& name, const std::int64_t reset) const
{
    // the latest of reset - length, the change of account and the last early reset
    std::int64_t from = std::max(reset - cluster::window_length(name), this->_loginSince);
    const auto kept = this->_shares.find(name);
    if (kept != this->_shares.end() && std::abs(kept->second.reset - reset) <= 600) from = std::max(from, cluster::share_start(kept->second));
    return from;
}

_cold void cluster::Manager::conversationSeen_(const std::string& conversation, const std::string& session)
{
    const std::function<bool(const std::string&)> word = [](const std::string& text) {return !text.empty() && text.find_first_of(" \t\n") == std::string::npos;};
    if (!word(conversation) || !word(session)) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (const auto it = this->_conversations.find(conversation); it != this->_conversations.end() && it->second == session) return;
    this->_conversations[conversation] = session;
    std::ofstream(cluster::data_dir() / "conversations.txt", std::ios::app) << cluster::now() << " " << conversation << " " << session << "\n";
}

_cold void cluster::Manager::refreshAccount_(void)
{
    // the windows of the account: its utilization in percent, the resets in ISO dates; the extra usage; kept per vendor
    if (this->_replica) return;
    this->loginWatch_(); // with the account off too
    if (!this->config().usage.account) return;
    {
        std::lock_guard<std::mutex> lock(this->_mutex); // read by this core moments ago: kept
        if (cluster::now() - this->_accountTried < 25) return;
        this->_accountTried = cluster::now();
    }
    static std::mutex starting; // one start at a time, as scanTranscripts_
    const std::lock_guard<std::mutex> lock(starting);
    if (this->_usageStop || this->_accountBusy.exchange(true)) return;
    if (this->_accountThread.joinable()) this->_accountThread.join(); // the one before (done)
    this->_accountThread = cluster::guarded([this]() {
        // the copy shared by every core of this user; the account itself asked only when that copy is too old
        std::int64_t at = 0;
        const std::optional<cluster::Json> json = cluster::account_usage_shared(this->config().usage.accountRefresh, &at);
        const std::string active = cluster::account_active().first;
        bool known = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            cluster::UsageReport& limits = this->_limits["anthropic"];
            known = at > 0 && at <= limits.accountAt;
        }
        if (!json || this->_usageStop || known) {
            this->_accountBusy = false;
            return;
        }
        const std::function<std::int64_t(const cluster::Json&)> reset = [](const cluster::Json& window) -> std::int64_t {
            if (!window.contains("resets_at")) return 0;
            if (window["resets_at"].is_number()) return window["resets_at"].get<std::int64_t>();
            if (!window["resets_at"].is_string()) return 0;
            return cluster::iso_time(window["resets_at"].get<std::string>());
        };
        std::vector<cluster::UsageWindow> windows;
        for (const auto &[key, name]: std::vector<std::pair<std::string, std::string>>{{"five_hour", "5h"}, {"seven_day", "7d"}, {"seven_day_opus", "7d opus"},
            {"seven_day_sonnet", "7d sonnet"}}) {
            if (!json->contains(key) || !(*json)[key].is_object()) continue;
            const cluster::Json& w = (*json)[key];
            cluster::UsageWindow window;
            window.name = name;
            if (w.contains("utilization") && w["utilization"].is_number()) window.used = std::max(0.0, w["utilization"].get<double>() / 100.0);
            if (w.contains("utilization_precise") && w["utilization_precise"].is_number()) window.used = std::max(0.0, w["utilization_precise"].get<double>() / 100.0);
            // the part of Claude Code in it (the account counts the chats and Cowork too): its row of the breakdown
            const cluster::Json breakdown = json->value(key + "_breakdown", cluster::Json::object());
            const cluster::Json rows = breakdown.is_object() ? breakdown.value("rows", cluster::Json::array()) : cluster::Json::array();
            for (const cluster::Json& row: rows)
                if (row.is_object() && row.value("key", std::string()) == "claude_code" && row.contains("percent") && row["percent"].is_number() && window.used >= 0.0)
                    window.code = window.used * std::clamp(row["percent"].get<double>() / 100.0, 0.0, 1.0);
            window.reset = reset(w);
            if (w.contains("locked_reason") && w["locked_reason"].is_string()) window.locked = w["locked_reason"].get<std::string>();
            windows.push_back(window);
        }
        if (json->contains("extra_usage") && (*json)["extra_usage"].is_object() && (*json)["extra_usage"].value("is_enabled", false)) {
            const cluster::Json& e = (*json)["extra_usage"];
            cluster::UsageWindow window;
            window.name = "extra usage";
            if (e.contains("used_credits") && e["used_credits"].is_number()) window.usedDollars = e["used_credits"].get<double>();
            if (e.contains("monthly_limit") && e["monthly_limit"].is_number()) window.limitDollars = e["monthly_limit"].get<double>();
            if (e.contains("utilization") && e["utilization"].is_number()) window.used = std::max(0.0, e["utilization"].get<double>() / 100.0);
            windows.push_back(window);
        }
        std::lock_guard<std::mutex> lock(this->_mutex);
        cluster::UsageReport& limits = this->_limits["anthropic"];
        limits.accountAt = at > 0 ? at : cluster::now(); // when the account told it (the shared copy may come from another core)
        for (const cluster::UsageWindow& w: windows)
            if (w.used >= 0.0 && w.limitDollars < 0.0) {
                this->shareRead_(w.name, w.used, w.code, w.reset, limits.accountAt);
                cluster::reading_add(this->_readings[w.name], {limits.accountAt, w.used, w.reset});
            }
        limits.windows = cluster::windows_merge(windows, limits.accountAt, limits.windows, cluster::now());
        limits.account = json->value("xcluster_account", std::string());
        limits.accountId = json->value("xcluster_account_id", std::string());
        if (limits.accountId.empty()) limits.accountId = active;
        this->saveLimits_();
        ++this->_version;
        this->_accountBusy = false;
    });
}

_cold void cluster::Manager::usageRefresh(void)
{
    this->scanTranscripts_();
    this->refreshAccount_();
}

/* limits and accounts */
#define ACCOUNTS_SAFETY_MS 1800000 // the providers read again at least this often

_cold static std::int64_t window_start_(const std::string& window)
{
    // day: the local midnight; month: the 1st of the local month, midnight; week: the last 7 days
    const std::int64_t now = cluster::now();
    if (window == "week") return now - 7 * 86400;
    std::time_t stamp = static_cast<std::time_t>(now);
    std::tm local{};
    ::localtime_r(&stamp, &local);
    local.tm_hour = 0;
    local.tm_min = 0;
    local.tm_sec = 0;
    if (window == "month") local.tm_mday = 1;
    return static_cast<std::int64_t>(std::mktime(&local));
}

_cold double cluster::Manager::spent(const std::int64_t since) const
{
    // the usage ledger since then; keys: only the providers billed through a key (never a subscription or a local model)
    const bool keysOnly = this->config().limits.scope != "all";
    std::map<std::string, bool> counted;
    std::lock_guard<std::mutex> lock(this->_mutex);
    double total = 0.0;
    for (auto it = this->_usage.rbegin(); it != this->_usage.rend() && it->time >= since; ++it) {
        if (!it->costKnown || it->cost <= 0.0) continue;
        if (keysOnly) {
            auto known = counted.find(it->vendor);
            if (known == counted.end()) {
                const std::optional<cluster::Provider> provider = this->_auth.find(it->vendor);
                known = counted.emplace(it->vendor, provider && provider->auth == cluster::AuthKind::Key && !provider->local).first;
            }
            if (!known->second) continue;
        }
        total += it->cost;
    }
    return total;
}

_cold std::string cluster::Manager::limitReached(void) const
{
    const cluster::LimitsConf& limits = this->config().limits;
    for (const auto &[window, limit]: {std::pair<std::string, double>{"day", limits.dailyUsd}, {"week", limits.weeklyUsd}, {"month", limits.monthlyUsd}})
        if (limit > 0.0 && this->spent(window_start_(window)) >= limit)
            return "the limit per " + window + " of " + cluster::human_cost(limit) + " is reached (" + cluster::human_cost(this->spent(window_start_(window))) + " spent)";
    return "";
}

_cold void cluster::Manager::limitsWarn(void)
{
    // each limit: told at the warn share and when reached, once per window (told again after it opened again)
    const cluster::LimitsConf& limits = this->config().limits;
    for (const auto &[window, limit]: {std::pair<std::string, double>{"day", limits.dailyUsd}, {"week", limits.weeklyUsd}, {"month", limits.monthlyUsd}}) {
        const double used = limit > 0.0 ? this->spent(window_start_(window)) / limit : 0.0;
        const int level = limit <= 0.0 ? 0 : used >= 1.0 ? 100 : limits.warnPercent > 0 && used * 100.0 >= limits.warnPercent ? limits.warnPercent : 0;
        int told = 0;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            told = this->_limitLevel["budget-" + window];
            if (level != told) this->_limitLevel["budget-" + window] = std::max(level, 0);
        }
        if (level <= told) continue;
        const std::string text = "the limit per " + window + " (" + cluster::human_cost(limit) + "): " + (level >= 100 ? "reached" : std::to_string(static_cast<int>(used * 100.0)) + " % used");
        this->notice_("", text + (level >= 100 && limits.block ? ": the prompts are refused (send --force passes)" : ""), level >= 100);
        cluster::guarded([this, window, level, text]() {
            (void)this->notify({"limit-budget-" + window, "xcluster · spending limit", text, level >= 100 ? cluster::Face::Idle : cluster::Face::Waiting, level >= 100,
                "dialog-warning"}, "limit");
        }).detach();
    }
}

_cold cluster::Json cluster::Manager::accountsJson(void)
{
    if (this->_replica) return this->replicaState("accounts");
    // the state of the providers is read in a thread of its own (the keyring of each one: seconds in all), the last reading kept: read
    // again only once what it depends on changed (a login, a credential file, the settings, another instance), else now and then
    bool stale = false;
    cluster::Json providers;
    const std::string stamp = this->_auth.stamp(); // before the reading: a change during it is seen
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        stale = this->_accountsAt == 0 || stamp != this->_accountsStamp || cluster::now_ms() - this->_accountsAt >= ACCOUNTS_SAFETY_MS;
        providers = this->_accountsProviders;
    }
    if (stale && !this->_accountsBusy.exchange(true)) {
        cluster::guarded([this, stamp]() {
            cluster::Json list = cluster::Json::array();
            bool changed = false;
            for (const cluster::Provider& p: this->_auth.providers()) {
                const auto [ready, detail] = this->_auth.status(p);
                list.push_back({{"name", p.name}, {"driver", p.driver}, {"auth", p.auth == cluster::AuthKind::Key ? "key" : p.auth == cluster::AuthKind::Login ? "login" : "none"},
                    {"ready", ready}, {"detail", detail}, {"local", p.local}});
            }
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                changed = this->_accountsProviders != list;
                this->_accountsProviders = std::move(list);
                this->_accountsAt = cluster::now_ms();
                this->_accountsStamp = stamp;
            }
            if (changed) ++this->_version; // never a sync of every interface for the same states
            this->_accountsBusy = false;
        }).detach();
    }
    return {{"providers", providers.is_array() ? providers : cluster::Json::array()}, {"spent", {{"day", this->spent(window_start_("day"))}, {"week", this->spent(window_start_("week"))},
        {"month", this->spent(window_start_("month"))}}}};
}

_cold void cluster::Manager::refreshAccounts(void)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "accounts_refresh"}});
        return;
    }
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (cluster::now_ms() - this->_accountsForced < 60000) return;
        this->_accountsForced = cluster::now_ms();
    }
    cluster::shared_fact_drop("auth-"); // the stamp of the accounts moves with it: read again
    (void)this->accountsJson();
}

_cold std::string cluster::Manager::authKind(const std::string& backend) const
{
    // how a session of this backend is billed: through an API key, through the login of its agent (a subscription), or nothing (a local model)
    const std::optional<cluster::Provider> provider = this->_auth.find(this->vendorOf(backend));
    if (!provider || provider->local || provider->auth == cluster::AuthKind::None) return "local";
    return provider->auth == cluster::AuthKind::Key ? "api" : "auth";
}

_cold void cluster::Manager::scaleTick_(void)
{
    // every 60 s: the scale of the % shown beside the token counts (A.k), what each session spent inside the windows and the burn rate
    // (A.d), from the account's windows and the transcripts of each window (else the ledger of xcluster)
    const std::int64_t now = cluster::now();
    std::vector<cluster::BurnWindow> windows;
    bool due = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        due = now - this->_scaleAt >= 60;
        if (due) this->_scaleAt = now;
    }
    if (!due) {
        this->burnTick_(false); // the pace follows the turns running
        return;
    }
    this->usageRefresh(); // the account and the transcripts: kept fresh with no panel open
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto limits = this->_limits.find("anthropic");
        if (limits != this->_limits.end())
            for (const cluster::UsageWindow& w: limits->second.windows) // live ones only: a reset passed is never used
                if (cluster::window_length(w.name) > 0 && w.reset > now && w.used >= 0.0)
                    windows.push_back({w.name, w.code >= 0.0 ? w.code : w.used, w.reset, 0.0, 0.0, this->windowFrom_(w.name, w.reset)});
    }
    const std::vector<cluster::UsageRecord> ledger = this->usageLedger();
    const bool transcripts = this->_transcripts.any();
    const std::function<double(const cluster::BurnWindow&)> weighed = [&](const cluster::BurnWindow& w) {
        const std::int64_t start = w.from;
        double weighted = 0.0;
        if (transcripts) {
            for (const auto &[model, sum]: this->_transcripts.since(start))
                if (cluster::window_counts(w.name, model)) weighted += sum.counted;
        } else {
            for (const cluster::UsageRecord& r: ledger)
                if (r.vendor == "anthropic" && r.time >= start && cluster::window_counts(w.name, r.model)) weighted += sum_of_(r).counted;
        }
        return weighted;
    };
    std::map<std::string, double> measured;
    std::map<std::string, double> counted; // of the transcripts, inside each window
    for (cluster::BurnWindow& w: windows) {
        if (w.used >= 0.01) { // under 1 %: too little to tell
            const double weighted = weighed(w);
            w.scale = weighted > 0.0 ? weighted / (w.used * 100.0) : 0.0;
            if (transcripts && w.scale > 0.0) measured[w.name] = w.scale; // the ledger alone: xcluster's part only, never kept
            if (transcripts) counted[w.name] = weighted;
        }
    }
    {   // a window too fresh to tell: its scale of before (the plan did not change), so the % never goes away at each reset
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[name, scale]: measured)
            this->_scaleKept[name] = scale;
        for (cluster::BurnWindow& w: windows)
            if (const auto kept = this->_scaleKept.find(w.name); w.scale <= 0.0 && kept != this->_scaleKept.end()) w.scale = kept->second;
        // what fills the time since the last reading: at what the recent readings cost, never far from the scale of the window
        for (cluster::BurnWindow& w: windows) {
            const auto found = this->_readings.find(w.name);
            if (found == this->_readings.end() || found->second.empty()) continue;
            cluster::Reading& last = found->second.back();
            if (const auto spent = counted.find(w.name); spent != counted.end() && last.counted < 0.0 && now - last.at < 120) last.counted = spent->second;
            if (const double recent = cluster::recent_scale(found->second); recent > 0.0 && w.scale > 0.0) w.fill = std::clamp(recent, w.scale / 2.0, w.scale * 2.0);
        }
        if (!measured.empty()) this->saveLimits_();
    }
    std::map<std::string, std::map<std::string, double>> spent; // the ledger: each turn of each session, when it ran
    for (const cluster::UsageRecord& r: ledger) {
        if (r.vendor != "anthropic") continue;
        for (const cluster::BurnWindow& w: windows) {
            if (r.time < w.from) continue;
            if (cluster::window_counts(w.name, r.model)) spent[r.session][w.name] += sum_of_(r).counted;
            for (const auto &[model, weighted]: r.agents)
                if (cluster::window_counts(w.name, model)) spent[r.session][w.name] += weighted;
        }
    }
    {
        const std::lock_guard<std::mutex> lock(this->_percentMutex);
        this->_percent = {windows, std::move(spent)};
    }
    (void)this->percentWindow(); // the settings row: which window stands in for the one asked for
    this->burnTick_(true);
}

_cold std::optional<cluster::UsageWindow> cluster::Manager::limitWindow(const std::string& vendor, const std::string& name) const
{
    std::vector<cluster::UsageWindow> windows;
    if (this->_replica) {
        windows = this->usage(vendor).windows; // kept 2 s
    } else {
        const std::lock_guard<std::mutex> lock(this->_mutex);
        if (const auto limits = this->_limits.find(vendor); limits != this->_limits.end()) windows = limits->second.windows;
    }
    cluster::windows_expire(windows, cluster::now()); // past its reset: nothing used of the new one, no reset to count down
    for (const cluster::UsageWindow& w: windows)
        if (w.name == name && w.used >= 0.0) return w;
    return std::nullopt;
}

_cold void cluster::Manager::burnTick_(const bool forced)
{
    // the burn rate: the pace of the account's readings; the money of the last burn_minutes of this instance (no window: API keys)
    const std::int64_t now = cluster::now();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!forced && now - this->_burnAt < 10) return;
    }
    std::vector<cluster::Snapshot> running = this->listLight(true);
    std::erase_if(running, [](const cluster::Snapshot& s) {return s.metrics.current.total() <= 0;});
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_burnAt = now;
    }
    if (!forced && running.empty()) return;
    const int minutes = this->config().burnMinutes;
    double usd = 0.0;
    for (const cluster::UsageRecord& r: this->usageLedger())
        if (r.costKnown && r.time >= now - static_cast<std::int64_t>(minutes) * 60) usd += r.cost;
    for (const cluster::Snapshot& s: running)
        usd += cluster::running_cost(this->config(), s).value_or(0.0);
    cluster::Readings readings;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        readings = this->_readings;
    }
    cluster::Json burn = this->config().burnRate ? cluster::burn_compute(usd, minutes, readings, now) : cluster::Json();
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_burn = std::move(burn);
}

_cold cluster::Json cluster::Manager::burn(void) const
{
    if (this->_replica) return this->replicaState("burn");
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_burn;
}

_cold void cluster::Manager::tipsTick_(void)
{
    // [ui] tips: a feature never used told once, one an hour at most, only while the user is there (a prompt in the last 15 min), never in the autonomous mode
    static std::int64_t checked = 0;
    const std::int64_t now = cluster::now();
    if (!this->config().tips || now - checked < 600) return;
    checked = now;
    if (now - this->_userAt.load() > 900) return;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_autonome.value("on", false)) return;
    }
    const std::filesystem::path file = cluster::data_dir() / "tips.json";
    cluster::Json saved = cluster::read_json(file).value_or(cluster::Json::object());
    if (!saved.is_object()) saved = cluster::Json::object();
    if (now - saved.value("last", std::int64_t{0}) < 3600) return;
    const std::vector<std::string> list = saved.contains("shown") && saved["shown"].is_array() ? saved["shown"].get<std::vector<std::string>>() : std::vector<std::string>();
    const std::set<std::string> shown(list.begin(), list.end());
    for (const auto &[key, text]: cluster::unused_features(*this)) {
        if (shown.contains(key)) continue;
        saved["shown"].push_back(key);
        saved["last"] = now;
        cluster::write_json(file, saved);
        this->notice_("", "tip: " + text + " (shown once; off: Settings > Notifications > Tips)");
        return;
    }
}
