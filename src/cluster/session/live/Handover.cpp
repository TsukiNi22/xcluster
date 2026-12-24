/**************************************************************\
Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file Handover.cpp

File Description:
##  A claude agent handed over to the new version of xcluster
##  (update): its process, pipes and turn go on, nothing is
##  started again
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* type */
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>                  // _cold, _nodiscard
#include "cluster/session/Session.hpp"      // cluster::Session
#include "cluster/base/Tools.hpp"           // cluster::process_start, is_pipe
#include "cluster/base/Wire.hpp"            // the structures in JSON
#include <sys/stat.h>                       // fstat
#include <fcntl.h>                          // fcntl
#include <csignal>                          // kill

//----------------------------------------------------------------//
/* DEFINE */

// what only a Session knows, kept by its name through a hand-over (its settings are given again by the manager)
#define CLUSTER_HANDED_(x) \
    x(_stderr) x(_lastText) x(_context) x(_note) x(_noteLine) x(_noteShow) x(_placeNote) x(_placeLine) x(_made) x(_remind) x(_worked) x(_reminded) x(_turnCalls) \
    x(_mcpCalls) x(_flagsSent) x(_listNudged) x(_codeNudged) x(_heldContext) x(_interrupted) x(_turnOver) x(_cutAfterCompaction) x(_interruptAt) x(_interruptDue) \
    x(_interruptAcked) x(_interruptAfterCompaction) x(_interruptNote) x(_stallSeen) x(_stallRecovered) x(_deaf) x(_heard) x(_idleAt) x(_turnAsked) x(_prompted) \
    x(_contextAsked) x(_transcript) x(_transcriptOf) x(_transcriptRead) x(_turnDispatched) x(_approved) x(_modeBack) x(_restoreAfter) x(_noVerdict) x(_liveFrom) \
    x(_liveThinking) x(_addedChars) x(_contextReal) x(_compactFresh) x(_costBase) x(_processCost) x(_baseline) x(_told) x(_toldOf) x(_toldBefore) x(_keepUntil) \
    x(_keptBytes)

//----------------------------------------------------------------//
/* FUNCTION */

namespace cluster::session_detail { // namespace start

/* serialization */
_cold static cluster::Json queued_keep_(const cluster::Queued& q)
{
    // every field: the wire form of a queued prompt has only what an interface shows
    return {{"text", q.text}, {"images", q.images}, {"context", q.context}, {"at", q.at}, {"given", q.given}, {"origin", q.origin}, {"warm", q.warm}, {"uuid", q.uuid}};
}

_cold static cluster::Queued queued_restore_(const cluster::Json& j)
{
    cluster::Queued q;
    q.text = j.value("text", std::string());
    q.images = j.value("images", std::vector<std::string>());
    q.context = j.value("context", std::string());
    q.at = j.value("at", std::int64_t{0});
    q.given = j.value("given", false);
    q.origin = j.value("origin", std::string());
    q.warm = j.value("warm", false);
    q.uuid = j.value("uuid", std::string());
    return q;
}

} // namespace end

_cold bool cluster::is_pipe(const int fd)
{
    struct stat what{};
    return fd >= 0 && ::fstat(fd, &what) == 0 && S_ISFIFO(what.st_mode);
}

_cold bool cluster::Session::handable(void) const
{
    // a claude agent running with its reader: the other drivers have one process per turn, waited for instead
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->persistent() && !this->_retired && this->_running > 0 && this->_in != -1 && this->_outFd != -1 && this->_forcedAt == 0 && !this->_killing;
}

_cold cluster::Json cluster::Session::detach(void)
{
    // the reader stopped between two reads (what is half read is kept), then everything only this object knows. Its pipes stay open and its
    // process runs: from here this object writes nothing to it, and it is never destroyed (its destructor would stop the agent)
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    if (!this->handable() || !this->_worker.joinable()) return {};
    this->_detach = true;
    this->_worker.join();
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_running <= 0) return {}; // it ended meanwhile: resumed like any session by the new version
    this->_retired = true; // what is sent from now on is refused: never a second agent started for it
    cluster::Json kept = {{"pid", this->_running.load()}, {"agent_start", this->_agentStart}, {"marker", this->_marker}, {"in", this->_in}, {"out", this->_outFd},
        {"err", this->_errFd}, {"out_buffer", std::vector<std::uint8_t>(this->_outBuffer.begin(), this->_outBuffer.end())}, // bytes: a line cut inside a character
        {"err_buffer", std::vector<std::uint8_t>(this->_errBuffer.begin(), this->_errBuffer.end())}};
    std::vector<cluster::Entry> entries; // read again from its log by the new version
    entries.swap(this->_data.entries);
    kept["data"] = this->_data;
    entries.swap(this->_data.entries);
    cluster::Json pending = cluster::Json::array();
    for (const cluster::Queued& q: this->_pending) pending.push_back(cluster::session_detail::queued_keep_(q));
    kept["pending"] = pending;
    cluster::Json wakes = cluster::Json::array();
    for (const LateWake& w: this->_lateWakes) wakes.push_back({{"prompt", cluster::session_detail::queued_keep_(w.prompt)}, {"due", w.due}, {"turns", w.turns}});
    kept["late_wakes"] = wakes;
    kept["last_prompt"] = cluster::session_detail::queued_keep_(this->_lastPrompt);
    cluster::Json agents = cluster::Json::object();
    for (const auto &[id, request]: this->_agentRequests) agents[id] = {{"model", request.first}, {"usage", request.second}};
    kept["agent_requests"] = agents;
    kept["agent_parents"] = this->_agentParents;
    kept["live_asked"] = this->_liveAsked;
    kept["live_failed"] = this->_liveFailed;
    kept["inputs"] = this->_inputs;
    kept["sent"] = this->_sent;
    kept["turn"] = this->_turn;
    kept["live"] = this->_live;
    #define CLUSTER_HAND_(field) kept[#field] = this->field;
    CLUSTER_HANDED_(CLUSTER_HAND_)
    #undef CLUSTER_HAND_
    this->_in = -1; // nothing written to it from here
    return kept;
}

