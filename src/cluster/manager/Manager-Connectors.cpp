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
#include <utils/utils.hpp>                           // _cold, utils::exception::IException

/* project */
#include "cluster/orchestrator/Orchestrator.hpp"     // cluster::orchestrator_bin_dir
#include "cluster/tools/ToolManager.hpp"             // cluster::tools_view, cluster::tools_flags, cluster::tools_named
#include "cluster/manager/Manager.hpp"               // cluster::Manager
#include "cluster/control/Mcp.hpp"                   // cluster::mcp_servers
#include "cluster/base/Tools.hpp"                    // cluster::self_exe, cluster::socket_path, cluster::read_json, cluster::write_json

/* type */
#include <filesystem>                                // std::filesystem
#include <functional>                                // std::function
#include <algorithm>                                 // std::all_of, std::find
#include <optional>                                  // std::optional
#include <utility>                                   // std::pair
#include <cstdlib>                                   // std::getenv
#include <vector>                                    // std::vector
#include <cctype>                                    // std::isalnum
#include <string>                                    // std::string
#include <set>                                       // std::set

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
    if (config.mcpShared == "all") servers["xcluster"] = {{"type", "stdio"}, {"command", cluster::mcp_exe().string()}, {"args", {"mcp"}},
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
            launch.driverArgs.insert(launch.driverArgs.end(), {"-c", key + "command=" + cluster::Json(cluster::mcp_exe().string()).dump(), "-c", key + "args=" + args.dump()});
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

_cold cluster::Json cluster::Manager::toolFlags_(const cluster::SessionSpec& spec, const cluster::ToolsView& view, const std::set<std::string>& lifted,
    const bool live) const
{
    // what its agent is refused: the claude.ai connectors not given (a sub-session), the skills of other kinds of projects by name only (lean
    // profile), the tools / skills off or manual (the tool manager, lifted: the ones its prompt named). live (apply_flag_settings, merged over its
    // file): every skill known told, the ones let go back to the user's own value - never left as a former push set them
    const cluster::Config& c = this->config();
    const bool sub = !spec.global && spec.kind == "sub-session";
    // the connectors and skills of the user: what the agents of the sessions running said at their start (the global one may not have yet)
    std::set<std::string> servers;
    std::set<std::string> skills;
    for (const cluster::Snapshot& snap: this->listLight(true)) {
        servers.insert(snap.mcpServers.begin(), snap.mcpServers.end());
        skills.insert(snap.skillsAvailable.begin(), snap.skillsAvailable.end());
    }
    cluster::Json deny = cluster::Json::array();
    cluster::Json overrides = cluster::Json::object();
    const bool allConnectors = c.subConnectors || std::find(spec.connectors.begin(), spec.connectors.end(), "*") != spec.connectors.end();
    if (sub && !allConnectors && !spec.connectors.empty()) {
        // some given: the other connectors of the user taken away (their tools: mcp__claude_ai_<Name>); none given: disableClaudeAiConnectors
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
            deny.push_back(tool);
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
                    overrides[skill] = "name-only";
                    break;
                }
        }
    }
    const cluster::Json managed = cluster::tools_flags(view, lifted);
    for (const cluster::Json& name: managed["deny"])
        deny.push_back(name);
    for (const auto &[name, value]: managed["skills"].items())
        overrides[name] = value;
    if (live) {
        const std::map<std::string, std::string> own = cluster::tools_user_skills(spec.cwd);
        for (const cluster::ToolItem& item: view.items)
            if (item.kind == "skill") skills.insert(item.name);
        for (const std::string& skill: skills)
            if (!overrides.contains(skill)) overrides[skill] = own.contains(skill) ? own.at(skill) : "on";
    }
    // xcluster's own tools always allowed (A.j): never a permission prompt for them, whatever the mode; told in the settings file and in
    // every live push (a push replaces the flag layer: --allowedTools alone was lost there)
    cluster::Json permissions = {{"allow", cluster::Json::array({"mcp__xcluster"})}, {"deny", deny}};
    // but the two that run a shell command outside the agent's own gate (orchestrator.sub_add): asked, an ask rule wins over the allow
    if (!spec.global) permissions["ask"] = cluster::Json::array({"mcp__xcluster__heavy_run", "mcp__xcluster__jobs_add"});
    cluster::Json out = {{"permissions", permissions}, {"skillOverrides", overrides}};
    // a plugin is taken at a start only: never in a live push
    if (!live && !managed["plugins"].empty()) out["enabledPlugins"] = managed["plugins"];
    return out;
}

