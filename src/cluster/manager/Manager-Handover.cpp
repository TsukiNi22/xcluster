/**************************************************************\
Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file Manager-Handover.cpp

File Description:
##  An update without stopping an agent: the old version writes
##  what its claude sessions are at (handover.json), execs the
##  new one in the same process, which takes their pipes back
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* type */
#define _Attribute
#define _Encapsulation
#define _Exception
#include <utils/utils.hpp>                  // _cold
#include "cluster/manager/core/ManagerShared.hpp" // spec_to_json_, spec_from_json_
#include "cluster/manager/Manager.hpp"      // cluster::Manager
#include "cluster/base/Tools.hpp"           // cluster::read_json, write_json, data_dir
#include <unistd.h>                         // getpid, close
#include <csignal>                          // kill

//----------------------------------------------------------------//
/* DEFINE */

#define HANDOVER_FORMAT 1       // of handover.json: another one is not read, its agents resumed like after any restart
#define HANDOVER_WAIT_S 60      // a session handed over and not made again by then: its agent let go

//----------------------------------------------------------------//
/* FUNCTION */

namespace cluster::manager_detail { // namespace start

_cold static void let_go_(const cluster::Json& kept)
{
    // an agent nothing takes back: its pipes closed, itself asked to end (only the very process handed over)
    for (const char* end: {"in", "out", "err"})
        if (const int fd = kept.value(end, -1); cluster::is_pipe(fd)) (void)::close(fd);
    const int pid = kept.value("pid", -1);
    if (pid > 0 && cluster::process_start(pid) == kept.value("agent_start", std::uint64_t{0})) (void)::kill(pid, SIGTERM);
}

_cold static std::filesystem::path handover_file_(void)
{
    return cluster::data_dir() / "handover.json";
}

_cold static std::function<void(cluster::SessionSpec&)> changed_(const cluster::Json& before, const cluster::Json& after)
{
    // the change a setting waiting for the end of a turn made, told as the fields it touches: a function does not go through an exec
    return [before, after](cluster::SessionSpec& spec) {
        cluster::Json now = cluster::manager_detail::spec_to_json_(spec);
        for (const auto &[key, value]: before.items())
            if (!after.contains(key)) now.erase(key);
        for (const auto &[key, value]: after.items())
            if (!before.contains(key) || before[key] != value) now[key] = value;
        spec = cluster::manager_detail::spec_from_json_(now);
    };
}

} // namespace end

_cold bool cluster::Manager::handable_(const std::string& id) const
{
    if (this->_noHandover) return false;
    std::shared_ptr<cluster::Session> session;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto it = this->_sessions.find(id);
        if (it == this->_sessions.end()) return false;
        session = it->second;
    }
    return session->handable();
}

_cold void cluster::Manager::handOver_(std::vector<std::shared_ptr<cluster::Session>>& sessions)
{
    // (shutdown, for an update) the claude sessions taken out of the ones to stop: their agents, turns, background shells and sub-agents go on
    static std::vector<std::shared_ptr<cluster::Session>>* handed = new std::vector<std::shared_ptr<cluster::Session>>(); // never destroyed: that stops the agent
    cluster::Json kept = {{"format", HANDOVER_FORMAT}, {"version", CLUSTER_VERSION}, {"pid", ::getpid()}, {"sessions", cluster::Json::object()},
        {"asks", cluster::Json::array()}, {"tasks", cluster::Json::array()}};
    std::vector<std::shared_ptr<cluster::Session>> stopped;
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        cluster::Json one;
        try {
            one = session->detach();
        } catch (const std::exception& e) { // stopped and resumed like any other
            cluster::debug("core", session->id() + " not handed over: " + e.what());
        }
        if (one.is_null() || one.empty()) {
            stopped.push_back(session);
            continue;
        }
        std::vector<std::pair<std::string, std::function<void(cluster::SessionSpec&)>>> waiting;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (const auto it = this->_deferred.find(session->id()); it != this->_deferred.end()) waiting = it->second;
        }
        if (!waiting.empty()) { // a setting asked during its turn: applied by the new version at the end of it
            const cluster::SessionSpec before = session->spec();
            cluster::SessionSpec after = before;
            std::string what;
            for (const auto &[label, change]: waiting) {
                change(after);
                what += (what.empty() ? "" : ", ") + label;
            }
            one["deferred"] = {{"what", what}, {"before", cluster::manager_detail::spec_to_json_(before)}, {"after", cluster::manager_detail::spec_to_json_(after)}};
        }
        kept["sessions"][session->id()] = one;
        handed->push_back(session);
    }
    sessions = std::move(stopped);
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        for (const auto &[id, a]: this->_toolAsks)
            if (kept["sessions"].contains(a.session))
                kept["asks"].push_back({{"id", id}, {"session", a.session}, {"questions", a.questions}, {"done", a.done}, {"declined", a.declined},
                    {"answers", a.answers}, {"restored", a.restored}, {"told", a.told}, {"told_answers", a.toldAnswers}, {"polled", a.polled},
                    {"parked", a.parked}, {"cancelled", a.cancelled}, {"later", a.later}, {"later_due", a.laterDue}, {"given", a.given}});
        kept["core_ask"] = this->_coreAskN.load();
    }
    const cluster::Json popup = this->asking().keep();
    for (cluster::Json& ask: kept["asks"]) {
        const std::string id = ask.value("id", std::string());
        if (popup.is_object() && id == popup.value("request_id", std::string())) ask["popup"] = popup;
        else if (const cluster::Json one = this->asking().kept(id); !one.is_null()) ask["popup"] = one;
    }
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const cluster::Task& t: this->_tasks)
            if (t.status == "running" && kept["sessions"].contains(t.session)) kept["tasks"].push_back(t.id);
    }
    try {
        cluster::write_json(cluster::manager_detail::handover_file_(), kept);
    } catch (const utils::exception::IException& e) { // their pipes closed by the exec: they end, resumed by the new version
        cluster::debug("core", std::string("the agents not handed over, resumed after the update: ") + e.info());
    }
}

