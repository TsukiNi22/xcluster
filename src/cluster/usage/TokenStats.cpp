/**************************************************************\
 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file TokenStats.cpp

File Description:
##  The token statistics (see TokenStats.hpp)
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>

/* project */
#include "cluster/usage/TokenStats.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"

/* type */
#include <filesystem>
#include <functional>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <array>
#include <cmath>
#include <ctime>
#include <tuple>
#include <map>
#include <set>

//----------------------------------------------------------------//
/* TOOLS */

static const std::array<const char*, 4> PERIODS = {"today", "7 days", "30 days", "lifetime"};

// What a row sums in a period: the tokens the limits count, every token, the cost, the turns
struct Acc {
    double counted = 0.0;
    std::int64_t tokens = 0;
    double cost = 0.0;
    std::int64_t turns = 0;
};
using Row = std::array<Acc, 4>;

_cold static cluster::Json acc_json_(const Acc& acc)
{
    return {{"c", std::llround(acc.counted)}, {"t", acc.tokens}, {"$", std::round(acc.cost * 10000.0) / 10000.0}, {"n", acc.turns}};
}

_cold static std::string origin_name_(const std::string& origin)
{
    static const std::map<std::string, std::string> names = {{"user", "prompts (typed)"}, {"mcp", "communication (sessions, global)"}, {"task", "tasks"},
        {"schedule", "schedules"}, {"wake", "callbacks of xcluster"}, {"warm", "keep-warm wake-ups"}, {"compact", "compactions (/compact)"},
        {"agent", "turns of the agent itself"}};
    const std::map<std::string, std::string>::const_iterator found = names.find(origin);
    return found != names.end() ? found->second : origin.empty() ? "not recorded (before 2.1)" : origin;
}

_cold static std::string part_name_(const std::string& id)
{
    static const std::map<std::string, std::string> names = {{"system_prompt", "system prompt"}, {"system_tools", "system tools"}, {"mcp_tools", "MCP tools"},
        {"mcp_instructions", "MCP instructions"}, {"custom_agents", "custom agents"}, {"memory_files", "memory files"}, {"skills", "skills"},
        {"messages", "messages (the conversation)"}};
    const std::map<std::string, std::string>::const_iterator found = names.find(id);
    return found != names.end() ? found->second : id;
}

_cold static std::string tool_kind_(const std::string& tool)
{
    if (tool.starts_with("mcp__xcluster")) return "mcp-internal (xcluster)";
    if (tool.starts_with("mcp__")) return "mcp";
    if (tool == "Skill") return "skills";
    if (tool == "Agent" || tool == "Task") return "agents";
    return "built-in";
}

_cold static void add_(Acc& to, const double counted, const std::int64_t tokens, const double cost = 0.0, const std::int64_t turns = 0)
{
    to.counted += counted;
    to.tokens += tokens;
    to.cost += cost;
    to.turns += turns;
}

_cold static cluster::Json rows_json_(const std::map<std::string, Row>& rows, const std::size_t keep)
{
    // the rows by their weight over 30 days, else over the lifetime; keep: how many at most (the others summed in "others")
    std::vector<std::pair<std::string, Row>> sorted(rows.begin(), rows.end());
    std::sort(sorted.begin(), sorted.end(), [](const std::pair<std::string, Row>& a, const std::pair<std::string, Row>& b) {
        return a.second[2].counted != b.second[2].counted ? a.second[2].counted > b.second[2].counted : a.second[3].counted > b.second[3].counted;
    });
    cluster::Json json = cluster::Json::array();
    Row others{};
    std::size_t rest = 0;
    for (std::size_t i = 0; i < sorted.size(); ++i) {
        if (i >= keep) {
            for (std::size_t p = 0; p < 4; ++p)
                add_(others[p], sorted[i].second[p].counted, sorted[i].second[p].tokens, sorted[i].second[p].cost, sorted[i].second[p].turns);
            ++rest;
            continue;
        }
        cluster::Json values = cluster::Json::array();
        for (const Acc& acc: sorted[i].second)
            values.push_back(acc_json_(acc));
        json.push_back({{"name", sorted[i].first}, {"values", values}});
    }
    if (rest > 0) {
        cluster::Json values = cluster::Json::array();
        for (const Acc& acc: others)
            values.push_back(acc_json_(acc));
        json.push_back({{"name", std::to_string(rest) + " others"}, {"values", values}});
    }
    return json;
}

