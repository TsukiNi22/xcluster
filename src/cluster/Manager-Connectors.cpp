/**************************************************************\
Edition:
##  @date 05/12/2026 by @author Tsukini

File Name:
##  @file Manager-Connectors.cpp

File Description:
##  The connectors of the user shared with the other agents ([mcp] shared): the custom MCP servers ([mcp] servers) - and xcluster's
##  own server with all - given to the sub-sessions of codex (its -c options), opencode (OPENCODE_CONFIG_CONTENT) and qwen (its
##  system settings); the ones of Claude Code: subArgs_
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>              // _cold, utils::exception::IException

/* project */
#include "cluster/Manager.hpp"          // cluster::Manager
#include "cluster/Tools.hpp"            // cluster::self_exe, cluster::socket_path, cluster::read_json, cluster::write_json
#include "cluster/Mcp.hpp"              // cluster::mcp_servers
#include "cluster/Orchestrator.hpp"     // cluster::orchestrator_bin_dir

/* type */
#include <filesystem>                   // std::filesystem
#include <functional>                   // std::function
#include <algorithm>                    // std::all_of, std::find
#include <utility>                      // std::pair
#include <vector>                       // std::vector
#include <set>                          // std::set
#include <optional>                     // std::optional
#include <cstdlib>                      // std::getenv
#include <cctype>                       // std::isalnum
#include <string>                       // std::string

