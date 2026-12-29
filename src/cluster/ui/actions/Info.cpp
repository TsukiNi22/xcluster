/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Info.cpp

File Description:
##  Actions of the front-ends: the texts of the information popups (session, jobs, tokens, context)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/actions/ActionsShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/ui/Gauge.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <ctime>
#include <regex>
#include <mutex>
#include <set>

namespace cluster::actions_detail { // namespace start

_cold std::string cell_(const std::string& text)
{
    // a cell of a markdown table of a popup: one line, its | kept as text
    std::string out;
    for (const char c: cluster::one_line(text, 400))
        out += c == '|' ? std::string("\\|") : std::string(1, c);
    return out;
}

_cold std::string row_(const std::vector<std::string>& cells)
{
    std::string out = "|";
    for (const std::string& c: cells)
        out += " " + cell_(c) + " |";
    return out;
}

_cold std::string agent_line_(const cluster::SubAgent& a, const std::string& where)
{
    // an agent or a shell a session made itself, a row of | id | kind | state | time | what |: the id /kill takes, in the background or in its turn
    const std::int64_t seconds = a.started > 0 ? std::max<std::int64_t>(0, ((a.ended > 0 ? a.ended : cluster::now_ms()) - a.started) / 1000) : 0;
    return row_({a.taskId.empty() ? std::string("-") : a.taskId, std::string(a.kind == "shell" ? "shell" : "agent") + " · " + (a.background ? "background" : "foreground"),
        a.stopping ? std::string("stopping") : a.status, std::to_string(seconds) + " s", cluster::one_line(a.description.empty() ? a.type : a.description, 70) + where});
}

_cold std::string jobs_text_(cluster::Manager& manager)
{
    // everything that runs without a prompt: the !commands (b1...), the heavy jobs of the orchestrator (j1...), the tasks (t1...), the agents and
    // shells the sessions made themselves (their task id), the sessions working; each with the id /kill takes
    std::string out;
    int count = 0;
    const cluster::Json shells = manager.shells();
    for (const cluster::Json& j: shells) {
        if (!j.value("running", false)) continue;
        ++count;
        out += "\n" + row_({j.value("id", std::string()), "!command", "running", std::to_string(j.value("seconds", std::int64_t{0})) + " s", cluster::one_line(j.value("command", std::string()), 70)});
    }
    const cluster::Json heavy = manager.jobsState();
    if (heavy.is_object() && heavy.contains("jobs") && heavy["jobs"].is_array())
        for (const cluster::Json& j: heavy["jobs"]) {
            const std::string state = j.value("state", std::string());
            if (state == "done" || state == "failed" || state == "killed" || state == "cancelled") continue;
            ++count;
            out += "\n" + row_({j.value("id", std::string()), "heavy job", state, "", cluster::one_line(j.value("command", std::string()), 70)
                + (j.value("session", std::string()).empty() ? "" : "  (" + j.value("session", std::string()) + ")")});
        }
    for (const cluster::Task& t: manager.tasks()) {
        if (t.status != "running" && t.status != "queued") continue;
        ++count;
        out += "\n" + row_({t.id, "task", t.status + (t.session.empty() ? "" : " in " + t.session), "", cluster::one_line(t.prompt, 70)});
    }
    const std::vector<cluster::Snapshot> sessions = manager.listLight(true);
    for (const cluster::Snapshot& s: sessions)
        for (const cluster::SubAgent& a: s.agents)
            if (a.status == "running") {
                ++count;
                out += "\n" + agent_line_(a, "  (" + (s.spec.global ? std::string("global") : s.spec.name) + ")");
            }
    for (const cluster::Snapshot& s: sessions)
        if (s.state == cluster::State::Working) {
            ++count;
            out += "\n" + row_({s.spec.id, "session", "working", "", s.spec.name + " (Ctrl+C in it, its prompt empty, stops the turn)"});
        }
    if (count == 0) return "# Background jobs\n\nno !command, heavy job, task, agent or working session runs";
    return "# Background jobs (" + std::to_string(count) + ")\n\n| id | kind | state | time | what |\n|---|---|---|---|---|" + out
        + "\n\n> /kill <id> stops one (b1 a !command, j1 a heavy job, t1 a task, the id of an agent or a shell), /kill all the !commands";
}

_cold std::string jobs_kill_(cluster::Manager& manager, const std::string& which)
{
    if (!which.empty() && which != "all")
        for (const cluster::Snapshot& s: manager.listLight(true))
            for (const cluster::SubAgent& a: s.agents)
                if (a.taskId == which && a.status == "running") {
                    manager.stopAgent(s.spec.id, which);
                    return std::string(a.kind == "shell" ? "shell " : "agent ") + which + " of " + (s.spec.global ? std::string("the global session") : s.spec.name) + " stopping: its session goes on";
                }
    if (which.empty() || which == "all" || (which.size() > 1 && which[0] == 'b' && std::all_of(which.begin() + 1, which.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})))
        return manager.shellKill(which.empty() ? std::string("all") : which);
    if (which.size() > 1 && which[0] == 't' && std::all_of(which.begin() + 1, which.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})) {
        manager.cancelTask(which);
        return "task " + which + " cancelled";
    }
    if (which.size() > 1 && which[0] == 'j') {
        (void)manager.jobsCommand("job_kill", {{"id", which}});
        return "job " + which + " killed";
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no job '" + which + "' (b1 a !command, j1 a heavy job, t1 a task, the id of a running agent or shell: /jobs)");
}