//----------------------------------------------------------------//
/* FUNCTION */

_cold cluster::Json cluster::token_stats(cluster::Manager& manager, const std::string& session)
{
    const std::int64_t now = cluster::now();
    std::time_t stamp = static_cast<std::time_t>(now);
    std::tm local{};
    ::localtime_r(&stamp, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    const std::array<std::int64_t, 4> from = {static_cast<std::int64_t>(std::mktime(&local)), now - 7 * 86400, now - 30 * 86400, 0};
    std::map<std::string, std::string> names; // a session id: its name (open or closed)
    for (const cluster::Snapshot& s: manager.listLight(true))
        names[s.spec.id] = s.spec.global ? "global" : s.spec.name;
    for (const cluster::SessionSpec& spec: manager.trash())
        names.emplace(spec.id, spec.name + " (closed)");
    std::string only;
    try {
        only = session.empty() ? std::string() : manager.resolve(session);
    } catch (const utils::exception::IException&) {
        only = session;
    }

    const std::vector<cluster::UsageRecord> ledger = manager.usageLedger();
    Row total{};
    std::map<std::string, Row> kinds;
    std::map<std::string, Row> origins;
    std::map<std::string, Row> parts;
    std::map<std::string, Row> toolKinds;
    std::map<std::string, Row> tools;
    std::map<std::string, Row> sessions;
    std::map<std::string, Row> models;
    std::map<std::string, Acc> days;
    std::array<std::int64_t, 4> compactions{};
    std::array<std::int64_t, 4> compacted{};
    std::vector<std::pair<double, std::size_t>> heavy; // the heaviest turns of 30 days: counted, index
    for (std::size_t i = 0; i < ledger.size(); ++i) {
        const cluster::UsageRecord& r = ledger[i];
        if (!only.empty() && r.session != only) continue;
        cluster::UsageSum sum;
        sum.input = r.input;
        sum.cacheWrite = r.cacheWrite;
        sum.cacheWrite1h = r.cacheWrite1h;
        sum.cacheRead = r.cacheRead;
        sum.output = r.output;
        const double counted = cluster::counted_tokens(sum, r.model);
        const std::int64_t tokens = r.tokens + r.cache;
        const double cost = r.costKnown ? r.cost : 0.0;
        // each kind at the price of its model; the thinking is a part of the output
        const cluster::Price w = cluster::weights_of(r.model);
        const std::int64_t thinking = std::min(r.thinking, r.output);
        const double write = w.cacheWrite5m * static_cast<double>(std::max<std::int64_t>(0, r.cacheWrite - r.cacheWrite1h)) + w.cacheWrite1h * static_cast<double>(r.cacheWrite1h);
        const double read = w.cacheRead * static_cast<double>(r.cacheRead);
        const double inSide = w.input * static_cast<double>(r.input) + write + read;
        const std::int64_t inTokens = r.input + r.cacheWrite + r.cacheRead;
        std::int64_t measured = 0;
        for (const auto &[id, size]: r.parts)
            measured += std::max<std::int64_t>(0, size);
        for (std::size_t p = 0; p < 4; ++p) {
            if (r.time < from[p]) continue;
            add_(total[p], counted, tokens, cost, 1);
            add_(kinds["input (new)"][p], w.input * static_cast<double>(r.input), r.input);
            add_(kinds["cache written"][p], write, r.cacheWrite);
            add_(kinds["cache read (the context read again)"][p], read, r.cacheRead);
            add_(kinds["output text"][p], w.output * static_cast<double>(r.output - thinking), r.output - thinking);
            add_(kinds["thinking"][p], w.output * static_cast<double>(thinking), thinking);
            add_(origins[origin_name_(r.origin)][p], counted, tokens, cost, 1);
            // the input side shared by the parts of the context when it ran (every request reads them all)
            if (measured > 0) {
                for (const auto &[id, size]: r.parts) {
                    const double share = static_cast<double>(std::max<std::int64_t>(0, size)) / static_cast<double>(measured);
                    add_(parts[part_name_(id)][p], inSide * share, static_cast<std::int64_t>(std::llround(static_cast<double>(inTokens) * share)));
                }
            } else add_(parts["not measured (before 2.1, another agent)"][p], inSide, inTokens);
            for (const auto &[tool, size]: r.tools) {
                add_(tools[tool][p], 0.0, size, 0.0, 1);
                add_(toolKinds[tool_kind_(tool)][p], 0.0, size, 0.0, 1);
            }
            add_(sessions[names.contains(r.session) ? names.at(r.session) : r.session][p], counted, tokens, cost, 1);
            add_(models[r.model.empty() ? "?" : r.model][p], counted, tokens, cost, 1);
            if (r.compacted > 0 || r.origin == "compact") {
                ++compactions[p];
                compacted[p] += r.compacted;
            }
        }
        if (r.time >= from[2]) {
            add_(days[cluster::day_of(r.time)], counted, tokens, cost, 1);
            heavy.emplace_back(counted, i);
        }
    }
    // tools: by the tokens they brought (not counted: they enter once, then are read again with the context)
    for (std::map<std::string, Row>* table: {&tools, &toolKinds})
        for (auto &[name, row]: *table)
            for (Acc& acc: row)
                acc.counted = static_cast<double>(acc.tokens);

    cluster::Json report = {{"generated", now}, {"periods", PERIODS}, {"session", only.empty() ? cluster::Json() : cluster::Json(names.contains(only) ? names.at(only) : only)},
        {"note", "counted: each kind of tokens at the API price of its model, as input tokens at $4 / M (an estimate: the real weights of the limits of a plan "
            "are not published);context parts: the input side of each turn shared by what filled its context; tools: the tokens their results brought "
            "(~4 characters each, read again at every later step); the turns of xcluster's sessions only"}};
    cluster::Json totals = cluster::Json::array();
    for (const Acc& acc: total)
        totals.push_back(acc_json_(acc));
    report["total"] = totals;
    report["kind"] = rows_json_(kinds, 8);
    report["origin"] = rows_json_(origins, 10);
    report["context"] = rows_json_(parts, 10);
    report["tool_kinds"] = rows_json_(toolKinds, 8);
    report["tools"] = rows_json_(tools, 15);
    for (cluster::Json& row: report["tools"])
        row["kind"] = tool_kind_(row.value("name", std::string()));
    report["sessions"] = rows_json_(sessions, 12);
    report["models"] = rows_json_(models, 8);
    cluster::Json dayRows = cluster::Json::array();
    for (const auto &[day, acc]: days)
        dayRows.push_back({{"day", day}, {"value", acc_json_(acc)}});
    report["days"] = dayRows;
    report["compactions"] = {{"count", compactions}, {"tokens", compacted}};
    std::sort(heavy.begin(), heavy.end(), [](const std::pair<double, std::size_t>& a, const std::pair<double, std::size_t>& b) {return a.first > b.first;});
    cluster::Json heaviest = cluster::Json::array();
    for (std::size_t i = 0; i < heavy.size() && i < 8; ++i) {
        const cluster::UsageRecord& r = ledger[heavy[i].second];
        std::string top;
        std::int64_t most = 0;
        for (const auto &[tool, size]: r.tools)
            if (size > most) {
                most = size;
                top = tool;
            }
        heaviest.push_back({{"time", r.time}, {"session", names.contains(r.session) ? names.at(r.session) : r.session}, {"origin", origin_name_(r.origin)},
            {"counted", std::llround(heavy[i].first)}, {"tokens", r.tokens + r.cache}, {"tool", top.empty() ? cluster::Json() : cluster::Json(top + " " + cluster::human_tokens(most))},
            {"compacted", r.compacted}});
    }
    report["heaviest"] = heaviest;

    // ---- the hot spots: where most of the counted tokens go, and what would spend less (7 days, else the lifetime)
    const std::size_t h = total[1].counted > 0.0 ? 1 : 3;
    const double all = std::max(1.0, total[h].counted);
    std::vector<std::tuple<double, std::string, std::string>> hot;
    const std::function<double(const std::map<std::string, Row>&, const std::string&)> of = [h](const std::map<std::string, Row>& table, const std::string& name) {
        const std::map<std::string, Row>::const_iterator found = table.find(name);
        return found == table.end() ? 0.0 : found->second[h].counted;
    };
    if (const double share = 100.0 * of(kinds, "cache read (the context read again)") / all; share >= 25.0)
        hot.emplace_back(share, "the context read again (cache read)", "long conversations read their whole context at every step: /compact, a new session for a new task");
    static const std::map<std::string, std::string> originAdvice = {{"keep-warm wake-ups", "keep warm only the sessions you come back to ([sessions] keep_warm)"},
        {"callbacks of xcluster", "jobs / tasks done wake the agent: fewer callbacks, grouped"}, {"communication (sessions, global)", "shorter messages between sessions, the global session asks less"},
        {"turns of the agent itself", "its background agents and monitors end in turns of their own"}, {"tasks", "the prompts of the tasks"}, {"schedules", "the frequency of the schedules"},
        {"compactions (/compact)", "a compaction reads the whole context once"}};
    for (const auto &[name, row]: origins)
        if (const double share = 100.0 * row[h].counted / all; share >= 10.0 && originAdvice.contains(name))
            hot.emplace_back(share, name + " (" + std::to_string(row[h].turns) + " turns)", originAdvice.at(name));
    static const std::map<std::string, std::string> partAdvice = {{"skills", "fewer skills / plugins enabled for these sessions"},
        {"MCP tools", "fewer MCP servers, or code-mode for them"}, {"MCP instructions", "fewer MCP servers, or code-mode for them"}, {"memory files", "shorter CLAUDE.md and memory files"},
        {"system tools", "the built-in tools of the agent"}, {"system prompt", "the system prompt (xcluster's part included)"}, {"custom agents", "fewer custom agents"}};
    for (const auto &[name, row]: parts)
        if (const double share = 100.0 * row[h].counted / all; share >= 10.0 && partAdvice.contains(name))
            hot.emplace_back(share, name + " in every request", partAdvice.at(name));
    std::string topTool;
    std::int64_t topTokens = 0;
    for (const auto &[name, row]: tools)
        if (row[h].tokens > topTokens) {
            topTokens = row[h].tokens;
            topTool = name;
        }
    if (topTokens > 20000) {
        const std::string kind = tool_kind_(topTool);
        hot.emplace_back(100.0 * static_cast<double>(topTokens) / all, topTool + " brought " + cluster::human_tokens(topTokens) + " tokens in " + std::to_string(tools[topTool][h].turns) + " turns",
            kind == "mcp" ? "filter its results (code-mode)" : kind.starts_with("mcp-internal") ? "ask xcluster for less (limit, search, summary)"
            : topTool == "Read" ? "read parts of files (offset / limit)" : "smaller results");
    }
    if (sessions.size() > 1)
        for (const auto &[name, row]: sessions)
            if (const double share = 100.0 * row[h].counted / all; share >= 30.0)
                hot.emplace_back(share, "the session " + name, "the biggest one: its context and its turns");
    const double out = of(kinds, "output text") + of(kinds, "thinking");
    if (const double share = 100.0 * of(kinds, "thinking") / all; share >= 15.0 && out > 0.0 && of(kinds, "thinking") / out >= 0.5)
        hot.emplace_back(share, "thinking", "a lower effort for the simple tasks");
    if (compactions[h] > 0)
        hot.emplace_back(0.0, std::to_string(compactions[h]) + " compactions (" + cluster::human_tokens(compacted[h]) + " tokens summarized)", "a context near its window: a new session sooner");
    using Spot = std::tuple<double, std::string, std::string>;
    std::sort(hot.begin(), hot.end(), [](const Spot& a, const Spot& b) {return std::get<0>(a) > std::get<0>(b);});
    cluster::Json hotJson = cluster::Json::array();
    for (const auto &[share, what, advice]: hot)
        hotJson.push_back({{"share", std::round(share * 10.0) / 10.0}, {"what", what}, {"advice", advice}});
    report["hot"] = hotJson;
    report["hot_period"] = PERIODS[h];
    return report;
}

//----------------------------------------------------------------//
/* RENDER */

_cold static std::string percent_(const double part, const double all)
{
    if (all <= 0.0) return "-";
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), "%.1f%%", 100.0 * part / all);
    return text.data();
}

