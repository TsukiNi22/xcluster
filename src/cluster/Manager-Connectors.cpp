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

/* type */
#include <filesystem>                   // std::filesystem
#include <algorithm>                    // std::all_of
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