_cold void cluster::Session::hand(const cluster::Json& kept)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_handed = kept;
}

_cold bool cluster::Session::adopt_(void)
{
    // the agent of the version before: taken as it is. False: it is not there any more (or not this one), started like any session
    cluster::Json kept;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_handed.is_null()) return false;
        kept = std::move(this->_handed);
        this->_handed = nullptr;
    }
    const int in = kept.value("in", -1);
    const int out = kept.value("out", -1);
    const int err = kept.value("err", -1);
    const int pid = kept.value("pid", -1);
    const bool alive = pid > 0 && ::kill(pid, 0) == 0 && cluster::process_start(pid) == kept.value("agent_start", std::uint64_t{0});
    if (!alive || !cluster::is_pipe(in) || !cluster::is_pipe(out) || (err != -1 && !cluster::is_pipe(err))) {
        for (const int fd: {in, out, err})
            if (cluster::is_pipe(fd)) (void)::close(fd);
        std::lock_guard<std::mutex> lock(this->_mutex); // its agent is started again: what waited for it goes to the new one
        for (const cluster::Json& q: kept.value("pending", cluster::Json::array())) this->_pending.push_back(cluster::session_detail::queued_restore_(q));
        this->queue_();
        return false;
    }
    for (const int fd: {in, out, err})
        if (fd != -1) (void)::fcntl(fd, F_SETFD, FD_CLOEXEC); // closed again by every program started
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::vector<std::uint8_t> outBuffer = kept["out_buffer"].get<std::vector<std::uint8_t>>();
        const std::vector<std::uint8_t> errBuffer = kept["err_buffer"].get<std::vector<std::uint8_t>>();
        this->_outBuffer.assign(outBuffer.begin(), outBuffer.end());
        this->_errBuffer.assign(errBuffer.begin(), errBuffer.end());
        std::vector<cluster::Entry> entries = std::move(this->_data.entries);
        const std::size_t older = this->_data.older;
        const cluster::SessionSpec spec = this->_data.spec; // as saved by the version before, read again by this one
        this->_data = kept["data"].get<cluster::Snapshot>();
        this->_data.entries = std::move(entries);
        this->_data.older = older;
        this->_data.spec.name = spec.name;
        this->_pending.clear();
        for (const cluster::Json& q: kept["pending"]) this->_pending.push_back(cluster::session_detail::queued_restore_(q));
        this->_lateWakes.clear();
        for (const cluster::Json& w: kept["late_wakes"])
            this->_lateWakes.push_back({cluster::session_detail::queued_restore_(w["prompt"]), w.value("due", std::int64_t{0}), w.value("turns", std::int64_t{0})});
        this->_lastPrompt = cluster::session_detail::queued_restore_(kept["last_prompt"]);
        this->_agentRequests.clear();
        for (const auto &[id, request]: kept["agent_requests"].items())
            this->_agentRequests[id] = {request.value("model", std::string()), request.value("usage", cluster::Usage{})};
        this->_agentParents = kept.value("agent_parents", std::map<std::string, std::string>());
        this->_liveAsked = kept.value("live_asked", std::map<std::string, cluster::Json>());
        this->_liveFailed = kept.value("live_failed", std::vector<cluster::Json>());
        this->_inputs = kept.value("inputs", std::map<std::string, cluster::Json>());
        this->_sent = kept.value("sent", std::set<std::string>());
        this->_turn = kept.value("turn", cluster::Usage{});
        this->_live = kept.value("live", cluster::Usage{});
        #define CLUSTER_TAKE_(field) if (kept.contains(#field)) kept[#field].get_to(this->field);
        CLUSTER_HANDED_(CLUSTER_TAKE_)
        #undef CLUSTER_TAKE_
        this->_in = in;
        this->_outFd = out;
        this->_errFd = err;
        this->_running = pid;
        this->_data.pid = pid;
        this->_marker = kept.value("marker", std::string());
        this->_agentStart = kept.value("agent_start", std::uint64_t{0});
        // the popups of xcluster: what answers them is in the old version, nothing waits for them any more
        std::erase_if(this->_data.permissions, [](const cluster::Permission& p) {return p.requestId.starts_with("core-q");});
        this->unblock_();
        this->queue_();
    }
    this->touch_();
    this->startReader_();
    return true;
}
