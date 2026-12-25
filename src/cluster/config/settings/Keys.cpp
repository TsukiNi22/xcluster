/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Keys.cpp

File Description:
##  The settings: the shortcuts, the suggestions, what is protected
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/config/settings/SettingsShared.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/tools/ToolManager.hpp"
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

/* the keys */
_cold static const std::vector<std::string>& key_names_(void)
{
    static const std::vector<std::string> names = {"Enter", "Tab", "Escape", "Space", "Backspace", "Delete", "Insert", "Home", "End", "PageUp", "PageDown", "Up", "Down", "Left", "Right",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
    return names;
}

_cold static bool key_valid_(const std::string& key)
{
    // modifiers (Ctrl, Alt, Shift, each once) joined by +, then a key: one character (a letter, a digit, a sign, the plus itself: "+", "Ctrl++"), or a name of the list
    std::string modifiers;
    std::string last;
    if (key == "+") return true;
    if (key.size() >= 2 && key.back() == '+' && key[key.size() - 2] == '+') { // "Ctrl++": the plus is the key
        modifiers = key.substr(0, key.size() - 2);
        last = "+";
    } else {
        const std::size_t plus = key.rfind('+');
        modifiers = plus == std::string::npos ? std::string() : key.substr(0, plus);
        last = plus == std::string::npos ? key : key.substr(plus + 1);
    }
    std::set<std::string> used;
    if (!modifiers.empty() || key.find('+') != std::string::npos) {
        for (const std::string& m: cluster::split(modifiers, '+')) {
            if ((m != "Ctrl" && m != "Alt" && m != "Shift") || !used.insert(m).second) return false;
        }
    }
    if (last.size() == 1 && static_cast<unsigned char>(last[0]) > 32) return true;
    return std::find(key_names_().begin(), key_names_().end(), last) != key_names_().end();
}

_cold std::vector<std::string> cluster::setting_invalid_parts(const cluster::Setting& setting, const std::string& value)
{
    std::vector<std::string> bad;
    if (setting.section != "keys") return bad;
    for (const std::string& part: cluster::split(value, '|')) {
        const std::string key = cluster::trim(part);
        if (!key.empty() && !key_valid_(key)) bad.push_back(key);
    }
    return bad;
}

_cold static std::string key_canon_(const std::string& key)
{
    // a key in one spelling: its modifiers in the order Ctrl, Alt, Shift, its key in lower case (Return / Enter, Esc / Escape: one key)
    std::string modifiers;
    std::string last;
    if (key == "+") return "+";
    if (key.size() >= 2 && key.back() == '+' && key[key.size() - 2] == '+') {
        modifiers = key.substr(0, key.size() - 2);
        last = "+";
    } else {
        const std::size_t plus = key.rfind('+');
        modifiers = plus == std::string::npos ? std::string() : key.substr(0, plus);
        last = plus == std::string::npos ? key : key.substr(plus + 1);
    }
    std::set<std::string> held;
    for (const std::string& m: cluster::split(modifiers, '+'))
        if (!cluster::trim(m).empty()) held.insert(cluster::lower(cluster::trim(m)));
    last = cluster::lower(cluster::trim(last));
    if (last == "return") last = "enter";
    if (last == "esc") last = "escape";
    return (held.contains("ctrl") ? "ctrl+" : "") + std::string(held.contains("alt") ? "alt+" : "") + (held.contains("shift") ? "shift+" : "") + last;
}

_cold std::vector<std::pair<std::string, std::vector<std::string>>> cluster::setting_key_clashes(const std::map<std::string, std::string>& keys,
    const std::string& action)
{
    std::vector<std::pair<std::string, std::vector<std::string>>> clashes;
    const auto mine = keys.find(action);
    if (mine == keys.end()) return clashes;
    const std::function<bool(const std::string&)> graph = [](const std::string& name) {return name.starts_with("graph_");}; // the keys of the graph view: its own
    for (const std::string& part: cluster::split(mine->second, '|')) {
        const std::string key = cluster::trim(part);
        if (key.empty()) continue;
        const std::string canon = key_canon_(key);
        std::vector<std::string> others;
        for (const auto &[other, value]: keys) {
            if (other == action || graph(other) != graph(action)) continue;
            for (const std::string& theirs: cluster::split(value, '|'))
                if (!cluster::trim(theirs).empty() && key_canon_(cluster::trim(theirs)) == canon) {
                    others.push_back(other);
                    break;
                }
        }
        if (!others.empty()) clashes.emplace_back(key, others);
    }
    return clashes;
}

/* the suggestions of a text value */
_cold std::vector<std::string> cluster::setting_suggestions(const cluster::Config& config, const cluster::Setting& setting, const std::string& typed, const bool local)
{
    if (setting.kind != SettingKind::Text && setting.kind != SettingKind::List) return {};
    if (setting.section == "compaction" || (setting.key == "context" && (setting.section == "global" || setting.section == "sessions"))) {
        // the sizes offered (any other typed), "same as" for the types that have no key of before; a list: the size of the entry typed
        const std::size_t comma = setting.kind == SettingKind::List ? typed.rfind(',') : std::string::npos;
        const std::size_t equal = typed.rfind('=');
        const bool list = setting.kind == SettingKind::List;
        if (list && (equal == std::string::npos || (comma != std::string::npos && equal < comma))) return {};
        const std::string head = list ? typed.substr(0, equal + 1) : std::string();
        const std::string word = cluster::lower(cluster::trim(list ? typed.substr(equal + 1) : typed));
        std::vector<std::string> pool = cluster::context_sizes();
        if (setting.section == "compaction" && !list)
            for (const std::string& type: cluster::context_types())
                pool.push_back("same as " + type);
        std::vector<std::string> out;
        const bool whole = typed == setting.value(config) || std::find(pool.begin(), pool.end(), cluster::trim(typed)) != pool.end(); // picked or saved: all offered again
        for (const std::string& choice: pool)
            if (whole || cluster::lower(choice).find(word) != std::string::npos) out.push_back(head + choice);
        return out;
    }
    // a list: the item being typed is the one completed, the others kept
    std::string head;
    std::string word = typed;
    if (setting.kind == SettingKind::List) {
        const std::size_t comma = typed.rfind(',');
        if (comma != std::string::npos) {
            head = typed.substr(0, comma + 1) + (typed.size() > comma + 1 && typed[comma + 1] == ' ' ? " " : "");
            word = cluster::trim(typed.substr(comma + 1));
        }
    }
    if (setting.section == "keys") { // the last alternative: its modifiers kept, then the modifiers left and the keys
        const std::size_t bar = typed.rfind('|');
        const std::string before = bar == std::string::npos ? std::string() : typed.substr(0, bar + 1);
        const std::string alternative = cluster::trim(bar == std::string::npos ? typed : typed.substr(bar + 1));
        const std::size_t plus = alternative.rfind('+');
        const std::string modifiers = plus == std::string::npos ? std::string() : alternative.substr(0, plus + 1);
        const std::string last = plus == std::string::npos ? alternative : alternative.substr(plus + 1);
        std::vector<std::string> pool;
        for (const char* modifier: {"Ctrl", "Alt", "Shift"})
            if (modifiers.find(std::string(modifier) + "+") == std::string::npos) pool.push_back(modifier);
        for (const std::string& name: key_names_())
            pool.push_back(name);
        std::vector<std::pair<float, std::string>> found;
        for (const std::string& name: pool) {
            if (last.empty()) found.emplace_back(0.0F, name);
            else if (const std::optional<float> score = cluster::match_score(last, name)) found.emplace_back(*score, name);
        }
        std::stable_sort(found.begin(), found.end(), [](const std::pair<float, std::string>& a, const std::pair<float, std::string>& b) {return a.first < b.first;});
        std::vector<std::string> out;
        for (std::size_t i = 0; i < found.size() && out.size() < 8; ++i) {
            const bool modifier = found[i].second == "Ctrl" || found[i].second == "Alt" || found[i].second == "Shift";
            const std::string whole = before + (before.empty() || before.back() != '|' ? "" : "") + modifiers + found[i].second + (modifier ? "+" : "");
            if (whole != typed) out.push_back(whole);
        }
        return out;
    }
    const std::string key = setting.key;
    const std::string lowered = [&key]() {std::string s = key; std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));}); return s;}();
    const std::function<bool(const char*)> ends = [&lowered](const char* tail) {return lowered.size() >= std::string(tail).size() && lowered.compare(lowered.size() - std::string(tail).size(), std::string::npos, tail) == 0;};
    std::vector<std::string> pool;
    bool names = true; // ranked by the matching; a path or a program: the entries of the folder / PATH starting with the word
    if (ends("cwd") || ends("dir") || ends("folder") || ends("path") || ends("file") || ends("editor") || setting.section == "commands" || ends("command") || ends("terminal")) {
        if (!local) return {};
        const bool program = setting.section == "commands" || ends("command") || ends("editor") || ends("terminal");
        const bool pathy = word.find('/') != std::string::npos || word.starts_with("~") || word.starts_with(".");
        if (!program || pathy) { // a path: the folder typed, its entries
            std::string dirPart = word.substr(0, word.rfind('/') == std::string::npos ? 0 : word.rfind('/') + 1);
            const std::string base = word.substr(dirPart.size());
            std::error_code error;
            const std::filesystem::path folder = dirPart.empty() ? std::filesystem::path(".") : cluster::expand_home(dirPart);
            for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, error)) {
                const std::string name = entry.path().filename().string();
                if (!base.starts_with(".") && name.starts_with(".")) continue;
                if (name.compare(0, base.size(), base) != 0) continue;
                const bool directory = entry.is_directory(error);
                if (!directory && (ends("cwd") || ends("dir") || ends("folder"))) continue; // a folder wanted
                pool.push_back(dirPart + name + (directory ? "/" : ""));
                if (pool.size() >= 200) break;
            }
            std::sort(pool.begin(), pool.end());
            names = false;
        } else { // a program: the executables of the PATH
            const char* path = std::getenv("PATH");
            std::set<std::string> seen;
            for (const std::string& dir: cluster::split(path != nullptr ? path : "", ':')) {
                std::error_code error;
                for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied, error))
                    if (seen.size() < 6000 && entry.is_regular_file(error) && ::access(entry.path().c_str(), X_OK) == 0) seen.insert(entry.path().filename().string());
            }
            pool.assign(seen.begin(), seen.end());
        }
    } else if (lowered.find("model") != std::string::npos) {
        pool.clear(); // Claude's, as Claude Code last told them (else the known ones)
        if (const std::optional<cluster::Provider> claude = cluster::Auth(config).find("anthropic"))
            for (const auto &[model, description]: cluster::model_choices(config, *claude))
                pool.push_back(model);
    } else if (lowered.find("provider") != std::string::npos || lowered.find("backend") != std::string::npos) {
        pool = {"claude"}; // the drivers, then every provider known: the logins and the API ones (anthropic-api, openrouter, deepseek...), the own ones of config.toml too
        for (const cluster::Provider& provider: cluster::Auth(config).providers())
            if (provider.driver != "voice" && provider.driver != "image" && std::find(pool.begin(), pool.end(), provider.name) == pool.end()) pool.push_back(provider.name);
    } else if (ends("effort") || ends("efforts")) {
        pool = {"low", "medium", "high", "xhigh", "max"};
    } else if (ends("shell") || ends("frontend")) {
        pool = {"tty", "gui", "web"};
    }
    if (pool.empty()) return {};
    std::vector<std::pair<float, std::string>> ranked;
    for (const std::string& item: pool) {
        if (word.empty()) {
            ranked.emplace_back(0.0f, item);
        } else if (!names) {
            ranked.emplace_back(0.0f, item);
        } else if (const std::optional<float> score = cluster::match_score(word, item)) {
            ranked.emplace_back(*score, item);
        }
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const std::pair<float, std::string>& a, const std::pair<float, std::string>& b) {return a.first < b.first;});
    std::vector<std::string> out;
    for (std::size_t i = 0; i < ranked.size() && i < 8; ++i)
        if (head + ranked[i].second != typed) out.push_back(head + ranked[i].second);
    return out;
}