_cold static std::string escape_(const std::string& text)
{
    std::string out;
    for (const char c: text)
        out += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : std::string(1, c);
    return out;
}

_cold std::string cluster::token_stats_text(const cluster::Json& report, const std::string& format, const std::string& sections)
{
    std::set<std::string> shown;
    std::stringstream list(sections);
    for (std::string item; std::getline(list, item, ',');)
        if (!cluster::trim(item).empty()) shown.insert(cluster::trim(item));
    const bool every = shown.empty() || shown.contains("all");
    const std::function<bool(const char*)> has = [&](const char* name) {return every || shown.contains(name);};
    const bool rtk = format == "rtk";
    const bool html = format == "html";
    const cluster::Json totals = report.value("total", cluster::Json::array());
    const std::function<double(std::size_t)> periodAll = [&](const std::size_t p) {return p < totals.size() ? totals[p].value("c", 0.0) : 0.0;};
    std::string out;
    // a table: its title, its head, its rows (cells already as text)
    const std::function<void(const std::string&, const std::vector<std::string>&, const std::vector<std::vector<std::string>>&)> table =
        [&](const std::string& title, const std::vector<std::string>& head, const std::vector<std::vector<std::string>>& rows) {
            if (rows.empty()) return;
            if (rtk) {
                out += "# " + title + "\n";
                for (std::size_t i = 0; i < head.size(); ++i)
                    out += (i ? "|" : "") + head[i];
                out += "\n";
                for (const std::vector<std::string>& row: rows) {
                    for (std::size_t i = 0; i < row.size(); ++i)
                        out += (i ? "|" : "") + row[i];
                    out += "\n";
                }
            } else if (html) {
                out += "<h2>" + escape_(title) + "</h2>\n<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\"><tr>"; // the attributes: the PDF of Qt (no CSS width)
                for (const std::string& cell: head)
                    out += "<th>" + escape_(cell) + "</th>";
                out += "</tr>\n";
                for (const std::vector<std::string>& row: rows) {
                    out += "<tr>";
                    for (const std::string& cell: row)
                        out += "<td>" + escape_(cell) + "</td>";
                    out += "</tr>\n";
                }
                out += "</table>\n";
            } else {
                out += "\n## " + title + "\n\n|";
                for (const std::string& cell: head)
                    out += " " + cell + " |";
                out += "\n|";
                for (std::size_t i = 0; i < head.size(); ++i)
                    out += i == 0 ? " --- |" : " ---: |";
                out += "\n";
                for (const std::vector<std::string>& row: rows) {
                    out += "|";
                    for (const std::string& cell: row)
                        out += " " + cell + " |";
                    out += "\n";
                }
            }
        };
    const std::vector<std::string> periods = {"today", "7 days", "30 days", "lifetime"};
    std::vector<std::string> head = {""};
    head.insert(head.end(), periods.begin(), periods.end());
    // a section of rows by period: counted (its share of the period)
    const std::function<void(const char*, const std::string&, bool)> section = [&](const char* key, const std::string& title, const bool raw) {
        if (!has(key == std::string("tool_kinds") ? "tools" : key)) return;
        std::vector<std::vector<std::string>> rows;
        for (const cluster::Json& row: report.value(key, cluster::Json::array())) {
            std::vector<std::string> cells = {row.value("name", std::string())};
            const cluster::Json values = row.value("values", cluster::Json::array());
            for (std::size_t p = 0; p < 4 && p < values.size(); ++p) {
                const double value = raw ? values[p].value("t", 0.0) : values[p].value("c", 0.0);
                cells.push_back(value <= 0.0 ? "-" : cluster::human_tokens(std::llround(value)) + (raw ? "" : " (" + percent_(value, periodAll(p)) + ")"));
            }
            rows.push_back(cells);
        }
        table(title, head, rows);
    };

    const std::string when = cluster::clock_time(report.value("generated", std::int64_t{0}));
    const cluster::Json session = report.value("session", cluster::Json());
    const std::string title = "Token statistics" + (session.is_string() ? " of " + session.get<std::string>() : std::string()) + " - " + cluster::day_of(report.value("generated", std::int64_t{0})) + " " + when;
    if (rtk) out += title + "\n";
    else if (html) out += "<h1>" + escape_(title) + "</h1>\n<p class=\"note\">" + escape_(report.value("note", std::string())) + "</p>\n";
    else out += "# " + title + "\n\n> " + report.value("note", std::string()) + "\n";
    if (has("total")) {
        std::vector<std::vector<std::string>> rows = {{"counted"}, {"tokens"}, {"cost"}, {"turns"}};
        for (const cluster::Json& value: totals) {
            rows[0].push_back(cluster::human_tokens(value.value("c", std::int64_t{0})));
            rows[1].push_back(cluster::human_tokens(value.value("t", std::int64_t{0})));
            rows[2].push_back(cluster::human_cost(value.value("$", 0.0)));
            rows[3].push_back(std::to_string(value.value("n", 0)));
        }
        table("Total", head, rows);
    }
    section("kind", "By kind of token (counted)", false);
    section("origin", "By origin of the turn (counted)", false);
    section("context", "By part of the context (counted, the input side)", false);
    section("tool_kinds", "Tool results by kind (tokens brought)", true);
    if (has("tools")) {
        std::vector<std::vector<std::string>> rows;
        for (const cluster::Json& row: report.value("tools", cluster::Json::array())) {
            std::vector<std::string> cells = {row.value("name", std::string()), row.value("kind", std::string())};
            const cluster::Json values = row.value("values", cluster::Json::array());
            for (std::size_t p = 0; p < 4 && p < values.size(); ++p)
                cells.push_back(values[p].value("t", 0) <= 0 ? "-" : cluster::human_tokens(values[p].value("t", std::int64_t{0})) + " / " + std::to_string(values[p].value("n", 0)));
            rows.push_back(cells);
        }
        std::vector<std::string> toolHead = {"tool", "kind"};
        toolHead.insert(toolHead.end(), periods.begin(), periods.end());
        table("Tools (tokens brought / turns)", toolHead, rows);
    }
    section("sessions", "By session (counted)", false);
    section("models", "By model (counted)", false);
    if (has("days")) {
        std::vector<std::vector<std::string>> rows;
        for (const cluster::Json& day: report.value("days", cluster::Json::array())) {
            const cluster::Json value = day.value("value", cluster::Json::object());
            rows.push_back({day.value("day", std::string()), cluster::human_tokens(value.value("c", std::int64_t{0})), cluster::human_tokens(value.value("t", std::int64_t{0})),
                cluster::human_cost(value.value("$", 0.0)), std::to_string(value.value("n", 0))});
        }
        table("By day (30 days)", {"day", "counted", "tokens", "cost", "turns"}, rows);
    }
    if (has("heaviest")) {
        std::vector<std::vector<std::string>> rows;
        for (const cluster::Json& turn: report.value("heaviest", cluster::Json::array()))
            rows.push_back({cluster::day_of(turn.value("time", std::int64_t{0})) + " " + cluster::clock_time(turn.value("time", std::int64_t{0})), turn.value("session", std::string()),
                turn.value("origin", std::string()), cluster::human_tokens(turn.value("counted", std::int64_t{0})), cluster::human_tokens(turn.value("tokens", std::int64_t{0})),
                turn.value("tool", cluster::Json()).is_string() ? turn["tool"].get<std::string>() : "-"});
        table("The heaviest turns (30 days)", {"when", "session", "origin", "counted", "tokens", "biggest tool result"}, rows);
    }
    if (has("hot")) {
        std::vector<std::vector<std::string>> rows;
        for (const cluster::Json& spot: report.value("hot", cluster::Json::array())) {
            const double share = spot.value("share", 0.0);
            std::array<char, 16> text{};
            std::snprintf(text.data(), text.size(), "%.1f%%", share);
            rows.push_back({share > 0.0 ? text.data() : "-", spot.value("what", std::string()), spot.value("advice", std::string())});
        }
        if (rows.empty()) rows.push_back({"-", "nothing stands out", "-"});
        table("Hot spots (" + report.value("hot_period", std::string("7 days")) + ", share of the counted tokens)", {"share", "what", "to spend less"}, rows);
    }
    if (html) {
        return "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>" + escape_(title) + "</title><style>"
            "body{font-family:'Noto Sans',sans-serif;font-size:9pt;color:#1b1f24;margin:24px}h1{color:#1a3d7c;border-bottom:2px solid #1a3d7c;padding-bottom:4px}"
            "h2{color:#1a3d7c;margin-top:18px}table{border-collapse:collapse;width:100%;margin:6px 0}th{background:#1a3d7c;color:#fff;text-align:left;padding:3px 6px}"
            "td{padding:3px 6px;border-bottom:1px solid #d8dde6}tr:nth-child(even) td{background:#f3f5f9}"
            ".note{background:#e8effa;border-left:4px solid #1a3d7c;padding:6px 10px}</style></head><body>\n" + out + "</body></html>\n";
    }
    return out;
}

