/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Global.cpp

File Description:
##  Manager of the sessions: the global session
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap
#include "cluster/tools/Plugins.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/Templates.hpp"
#include "cluster/app/Name.hpp"

#include "cluster/manager/core/ManagerShared.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/manager/Method.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/prctl.h>
#include <filesystem>
#include <sys/wait.h>
#include <algorithm>
#include <malloc.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <thread>
#include <chrono>
#include <regex>
#include <cmath>

/* global session */
_cold std::vector<std::string> cluster::Manager::globalArgs_(void) const
{
    std::vector<std::string> args = {"--mcp-config", cluster::mcp_config_path().string(), "--allowedTools", "mcp__xcluster"};
    const std::vector<std::string> prompt = cluster::manager_detail::prompt_args_(this->config().globalPrompt, true, cluster::method_text(this->config(), true), this->config().orchestration, this->config().workflow,
        cluster::manager_detail::questions_text_(this->config()), cluster::manager_detail::language_text_(this->config(), this->config().globalModel.empty() ? this->config().globalBackend : this->config().globalModel));
    args.insert(args.end(), prompt.begin(), prompt.end());
    return args;
}

_cold bool cluster::Manager::globalBypass(void) const
{
    const std::optional<cluster::Snapshot> global = this->snapshot(GLOBAL_ID);
    return (global && !global->spec.mode.empty() ? global->spec.mode : this->config().globalMode) == "bypassPermissions";
}

_cold void cluster::Manager::writeMcpConfig_(void) const
{
    // the custom ones ([mcp] servers), each by its route (code_route: a profile's mode:, its [mcp_sources] entry, [mcp] code_default):
    // internal - xcluster's execute reaches it, its tools out of the list; external - the code-mode skill drives it (servers.json of
    // codemode, its server given to the global session); direct - its tools in the list. auto: internal unless code mode is off, the
    // custom servers kept direct ([mcp] code_external false), a name of [mcp] direct_servers (their own tools run code: Blender, Roblox
    // Studio) or learned (its scripts made single small calls). internal without a script runner (not in bypassPermissions, code mode
    // off) and external without the skill: direct
    const cluster::Config& c = this->config();
    const bool scripts = c.mcpCodeMode != "off" && this->globalBypass();
    const bool engine = !cluster::codemode_script().empty();
    cluster::Json direct = cluster::Json::object();
    cluster::Json code = cluster::Json::object();
    cluster::Json external = cluster::Json::object();
    const cluster::Json custom = cluster::mcp_servers(c.mcpServers); // kept: items() of a temporary would dangle
    for (const auto &[name, spec]: custom.items()) {
        std::string mode = cluster::code_route(c, name).mode;
        if (mode == "auto") {
            std::string lowered = name;
            std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](const unsigned char ch) {return static_cast<char>(std::tolower(ch));});
            const bool kept = std::any_of(c.mcpDirectServers.begin(), c.mcpDirectServers.end(), [&lowered](std::string word) {
                std::transform(word.begin(), word.end(), word.begin(), [](const unsigned char ch) {return static_cast<char>(std::tolower(ch));});
                return !word.empty() && lowered.find(word) != std::string::npos;
            });
            mode = c.mcpCodeExternal && !kept && !const_cast<cluster::CodeMode&>(this->_codeMode).serverDirect(name) ? "internal" : "direct";
        }
        if ((mode == "internal" && !scripts) || (mode == "external" && !engine)) mode = "direct";
        (mode == "internal" ? code : mode == "external" ? external : direct)[name] = spec;
    }
    if (engine) {
        try {
            cluster::codemode_servers_sync(external);
        } catch (const std::exception& e) {
            cluster::debug("core", "code mode: servers.json of codemode not written: " + std::string(e.what()));
        }
        if (const cluster::Json entry = cluster::codemode_entry(); !external.empty() && !entry.is_null()) direct["codemode"] = entry;
    }
    cluster::Json env = {{"XCLUSTER_SOCKET", cluster::socket_path().string()}};
    if (!code.empty()) env["XCLUSTER_CODE_SERVERS"] = code.dump();
    cluster::Json config = {{"mcpServers", direct}};
    config["mcpServers"]["xcluster"] = {{"type", "stdio"}, {"command", cluster::self_exe().string()}, {"args", {"mcp"}}, {"env", env}};
    cluster::write_json(cluster::mcp_config_path(), config);
}

