/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file CodeExternal.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/config/Config.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Tools.hpp"
#include <fnmatch.h>
#include <algorithm>
#include <optional>
#include <fstream>
#include <sstream>
#include <thread>
#include <mutex>
#include <map>

/* tools */
namespace {

constexpr std::int64_t STATS_FRESH_S = 60;   // the stats read again past this age
constexpr int STATS_TIMEOUT_S = 30;          // codemode.py stats: its journal read in a few seconds
constexpr const char* ORIGIN = "xcluster";   // the servers of xcluster in servers.json of codemode

struct Stats {
    cluster::Json data = cluster::Json::object();
    std::int64_t at = 0;
    bool reading = false;
};

std::mutex stats_mutex_;                     // NOLINT: the stats read, by period
std::map<std::string, Stats> stats_;         // NOLINT

_cold std::string lowered_(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](const unsigned char ch) {return static_cast<char>(std::tolower(ch));});
    return text;
}

_cold std::vector<std::string> words_(const std::string& text, const bool lower)
{
    // "a, b ,c" -> {a, b, c}
    std::vector<std::string> out;
    std::stringstream in(text);
    std::string word;
    while (std::getline(in, word, ','))
        if (const std::string w = cluster::trim(word); !w.empty()) out.push_back(lower ? lowered_(w) : w);
    return out;
}

_cold std::string read_file_(const std::filesystem::path& path)
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

_cold bool profile_name_(const std::string& name)
{
    return !name.empty() && name.size() <= 64 && std::all_of(name.begin(), name.end(), [](const unsigned char ch) {return std::isalnum(ch) || ch == '-' || ch == '_';});
}

_cold std::optional<cluster::CodeProfile> parse_profile_(const std::filesystem::path& path, const bool shipped)
{
    // header lines "key: value" up to a line "---", then the notes
    const std::string text = read_file_(path);
    const std::size_t cut = text.find("\n---\n");
    if (cut == std::string::npos) return std::nullopt;
    cluster::CodeProfile profile;
    profile.name = path.stem().string();
    profile.shipped = shipped;
    profile.path = path;
    profile.text = text;
    std::stringstream head(text.substr(0, cut));
    std::string line;
    while (std::getline(head, line)) {
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = lowered_(cluster::trim(line.substr(0, colon)));
        const std::string value = cluster::trim(line.substr(colon + 1));
        if (key == "tools") profile.tools = words_(value, false);
        else if (key == "server") profile.server = words_(value, true);
        else if (key == "mode") profile.mode = cluster::code_route_known(lowered_(value)) ? lowered_(value) : std::string();
    }
    return profile;
}

_cold void read_stats_(const std::string& period)
{
    // codemode.py stats for the period, its JSON kept (an error kept as {error})
    cluster::Json data = cluster::Json::object();
    const std::filesystem::path script = cluster::codemode_script();
    if (script.empty()) {
        data = {{"error", "the code-mode skill is not installed"}};
    } else {
        try {
            const cluster::Captured out = cluster::capture({"python3", script.string(), "stats", "--format", "json", "--period", period}, "", STATS_TIMEOUT_S);
            const std::size_t open = out.out.find('{');
            data = open == std::string::npos ? cluster::Json() : cluster::Json::parse(out.out.substr(open), nullptr, false);
            if (!data.is_object() || data.is_discarded()) data = {{"error", cluster::one_line(out.out.empty() ? std::string("no answer") : out.out, 160)}};
        } catch (const std::exception& e) {
            data = {{"error", e.what()}};
        }
    }
    std::lock_guard<std::mutex> lock(stats_mutex_);
    Stats& stats = stats_[period];
    stats.data = data;
    stats.at = cluster::now();
    stats.reading = false;
}

} // namespace

/* the engine */
_cold std::filesystem::path cluster::codemode_script(void)
{
    const std::filesystem::path script = cluster::expand_home("~/.claude/skills/code-mode/scripts/codemode.py");
    std::error_code ec;
    return std::filesystem::is_regular_file(script, ec) ? script : std::filesystem::path();
}

_cold std::filesystem::path cluster::codemode_home(void)
{
    if (const char* given = std::getenv("CODEMODE_HOME"); given != nullptr && *given != '\0') return cluster::expand_home(given);
    if (const char* data = std::getenv("XDG_DATA_HOME"); data != nullptr && *data != '\0') return std::filesystem::path(data) / "codemode";
    return cluster::expand_home("~/.local/share/codemode");
}

