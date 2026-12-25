/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.cpp

File Description:
##  The settings: read, checked, set, searched, written
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/config/settings/SettingsShared.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/tools/Aliases.hpp"
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_choice, context_override, context_measured
#include "cluster/config/Profiles.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/tools/CodeMode.hpp"
#include "cluster/manager/Method.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Types.hpp"
#include "cluster/agent/Auth.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/app/Name.hpp"
#include <toml++/toml.hpp>
#include <filesystem>
#include <algorithm>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <set>

namespace cluster::settings_detail { // namespace start

/* tools */
_cold std::string join_(const std::vector<std::string>& list)
{
    std::string text;
    for (const std::string& item: list)
        text += (text.empty() ? "" : ", ") + item;
    return text;
}

_cold std::string number_(const double value)
{
    std::ostringstream out;
    out << std::setprecision(10) << value;
    return out.str();
}

} // namespace end

_cold static std::string quote_(const std::string& text)
{
    // a TOML basic string on one line: a line break in a value (a device of the page, the global session) broke the whole file (its defaults at the next start)
    std::string out = "\"";
    for (const char c: text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
            static const char* hex = "0123456789ABCDEF";
            out += std::string("\\u00") + hex[(static_cast<unsigned char>(c) >> 4) & 15] + hex[static_cast<unsigned char>(c) & 15];
        } else {
            out += c;
        }
    }
    return out + "\"";
}

_cold static std::string encode_(const cluster::Setting& setting, const std::string& value)
{
    // The value shown in the page -> its TOML form
    switch (setting.kind) {
        case cluster::SettingKind::Bool: return value == "true" ? "true" : "false";
        case cluster::SettingKind::Int: return std::to_string(std::stol(value));
        case cluster::SettingKind::Float: {
            const std::string number = cluster::settings_detail::number_(std::stod(value));
            return number.find_first_of(".e") == std::string::npos ? number + ".0" : number;
        }
        case cluster::SettingKind::List: {
            std::string out = "[";
            for (const std::string& item: cluster::split(value, ','))
                out += (out.size() > 1 ? ", " : "") + quote_(item);
            return out + "]";
        }
        default: return quote_(value);
    }
}

_cold static std::size_t comment_start_(const std::string& line)
{
    // first # outside a string ("..." or '...'), npos when there is none
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == '\\' && quote == '"') ++i;
            else if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '#') {
            return i;
        }
    }
    return std::string::npos;
}