_cold void cluster::Manager::startGlobal(void)
{
    this->_startDecided = true;
    const cluster::Config& config = this->config();
    if (!config.globalEnabled) return;
    // one at a time (the answer to the previous-run question, the tick, its retry), never over a session that runs: only the first one gets its saved
    // conversation, a second one would replace it by a new one - and drop the session under the lock, its reader waiting for that lock
    if (this->_globalStarting.exchange(true)) return;
    struct Starting {
        std::atomic<bool>& flag;
        explicit Starting(std::atomic<bool>& f): flag(f) {};
        Starting(const Starting&) = delete;
        Starting& operator=(const Starting&) = delete;
        ~Starting() {this->flag = false;};
    } starting(this->_globalStarting);
    cluster::SessionSpec spec;
    bool saved = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_sessions.contains(GLOBAL_ID)) return;
        auto it = std::find_if(this->_previous.begin(), this->_previous.end(), [](const cluster::SessionSpec& s) {return s.global;});
        if (it != this->_previous.end()) {
            spec = *it;
            saved = true;
            this->_previous.erase(it);
        }
    }
    const cluster::SessionSpec taken = spec;
    bool listed = false;
    const std::function<void(const std::string&)> failed = [&](const std::string& why) {
        if (saved && !listed) { // its conversation for the next try, never a new one (a failed start, an agent not installed yet)
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_previous.push_back(taken);
        }
        this->notice_(GLOBAL_ID, "global session: " + why, true);
        this->retryGlobal_();
    };
    try {
        spec.id = GLOBAL_ID;
        spec.name = "global";
        spec.global = true;
        const std::string cwd = this->globalDir_().string();
        if (!spec.cwd.empty() && spec.cwd != cwd) spec.claudeId.clear(); // its conversation is kept by claude in the other folder
        spec.cwd = cwd;
        spec.backend = config.globalBackend + (config.globalModel.empty() ? "" : "/" + config.globalModel);
        if (spec.created == 0) spec.created = cluster::now();
        if (spec.panels.empty()) spec.panels = {"tokens", "context", "cost", "usage"};
        spec.mode = !config.globalMode.empty() ? config.globalMode : spec.mode.empty() ? config.mode : spec.mode;
        if (!config.globalEffort.empty()) spec.effort = config.globalEffort; // else its own (/effort), first: [agent]
        else if (spec.effort.empty()) spec.effort = config.effort;
        if (this->_auth.resolve(spec.backend).provider.driver != "claude") {
            this->notice_(GLOBAL_ID, "the global session needs Claude Code (MCP control, permissions, resume): it stays on claude, not on '" + spec.backend + "' (the sub-sessions use it)", true);
            spec.backend = "claude";
            spec.claudeId.clear();
        }
        // a background claude of the old Remote Control (claude --bg) still has the conversation: stopped (its conversation
        // kept), Remote Control goes on in the session itself
        if (!spec.claudeId.empty() && this->_auth.resolve(spec.backend).provider.driver == "claude") {
            const std::string claude = config.command("claude");
            const cluster::Captured agents = cluster::capture({claude, "agents", "--json"}, "", 15);
            const cluster::Json list = cluster::json_parse(agents.out, nullptr, false);
            if (list.is_array()) {
                for (const cluster::Json& agent: list) {
                    if (!agent.is_object()) continue;
                    const cluster::Json conversation = agent.value("sessionId", cluster::Json());
                    const cluster::Json id = agent.value("id", cluster::Json());
                    // the output of another tool: a field of another kind (null) is not this conversation
                    if (!conversation.is_string() || !id.is_string() || conversation.get<std::string>() != spec.claudeId || id.get<std::string>().empty()) continue;
                    (void)cluster::capture({claude, "stop", id.get<std::string>()}, "", 30);
                    this->setUi("remote", "true");
                    this->notice_(GLOBAL_ID, "the background Remote Control session was stopped: Remote Control goes on in the global session itself");
                }
            }
        }
        if (this->_globalNew) { // "start new": its transcript archived, the new conversation shown alone
            this->_globalNew = false;
            this->archive_(GLOBAL_ID);
        }
        const std::shared_ptr<cluster::Session> session = this->make_(spec);
        session->loadHistory();
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_sessions[GLOBAL_ID] = session;
        }
        listed = true;
        this->hand_(session);
        session->start();
    } catch (const utils::exception::IException& e) {
        failed(std::string(e.what()) + ": " + e.info());
    } catch (const std::exception& e) { // a bad conversation file (JSON...) must not leave the cluster without its global session
        failed(e.what());
    }
}