/* tools */
_cold static bool codex_name_(const std::string& name)
{
    // a part of the dotted key of -c: letters, digits, - and _ only
    return !name.empty() && std::all_of(name.begin(), name.end(), [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_';});
}

_cold static std::string toml_table_(const cluster::Json& env)
{
    // {"A" = "x", "B" = "y"}: a JSON string is a basic string of TOML
    std::string out;
    for (const auto &[key, value]: env.items())
        out += (out.empty() ? "" : ", ") + cluster::Json(key).dump() + " = " + cluster::Json(value.is_string() ? value.get<std::string>() : value.dump()).dump();
    return "{" + out + "}";
}

/* share */
_cold void cluster::Manager::connectorsShare_(const cluster::SessionSpec& spec, cluster::Launch& launch) const
{
    const cluster::Config& config = this->config();
    const std::string& driver = launch.backend.provider.driver;
    cluster::Json servers = cluster::mcp_servers(config.mcpServers);
    if (config.mcpShared == "all") servers["xcluster"] = {{"type", "stdio"}, {"command", cluster::self_exe().string()}, {"args", {"mcp"}},
        {"env", {{"XCLUSTER_SOCKET", cluster::socket_path().string()}, {"XCLUSTER_SESSION", spec.id}}}};
    if (servers.empty()) return;
    if (driver == "codex") {
        // -c mcp_servers.<name>.*: a custom server through xcluster mcp-run <name> (its arguments, a key among them, kept out of the command line of codex)
        for (const auto &[name, server]: servers.items()) {
            if (!codex_name_(name)) continue;
            const std::string key = "mcp_servers." + name + ".";
            if (server.value("type", std::string()) == "http") {
                launch.driverArgs.insert(launch.driverArgs.end(), {"-c", key + "url=" + server.value("url", cluster::Json(std::string())).dump()});
                continue;
            }
            const bool own = name == "xcluster";
            const cluster::Json args = own ? cluster::Json::array({"mcp"}) : cluster::Json::array({"mcp-run", name});
            launch.driverArgs.insert(launch.driverArgs.end(), {"-c", key + "command=" + cluster::Json(cluster::self_exe().string()).dump(), "-c", key + "args=" + args.dump()});
            if (own) launch.driverArgs.insert(launch.driverArgs.end(), {"-c", key + "env=" + toml_table_(server["env"])});
        }
    } else if (driver == "opencode") {
        // its inline config (merged over the user's): mcp.<name> local (a command line) or remote
        cluster::Json mcp = cluster::Json::object();
        for (const auto &[name, server]: servers.items()) {
            if (server.value("type", std::string()) == "http") {
                mcp[name] = {{"type", "remote"}, {"url", server.value("url", std::string())}, {"enabled", true}};
                continue;
            }
            cluster::Json command = cluster::Json::array({server.value("command", std::string())});
            for (const cluster::Json& arg: server.value("args", cluster::Json::array()))
                command.push_back(arg);
            mcp[name] = {{"type", "local"}, {"command", command}, {"enabled", true}};
            if (server.contains("env")) mcp[name]["environment"] = server["env"];
        }
        launch.env.emplace_back("OPENCODE_CONFIG_CONTENT", cluster::Json{{"mcp", mcp}}.dump());
    } else if (driver == "qwen") {
        // its system settings (the highest scope; mcpServers merged with the user's ones): a file of xcluster, the system one of the computer kept in it
        const char* given = std::getenv("QWEN_CODE_SYSTEM_SETTINGS_PATH");
        const std::filesystem::path system = given != nullptr && *given != '\0' ? std::filesystem::path(given) : std::filesystem::path("/etc/qwen-code/settings.json");
        const std::optional<cluster::Json> read = cluster::read_json(system);
        cluster::Json settings = read && read->is_object() ? *read : cluster::Json::object();
        if (!settings.contains("mcpServers") || !settings["mcpServers"].is_object()) settings["mcpServers"] = cluster::Json::object();
        for (const auto &[name, server]: servers.items()) {
            if (server.value("type", std::string()) == "http") {
                settings["mcpServers"][name] = {{"httpUrl", server.value("url", std::string())}};
                continue;
            }
            settings["mcpServers"][name] = {{"command", server.value("command", std::string())}, {"args", server.value("args", cluster::Json::array())}};
            if (server.contains("env")) settings["mcpServers"][name]["env"] = server["env"];
        }
        const std::filesystem::path path = cluster::socket_path().parent_path() / ("qwen-" + spec.id + ".json");
        try {
            cluster::write_json(path, settings);
            launch.env.emplace_back("QWEN_CODE_SYSTEM_SETTINGS_PATH", path.string());
        } catch (const utils::exception::IException&) {
            return; // not written: the session starts without them
        }
    }
}

/* the connectors of a session */
_cold std::string cluster::Manager::connectors(const std::string& id, const std::vector<std::string>& names)
{
    if (this->_replica) return this->call({{"cmd", "connectors"}, {"session", id}, {"connectors", names}}).value("data", cluster::Json::object()).value("message", std::string());
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    std::string list;
    for (const std::string& name: names)
        list += (list.empty() ? "" : ", ") + name;
    const std::string done = this->agentChange_(id, "connectors", [names](cluster::SessionSpec& now) {now.connectors = names;});
    this->save();
    const std::string text = session->spec().name + ": connectors " + (list.empty() ? std::string("none") : list) + done;
    this->notice_(id, text);
    return text;
}

/* the settings file of a session (claude --settings) */
_cold static std::set<std::string> project_kinds_(const std::string& cwd)
{
    // what its folder holds, from its files and the ones a level under (400 at most): cpp, python, rust, js, roblox, media
    std::set<std::string> kinds;
    std::error_code error;
    const std::function<void(const std::filesystem::path&)> look = [&kinds](const std::filesystem::path& file) {
        const std::string name = file.filename().string();
        const std::string ext = file.extension().string();
        if (name == "CMakeLists.txt" || ext == ".cpp" || ext == ".hpp" || ext == ".cc" || ext == ".h") kinds.insert("cpp");
        if (name == "pyproject.toml" || name == "setup.py" || ext == ".py") kinds.insert("python");
        if (name == "Cargo.toml" || ext == ".rs") kinds.insert("rust");
        if (name == "package.json" || ext == ".ts" || ext == ".js") kinds.insert("js");
        if (name == "default.project.json" || name == "wally.toml" || ext == ".luau") kinds.insert("roblox");
        if (ext == ".blend" || ext == ".kdenlive" || ext == ".mp4" || ext == ".wav" || ext == ".kra" || ext == ".xcf" || ext == ".psd") kinds.insert("media");
    };
    int seen = 0;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(cwd, error)) {
        if (++seen > 400) break;
        const std::string name = entry.path().filename().string();
        if (!entry.is_directory(error)) {
            look(entry.path());
        } else if (!name.starts_with(".") && name != "build" && name != "node_modules" && name != "target") {
            for (const std::filesystem::directory_entry& inner: std::filesystem::directory_iterator(entry.path(), error))
                if (++seen <= 400 && !inner.is_directory(error)) look(inner.path());
        }
    }
    return kinds;
}

_cold static bool user_rtk_hook_(void)
{
    // rtk hooked by the user already (~/.claude/settings.json): not a second time
    const char* own = std::getenv("CLAUDE_CONFIG_DIR");
    const std::filesystem::path file = (own && *own ? std::filesystem::path(own) : cluster::expand_home("~/.claude")) / "settings.json";
    const std::optional<cluster::Json> settings = cluster::read_json(file);
    return settings && settings->contains("hooks") && (*settings)["hooks"].dump().find("rtk ") != std::string::npos;
}

_cold std::string cluster::Manager::sessionSettings_(const cluster::SessionSpec& spec) const
{
    // its hooks (P9: a poll answered by one line of advice; P10: rtk), its claude.ai connectors (a sub-session: the ones given to it only), its
    // skills (lean profile: the ones of other kinds of projects by their name only); written in <runtime>/settings/<id>.json, "": nothing to give
    const cluster::Config& c = this->config();
    const bool sub = !spec.global && spec.kind == "sub-session";
    // the connectors and skills of the user: what the agents of the sessions running said at their start (the global one may not have yet)
    std::set<std::string> servers;
    std::set<std::string> skills;
    for (const cluster::Snapshot& snap: this->listLight(true)) {
        servers.insert(snap.mcpServers.begin(), snap.mcpServers.end());
        skills.insert(snap.skillsAvailable.begin(), snap.skillsAvailable.end());
    }
    cluster::Json settings = cluster::Json::object();
    const std::string run = (cluster::orchestrator_bin_dir() / "xcluster-run").string();
    if (c.pollHint)
        settings["hooks"]["PostToolUse"].push_back({{"matcher", "Bash"}, {"hooks", {{{"type", "command"}, {"command", run + " --hook post"}, {"timeout", 10}}}}});
    if (c.rtkHook && spec.mode != "auto" && cluster::has_command("rtk") && !user_rtk_hook_())
        settings["hooks"]["PreToolUse"].push_back({{"matcher", "Bash"}, {"hooks", {{{"type", "command"}, {"command", "rtk hook claude"}}}}});
    const bool allConnectors = c.subConnectors || std::find(spec.connectors.begin(), spec.connectors.end(), "*") != spec.connectors.end();
    if (sub && !allConnectors && spec.connectors.empty()) {
        settings["disableClaudeAiConnectors"] = true;
    } else if (sub && !allConnectors) {
        // some given: the other connectors of the user taken away (their tools: mcp__claude_ai_<Name>)
        const std::function<std::string(const std::string&)> key = [](const std::string& name) {
            std::string out;
            for (const char ch: cluster::lower(name))
                out += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
            return out;
        };
        std::set<std::string> given;
        for (const std::string& name: spec.connectors)
            given.insert(key(name.starts_with("claude.ai ") ? name.substr(10) : name));
        for (const std::string& server: servers) {
            if (!server.starts_with("claude.ai ") || given.contains(key(server.substr(10)))) continue;
            std::string tool = "mcp__";
            for (const char ch: server)
                tool += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
            settings["permissions"]["deny"].push_back(tool);
        }
    }
    if (sub && c.leanProfile) {
        static const std::vector<std::pair<std::string, std::string>> families = {{"roblox-dev:", "roblox"}, {"luau-", "roblox"}, {"studio-", "media"},
            {"setup-studio", "media"}, {"gameplay-mockups", "media"}, {"cpp-", "cpp"}, {"cmake-style", "cpp"}, {"libutils", "cpp"}, {"python-", "python"}};
        const std::set<std::string> kinds = project_kinds_(spec.cwd);
        for (const std::string& skill: skills) {
            const std::size_t colon = skill.find(':');
            const std::string base = colon == std::string::npos ? skill : skill.substr(colon + 1);
            for (const auto &[prefix, kind]: families)
                if ((skill.starts_with(prefix) || base.starts_with(prefix)) && !kinds.contains(kind)) {
                    settings["skillOverrides"][skill] = "name-only";
                    break;
                }
        }
    }
    const std::filesystem::path file = cluster::runtime_dir() / "settings" / (spec.id + ".json");
    std::error_code error;
    if (settings.empty()) {
        std::filesystem::remove(file, error);
        return "";
    }
    try {
        std::filesystem::create_directories(file.parent_path(), error);
        cluster::write_json(file, settings);
    } catch (const utils::exception::IException&) {
        return ""; // not written: the session starts without them
    }
    return file.string();
}