/* pages */
_cold const std::vector<cluster::Behaviour>& cluster::behaviour_settings(void)
{
    // the settings that change what an agent does: who is told of a change (global | subs | all), taken at the start of an agent only
    // (its tools, its system prompt: started again once idle), the theme of its row on the Overview page; a default for the sessions to
    // come (provider, mode, effort, context) is not one: a session running keeps its own
    static const std::vector<cluster::Behaviour> list = {
        {"policy.default_model", "global", false, "Models"}, {"policy.model_mode", "global", false, "Models"},
        {"policy.default_effort", "global", false, "Models"}, {"policy.effort_mode", "global", false, "Models"},
        {"policy.allowed_models", "global", false, "Models"}, {"policy.allowed_efforts", "global", false, "Models"},
        {"policy.ask_costly", "global", false, "Models"}, {"policy.costly_models", "global", false, "Models"},
        {"policy.costly_efforts", "global", false, "Models"}, {"sessions.budget_usd", "global", false, "Models"},
        {"policy.team", "global", false, "Models"}, {"policy.roles", "global", false, "Models"}, {"policy.cross_review", "all", true, "Models"},
        {"policy.review_with", "global", false, "Models"},
        {"agent.orchestration", "global", false, "Orchestration"}, {"sessions.max_parallel", "global", false, "Orchestration"},
        {"agent.sub_spawn_cap", "all", false, "Orchestration"}, {"sessions.questions_to_global", "global", false, "Orchestration"},
        {"sessions.global_answers", "global", false, "Orchestration"}, {"sessions.bypass_to_global", "global", false, "Orchestration"},
        {"sessions.global_fork", "global", false, "Orchestration"}, {"sessions.global_edit", "global", false, "Orchestration"},
        {"sessions.archive_one_shot", "global", false, "Orchestration"}, {"agent.global_pin", "global", false, "Orchestration"},
        {"agent.taxonomy_edit", "global", false, "Orchestration"}, {"sessions.rewrite_global_prompt", "global", false, "Orchestration"},
        {"sessions.rewrite_sessions_prompt", "global", false, "Orchestration"}, {"agent.allow_bypass", "global", false, "Orchestration"},
        {"agent.work_method", "all", false, "Work method"}, {"agent.work_method_text", "all", false, "Work method"},
        {"agent.work_method_detect", "global", false, "Work method"},
        {"agent.questions", "all", true, "Questions"}, {"agent.question_options", "all", false, "Questions"},
        {"agent.question_count", "all", false, "Questions"}, {"agent.question_categories", "all", false, "Questions"},
        {"agent.workflow", "all", true, "Agent"}, {"agent.extra_args", "subs", true, "Agent"}, {"tooldup.duplicates", "all", true, "Agent"},
        {"agent.sub_read", "subs", false, "Sub-sessions"}, {"agent.sub_tasks", "subs", false, "Sub-sessions"},
        {"agent.sub_schedules", "subs", false, "Sub-sessions"}, {"agent.sub_spawn", "subs", false, "Sub-sessions"},
        {"agent.sub_pin", "subs", false, "Sub-sessions"},
        {"sessions.session_policy", "all", false, "Session trees"}, {"sessions.annex_to_global", "all", false, "Session trees"},
        {"global.prompt", "global", true, "Prompts"}, {"sessions.prompt", "subs", true, "Prompts"},
        {"file.global_prompt", "global", true, "Prompts"}, {"file.sessions_prompt", "subs", true, "Prompts"},
        {"mcp.servers", "global", true, "MCP"}, {"mcp.shared", "subs", true, "MCP"}, {"mcp.code_mode", "global", false, "MCP"},
        {"images.enabled", "all", true, "Images"}, {"images.ask", "all", false, "Images"}, {"images.provider", "all", false, "Images"},
        {"images.max_per_day", "all", false, "Images"},
        {"mcp.code_external", "global", true, "MCP"}, {"mcp.direct_servers", "global", true, "MCP"},
        {"mcp.code_default", "global", true, "MCP"}, {"mcp.code_routing", "global", true, "MCP"},
    };
    return list;
}

_cold const cluster::Behaviour* cluster::setting_behaviour(const std::string& key)
{
    for (const cluster::Behaviour& b: cluster::behaviour_settings())
        if (b.key == key) return &b;
    return nullptr;
}

/* editing */
_cold std::string cluster::setting_next(const cluster::Setting& setting, const std::string& value, const int step)
{
    switch (setting.kind) {
        case cluster::SettingKind::Bool: return value == "true" ? "false" : "true";
        case cluster::SettingKind::Choice: {
            if (setting.choices.empty()) return value;
            auto it = std::find(setting.choices.begin(), setting.choices.end(), value);
            const long size = static_cast<long>(setting.choices.size());
            const long index = it == setting.choices.end() ? 0 : ((it - setting.choices.begin()) + step % size + size) % size;
            return setting.choices[static_cast<std::size_t>(index)];
        }
        case cluster::SettingKind::Int:
            try {
                return std::to_string(std::max(0L, std::stol(value) + step));
            } catch (const std::exception&) {
                return value;
            }
        case cluster::SettingKind::Float:
            try {
                return cluster::settings_detail::number_(std::max(0.0, std::stod(value) + step * 0.5));
            } catch (const std::exception&) {
                return value;
            }
        default: return value;
    }
}