_cold std::string session_info_(cluster::Manager& manager, const std::string& id)
{
    // everything about a session: how it runs (agent, model, thinking, api | auth), where, its conversation, what it used and what limits it
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
    const cluster::SessionSpec& spec = snap->spec;
    const cluster::Metrics& m = snap->metrics;
    const std::string provider = spec.backend.substr(0, spec.backend.find('/'));
    const std::string auth = manager.authKind(spec.backend);
    const std::string model = snap->modelUsed.empty() ? spec.model : snap->modelUsed;
    // a title, its summary, then a table of name | value (each interface boxes it)
    std::string text = "# " + spec.name + " (" + spec.id + ") · " + cluster::state_name(snap->state);
    if (!spec.summary.empty()) text += "\n\n" + spec.summary;
    const std::function<void(const std::string&, const std::string&)> put = [&text](const std::string& name, const std::string& value) {text += "\n" + row_({name, value});};
    text += "\n";
    put("category", spec.category.empty() ? std::string("none (/category <word>)") : spec.category);
    put("tags", spec.tags.empty() ? std::string("none (/tags a b c)") : "#" + cluster::join_labels(spec.tags));
    if (spec.pin.is_object()) put("pinned", spec.pin.value("id", std::string()) + " · " + spec.pin.value("title", std::string()) + " (" + spec.pin.value("by", std::string("user")) + ")");
    put("agent", provider + " · " + (auth == "api" ? "API key (billed per token)" : auth == "auth" ? "login (a subscription)" : "local (no cost)"));
    put("model", (model.empty() ? std::string("the default of the agent") : model) + (spec.model.empty() || spec.model == model ? "" : "  (asked: " + spec.model + ")"));
    put("thinking", spec.effort.empty() ? std::string("default (the one of the agent)") : spec.effort);
    put("mode", spec.mode + " in its folder · extern " + (spec.modeExtern.empty() ? manager.config().externMode + " (setting)" : spec.modeExtern) + " (/mode-extern)");
    const cluster::Json report = manager.reportInfo(spec.id);
    put("report", report.value("rule", std::string()) + " · jobs " + report.value("jobs", std::string()) + " (/report)"
        + (report.contains("kept") ? " · last kept " + cluster::took(cluster::now_ms() - report["kept"].value("at", std::int64_t{0}) * 1000) + " ago" : std::string()));
    put("folder", cluster::short_path(spec.cwd));
    put("conversation", (spec.claudeId.empty() ? std::string("not started") : spec.claudeId) + " · " + std::to_string(cluster::live_turns(m)) + " turn(s)");
    put("tokens", manager.tokensLabel(*snap, false) + " (last turn " + cluster::human_tokens(m.last.total()) + ", cache read " + cluster::human_tokens(cluster::live_total(m).cacheRead)
        + ", thinking " + cluster::human_tokens(cluster::live_total(m).thinking) + ")");
    if (snap->context.at != 0) put("context at most", cluster::context_text(cluster::context_cap(manager.config(), spec)));
    put("context", cluster::human_tokens(m.contextUsed) + " / " + (m.contextWindow > 0 ? cluster::human_tokens(m.contextWindow) : std::string("window not available"))
        + (m.contextWindow > 0 ? " (" + std::to_string(100 * m.contextUsed / m.contextWindow) + "%)" : std::string()));
    const cluster::Config& config = manager.config();
    put("cost", (m.costKnown ? cost_now_(config, *snap) + " (last turn " + cluster::human_cost(m.lastCost) + ")" : std::string("local / unknown"))
        + (config.budget > 0 ? "  · budget " + cluster::human_cost(config.budget) : std::string()));
    const cluster::Json accounts = manager.accountsJson();
    const cluster::Json spent = accounts.is_object() ? cluster::json_field(accounts, "spent", cluster::Json::object()) : cluster::Json::object();
    std::string limits;
    for (const auto &[window, limit]: {std::pair<std::string, double>{"day", config.limits.dailyUsd}, {"week", config.limits.weeklyUsd}, {"month", config.limits.monthlyUsd}})
        if (limit > 0) limits += (limits.empty() ? "" : " · ") + window + " " + cluster::human_cost(spent.value(window, 0.0)) + " / " + cluster::human_cost(limit);
    if (!limits.empty()) put("limits", limits + " (" + config.limits.scope + ")");
    const cluster::UsageReport usage = manager.usage(provider == "claude" ? "anthropic" : provider);
    for (const cluster::UsageWindow& w: usage.windows)
        if (w.used >= 0) put("account", w.name + " window " + account_share_(w) + (w.reset > 0 ? " (reset in " + cluster::took((w.reset - cluster::now()) * 1000) + ")" : ""));
    if (snap->queued > 0) put("queued", std::to_string(snap->queued) + " prompt(s)");
    if (snap->asked() > 0) put("waiting", std::to_string(snap->asked()) + " permission(s)");
    if (!snap->remoteUrl.empty()) put("remote", snap->remoteUrl);
    return text;
}

