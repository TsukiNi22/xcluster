/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Aliases.cpp

File Description:
##  The alias registry: the aliases of the shell (read in the
##  background, cached), the category and default of each, the
##  decisions of the user and of the sessions
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>

/* project */
#include "cluster/config/Settings.hpp"
#include "cluster/tools/Aliases.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/app/Demo.hpp"

/* type */
#include <system_error>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>
#include <ctime>
#include <mutex>
#include <set>

constexpr const char* LISTING_MARK = "__CLUSTER_ALIASES__";

_cold static std::string whole_(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

_cold static std::filesystem::path listing_path_(void)
{
    const char* given = std::getenv("XCLUSTER_SHELL_ALIASES"); // the tests: a listing of their own, the shell never started
    return given && *given ? std::filesystem::path(given) : cluster::data_dir() / "shell-aliases";
}

_cold static void scan_(void)
{
    // the shell of the user started once (interactive, a session of its own: else it takes the terminal)
    const char* env = std::getenv("SHELL");
    const std::string shell = env && *env ? env : "/bin/sh";
    std::vector<std::string> command = {shell, "-ic", std::string("echo ") + LISTING_MARK + "; alias"};
    if (cluster::has_command("setsid")) command.insert(command.begin(), {"setsid", "-w"});
    const std::string out = cluster::capture(command, "", 15).out;
    const std::size_t mark = out.find(LISTING_MARK);
    if (mark == std::string::npos) return; // a shell which gave nothing: the last listing kept
    std::error_code error;
    std::filesystem::create_directories(cluster::data_dir(), error);
    cluster::write_text(listing_path_(), out.substr(out.find('\n', mark) + 1));
}

_cold static void refresh_(const bool wait)
{
    static std::once_flag once;
    const char* given = std::getenv("XCLUSTER_SHELL_ALIASES");
    if ((given && *given) || cluster::demo_enabled()) return;
    std::call_once(once, [wait]() {
        std::error_code error;
        if (wait && !std::filesystem::exists(listing_path_(), error)) scan_();
        else std::thread([]() {
            try {
                scan_();
            } catch (const std::exception&) { // the cache not written: read again at the next start
            }
        }).detach();
    });
}

_cold static std::map<std::string, std::string> shell_(const bool wait)
{
    static std::mutex reading;
    static std::filesystem::path read;
    static std::filesystem::file_time_type at;
    static std::map<std::string, std::string> names;
    refresh_(wait);
    const std::lock_guard<std::mutex> lock(reading);
    const std::filesystem::path file = listing_path_();
    std::error_code error;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);
    if (error) return {};
    if (file != read || time != at) {
        names = cluster::alias_parse(whole_(file));
        read = file;
        at = time;
    }
    return names;
}

// the registry as it is on the disk; broken: a file written by hand which is not JSON
_cold static cluster::Json registry_(bool* broken = nullptr)
{
    const std::string text = whole_(cluster::aliases_path());
    if (broken) *broken = false;
    if (cluster::trim(text).empty()) return cluster::Json::object();
    const cluster::Json file = cluster::Json::parse(text, nullptr, false);
    if (file.is_discarded() || !file.is_object()) {
        if (broken) *broken = true;
        return cluster::Json::object();
    }
    return cluster::json_field(file, "aliases", cluster::Json::object());
}

_cold static std::string text_(const cluster::Json& from, const char* key)
{
    return cluster::json_field(from, key, std::string()).get<std::string>();
}

_cold static std::string first_word_(const std::string& command)
{
    std::istringstream words(command);
    for (std::string word; words >> word;) {
        if (word == "command" || word == "builtin" || word == "sudo" || word == "exec" || word == "nohup" || word.starts_with('-') || word.find('=') != std::string::npos) continue;
        return word;
    }
    return {};
}

// what a value runs which locks, ends the session or deletes; the aliases it goes through followed
_cold static bool runs_danger_(const std::string& name, const std::string& value, const std::map<std::string, std::string>& shell, const int depth)
{
    static const std::set<std::string> dangerous = {"lock", "swaylock", "hyprlock", "i3lock", "loginctl", "shutdown", "poweroff", "reboot", "halt",
        "logout", "exit", "pkill", "killall", "kill", "rm", "shred", "dd", "mkfs"};
    std::string part;
    std::vector<std::string> parts;
    for (const char c: value) {
        if (c == ';' || c == '&' || c == '|') {
            parts.push_back(part);
            part.clear();
        } else part += c;
    }
    parts.push_back(part);
    for (const std::string& command: parts) {
        std::string word = first_word_(command);
        const bool escaped = word.starts_with('\\');
        if (escaped) word.erase(0, 1);
        if (word.empty() || word == name) continue; // rm='rm -i': itself, with options
        if (dangerous.contains(std::filesystem::path(word).filename().string())) return true;
        if (!escaped && depth < 8 && shell.contains(word) && runs_danger_(word, shell.at(word), shell, depth + 1)) return true;
    }
    return false;
}

