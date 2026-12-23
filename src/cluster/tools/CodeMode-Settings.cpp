/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file CodeMode-Settings.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/tools/CodeMode.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/config/Config.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/control/Mcp.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

/* tools */
namespace {

using cluster::Setting;
using cluster::SettingKind;

constexpr std::size_t SERVERS_SHOWN = 8;    // the servers of the external stats shown, the most called first

_cold std::string tokens_(const std::int64_t n)
{
    // 950 -> "950", 12345 -> "12.3k", 2500000 -> "2.5M"
    std::ostringstream out;
    out << std::fixed << std::setprecision(1);
    if (n >= 1000000) out << static_cast<double>(n) / 1e6 << "M";
    else if (n >= 1000) out << static_cast<double>(n) / 1e3 << "k";
    else return std::to_string(n);
    return out.str();
}

_cold std::string join_(const std::vector<std::string>& list)
{
    std::string out;
    for (const std::string& item: list)
        out += (out.empty() ? "" : ", ") + item;
    return out;
}

_cold std::int64_t n_(const cluster::Json& from, const char* key) {return from.contains(key) && from[key].is_number() ? from[key].get<std::int64_t>() : 0;}

// the share of code mode in a row of the skill's stats: saved of what the calls would have been without it (saved + what stayed in
// context), 0..100; its own "share" is already a percentage, over another base (-1: nothing told)
_cold double share_(const cluster::Json& row)
{
    if (row.contains("context") && row["context"].is_number()) return cluster::saved_percent(n_(row, "saved"), n_(row, "context"));
    return row.contains("share") && row["share"].is_number() ? std::clamp(row["share"].get<double>(), 0.0, 100.0) : -1.0;
}

_cold std::string figures_(const cluster::Json& row)
{
    // one line of codemode stats: what went through code, what stayed direct, what it saved
    std::ostringstream out;
    out << n_(row, "all_calls") << " calls: " << n_(row, "calls") << " in " << n_(row, "runs") << " scripts, " << n_(row, "single") << " single, " << n_(row, "direct")
        << " direct · saved ~" << tokens_(n_(row, "saved")) << " tok";
    if (share_(row) > 0.0) out << " (" << std::fixed << std::setprecision(0) << share_(row) << "%)";
    if (row.contains("usd") && row["usd"].is_number() && row["usd"].get<double>() > 0) out << " · ~$" << std::fixed << std::setprecision(2) << row["usd"].get<double>();
    if (n_(row, "failed") + n_(row, "errors") > 0) out << " · " << n_(row, "failed") + n_(row, "errors") << " failed";
    return out.str();
}

_cold cluster::Json stats_(const cluster::Config& config) {return cluster::codemode_stats(config.mcpStatsPeriod);}

_cold cluster::Json by_(const cluster::Json& stats, const char* group, const std::string& name)
{
    for (const cluster::Json& row: stats.value("by", cluster::Json::object()).value(group, cluster::Json::array()))
        if (row.value("name", std::string()) == name) return row;
    return nullptr;
}

_cold std::string internal_(const cluster::Config& config)
{
    // the profile of xcluster's own code mode, in a few lines
    cluster::CodeMode mode;
    mode.load(cluster::data_dir() / "code-mode.json");
    const cluster::Json report = mode.report();
    const cluster::Json scripts = report.value("scripts", cluster::Json::object());
    const cluster::Json window = report.value("window", cluster::Json::object());
    std::string out = mode.brief(config.mcpCodeMode) + "\n\n" + std::to_string(n_(scripts, "n")) + " scripts, " + std::to_string(n_(scripts, "calls")) + " calls in them, read ~"
        + tokens_(n_(scripts, "read")) + " tok, printed ~" + tokens_(n_(scripts, "printed")) + " tok, saved ~" + tokens_(n_(scripts, "saved")) + " tok\n"
        + std::to_string(n_(window, "heavy")) + " heavy turns of the last " + std::to_string(n_(window, "turns")) + "\n";
    for (const cluster::Json& tool: report.value("tools", cluster::Json::array()))
        out += "\n" + tool.value("tool", std::string()) + ": " + std::to_string(n_(tool, "calls")) + " calls, ~" + tokens_(n_(tool, "avg")) + " tok each, alone "
            + std::to_string(n_(tool, "alone")) + "%";
    return out + "\n\nSince its last reset (palette: code_mode_reset); Enter: the whole profile";
}

_cold std::string route_help_(const std::string& value)
{
    if (value.empty()) return "the global route (Route of the servers)";
    if (value == "auto") return "learned: xcluster's scripts when they can run, direct for the Direct servers and the ones its scripts called alone";
    if (value == "internal") return "xcluster's execute reaches it (call(server, tool, ...)), its tools out of the list";
    if (value == "external") return "the code-mode skill drives it (its codemode server: search / call / execute, its stats, recipes, sandbox)";
    return "its tools in the list of the global session";
}

} // namespace