_cold void cluster::Manager::toolsTick_(void)
{
    // every 5 s: the tool states of now given each claude agent running whose own differ (a change of the page, of the mode, a turn over)
    const std::int64_t now = cluster::now();
    if (this->_replica || now - this->_toolsAt < 5) return;
    this->_toolsAt = now;
    std::vector<std::pair<std::shared_ptr<cluster::Session>, std::set<std::string>>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            sessions.push_back({session, this->_toolLift.contains(id) ? this->_toolLift.at(id) : std::set<std::string>()});
    }
    if (sessions.empty()) return;
    const cluster::ToolsView view = cluster::tools_view(this->config());
    for (const auto &[session, lifted]: sessions)
        session->applyFlags(this->toolFlags_(session->snapshotLight().spec, view, lifted, true));
}

_cold void cluster::Manager::toolsLift_(const std::shared_ptr<cluster::Session>& session, const std::string& text)
{
    // a prompt naming a hidden tool / skill: given to that session before the prompt reaches it, until its turn ends; every name counted (auto: shown back)
    const cluster::ToolsView view = cluster::tools_view(this->config());
    const std::set<std::string> named = cluster::tools_named(view, text);
    if (named.empty()) return;
    for (const std::string& item: named)
        this->statsRecord("named", {{"item", item}, {"session", session->id()}});
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_toolLift[session->id()] = named;
    }
    session->applyFlags(this->toolFlags_(session->snapshotLight().spec, view, named, true));
}

_cold std::string cluster::Manager::sessionSettings_(const cluster::SessionSpec& spec) const
{
    // its hooks (P9: a poll answered by one line of advice; P10: rtk), what it is refused (toolFlags_: connectors, lean skills, the tool
    // manager); written in <runtime>/settings/<id>.json, "": nothing to give
    const cluster::Config& c = this->config();
    const bool sub = !spec.global && spec.kind == "sub-session";
    cluster::Json settings = cluster::Json::object();
    const std::string run = (cluster::orchestrator_bin_dir() / "xcluster-run").string();
    if (c.pollHint)
        settings["hooks"]["PostToolUse"].push_back({{"matcher", "Bash"}, {"hooks", {{{"type", "command"}, {"command", run + " --hook post"}, {"timeout", 10}}}}});
    if (c.rtkHook && spec.mode != "auto" && cluster::has_command("rtk") && !user_rtk_hook_())
        settings["hooks"]["PreToolUse"].push_back({{"matcher", "Bash"}, {"hooks", {{{"type", "command"}, {"command", "rtk hook claude"}}}}});
    const bool allConnectors = c.subConnectors || std::find(spec.connectors.begin(), spec.connectors.end(), "*") != spec.connectors.end();
    if (sub && !allConnectors && spec.connectors.empty()) settings["disableClaudeAiConnectors"] = true;
    const cluster::Json flags = this->toolFlags_(spec, cluster::tools_view(c), {}, false);
    settings["permissions"] = flags["permissions"];
    if (!flags["skillOverrides"].empty()) settings["skillOverrides"] = flags["skillOverrides"];
    if (flags.contains("enabledPlugins")) settings["enabledPlugins"] = flags["enabledPlugins"];
    if (sub && c.subBashMax > 0) settings["bashOutputMaxChars"] = c.subBashMax; // past it: a file, its path given
    if (sub && c.subShortSkills) settings["skillListingBudgetFraction"] = 0.005; // half of claude's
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