_cold void cluster::Manager::ensureGlobal_(void)
{
    // the global session must always be there: missing (and its start not waiting for the answer of the previous-run question), it is started
    // again, at most every 10 s, out of the tick (the start may wait for claude)
    if (!this->config().globalEnabled || this->_restoreAsk || !this->_startDecided || this->_closing || this->_globalRetrying.load() || this->_globalStarting.load()) return;
    if (this->snapshot(GLOBAL_ID)) return;
    const std::int64_t now = cluster::now();
    if (now - this->_globalEnsured < 10) return;
    this->_globalEnsured = now;
    if (this->_globalRetrying.exchange(true)) return;
    cluster::guarded([this]() {
        try {
            this->notice_(GLOBAL_ID, "the global session was missing: started again", true);
            this->startGlobal();
        } catch (const std::exception& e) { // tried again in 10 s
            cluster::debug("core", std::string("the global session not started: ") + e.what());
        }
        this->_globalRetrying = false;
    }).detach();
}

_cold void cluster::Manager::retryGlobal_(void)
{
    // the global session must always exist: started again every 15 s until its process runs
    if (this->_globalRetrying.exchange(true)) return;
    cluster::guarded([this]() {
        for (int attempt = 0; attempt < 240; ++attempt) {
            std::this_thread::sleep_for(std::chrono::seconds(15));
            const std::optional<cluster::Snapshot> snap = this->snapshot(GLOBAL_ID);
            if (snap && snap->state != cluster::State::Error) break;
            try {
                if (snap) this->get_(GLOBAL_ID)->restart();
                else this->startGlobal();
            } catch (...) {} // tried again at the next turn of the loop
        }
        this->_globalRetrying = false;
    }).detach();
}

_cold std::filesystem::path cluster::Manager::globalDir_(void) const
{
    if (!this->config().globalCwd.empty()) return cluster::expand_home(this->config().globalCwd);
    const std::filesystem::path dir = cluster::data_dir() / "global";
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    return dir;
}

namespace {

_cold void trust_folder_(const std::filesystem::path& folder)
{
    // claude --bg needs a trusted folder (the trust prompt of an interactive claude): xcluster accepts it for its
    // own folder in ~/.claude.json (written to a temporary file then renamed: never a half-written file)
    const std::filesystem::path file = cluster::expand_home("~/.claude.json");
    std::ifstream in(file);
    if (!in) return;
    cluster::Json data = cluster::json_parse(in, nullptr, false);
    if (data.is_discarded() || !data.is_object()) return;
    cluster::Json& project = data["projects"][folder.string()];
    if (project.is_object() && project.value("hasTrustDialogAccepted", false)) return;
    project["hasTrustDialogAccepted"] = true;
    try {
        cluster::write_text(file, data.dump(2, ' ', false, cluster::JSON_LENIENT)); // its mode kept (its account in it: never more readable than it was)
    } catch (const utils::exception::IException&) {}
}

} // namespace

_cold void cluster::Manager::setRemote(const bool on)
{
    // the global session itself on claude.ai (live both ways), on again at every start until it is turned off
    const std::shared_ptr<cluster::Session> session = this->get_(GLOBAL_ID);
    if (on && this->config().globalCwd.empty()) trust_folder_(session->spec().cwd);
    session->remoteControl(on, this->config().remoteName);
    this->setUi("remote", on ? "true" : "false");
    this->notice_(GLOBAL_ID, on ? "Remote Control: connecting (its claude.ai link in the global session)" : "Remote Control off");
    ++this->_version;
}

_cold void cluster::Manager::restartGlobal(void)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "restart_global"}});
        return;
    }
    const std::string done = this->agentChange_(GLOBAL_ID, "a restart", [](cluster::SessionSpec&) {}); // its turn running: at its end
    this->notice_(GLOBAL_ID, "global session started again: its system prompt read again (same conversation)" + done);
}