_cold cluster::Json cluster::codemode_config(void)
{
    const std::optional<cluster::Json> config = cluster::read_json(cluster::codemode_home() / "config.json");
    return config && config->is_object() ? *config : cluster::Json::object();
}

_cold std::string cluster::codemode_setting(const std::string& key)
{
    const cluster::Json config = cluster::codemode_config();
    if (key == "priority") return config.value("priority", std::string("tokens")) == "cost" ? "cost" : "tokens";
    if (key == "sandbox") return config.value("sandbox", false) == true ? "true" : "false";
    if (config.contains(key) && config[key].is_number_integer()) return std::to_string(config[key].get<int>());
    return "0"; // the preset of the priority
}

_cold void cluster::codemode_setting_set(const std::string& key, const std::string& value)
{
    // config.json of codemode: the value changed, the rest kept as it is
    cluster::Json config = cluster::codemode_config();
    if (key == "priority") {
        if (value != "tokens" && value != "cost") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "priority: tokens or cost");
        config["priority"] = value;
    } else if (key == "sandbox") {
        if (value != "true" && value != "false") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "sandbox: true or false");
        config["sandbox"] = value == "true";
    } else if (key == "remind_after" || key == "compress_over_tokens") {
        int number = 0;
        try {
            number = value.empty() ? 0 : std::stoi(value);
        } catch (const std::exception&) {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, key + ": a number (0: the preset of the priority)");
        }
        if (number < 0) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, key + ": 0 or more");
        if (number == 0) config.erase(key);
        else config[key] = number;
    } else {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no codemode setting " + key);
    }
    std::error_code ec;
    std::filesystem::create_directories(cluster::codemode_home(), ec);
    cluster::write_json(cluster::codemode_home() / "config.json", config);
}

_cold cluster::Json cluster::codemode_stats(const std::string& period, const bool wait)
{
    if (wait) {
        read_stats_(period);
    } else {
        std::lock_guard<std::mutex> lock(stats_mutex_);
        Stats& stats = stats_[period];
        if (!stats.reading && stats.at + STATS_FRESH_S < cluster::now()) {
            stats.reading = true;
            std::thread(read_stats_, period).detach();
        }
        if (stats.at == 0) return {{"reading", true}};
    }
    std::lock_guard<std::mutex> lock(stats_mutex_);
    return stats_[period].data;
}

