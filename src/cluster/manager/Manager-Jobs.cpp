/**************************************************************\
Edition:
##  @date 21/10/2026 by @author Tsukini

File Name:
##  @file Manager-Jobs.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/base/Tools.hpp"

/* the resource orchestrator of the core (readme/orchestrator.md) */
_cold void cluster::Manager::startOrchestrator_(void)
{
    if (this->_replica || this->_orch) return;
    cluster::Orchestrator::Hooks hooks;
    hooks.active = [this]() {return this->active();};
    hooks.nameOf = [this](const std::string& id) {
        const std::optional<cluster::Snapshot> snap = this->snapshot(id);
        return snap ? snap->spec.name : id;
    };
    hooks.tell = [this](const std::string& session, const std::string& text) {this->tell_(session, text);};
    hooks.ended = [this](const cluster::Job& job, const std::string& text) {this->jobEnded_(job, text);};
    hooks.notice = [this](const std::string& text, const bool error) {this->notice_("", text, error);};
    hooks.notify = [this](const std::string& kind, const std::string& title, const std::string& text, const bool urgent) {
        cluster::Notification n;
        n.title = title;
        n.body = text;
        n.urgent = urgent;
        n.face = urgent ? cluster::Face::Attentive : cluster::Face::Happy;
        n.sound = urgent ? "dialog-warning" : "complete";
        this->notify(n, kind == "job" ? "task" : kind); // the notifications of the tasks (their setting)
    };
    hooks.sessions = [this]() {
        std::vector<std::pair<std::string, int>> out;
        for (const cluster::Snapshot& snap: this->listLight(true))
            if (snap.pid > 1) out.push_back({snap.spec.id, snap.pid});
        return out;
    };
    hooks.changed = [this]() {++this->_version;};
    this->_orch = std::make_unique<cluster::Orchestrator>(this->config(), std::move(hooks));
    this->_orch->start();
}

_cold std::vector<std::pair<std::string, std::string>> cluster::Manager::jobEnv_(const std::string& session) const
{
    // the environment of a session: its id and the socket for xcluster-run, and the folder holding it first in the PATH (before it: the shims of the
    // heavy commands, [orchestrator] heavy_shims)
    const char* path = std::getenv("PATH");
    std::string bin = cluster::orchestrator_bin_dir().string();
    if (const cluster::OrchConf& orch = this->config().orch; orch.enabled && orch.heavyShims)
        if (const std::filesystem::path heavy = cluster::orchestrator_heavy_dir(); !heavy.empty()) bin = heavy.string() + ":" + bin;
    return {{"CLUSTER_RUN_SESSION", session}, {"CLUSTER_RUN_SOCKET", cluster::socket_path().string()}, {"PATH", bin + ":" + (path ? path : "/usr/local/bin:/usr/bin:/bin")}};
}

_cold cluster::Json cluster::Manager::jobsCommand(const std::string& cmd, const cluster::Json& request)
{
    if (this->_replica) {
        cluster::Json call = request;
        call["cmd"] = cmd;
        return this->call(call);
    }
    if (!this->_orch) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "the orchestrator is not running");
    return this->_orch->handle(cmd, request, {});
}

_cold cluster::Json cluster::Manager::jobsState(void) const
{
    if (this->_replica) return this->replicaState("jobs");
    return this->_orch ? this->_orch->state() : cluster::Json::object();
}