_cold std::string code_mode_text_(cluster::Manager& manager)
{
    const cluster::Json state = manager.codeMode().state(manager.config().mcpCodeMode, manager.globalBypass());
    const cluster::Json r = manager.codeMode().report();
    std::ostringstream out;
    out << "# Code mode of the MCP of the global session\n\nsetting: " << manager.config().mcpCodeMode << " · now: "
        << (state.value("mode", std::string()) == "code" ? "code mode" : "direct tools") << (state.value("execute", false) == true ? "" : ", no execute") << "\nwhy: " << state.value("reason", std::string()) << "\n";
    if (state.value("mode", std::string()) == "code") {
        out << "kept direct:";
        for (const cluster::Json& tool: cluster::json_field(state, "direct", cluster::Json::array()))
            out << " " << tool.get<std::string>();
        out << "\n";
    }
    const cluster::Json scripts = cluster::json_field(r, "scripts", cluster::Json::object());
    out << "\n## Scripts\n\n| scripts | calls | read | printed | saved |\n|---|---|---|---|---|\n"
        << row_({std::to_string(scripts.value("n", 0)), std::to_string(scripts.value("calls", 0)), "~" + cluster::human_tokens(scripts.value("read", std::int64_t{0})),
            "~" + cluster::human_tokens(scripts.value("printed", std::int64_t{0})), "~" + cluster::human_tokens(std::max<std::int64_t>(0, scripts.value("saved", std::int64_t{0})))}) << "\n\n";
    out << "last turns with its tools: " << r["window"].value("turns", 0) << " (" << r["window"].value("heavy", 0) << " with 3+ calls or a big answer)\n";
    if (!cluster::json_field(r, "tools", cluster::Json::array()).empty()) out << "\n## Tools\n\n| tool | calls | tokens an answer | called alone |\n|---|---|---|---|\n";
    for (const cluster::Json& tool: cluster::json_field(r, "tools", cluster::Json::array()))
        out << row_({tool.value("tool", std::string()), std::to_string(tool.value("calls", 0)), "~" + cluster::human_tokens(tool.value("avg", std::int64_t{0})),
            std::to_string(tool.value("alone", 0)) + "%"}) << "\n";
    if (!cluster::json_field(r, "servers", cluster::Json::object()).empty()) out << "\n## Custom servers in scripts\n\n| server | scripts | calls | tokens | next start |\n|---|---|---|---|---|\n";
    const cluster::Json eachServer = cluster::json_field(r, "servers", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[server, kept]: eachServer.items())
        out << row_({server, std::to_string(kept.value("scripts", 0)), std::to_string(kept.value("calls", 0)), "~" + cluster::human_tokens(kept.value("tokens", std::int64_t{0})),
            kept.value("direct", false) == true ? "direct (single small calls)" : "in scripts"}) << "\n";
    out << "\n> forget it: palette > code_mode_reset";
    return out.str();
}