_cold static bool editor_(const std::string& name)
{
    return name == "vi" || name == "vim" || name == "nvim" || name == "nano" || name == "emacs";
}

_cold static bool decision_(const std::string& decision)
{
    return decision == "keep" || decision == "bypass" || decision == "refuse";
}

_cold static cluster::Alias alias_(const std::string& name, const cluster::Json& entry, const std::map<std::string, std::string>& shell)
{
    cluster::Alias alias;
    const std::string recorded = text_(entry, "value");
    alias.name = name;
    alias.value = shell.contains(name) ? shell.at(name) : recorded;
    std::map<std::string, std::string> all = shell;
    all[name] = alias.value;
    alias.category = cluster::alias_category(name, all);
    alias.standard = cluster::alias_standard(name, alias.category);
    alias.decision = "undecided";
    if (!entry.is_object()) return alias;
    alias.by = text_(entry, "by");
    alias.note = text_(entry, "note");
    alias.decided = text_(entry, "decided");
    if (!decision_(text_(entry, "decision"))) return alias;
    if (!recorded.empty() && recorded != alias.value) alias.note = "value changed since the decision (" + text_(entry, "decision") + " of " + alias.by + ")";
    else alias.decision = text_(entry, "decision");
    return alias;
}

/* listed first: the undecided ones nobody proposed for, by category; then the decided ones */
_cold static int rank_(const cluster::Alias& a)
{
    const int category = a.category == "dangerous" ? 1 : a.category == "replaces" ? 2 : 3;
    return a.decision != "undecided" ? category + 4 : a.by.empty() ? category : 0;
}

_cold std::map<std::string, std::string> cluster::alias_parse(const std::string& listing)
{
    std::map<std::string, std::string> names;
    std::istringstream lines(listing);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("alias ")) line.erase(0, line.starts_with("alias -- ") ? 9 : 6);
        const std::size_t equal = line.find('=', 1);
        if (equal == std::string::npos) continue;
        std::string name = line.substr(0, equal);
        if (name.size() >= 2 && name.front() == '\'' && name.back() == '\'') name = name.substr(1, name.size() - 2);
        if (name.empty() || name.find_first_of(" \t\"'") != std::string::npos) continue; // noise of the start of the shell
        std::string value = line.substr(equal + 1);
        const bool ansi = value.starts_with("$'");
        if (ansi) value.erase(0, 1);
        if (value.starts_with('\'')) {
            std::string more;
            while ((value.size() < 2 || !value.ends_with('\'')) && std::getline(lines, more))
                value += "\n" + more;
            value = value.size() < 2 ? std::string() : value.substr(1, value.size() - 2);
            const std::string quote = ansi ? "\\'" : "'\\''";
            for (std::size_t at = value.find(quote); at != std::string::npos; at = value.find(quote, at + 1))
                value.replace(at, quote.size(), "'");
        }
        names[name] = value;
    }
    return names;
}

_cold std::string cluster::alias_category(const std::string& name, const std::map<std::string, std::string>& shell)
{
    static const std::set<std::string> builtins = {"cd", "echo", "test", "kill", "pwd", "printf", "read", "history", "type", "time", "which", "source",
        "exit", "export", "set", "unset", "jobs", "fg", "bg", "wait", "exec", "eval", "trap", "umask", "ulimit"};
    if (shell.contains(name) && runs_danger_(name, shell.at(name), shell, 0)) return "dangerous";
    return builtins.contains(name) || cluster::has_command(name) ? "replaces" : "shortcut";
}

_cold std::string cluster::alias_standard(const std::string& name, const std::string& category)
{
    if (editor_(name)) return "refuse"; // interactive: an agent waits for it forever
    return category == "shortcut" ? "keep" : "bypass";
}

_cold std::vector<cluster::Alias> cluster::alias_list(const bool wait)
{
    const std::map<std::string, std::string> shell = shell_(wait);
    const cluster::Json registry = registry_();
    std::set<std::string> names;
    for (const auto &[name, value]: shell)
        names.insert(name);
    for (cluster::Json::const_iterator it = registry.begin(); it != registry.end(); ++it)
        names.insert(it.key());
    std::vector<cluster::Alias> list;
    for (const std::string& name: names)
        list.push_back(alias_(name, cluster::json_field(registry, name.c_str(), cluster::Json()), shell));
    std::stable_sort(list.begin(), list.end(), [](const cluster::Alias& a, const cluster::Alias& b) {return rank_(a) < rank_(b);});
    return list;
}