_cold std::string cluster::setting_check(const cluster::Setting& setting, const std::string& value)
{
    try {
        std::size_t used = 0;
        if (setting.kind == cluster::SettingKind::Int) {
            const long number = std::stol(value, &used);
            if (used != cluster::trim(value).size()) return "not an integer";
            if (setting.key.ends_with("port") && (number < 0 || number > 65535)) return "a port: 0 to 65535";
            if (number < 0) return "0 or more";
        } else if (setting.kind == cluster::SettingKind::Float) {
            (void)std::stod(value, &used);
            if (used != cluster::trim(value).size()) return "not a number";
        }
    } catch (const std::exception&) {
        return "not a number";
    }
    if (setting.kind == cluster::SettingKind::Choice && std::find(setting.choices.begin(), setting.choices.end(), value) == setting.choices.end())
        return "one of the choices only";
    if (setting.section == "ui" && setting.key == "name") return cluster::name_check(cluster::trim(value));
    if (setting.key == "context" && (setting.section == "global" || setting.section == "sessions"))
        return cluster::Config::contextWindow(value) ? "" : "auto, or " + cluster::context_expected();
    if (setting.section == "compaction" && setting.kind == cluster::SettingKind::Text)
        return cluster::context_choice(value) ? "" : "auto, " + cluster::context_expected() + ", or same as <" + cluster::settings_detail::join_(cluster::context_types()) + ">";
    if (setting.section == "compaction" && setting.kind == cluster::SettingKind::List)
        for (const std::string& entry: cluster::split(value, ','))
            if (!cluster::trim(entry).empty() && !cluster::context_override(entry)) return "name=size, comma separated (docs=120k): " + cluster::trim(entry);
    return "";
}

_cold bool cluster::settings_set(const cluster::Config& config, const std::string& section, const std::string& key, const std::string& value)
{
    // one option of the settings page by its section / key: written; true when applied at the next start only
    for (const cluster::SettingsPage& page: cluster::settings_pages(config))
        for (const cluster::Setting& setting: page.settings)
            if (setting.section == section && setting.key == key && setting.kind != cluster::SettingKind::Action) {
                if (const std::string why = cluster::setting_check(setting, value); !why.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, section + "." + key + ": " + why);
                cluster::settings_write(config, {{{section, key}, {setting, value}}});
                return setting.restart;
            }
    if (section == "sessions" && key == "keep_warm_ttl") // hidden while keep warm is off
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "sessions.keep_warm_ttl: keep warm is off (sessions.keep_warm first)");
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no option " + section + "." + key);
}

_cold std::vector<cluster::SettingHit> cluster::settings_search(const std::vector<cluster::SettingsPage>& pages, const std::string& query)
{
    // the name: its label (every word typed close to one of its words), its key, section.key; the description: the same,
    // 6 further (a word of a description never before a name close to it). Overview and Debug left out: their lines are the settings of the other
    // pages again (found there), or no setting (a session, a note, a showcase, a sound)
    constexpr float DESCRIPTION = 6.0F;
    std::vector<cluster::SettingHit> hits;
    if (cluster::trim(query).empty()) return hits;
    for (std::size_t p = 0; p < pages.size(); ++p) {
        if (pages[p].section == "overview" || pages[p].section == "debug") continue;
        for (std::size_t i = 0; i < pages[p].settings.size(); ++i) {
            const cluster::Setting& s = pages[p].settings[i];
            std::optional<float> name = cluster::match_words(query, s.label);
            for (const std::string& key: {s.key, s.section + "." + s.key}) {
                if (const std::optional<float> k = cluster::match_score(cluster::trim(query), key); k && (!name || *k < *name)) name = k;
                std::string spaced = key; // "shell_context" found by "shell context"
                std::replace_if(spaced.begin(), spaced.end(), [](const char c) {return c == '_' || c == '.';}, ' ');
                if (const std::optional<float> k = cluster::match_words(query, spaced); k && (!name || *k < *name)) name = k;
            }
            const std::optional<float> about = cluster::match_words(query, s.description);
            if (!name && !about) continue;
            const float described = about ? *about + DESCRIPTION : 1e9F;
            hits.push_back({p, i, name ? std::min(*name, described) : described, name && *name <= described});
        }
    }
    std::stable_sort(hits.begin(), hits.end(), [](const cluster::SettingHit& a, const cluster::SettingHit& b) {return a.score < b.score;});
    if (hits.size() > 50) hits.resize(50);
    return hits;
}