_cold std::string cluster::token_stats_export(const cluster::Json& report, const std::string& format, const std::string& path)
{
    static const std::set<std::string> formats = {"md", "rtk", "json", "html", "pdf"};
    if (!formats.contains(format))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the format: md, rtk, json, html or pdf");
    std::filesystem::path target = path.empty() ? std::filesystem::path() : std::filesystem::path(cluster::expand_home(path));
    std::error_code error;
    if (target.empty()) {
        std::array<char, 32> stamp{};
        const std::time_t now = static_cast<std::time_t>(cluster::now());
        std::tm local{};
        ::localtime_r(&now, &local);
        (void)std::strftime(stamp.data(), stamp.size(), "%Y%m%d-%H%M%S", &local);
        target = cluster::data_dir() / "exports" / ("token-stats-" + std::string(stamp.data()) + "." + format);
    }
    std::filesystem::create_directories(target.parent_path(), error);
    if (format != "pdf") {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << (format == "json" ? report.dump(2, ' ', false, cluster::JSON_LENIENT) + "\n" : cluster::token_stats_text(report, format == "rtk" ? "rtk" : format));
        if (!file) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "cannot write " + target.string());
        return target.string();
    }
    // the PDF: the page printed by the window of xcluster (Qt, offscreen), else a converter found here
    const std::filesystem::path page = target.parent_path() / (target.stem().string() + ".html");
    std::ofstream(page, std::ios::binary | std::ios::trunc) << cluster::token_stats_text(report, "html");
    std::filesystem::remove(target, error);
    const std::vector<std::vector<std::string>> ways = {{cluster::self_exe().string(), "__pdf", page.string(), target.string()}, {"weasyprint", page.string(), target.string()},
        {"wkhtmltopdf", "--quiet", page.string(), target.string()}, {"chromium-browser", "--headless", "--no-sandbox", "--print-to-pdf=" + target.string(), page.string()},
        {"chromium", "--headless", "--no-sandbox", "--print-to-pdf=" + target.string(), page.string()},
        {"google-chrome", "--headless", "--no-sandbox", "--print-to-pdf=" + target.string(), page.string()}};
    for (const std::vector<std::string>& way: ways) {
        (void)cluster::capture(way, "", 60);
        if (std::filesystem::file_size(target, error) > 0 && !error) {
            std::filesystem::remove(page, error);
            return target.string();
        }
        error.clear();
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no way to make a PDF here (xcluster without its window, no weasyprint, "
        "wkhtmltopdf or Chromium): the page is " + page.string());
}