_cold void cluster::Manager::takeOver_(void)
{
    // (start, after the state is read) what the version before left: read once
    const std::filesystem::path file = cluster::manager_detail::handover_file_();
    const cluster::Json kept = cluster::read_json(file).value_or(cluster::Json());
    std::error_code error;
    std::filesystem::remove(file, error);
    if (!kept.is_object() || kept.value("pid", 0) != ::getpid()) return; // not from this process (an exec keeps its pid): no pipe of it is open here
    const cluster::Json sessions = kept.value("sessions", cluster::Json::object());
    if (kept.value("format", 0) != HANDOVER_FORMAT) {
        for (const cluster::Json& one: sessions) cluster::manager_detail::let_go_(one);
        return;
    }
    for (const cluster::Json& ask: kept.value("asks", cluster::Json::array())) {
        if (ask.contains("popup") && ask["popup"].is_object()) this->asking().restore(ask["popup"]);
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        ToolAsk a;
        a.session = ask.value("session", std::string());
        a.questions = ask.value("questions", cluster::Json());
        a.done = ask.value("done", false);
        a.declined = ask.value("declined", false);
        a.answers = ask.value("answers", cluster::Json::object());
        a.restored = ask.value("restored", false);
        a.told = ask.value("told", std::string());
        a.toldAnswers = ask.value("told_answers", cluster::Json::object());
        a.polled = ask.value("polled", std::int64_t{0});
        a.parked = ask.value("parked", false);
        a.cancelled = ask.value("cancelled", false);
        a.later = ask.value("later", false);
        a.laterDue = ask.value("later_due", false);
        a.given = ask.value("given", cluster::Json::object());
        this->_toolAsks[ask.value("id", std::string())] = a;
    }
    this->_coreAskN = kept.value("core_ask", 0);
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_handed = sessions;
    this->_handedAt = cluster::now();
    const cluster::Json running = kept.value("tasks", cluster::Json::array());
    for (cluster::Task& t: this->_tasks) // read as queued again by load(): its turn goes on
        if (std::find(running.begin(), running.end(), cluster::Json(t.id)) != running.end()) t.status = "running";
}

_cold void cluster::Manager::hand_(const std::shared_ptr<cluster::Session>& session)
{
    // a restored session, before its start: its agent of before given to it, its queued prompts with it (not sent a second time)
    cluster::Json kept;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_handed.is_object() || !this->_handed.contains(session->id())) return;
        kept = this->_handed[session->id()];
        this->_handed.erase(session->id());
        if (this->_handoff.is_object() && this->_handoff.contains("queued") && this->_handoff["queued"].is_object()) this->_handoff["queued"].erase(session->id());
    }
    session->hand(kept);
    if (!kept.contains("deferred")) return;
    session->hold(true); // its queue for the agent the change makes
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_deferred[session->id()].emplace_back(kept["deferred"].value("what", std::string()),
        cluster::manager_detail::changed_(kept["deferred"].value("before", cluster::Json::object()), kept["deferred"].value("after", cluster::Json::object())));
}

_cold void cluster::Manager::handedLeft_(void)
{
    // (tick) a session handed over that was never made again: its agent not left running
    cluster::Json left;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_handed.is_object() || this->_handed.empty() || cluster::now() - this->_handedAt < HANDOVER_WAIT_S) return;
        left = std::move(this->_handed);
        this->_handed = cluster::Json();
    }
    for (const cluster::Json& one: left) cluster::manager_detail::let_go_(one);
}