/* the protected settings */
_cold bool cluster::setting_protected(const std::string& section, const std::string& key)
{
    // a shell / a program run as the user, the web opened wider, the permissions of the agents, the tools of the global session
    static const std::set<std::string> keys = {"web.shell", "web.settings", "web.tty_port", "web.tty_remote_port", "web.discovery", "web.app", "usage.transcripts", "web.remote", "web.remote_host", "web.remote_port", "web.approve", "web.https", "web.enabled", "web.port",
        "agent.permission_mode", "agent.allow_bypass", "agent.extra_args", "agent.work_method", "agent.orchestration", "agent.workflow", "agent.work_method_text", "agent.work_method_detect", "agent.work_method_every", "global.permission_mode", "sessions.bypass_to_global", "sessions.global_prompts", "sessions.rewrite_global_prompt", "sessions.rewrite_sessions_prompt", "sessions.global_answers", "sessions.global_fork", "sessions.global_edit", "agent.global_pin", "agent.taxonomy_edit", "agent.sub_read", "agent.sub_tasks", "agent.sub_schedules", "agent.sub_spawn", "agent.sub_spawn_cap", "agent.sub_pin", "global.leads", "global.max_leads", "sessions.session_policy", "sessions.annex_to_global",
        "mcp.servers", "mcp.shared", "orchestrator.sub_add", "orchestrator.sub_kill_own", "orchestrator.sub_see_others", "orchestrator.kill_on_oom", "orchestrator.memory_guard", "orchestrator.guard_free_mb", "ui.editor", "ui.image_viewer", "ui.terminal", "user.editor", "service.terminal", "service.python", "service.frontend", "voice.listen_command", "voice.say_command",
        // the path of a file the global session may then read and write (config_read, config_write): ~/.bashrc, ~/.ssh/id_rsa
        "voice.words", "voice.vocabulary", "global.prompt", "sessions.prompt",
        "codemode.sandbox", "agent.alias_rights"}; // the scripts of the code-mode skill out of the OS sandbox: with the rights of the user
    return section == "commands" || section == "mcp_tools" || section == "plugins" || section.starts_with("plugins.") || section == "tooldup" || section == "limits" || section == "policy" || section == "attachments" || section == "images" || section == "aliases"
        || (section == "sessions" && key == "budget_usd") || keys.contains(section + "." + key);
}