_cold void cluster::codemode_servers_sync(const cluster::Json& external)
{
    // servers.json of codemode: name -> {config, origin, moved}; the ones of xcluster follow the routes, the others never touched
    const std::filesystem::path file = cluster::codemode_home() / "servers.json";
    std::optional<cluster::Json> read = cluster::read_json(file);
    cluster::Json servers = read && read->is_object() ? *read : cluster::Json::object();
    bool changed = false;
    for (auto it = servers.begin(); it != servers.end();) {
        if (it.value().is_object() && it.value().value("origin", std::string()) == ORIGIN && !external.contains(it.key())) {
            it = servers.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    for (const auto &[name, spec]: external.items()) {
        if (servers.contains(name) && servers[name].is_object() && servers[name].value("origin", std::string()) != ORIGIN) continue; // moved there by its setup
        if (servers.contains(name) && servers[name].value("config", cluster::Json()) == spec) continue;
        servers[name] = {{"config", spec}, {"origin", ORIGIN}, {"moved", cluster::now()}};
        changed = true;
    }
    if (!changed) return;
    std::error_code ec;
    std::filesystem::create_directories(cluster::codemode_home(), ec);
    cluster::write_json(file, servers);
}

_cold cluster::Json cluster::codemode_entry(void)
{
    // its MCP server for the global session, unless Claude Code already gives it (user scope: ~/.claude.json)
    const std::filesystem::path script = cluster::codemode_script();
    if (script.empty()) return nullptr;
    const char* dir = std::getenv("CLAUDE_CONFIG_DIR");
    const std::optional<cluster::Json> claude = cluster::read_json(dir != nullptr && *dir != '\0' ? std::filesystem::path(dir) / ".claude.json" : cluster::expand_home("~/.claude.json"));
    if (claude && claude->is_object() && claude->value("mcpServers", cluster::Json::object()).contains("codemode")) return nullptr;
    return {{"type", "stdio"}, {"command", "python3"}, {"args", {script.string(), "serve"}}, {"env", cluster::Json::object()}};
}

/* the profiles */
_cold std::vector<cluster::CodeProfile> cluster::code_profiles(void)
{
    std::map<std::string, cluster::CodeProfile> found;
    const std::filesystem::path script = cluster::codemode_script();
    const std::vector<std::pair<std::filesystem::path, bool>> folders = {{script.empty() ? std::filesystem::path() : script.parent_path().parent_path() / "profiles", true},
        {cluster::code_profiles_dir(), false}};
    for (const auto &[folder, shipped]: folders) {
        std::error_code ec;
        if (folder.empty() || !std::filesystem::is_directory(folder, ec)) continue;
        std::vector<std::filesystem::path> files;
        for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(folder, ec))
            if (entry.path().extension() == ".md") files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        for (const std::filesystem::path& file: files)
            if (std::optional<cluster::CodeProfile> profile = parse_profile_(file, shipped)) found[profile->name] = std::move(*profile);
    }
    std::vector<cluster::CodeProfile> out;
    for (auto &[name, profile]: found)
        out.push_back(std::move(profile));
    return out;
}

_cold std::filesystem::path cluster::code_profile_write(const std::string& name, const std::string& text)
{
    if (!profile_name_(name)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a profile name: letters, digits, - and _ (64 at most)");
    std::string body = text;
    if (!body.ends_with("\n")) body += "\n";
    const std::size_t cut = body.find("\n---\n");
    if (cut == std::string::npos) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a profile: its header lines (tools: / server: / mode:), a line ---, then its notes");
    const std::filesystem::path path = cluster::code_profiles_dir() / (name + ".md");
    const std::filesystem::path probe = cluster::data_dir() / ("code-profile-" + name + ".md");
    cluster::write_text(probe, body); // read back as codemode reads it: never a file it would skip
    const std::optional<cluster::CodeProfile> parsed = parse_profile_(probe, false);
    std::error_code ec;
    std::filesystem::remove(probe, ec);
    if (!parsed || (parsed->tools.empty() && parsed->server.empty()))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a profile applies to a server by its tools (tools: a, b) or its name (server: *pattern*): one of them in its header");
    std::stringstream head(body.substr(0, cut));
    std::string line;
    while (std::getline(head, line)) // a mode: it would not know: refused, never read as no mode
        if (const std::size_t colon = line.find(':'); colon != std::string::npos && lowered_(cluster::trim(line.substr(0, colon))) == "mode" && parsed->mode.empty())
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "mode: auto | internal | external | direct");
    std::filesystem::create_directories(cluster::code_profiles_dir(), ec);
    cluster::write_text(path, body);
    return path;
}

_cold bool cluster::code_profile_applies(const cluster::CodeProfile& profile, const std::string& server, const std::vector<std::string>& tools)
{
    for (const std::string& tool: tools)
        if (std::find(profile.tools.begin(), profile.tools.end(), tool) != profile.tools.end()) return true;
    const std::string name = lowered_(server);
    return std::any_of(profile.server.begin(), profile.server.end(), [&name](const std::string& pattern) {return fnmatch(pattern.c_str(), name.c_str(), 0) == 0;});
}

/* the routes */
_cold cluster::CodeRoute cluster::code_route(const cluster::Config& config, const std::string& server, const std::vector<std::string>& tools)
{
    for (const cluster::CodeProfile& profile: cluster::code_profiles())
        if (!profile.mode.empty() && cluster::code_profile_applies(profile, server, tools)) return {profile.mode, "profile " + profile.name};
    if (const auto it = config.mcpSources.find(server); it != config.mcpSources.end()) return {it->second, "source"};
    if (config.mcpCodeDefault != "auto") return {config.mcpCodeDefault, "global"};
    return {"auto", "auto"};
}

_cold std::string cluster::code_routes_text(const cluster::Config& config)
{
    std::string out;
    const cluster::Json custom = cluster::mcp_servers(config.mcpServers); // kept: items() of a temporary would dangle
    for (const auto &[name, spec]: custom.items()) {
        const cluster::CodeRoute route = cluster::code_route(config, name);
        out += name + "=" + route.mode + " (" + route.by + ")\n";
    }
    return out;
}