_cold cluster::SettingsPage cluster::code_mode_settings_page(const cluster::Config& config)
{
    // Code mode: the stats of xcluster's code mode and of the code-mode skill for a period, the settings of the skill, the route of each
    // custom server (profile > source > global > auto), the profiles
    const std::vector<std::string> routes = {"auto", "internal", "external", "direct"};
    const bool installed = !cluster::codemode_script().empty();
    cluster::SettingsPage page{"code_mode", "Code mode", {}};
    // at a glance (task 11): the key numbers of the period as tiles (the web page, the window); a line elsewhere
    page.settings.push_back({"code_mode", "cm_summary", "At a glance", SettingKind::Action, {}, "the calls of the period through code (xcluster's code mode "
        "and the skill), the tokens they saved, their cost saved, the failures", false, [installed](const cluster::Config& cf) {
            if (!installed) return std::string("skill not installed");
            const cluster::Json now = stats_(cf);
            if (now.value("reading", false)) return std::string("reading...");
            if (now.contains("error")) return "not read: " + now.value("error", std::string());
            const cluster::Json total = now.value("total", cluster::Json::object());
            std::ostringstream out;
            out << n_(total, "all_calls") << " calls · " << n_(total, "runs") << " scripts · ~" << tokens_(n_(total, "saved")) << " saved";
            if (share_(total) >= 0.0) out << " · " << std::fixed << std::setprecision(0) << share_(total) << "% saved";
            if (total.contains("usd") && total["usd"].is_number() && total["usd"].get<double>() > 0) out << " · ~$" << std::fixed << std::setprecision(2) << total["usd"].get<double>() << " saved";
            out << " · " << n_(total, "failed") + n_(total, "errors") << " failed";
            return out.str();
        }});
    page.settings.push_back({"mcp", "code_stats_period", "Stats · period", SettingKind::Choice, {"1d", "7d", "30d", "all"}, "the period of the stats of the code-mode "
        "skill on this page: the last day, 7 days, 30 days, everything it kept", false, [](const cluster::Config& cf) {return cf.mcpStatsPeriod;}});
    page.settings.push_back({"code_mode", "cm_internal", "Stats · xcluster's code mode", SettingKind::Action, {}, internal_(config), false,
        [](const cluster::Config& cf) {
            cluster::CodeMode mode;
            mode.load(cluster::data_dir() / "code-mode.json");
            return mode.brief(cf.mcpCodeMode);
        }});
    if (!installed) {
        page.settings.push_back({"code_mode", "cm_external", "Stats · the code-mode skill", SettingKind::Action, {}, "the code-mode skill "
            "(~/.claude/skills/code-mode) drives the MCP servers of every Claude Code session through scripts; once installed, its stats, its settings "
            "and the route external are here", false, [](const cluster::Config&) {return std::string("not installed");}});
    } else {
        const cluster::Json stats = stats_(config);
        page.settings.push_back({"code_mode", "cm_external", "Stats · the code-mode skill", SettingKind::Action, {}, "every session of this computer that "
            "used the code-mode skill (codemode.py stats), for the period chosen; read again every minute", false,
            [](const cluster::Config& cf) {
                const cluster::Json now = stats_(cf);
                if (now.value("reading", false)) return std::string("reading...");
                if (now.contains("error")) return "not read: " + now.value("error", std::string());
                return figures_(now.value("total", cluster::Json::object())) + " · " + now.value("scope", cf.mcpStatsPeriod);
            }});
        std::vector<cluster::Json> servers;
        for (const cluster::Json& row: stats.value("by", cluster::Json::object()).value("server", cluster::Json::array()))
            servers.push_back(row);
        std::stable_sort(servers.begin(), servers.end(), [](const cluster::Json& a, const cluster::Json& b) {return n_(a, "all_calls") > n_(b, "all_calls");});
        for (std::size_t i = 0; i < servers.size() && i < SERVERS_SHOWN; ++i) {
            const std::string name = servers[i].value("name", std::string());
            page.settings.push_back({"code_mode", "cm_srv:" + name, "Stats · server " + name, SettingKind::Action, {}, "the calls of the server " + name
                + " in the period, every session that used the skill", false, [name](const cluster::Config& cf) {
                    const cluster::Json row = by_(stats_(cf), "server", name);
                    return row.is_object() ? figures_(row) : std::string("no call in the period");
                }});
        }
        page.settings.push_back({"codemode", "priority", "Skill · priority", SettingKind::Choice, {"tokens", "cost"}, "what the skill asks of the model and its hooks: "
            "tokens first (a subscription: the context kept small) or cost first (the API: fewer calls, each one reads the whole context again); its "
            "config.json, every session", false, [](const cluster::Config&) {return cluster::codemode_setting("priority");}});
        page.settings.push_back({"codemode", "sandbox", "Skill · sandbox", SettingKind::Bool, {}, "its scripts run inside the OS sandbox (bubblewrap): the hidden "
            "files of your home out of reach, the writes limited; off: with your rights", false, [](const cluster::Config&) {return cluster::codemode_setting("sandbox");}});
        page.settings.push_back({"codemode", "remind_after", "Skill · reminder after", SettingKind::Int, {}, "its hook: direct calls in a row on one server "
            "before the model is reminded to use a script; 0: the preset of the priority (tokens 3, cost 2)", false,
            [](const cluster::Config&) {return cluster::codemode_setting("remind_after");}});
        page.settings.push_back({"codemode", "compress_over_tokens", "Skill · compress over", SettingKind::Int, {}, "its hook: a direct MCP result over this "
            "many tokens replaced by a preview; 0: the preset of the priority (tokens 6000, cost 9000)", false,
            [](const cluster::Config&) {return cluster::codemode_setting("compress_over_tokens");}});
    }
    page.settings.push_back({"mcp", "code_default", "Route · of the servers", SettingKind::Choice, routes, "the route of the custom servers ([mcp] servers) of the "
        "global session, unless a profile (its mode:) or the server's own route below says otherwise - profile > server > this > auto.\n"
        "internal falls back to direct without a script runner (bypassPermissions, Code mode not off), external without the code-mode skill. "
        "Applied at the next start of the global session", true, [](const cluster::Config& cf) {return cf.mcpCodeDefault;}, route_help_});
    const cluster::Json custom = cluster::mcp_servers(config.mcpServers); // kept: items() of a temporary would dangle
    for (const auto &[name, spec]: custom.items()) {
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](const unsigned char ch) {return std::isalnum(ch) || ch == '-' || ch == '_';})) continue;
        const cluster::CodeRoute route = cluster::code_route(config, name);
        std::vector<std::string> choices = {""};
        choices.insert(choices.end(), routes.begin(), routes.end());
        page.settings.push_back({"mcp_sources", name, "Route · " + name, SettingKind::Choice, choices, "the route of the server " + name + " (empty: the route of the "
            "servers); now " + route.mode + (route.by == "source" ? std::string() : ", by " + route.by) + (route.by.starts_with("profile") ? " - its mode: wins over this" : "")
            + ". Applied at the next start of the global session", true, [name](const cluster::Config& cf) {
                const auto it = cf.mcpSources.find(name);
                return it == cf.mcpSources.end() ? std::string() : it->second;
            }, route_help_});
    }
    for (const cluster::CodeProfile& profile: cluster::code_profiles()) {
        std::string head = "server " + (profile.server.empty() ? std::string("-") : join_(profile.server)) + " · tools "
            + (profile.tools.empty() ? std::string("-") : join_(profile.tools)) + " · mode " + (profile.mode.empty() ? std::string("-") : profile.mode)
            + (profile.shipped ? " · shipped" : " · yours");
        const std::string name = profile.name;
        page.settings.push_back({"code_mode", "cm_prof:" + name, "Profile · " + name, SettingKind::Action, {}, profile.text + "\n\n" + profile.path.string()
            + "\n(a session writes one with its tool code_profile_write; yours: " + cluster::code_profiles_dir().string() + ", the same name replaces a shipped one)", false,
            [head, name](const cluster::Config& cf) {
                const cluster::Json row = by_(stats_(cf), "profile", name);
                return head + (row.is_object() ? " · " + figures_(row) : std::string());
            }});
    }
    return page;
}