_cold std::vector<std::string> cluster::protected_changes(const std::string& oldToml, const std::string& newToml)
{
    // the protected settings whose value differs between two config.toml texts (unparsable: everything counts as changed)
    std::vector<std::string> changed;
    toml::table before;
    toml::table after;
    try {
        before = toml::parse(oldToml);
        after = toml::parse(newToml);
    } catch (const toml::parse_error&) {
        return {"config.toml (unreadable)"};
    }
    const std::function<std::string(const toml::table&, const std::string&, const std::string&)> value = [](const toml::table& table, const std::string& section, const std::string& key) {
        const toml::node* node = table.at_path(section + "." + key).node();
        if (node == nullptr) return std::string();
        std::ostringstream out;
        out << toml::node_view<const toml::node>(node);
        return out.str();
    };
    std::set<std::string> keys;
    for (const char* section: {"web", "agent", "global", "sessions", "mcp", "ui", "user", "service", "voice", "usage", "limits", "policy", "orchestrator", "attachments"})
        for (const toml::table* table: {before.at_path(section).as_table(), after.at_path(section).as_table()})
            if (table != nullptr)
                for (const auto &[key, node]: *table)
                    if (cluster::setting_protected(section, std::string(key.str()))) keys.insert(std::string(section) + "." + std::string(key.str()));
    for (const char* section: {"commands", "mcp_tools"})
        for (const toml::table* table: {before.at_path(section).as_table(), after.at_path(section).as_table()})
            if (table != nullptr)
                for (const auto &[key, node]: *table)
                    keys.insert(std::string(section) + "." + std::string(key.str()));
    {
        // the plugins: code of repositories run as the user (their links, their ticks)
        std::ostringstream a;
        std::ostringstream b;
        if (const toml::table* t = before.at_path("plugins").as_table()) a << *t;
        if (const toml::table* t = after.at_path("plugins").as_table()) b << *t;
        if (a.str() != b.str()) changed.push_back("plugins");
    }
    for (const std::string& path: keys) {
        const std::size_t dot = path.find('.');
        if (value(before, path.substr(0, dot), path.substr(dot + 1)) != value(after, path.substr(0, dot), path.substr(dot + 1))) changed.push_back(path);
    }
    return changed;
}

_cold bool cluster::web_may(const cluster::Config& config, const std::string& section)
{
    // a device of the web page: the sections it may change ([web] settings: "all", or the sections)
    for (const std::string& s: config.web.settings)
        if (s == "all" || s == section) return true;
    return false;
}