_cold void cluster::settings_write(const cluster::Config& config,
    const std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>>& changes)
{
    if (cluster::demo_enabled()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the demo: the settings are shown, not changed");
    // the settings of the code-mode skill: its own config.json (never config.toml)
    bool others = false;
    for (const auto &[where, change]: changes) {
        if (where.first == "codemode") cluster::codemode_setting_set(where.second, change.second);
        else if (where.first == "toolstate") cluster::tools_state_set(where.second, change.second); // <config>/tools.json, never config.toml
        else if (where.first == "tooldup") cluster::tools_duplicate_set(where.second, change.second); // the same file
        else if (where.first == "aliases") (void)cluster::alias_decide(where.second, change.second, "user"); // <config>/aliases.json
        else others = true;
    }
    if (!others) return;
    // Line edit of config.toml: the value of "key = value" in its [section] is replaced (comment kept), a missing key
    // is added at the end of its section, a missing section at the end of the file; one writer at a time (a change read and written back: never lost)
    static std::mutex writing;
    const std::lock_guard<std::mutex> lock(writing);
    std::vector<std::string> lines;
    {
        std::ifstream in(config.path());
        std::string line;
        while (std::getline(in, line))
            lines.push_back(line);
    }
    for (const auto &[where, change]: changes) {
        const auto &[section, key] = where;
        if (section == "codemode" || section == "toolstate" || section == "tooldup" || section == "aliases") continue;
        const std::string value = encode_(change.first, change.second);
        std::size_t start = lines.size();
        std::size_t end = lines.size();
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::string line = cluster::trim(lines[i]);
            if (line == "[" + section + "]") start = i;
            else if (start != lines.size() && i > start && line.starts_with("[")) {
                end = i;
                break;
            }
        }
        if (start == lines.size()) {
            lines.push_back("");
            lines.push_back("[" + section + "]");
            lines.push_back(key + " = " + value);
            continue;
        }
        bool done = false;
        for (std::size_t i = start + 1; i < end && !done; ++i) {
            const std::string line = cluster::trim(lines[i]);
            if (line.starts_with("#") || line.find('=') == std::string::npos) continue;
            if (cluster::trim(line.substr(0, line.find('='))) != key) continue;
            const std::size_t comment = comment_start_(lines[i]);
            const std::string before = key + " = " + value;
            if (comment == std::string::npos) lines[i] = before;
            else lines[i] = before + std::string(before.size() < comment ? comment - before.size() : 1, ' ') + lines[i].substr(comment);
            done = true;
        }
        if (!done) {
            std::size_t at = end;
            while (at > start + 1 && cluster::trim(lines[at - 1]).empty()) --at;
            lines.insert(lines.begin() + static_cast<long>(at), key + " = " + value);
        }
    }
    std::string text;
    for (const std::string& line: lines)
        text += line + "\n";
    // never a file it could not read at its next start: every other setting back to its default
    if (const std::string why = cluster::Config::check(text); !why.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "config.toml not written: " + why);
    cluster::write_text(config.path(), text);
}

/* the overview */
static std::mutex overview_mutex_;     // NOLINT: the state the core computed

static cluster::Json overview_json_;   // NOLINT

_cold void cluster::overview_status_set(const cluster::Json& status)
{
    std::lock_guard<std::mutex> lock(overview_mutex_);
    overview_json_ = status;
}

_cold cluster::Json cluster::overview_status_get(void)
{
    std::lock_guard<std::mutex> lock(overview_mutex_);
    return overview_json_.is_object() ? overview_json_ : cluster::Json::object();
}

_cold std::string cluster::overview_waits(const std::string& session)
{
    const cluster::Json status = cluster::overview_status_get(); // a replica: the core's one
    for (const cluster::Json& row: status.value("sessions", cluster::Json::array()))
        if (row.value("id", std::string()) == session && row.value("state", std::string()).starts_with("behind"))
            return row.value("detail", std::string());
    return {};
}

/* the accounts */
static std::mutex accounts_mutex_;     // NOLINT: the cache of the core's answer

static cluster::Json accounts_json_;   // NOLINT

_cold void cluster::accounts_status_set(const cluster::Json& status)
{
    std::lock_guard<std::mutex> lock(accounts_mutex_);
    accounts_json_ = status;
}

_cold cluster::Json cluster::accounts_status_get(void)
{
    std::lock_guard<std::mutex> lock(accounts_mutex_);
    return accounts_json_.is_object() ? accounts_json_ : cluster::Json::object(); // nothing yet: no state
}