_cold std::string tokens_text_(cluster::Manager& manager, const std::string& args)
{
    // /tokens [all|<sections>] - a popup; /tokens export <md|pdf|html|json|rtk> [file] - a file, its path
    std::vector<std::string> words;
    std::stringstream stream(args);
    for (std::string word; stream >> word;)
        words.push_back(word);
    cluster::Json request = {{"cmd", "token_stats"}, {"format", "md"}, {"sections", words.empty() ? "total,kind,origin,context,tools,hot" : words[0]}};
    if (!words.empty() && words[0] == "export")
        request = {{"cmd", "token_stats"}, {"export", words.size() > 1 ? words[1] : "pdf"}, {"path", words.size() > 2 ? cluster::expand_home(words[2]).string() : ""}};
    if (manager.replica()) {
        const cluster::Json data = manager.call(request);
        return data.is_string() ? data.get<std::string>() : "written: " + data.value("path", std::string());
    }
    const cluster::Json report = cluster::token_stats(manager);
    if (request.contains("export")) return "written: " + cluster::token_stats_export(report, request["export"].get<std::string>(), request["path"].get<std::string>());
    return cluster::token_stats_text(report, "md", request["sections"].get<std::string>());
}

_cold std::string gauge_(const double used, const int cells)
{
    // a gauge of the popups: its filled part, the rest, its percent (each interface colours it by its level: ok, warn past 60%, error past 85%)
    const int full = static_cast<int>(std::clamp(used, 0.0, 1.0) * cells + 0.5);
    std::string bar;
    for (int k = 0; k < cells; ++k)
        bar += k < full ? "█" : "░";
    return bar + " " + cluster::percent_label(used * 100.0);
}

_cold std::string limit_gauge_(const double used, const int cells)
{
    // the gauge of a limit of a plan: filled in eighths of a cell, its percent as precise as the account tells it
    static const std::array<const char*, 8> PART = {"", "▏", "▎", "▍", "▌", "▋", "▊", "▉"};
    const int eighths = static_cast<int>(std::clamp(used, 0.0, 1.0) * cells * 8 + 0.5);
    std::string bar;
    for (int k = 0; k < cells; ++k) {
        const int here = std::clamp(eighths - k * 8, 0, 8);
        bar += here == 8 ? "█" : here > 0 ? PART[static_cast<std::size_t>(here)] : "░";
    }
    return bar + " " + cluster::limit_label(used * 100.0);
}