_cold std::string cluster::alias_decision(const std::string& name)
{
    const cluster::Json entry = cluster::json_field(registry_(), name.c_str(), cluster::Json());
    const std::string decision = text_(entry, "decision");
    if (!decision_(decision)) return "undecided";
    const std::map<std::string, std::string> shell = shell_(false);
    return shell.contains(name) && !text_(entry, "value").empty() && shell.at(name) != text_(entry, "value") ? "undecided" : decision;
}

_cold std::string cluster::alias_decide(const std::string& name, const std::string& decision, const std::string& by, const std::string& note,
    const std::string& rights)
{
    if (!decision_(decision) && decision != "undecided")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "decision: keep, bypass, refuse or undecided");
    const bool user = by == "user";
    if (!user && rights == "off")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the user decides the aliases ([agent] alias_rights = off)");
    static std::mutex writing;
    const std::map<std::string, std::string> shell = shell_(!user);
    const std::lock_guard<std::mutex> lock(writing);
    bool broken = false;
    cluster::Json registry = registry_(&broken);
    if (broken) // never written over: what was typed by hand would be lost
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, cluster::aliases_path().string() + " is not valid JSON: fix or remove it");
    const cluster::Json before = cluster::json_field(registry, name.c_str(), cluster::Json());
    const cluster::Alias alias = alias_(name, before, shell);
    if (alias.value.empty() && !shell.contains(name)) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no alias " + name);
    std::string taken = decision;
    std::string why = note;
    std::string done = name + ": " + decision;
    if (!user) {
        if (decision == "undecided") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "decision: keep, bypass or refuse");
        if (text_(before, "by") == "user")
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, name + ": decided by the user, only the user changes it");
        if (alias.decision != "undecided")
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, name + ": already decided (" + alias.decision + " by " + alias.by + ")");
        if (alias.category == "dangerous" && decision == "keep")
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, name + ": a dangerous alias is kept by the user only");
        if (rights == "ask") {
            taken = "undecided";
            why = "proposes " + decision + (note.empty() ? "" : ": " + note);
            done = name + ": " + decision + " proposed, the user decides (settings, Aliases)";
        }
    }
    if (user && decision == "undecided") registry.erase(name);
    else {
        char date[11] = {};
        const std::time_t now = std::time(nullptr);
        std::tm local = {};
        (void)::localtime_r(&now, &local);
        (void)std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
        registry[name] = {{"value", alias.value}, {"category", alias.category}, {"decision", taken}, {"by", by}, {"note", why}, {"decided", std::string(date)}};
    }
    std::error_code error;
    std::filesystem::create_directories(cluster::config_dir(), error);
    cluster::write_text(cluster::aliases_path(), cluster::Json{{"version", 1}, {"aliases", registry}}.dump(2) + "\n");
    return done;
}

_cold cluster::SettingsPage cluster::aliases_settings_page(void)
{
    cluster::SettingsPage page{"aliases", "Aliases", {}};
    page.settings.push_back({"agent", "alias_rights", "Sessions may decide", cluster::SettingKind::Choice, {"undecided", "ask", "off"}, "what a session does of an "
        "alias nobody decided. It never changes a decision of yours and never keeps a dangerous one.\n• undecided: it decides those\n• ask: it proposes, you "
        "decide here\n• off: you alone", false, [](const cluster::Config& cf) {return cf.aliasRights;}});
    if (cluster::demo_enabled()) return page; // the aliases of this computer: not shown in a demo
    for (const cluster::Alias& alias: cluster::alias_list()) {
        const std::string name = alias.name;
        std::string description = "value: " + alias.value + "\n" + alias.category + "; without a decision: " + alias.standard;
        if (!alias.by.empty())
            description += "\n" + std::string(alias.decision == "undecided" ? "" : alias.decision + " ") + "by " + alias.by + " on " + alias.decided
                + (alias.note.empty() ? "" : ": " + alias.note);
        page.settings.push_back({"aliases", name, name + " → " + cluster::one_line(alias.value, 40), cluster::SettingKind::Choice,
            {"undecided", "keep", "bypass", "refuse"}, description, false, [name](const cluster::Config&) {return cluster::alias_decision(name);},
            [](const std::string& value) {
                return std::string(value == "keep" ? "the agents use it as it is" : value == "bypass" ? "the agents run the command itself (command <name>)"
                    : value == "refuse" ? "a command with it is stopped, with the reason" : "to decide: the default of its category applies");
            },
            [dangerous = alias.category == "dangerous"](const std::string& value) {
                return std::string(dangerous && value == "keep" ? "this alias locks, ends the session or deletes: the agents would run it as it is" : "");
            }});
    }
    return page;
}
