/**************************************************************\
Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file Stop.cpp

File Description:
##  A live session: its agent stopped by force (/kill-session), it staying open
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/session/Session.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>
#include <unistd.h>

static constexpr int FORCE_GRACE_MS = 1500; // between SIGTERM and SIGKILL

_cold cluster::ForceStop cluster::Session::forceStop(const std::set<int>& keep, const bool hold)
{
    // never waits for the agent (it may be hung), nor for a stop or a start itself hung: its lock only tried
    std::unique_lock<std::recursive_mutex> life(this->_life, std::try_to_lock);
    cluster::ForceStop report;
    std::vector<cluster::Event> events;
    std::string marker;
    std::uint64_t began = 0;
    int pid = -1;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const bool working = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting;
        pid = this->_running;
        marker = this->_marker;
        began = this->_agentStart;
        report.agent = pid > 0;
        report.turn = working && !(this->persistent() && this->_turnOver);
        if (hold) this->_data.spec.halted = true;
        if (report.agent) {
            this->_forcedAt = cluster::now_ms();
            if (this->persistent()) {
                this->_killing = true; // its end is no failure
                if (this->_in != -1) {
                    ::close(this->_in); // nothing written to it any more: the next prompt starts another one
                    this->_in = -1;
                }
            } else
                this->_interrupted = report.turn; // the end of its process is the end of its turn
        }
        if (this->persistent() && (report.agent || working)) {
            for (const cluster::Permission& p: this->_data.permissions)
                if (!p.later && p.requestId.starts_with("core-ask-")) report.asks.push_back(p.requestId);
            std::erase_if(this->_data.permissions, [](const cluster::Permission& p) {return !p.later && !p.safety && (!p.core() || p.requestId.starts_with("core-ask-"));});
            this->_data.partial.clear();
            this->_interruptAt = this->_interruptDue = 0;
            this->_deaf = this->_interrupted = this->_cutAfterCompaction = false;
            this->_turnOver = true;
            if (report.turn) {
                this->_data.stopped = true; // to continue (Continue / F4)
                this->_data.failure.clear();
                this->_interruptNote = true;
            }
            this->step_("");
            this->_data.state = cluster::State::Idle;
            if (report.turn) {
                if (!std::exchange(this->_turnDispatched, false)) {
                    this->_data.turnOrigin = "agent";
                    this->_data.turnTools.clear();
                }
                this->emit_(cluster::Event::Kind::TurnDone, this->_lastText, false, true, !std::exchange(this->_prompted, false));
                events.swap(cluster::session_detail::pending_events_);
            }
        }
        this->touch_();
    }

    // its processes: read once, before the first signal (a parent ended, its children are no longer found under it)
    if (report.agent) {
        const std::vector<cluster::ProcessInfo> table = cluster::process_table();
        const std::set<int> spared = cluster::process_ancestors(table, static_cast<int>(::getpid()));
        if (began == 0 || cluster::process_start(pid) == began) report.stopped = cluster::process_tree(table, pid, keep, spared);
        for (const cluster::ProcessInfo& process: cluster::process_marked(table, "XCLUSTER_AGENT=" + marker)) {
            if (keep.contains(process.pid) || spared.contains(process.pid)) continue;
            if (std::none_of(report.stopped.begin(), report.stopped.end(), [&process](const cluster::ProcessInfo& other) {return other.pid == process.pid;}))
                report.survivors.push_back(process);
        }
        cluster::process_end(report.stopped, keep, spared, FORCE_GRACE_MS);
    }
    if (report.agent && this->persistent()) { // given to it and never taken: for the next agent
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->taken_();
        for (cluster::Queued& queued: this->_pending)
            queued.given = false;
        this->queue_();
        this->touch_();
    }
    // its reader ends at once (or gives its pipes up): joined, the next start makes a new one
    if (life.owns_lock() && this->persistent() && this->_worker.joinable() && std::this_thread::get_id() != this->_workerId.load())
        this->_worker.join();
    this->tell_(events);
    return report;
}