_cold std::string share_(const std::int64_t part, const std::int64_t whole)
{
    // the share of a part of the context: a bar of 10 (one at least when it holds something), its percent (each interface colours it in the accent)
    const double share = whole > 0 ? static_cast<double>(part) / static_cast<double>(whole) : 0.0;
    const int full = std::max(part > 0 ? 1 : 0, static_cast<int>(std::clamp(share, 0.0, 1.0) * 10 + 0.5));
    std::string bar;
    for (int k = 0; k < 10; ++k)
        bar += k < full ? "■" : "□";
    const int percent = static_cast<int>(share * 100 + 0.5);
    return bar + " " + (percent == 0 && part > 0 ? std::string("<1") : std::to_string(percent)) + "%";
}

_cold std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args)
{
    // /context: what fills the context of a session (the one shown, or the one named) - its gauge, the auto-compact, its parts as claude tells them,
    // its messages by kind, the tokens and cost of its turns; /context all: every session of this instance (the global one, its sub-sessions), their
    // context and usage side by side, their sum
    const std::string arg = cluster::trim(args);
    const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::function<std::pair<std::int64_t, std::int64_t>(const cluster::Snapshot&)> fill = [](const cluster::Snapshot& s) {
        const bool parts = s.context.at != 0 && !s.context.parts.empty(); // its parts told by claude after its last turn: their total may be ahead
        const std::int64_t used = parts ? std::max(s.context.total, s.metrics.contextUsed) : s.metrics.contextUsed;
        return std::make_pair(used, std::max<std::int64_t>({parts ? s.context.window : 0, s.metrics.contextWindow, 0})); // 0: not told
    };
    const std::function<std::string(const cluster::Snapshot&)> label = [](const cluster::Snapshot& s) {
        return s.spec.global ? std::string("global session") : s.spec.id + " · " + cluster::one_line(s.spec.name, 28);
    };
    if (arg == "all" || arg == "*") {
        const std::vector<cluster::Snapshot> all = manager.shown();
        if (all.empty()) return "# Context · every session of this instance\n\nno session open";
        std::int64_t inContext = 0;
        std::int64_t tokens = 0;
        double cost = 0.0;
        int turns = 0;
        const cluster::Snapshot* fullest = nullptr;
        double most = -1.0;
        std::string table = row_({"session", "state", "context", "used / window", "tokens", "cost", "turns"}) + "\n|---|---|---|---|---|---|---|";
        for (const cluster::Snapshot& s: all) {
            const auto [used, window] = fill(s);
            const double ratio = window > 0 ? static_cast<double>(used) / static_cast<double>(window) : -1.0;
            const std::string guess = s.metrics.estimated ? "~" : "";
            inContext += used;
            tokens += cluster::live_total(s.metrics).total();
            cost += cluster::live_cost(manager.config(), s);
            turns += cluster::live_turns(s.metrics);
            if (ratio > most) {
                most = ratio;
                fullest = &s;
            }
            table += "\n" + row_({(s.spec.id == session ? "● " : "") + label(s), cluster::state_name(s.state), window > 0 ? gauge_(ratio, 10) : std::string("-"),
                guess + cluster::human_tokens(used) + " / " + (window > 0 ? cluster::human_tokens(window) : std::string("n/a")), manager.tokensLabel(s, true),
                s.metrics.costKnown ? cost_now_(manager.config(), s) : std::string("-"), std::to_string(cluster::live_turns(s.metrics))});
        }
        table += "\n" + row_({"all (" + std::to_string(all.size()) + ")", "", "", cluster::human_tokens(inContext), cluster::human_tokens(tokens), cluster::human_cost(cost), std::to_string(turns)});
        std::string text = "# Context · every session of this instance (" + std::to_string(all.size()) + ")\n\n";
        text += "in context: " + cluster::human_tokens(inContext) + " over " + std::to_string(all.size()) + " session(s)";
        if (fullest != nullptr) text += "\nthe fullest: " + label(*fullest) + " · " + gauge_(most, 20);
        text += "\nused: " + cluster::human_tokens(tokens) + " tokens · " + cluster::human_cost(cost) + " · " + std::to_string(turns) + " turn(s) (this run of xcluster)";
        return text + "\n\n" + table + "\n\n> ● the session shown · the global session first, its sub-sessions after · /context <id>: one of them · /usage: the account";
    }
    const std::string id = arg.empty() ? session : arg;
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, arg.empty() ? "no session" : "no session " + arg + " (/context all: every one)");
    const cluster::Snapshot& s = *snap;
    const cluster::Metrics& m = s.metrics;
    const cluster::ContextUsage& c = s.context;
    const bool parts = c.at != 0 && !c.parts.empty();
    const auto [used, window] = fill(s);
    const std::string guess = m.estimated && used == m.contextUsed ? "~" : ""; // guessed while its turn streams, the real one once the API tells it
    const std::int64_t buffer = parts && c.threshold > 0 ? std::max<std::int64_t>(0, window - c.threshold) : 0;
    const std::string model = !s.modelUsed.empty() ? s.modelUsed : !s.spec.model.empty() ? s.spec.model : s.spec.backend;
    std::string text = "# Context · " + label(s) + "\n\n";
    if (window <= 0) // another agent than Claude Code: not told, never a gauge against a guess
        return text + "used: " + (used > 0 ? cluster::human_tokens(used) : std::string("not available")) + "\nwindow: not available\nmodel: " + model
            + "\nstate: " + cluster::state_label(s);
    text += "used: " + gauge_(static_cast<double>(used) / static_cast<double>(window), 20) + " · " + guess + cluster::human_tokens(used) + " / " + cluster::human_tokens(window);
    if (parts && c.threshold > 0)
        text += "\nauto-compact: at " + cluster::human_tokens(c.threshold) + " (" + std::to_string(c.threshold * 100 / window) + "%) · "
            + cluster::human_tokens(std::max<std::int64_t>(0, c.threshold - used)) + " before it";
    else if (parts) text += "\nauto-compact: off";
    if (s.spec.backend.starts_with("anthropic") || s.spec.backend.starts_with("claude") || parts)
        text += "\nat most: " + cluster::context_text(cluster::context_cap(manager.config(), s.spec)) + " (/context <size>: this session's own)";
    if (const std::string waits = cluster::overview_waits(s.spec.id); !waits.empty())
        text += "\nwaits: " + waits + " (/update session: now)";
    text += "\nfree: " + cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer)) + "\nmodel: " + model + "\nstate: " + cluster::state_label(s);
    if (parts) {
        // what fills it, as claude tells it (its /context): the parts in it - what came since counted in its messages (~: guessed until it tells
        // them again) -, the room kept for the compaction, the free room
        text += "\n\n## What fills it\n\n" + row_({"part", "tokens", "share of the window"}) + "\n|---|---|---|";
        std::int64_t told = 0;
        for (const cluster::ContextPart& part: c.parts)
            if (part.kind == "used" && part.tokens > 0) told += part.tokens;
        std::int64_t since = std::max<std::int64_t>(0, used - told);
        std::string aside;
        for (const cluster::ContextPart& part: c.parts) {
            const std::int64_t tokens = part.tokens + (part.kind == "used" && part.id == "messages" ? std::exchange(since, 0) : 0);
            if (tokens <= 0 || part.kind == "free" || part.kind == "buffer") continue;
            if (part.kind != "used") {
                aside += (aside.empty() ? "" : ", ") + part.name + " " + cluster::human_tokens(part.tokens);
                continue;
            }
            text += "\n" + row_({part.name, (tokens != part.tokens ? "~" : "") + cluster::human_tokens(tokens), share_(tokens, window)});
        }
        if (since > 0) text += "\n" + row_({"Messages", "~" + cluster::human_tokens(since), share_(since, window)});
        if (buffer > 0) text += "\n" + row_({"kept for the auto-compact", cluster::human_tokens(buffer), share_(buffer, window)});
        text += "\n" + row_({"free", cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer)), share_(std::max<std::int64_t>(0, window - used - buffer), window)});
        if (!aside.empty()) text += "\n\n> not in it (deferred, loaded when used): " + aside;
        if (!c.messages.empty()) {
            std::int64_t messages = 0;
            for (const auto &[kind, count]: c.messages)
                messages += std::max<std::int64_t>(0, count);
            text += "\n\n## Its messages by kind\n\n" + row_({"kind", "tokens", "share of the messages"}) + "\n|---|---|---|";
            for (const auto &[kind, count]: c.messages)
                if (count > 0) text += "\n" + row_({kind, cluster::human_tokens(count), share_(count, messages)});
        }
        const std::int64_t age = std::max<std::int64_t>(0, now - c.at);
        text += "\n\n> its parts told by claude (at its start, while a turn runs, after it; ~: Messages with what came since, from the tokens of the API) "
            + (age < 60 ? std::string("just now") : age < 3600 ? std::to_string(age / 60) + " min ago"
            : std::to_string(age / 3600) + " h ago");
    }
    // its tokens: the last turn, the one running (guessed while it streams), since its start
    const std::function<std::string(const cluster::Usage&)> fresh = [](const cluster::Usage& u) {return cluster::human_tokens(u.input + u.cacheCreation + u.output);};
    text += "\n\n## Its tokens\n\n" + row_({"", "new", "cache read", "output", "cost"}) + "\n|---|---|---|---|---|";
    if (m.last.total() > 0)
        text += "\n" + row_({"the last turn", fresh(m.last), cluster::human_tokens(m.last.cacheRead), cluster::human_tokens(m.last.output), m.costKnown ? cluster::human_cost(m.lastCost) : "-"});
    if (s.state == cluster::State::Working && m.current.total() > 0) {
        const std::optional<double> running = m.costKnown ? cluster::turn_cost(manager.config(), m, model) : std::nullopt;
        const std::string mark = m.estimated ? "~" : "";
        text += "\n" + row_({"this turn (running)", mark + fresh(m.current), mark + cluster::human_tokens(m.current.cacheRead), mark + cluster::human_tokens(m.current.output),
            running ? "~" + cluster::human_cost(*running) : std::string("-")});
    }
    const cluster::Usage since = cluster::live_total(m);
    text += "\n" + row_({"since its start", fresh(since), cluster::human_tokens(since.cacheRead), cluster::human_tokens(since.output), m.costKnown ? cost_now_(manager.config(), s) : "-"});
    text += "\n\nturns: " + std::to_string(cluster::live_turns(m));
    return text + "\n\n> /context all: every session of this instance · /usage: the account and its windows";
}

} // namespace end