_cold cluster::Json cluster::Manager::runHeavy_(const std::string& command, const std::string& cwd, const int timeout, const std::string& session)
{
    // a command of a schedule: a heavy one waits its turn in the orchestrator (null: not heavy / no orchestrator: the caller runs it)
    if (this->_replica || !this->_orch || !this->config().orch.enabled || cluster::job_class(command, {}, this->config().orch.patterns).empty()) return nullptr;
    const std::string owner = session.empty() ? std::string() : session;
    cluster::Json made = this->_orch->handle("job_add", {{"command", command}, {"cwd", cwd}, {"callback", false}, {"session", owner}, {"name", cluster::one_line(command, 40)},
        {"timeout_minutes", std::max(1, timeout / 60)}}, {});
    const std::string id = made.value("id", std::string());
    const std::int64_t end = cluster::now() + std::max(1, timeout);
    cluster::Json state = made;
    while (!state.value("done", false) && state.value("state", std::string()) != "done" && state.value("state", std::string()) != "failed" && state.value("state", std::string()) != "killed" && cluster::now() < end) {
        state = this->_orch->handle("job_wait", {{"id", id}, {"timeout", 20}}, {});
        if (this->_closing) break;
    }
    if (state.value("state", std::string()) == "queued" || state.value("state", std::string()) == "running" || state.value("state", std::string()) == "stopped") { // too long: given up
        (void)this->_orch->handle("job_kill", {{"id", id}, {"reason", "its schedule gave up waiting"}}, {});
        state = this->_orch->handle("job_status", {{"id", id}}, {});
    }
    return {{"exit", state.value("exit", -1)}, {"tail", state.value("tail", std::string())}, {"message", state.value("message", std::string())}};
}

/* the force stop of the agent of a session (/kill-session) */
_cold static std::string killed_list_(const std::vector<cluster::ProcessInfo>& processes)
{
    constexpr std::size_t shown = 8;
    std::string list;
    for (std::size_t i = 0; i < processes.size() && i < shown; ++i)
        list += (list.empty() ? "" : ", ") + std::to_string(processes[i].pid) + " " + cluster::one_line(processes[i].command, 60);
    if (processes.size() > shown) list += ", " + std::to_string(processes.size() - shown) + " more";
    return list;
}

_cold std::string cluster::Manager::killSession(const std::string& id, const bool hold)
{
    if (this->_replica) return this->call({{"cmd", "kill_session"}, {"session", id}}).value("message", std::string());
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    std::set<int> keep; // the agents of the other sessions: never signaled
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[other, held]: this->_sessions)
            if (other != id && held->agentPid() > 0) keep.insert(held->agentPid());
    }
    // its heavy jobs, read before: those of its shell (xcluster-run) end with it, those of the core go on
    std::string again;
    std::string going;
    if (this->_orch) {
        try {
            for (const cluster::Json& job: this->_orch->handle("job_list", {{"session", id}, {"state", "active"}}, {}).value("jobs", cluster::Json::array())) {
                const std::string jid = job.value("id", std::string());
                if (job.value("origin", std::string()) == "wrap")
                    again += "\n  xcluster-run -- " + this->_orch->handle("job_status", {{"id", jid}}, {}).value("command", job.value("command", std::string()));
                else
                    going += (going.empty() ? "" : ", ") + jid + " " + cluster::one_line(job.value("name", job.value("command", std::string())), 40) + " (/kill " + jid + ")";
            }
        } catch (const utils::exception::IException& e) {
            cluster::debug("session", std::string("the jobs of a session stopped by force not read: ") + e.info());
        }
    }
    const cluster::ForceStop report = session->forceStop(keep, hold);
    if (!report.asks.empty()) {
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            for (const std::string& ask: report.asks)
                this->_toolAsks.erase(ask);
        }
        this->_toolAskDone.notify_all();
    }
    std::string said = report.agent
        ? "stopped by force: " + std::to_string(report.stopped.size()) + " process(es) of its agent ended" + (report.stopped.empty() ? "" : " (" + killed_list_(report.stopped) + ")")
        : std::string("stopped by force: no agent was running");
    if (!report.survivors.empty()) said += "\nleft running, detached from it (kill <pid> when not wanted): " + killed_list_(report.survivors);
    if (!again.empty()) said += "\nheavy commands of its shell stopped with it, to start them again:" + again;
    if (!going.empty()) said += "\nheavy jobs of the core still running: " + going;
    if (hold) said += "\nqueue held: a prompt or /continue-work starts its agent again, same conversation";
    session->mark(said);
    ++this->_version;
    this->save();
    return said;
}