std::optional<cluster::GaugeParts> cluster::gauge_parts(const std::string& text)
{
    // a gauge (█ filled, ░ the rest) or a share (■ / □), as written by gauge_ / share_ above
    static const std::array<std::string, 11> glyphs = {"█", "░", "■", "□", "▏", "▎", "▍", "▌", "▋", "▊", "▉"}; // the last ones: parts of a cell
    const std::function<int(std::size_t)> glyph = [&text](const std::size_t at) {
        for (std::size_t g = 0; g < glyphs.size(); ++g)
            if (text.compare(at, glyphs[g].size(), glyphs[g]) == 0) return static_cast<int>(g);
        return -1;
    };
    cluster::GaugeParts parts;
    while (parts.from < text.size() && glyph(parts.from) < 0)
        ++parts.from;
    if (parts.from == text.size()) return std::nullopt;
    parts.to = parts.from;
    for (int g = glyph(parts.to); g >= 0; g = glyph(parts.to)) {
        parts.share = parts.share || g == 2 || g == 3;
        (g == 1 || g == 3 ? parts.rest : parts.filled) += glyphs[static_cast<std::size_t>(g)];
        parts.to += glyphs[static_cast<std::size_t>(g)].size();
    }
    const std::size_t digit = text.find_first_of("0123456789", parts.to);
    parts.percent = digit != std::string::npos && digit <= parts.to + 2 ? std::atoi(text.c_str() + digit) : 0;
    return parts;
}
