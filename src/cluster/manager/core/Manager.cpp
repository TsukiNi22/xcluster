/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Manager.cpp

File Description:
##  Manager of the sessions: loaded, saved, ticked, listed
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
#include "cluster/base/Memory.hpp"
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
#include <cstdlib>
#include <cstdio>
#include <thread>
#include <chrono>
#include <regex>
#include <cmath>
#include <set>

_cold static std::filesystem::path state_file_(void)
{
    return cluster::data_dir() / "state.json";
}

namespace cluster::manager_detail { // namespace start

_cold std::string why_(const std::exception& e)
{
    const utils::exception::IException* detail = dynamic_cast<const utils::exception::IException*>(&e);
    return detail != nullptr ? detail->info() : e.what();
}

} // namespace end

_cold static void next_past_(int& next, const std::string& id, const char kind)
{
    if (id.size() < 2 || id.size() > 9 || id[0] != kind || !std::all_of(id.begin() + 1, id.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})) return;
    next = std::max(next, std::stoi(id.substr(1)) + 1);
}

/* constructor */
_cold cluster::Manager::Manager(cluster::Config& config)
    : _config(config), _auth(config), _asking(std::make_unique<cluster::Asking>(*this)), _helper(std::make_unique<cluster::Helper>(*this)), _improver(std::make_unique<cluster::Improver>(*this)), _translator(std::make_unique<cluster::Translator>(*this)), _transcripts(config.usage.transcripts, cluster::data_dir() / "usage-scan.json")
{
    this->loadUsage_();
    this->_codeMode.load(cluster::data_dir() / "code-mode.json");
}

_cold cluster::Manager::~Manager()
{
    this->shutdown();
    this->_translator.reset(); // its thread (it reads the settings, asks the core) ends before the rest
    for (int i = 0; i < 100 && (this->_accountsBusy || this->_pluginsBusy); ++i) // the readings of the providers / the plugins end first
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (this->_bgThread.joinable()) this->_bgThread.join(); // the checks of the tasks / schedules end first
    this->_usageStop = true; // the threads of the usage (a scan, a read of the account) end before anything of this manager goes
    if (this->_scanThread.joinable()) this->_scanThread.join();
    if (this->_accountThread.joinable()) this->_accountThread.join();
    // gdbus monitor stopped: a closed pipe would only stop it at its next line, and a signal of the daemon may never come (one process left behind per core);
    // its read ends, its thread with it, before anything it uses goes
    this->_notifyMonitorStop = true;
    if (const pid_t monitor = this->_notifyMonitorPid.load(); monitor > 0) (void)::kill(monitor, SIGKILL);
    if (this->_notifyMonitor.joinable()) this->_notifyMonitor.join();
}

_cold void cluster::Manager::load(void)
{
    this->startOrchestrator_(); // the heavy jobs of the sessions: queued, limited (its saved jobs settled)
    this->loadTaxonomy_();      // the forest of the categories / tags
    if (this->config().historyLimit > 0) // the prompt history kept to its limit at the start
        (void)cluster::keep_newest(cluster::data_dir() / "history.jsonl", static_cast<std::size_t>(this->config().historyLimit), 0);
    const std::optional<cluster::Json> state = cluster::read_json(state_file_());
    if (!state || !state->is_object()) return;
    // one item of another shape (edited by hand, an infinite number written as null by a version before) is left out, told: never the end of the core, every session unreachable
    std::vector<std::string> bad;
    const std::function<void(const std::string&, const std::function<void(void)>&)> read = [&bad](const std::string& what, const std::function<void(void)>& item) {
        try {
            item();
        } catch (const std::exception& e) {
            bad.push_back(what + ": " + e.what());
        }
    };
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        (void)read("next", [&]() {this->_next = state->value("next", 1);});
        (void)read("quit", [&]() {this->_previousQuit = state->value("quit", false);});
        (void)read("next_task", [&]() {this->_nextTask = state->value("next_task", 1);});
        (void)read("next_schedule", [&]() {this->_nextSchedule = state->value("next_schedule", 1);});
        for (const cluster::Json& w: state->value("schedules", cluster::Json::array()))
            (void)read("a schedule", [&]() {this->_schedules.push_back(w.get<cluster::Schedule>());});
        for (const cluster::Json& spec: state->value("sessions", cluster::Json::array()))
            (void)read("a session", [&]() {
                this->_previous.push_back(cluster::manager_detail::spec_from_json_(spec));
                this->repairCost_(this->_previous.back());
                if (!this->_previous.back().global) this->adoptProvider_(this->_previous.back());
            });
        for (const cluster::Json& spec: state->value("trash", cluster::Json::array()))
            (void)read("a session of the trash", [&]() {
                this->_trash.push_back(cluster::manager_detail::spec_from_json_(spec));
                this->repairCost_(this->_trash.back());
            });
        for (const cluster::Json& t: state->value("tasks", cluster::Json::array()))
            (void)read("a task", [&]() {
                cluster::Task task = t.get<cluster::Task>();
                if (task.status == "running") task.status = "queued"; // interrupted by the end of the previous run
                this->_tasks.push_back(task);
            });
        (void)read("ui", [&]() {this->_ui = state->value("ui", std::map<std::string, std::string>());});
        (void)read("replies", [&]() {this->_replies = state->value("replies", std::map<std::string, int>());});
        (void)read("followed", [&]() {this->_followed = state->value("followed", std::map<std::string, std::set<std::string>>());});
        (void)read("one_shot", [&]() {this->_oneShot = state->value("one_shot", std::set<std::string>());});
        (void)read("subscribed", [&]() {this->_subscribed = state->value("subscribed", std::map<std::string, std::map<std::string, unsigned>>());});
        (void)read("kept", [&]() {
            const cluster::Json all = state->value("kept", cluster::Json::object()); // held while walked: items() of a temporary would outlive it
            for (const auto& [id, kept]: all.items())
                this->_kept[id] = {kept.value("text", std::string()), kept.value("at", std::int64_t(0)), kept.value("awaiting", false), 0};
        });
        if (state->contains("queued") && (*state)["queued"].is_object() && !(*state)["queued"].empty()) // sent again once their session runs (handoff_)
            this->_handoff = {{"turns", cluster::Json::array()}, {"queued", (*state)["queued"]}, {"at", cluster::now()}};
        // a counter left out: the next ids still never one of a session, a task or a schedule kept
        for (const std::vector<cluster::SessionSpec>* specs: {&this->_previous, &this->_trash})
            for (const cluster::SessionSpec& spec: *specs)
                next_past_(this->_next, spec.id, 's');
        for (const cluster::Task& task: this->_tasks)
            next_past_(this->_nextTask, task.id, 't');
        if (const std::size_t placed = cluster::manager_detail::migrate_tree_(this->_previous, this->_trash, this->_tasks); placed > 0)
            cluster::debug("core", "state.json: " + std::to_string(placed) + " session(s) placed in the session trees");
        // the view preferences of each kind; a state before 3.1.0 (a view per session): the one of the session of each kind used last
        (void)read("views", [&]() {this->_views = cluster::kind_views_parse(state->value("views", cluster::Json::object()));});
        if (!state->contains("views")) {
            std::vector<cluster::SessionSpec> all = this->_previous;
            all.insert(all.end(), this->_trash.begin(), this->_trash.end());
            this->_views = cluster::kind_views_migrate(all);
        }
        (void)cluster::kind_views_apply(this->_previous, this->_views);
        (void)cluster::kind_views_apply(this->_trash, this->_views);
        for (const cluster::Schedule& w: this->_schedules)
            next_past_(this->_nextSchedule, w.id, 'w');
    }
    this->takeOver_(); // an update: the agents of the version before, its tasks running again
    if (bad.empty()) return;
    std::error_code error;
    std::filesystem::copy_file(state_file_(), cluster::data_dir() / "state.json.bad", std::filesystem::copy_options::overwrite_existing, error); // the next save drops them: kept once
    for (const std::string& what: bad)
        cluster::debug("core", "state.json, left out: " + what);
    this->notice_("", std::to_string(bad.size()) + " item(s) of state.json not read, left out (" + bad.front() + "); a copy in state.json.bad", true);
}

_cold void cluster::Manager::save(void) const
{
    const std::lock_guard<std::mutex> saving(this->_saveMutex); // called from every thread: the last state written last
    cluster::Json state = {{"version", 1}};
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        state["next"] = this->_next;
        state["quit"] = this->_quitByUser.load(); // the run ends by the user's quit: the next start asks (else its sessions come back by themselves)
        state["next_task"] = this->_nextTask;
        state["next_schedule"] = this->_nextSchedule;
        state["schedules"] = cluster::Json::array();
        for (const cluster::Schedule& w: this->_schedules)
            state["schedules"].push_back(w);
        state["sessions"] = cluster::Json::array();
        auto global = this->_sessions.find(GLOBAL_ID);
        if (global != this->_sessions.end()) state["sessions"].push_back(cluster::manager_detail::spec_to_json_(global->second->spec()));
        for (const std::string& id: this->_order)
            state["sessions"].push_back(cluster::manager_detail::spec_to_json_(this->_sessions.at(id)->spec()));
        for (const cluster::SessionSpec& spec: this->_previous) // not restored yet: kept for the next run
            state["sessions"].push_back(cluster::manager_detail::spec_to_json_(spec));
        state["trash"] = cluster::Json::array();
        for (const cluster::SessionSpec& spec: this->_trash)
            state["trash"].push_back(cluster::manager_detail::spec_to_json_(spec));
        state["tasks"] = cluster::Json::array();
        for (const cluster::Task& t: this->_tasks)
            state["tasks"].push_back(t);
        state["ui"] = this->_ui;
        state["views"] = cluster::kind_views_json(this->_views);   // the view preferences of each kind (3.1.0)
        // the callbacks still owed (who waits for which session): kept over a restart of the core
        state["replies"] = this->_replies;
        state["followed"] = this->_followed;
        state["one_shot"] = this->_oneShot;
        state["subscribed"] = this->_subscribed;
        state["kept"] = cluster::Json::object();
        for (const auto& [id, kept]: this->_kept)
            state["kept"][id] = {{"text", kept.text}, {"at", kept.at}, {"awaiting", kept.awaiting}};
        // the prompts waiting in the queues (and the ones of the last run not given back yet): a quit / crash keeps them, sent again
        cluster::Json queued = this->_handoff.is_object() && this->_handoff.contains("queued") && this->_handoff["queued"].is_object() ? this->_handoff["queued"] : cluster::Json::object();
        for (const auto &[id, session]: this->_sessions) {
            const std::vector<cluster::Queued> waiting = session->waiting();
            if (!waiting.empty()) queued[id] = waiting;
        }
        if (!queued.empty()) state["queued"] = queued;
    }
    try {
        cluster::write_json(state_file_(), state);
    } catch (const utils::exception::IException& e) { // the state is saved again at the next change
        cluster::debug("core", std::string("the state not saved: ") + e.info());
    }
}

_cold void cluster::Manager::restorePrevious(const bool restore)
{
    std::vector<cluster::SessionSpec> previous;
    {
        // the sub-sessions only: the global one stays for startGlobal (called before or after)
        std::lock_guard<std::mutex> lock(this->_mutex);
        std::copy_if(this->_previous.begin(), this->_previous.end(), std::back_inserter(previous), [](const cluster::SessionSpec& s) {return !s.global;});
        std::erase_if(this->_previous, [](const cluster::SessionSpec& s) {return !s.global;});
    }
    const std::uint64_t shown = restore && !previous.empty() ? this->progressBegin("Restoring the previous run (" + std::to_string(previous.size()) + " session" + (previous.size() == 1 ? "" : "s") + ")") : 0;
    std::size_t done = 0;
    for (cluster::SessionSpec& spec: previous) {
        if (shown != 0) this->progressStep(shown, "resuming " + std::to_string(++done) + " / " + std::to_string(previous.size()) + ": " + spec.name + " (" + cluster::short_path(spec.cwd) + ")");
        if (!restore) {
            spec.deleted = cluster::now();
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_trash.push_back(spec);
            continue;
        }
        try {
            const std::shared_ptr<cluster::Session> session = this->make_(spec);
            session->loadHistory();
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                this->_sessions[spec.id] = session;
                this->_order.push_back(spec.id);
            }
            this->hand_(session);
            session->startParked();
            if (shown != 0) this->progressLog(shown, "✓ " + spec.name + " · " + spec.backend);
        } catch (const std::exception& e) { // one session: never the others, never the start of the core
            const std::string why = cluster::manager_detail::why_(e);
            this->notice_(spec.id, spec.name + " not restored: " + why, true);
            if (shown != 0) this->progressLog(shown, "✗ " + spec.name + ": " + why);
        }
    }
    if (shown != 0) this->progressEnd(shown, true, std::to_string(previous.size()) + " session(s) restored", false);
    if (!previous.empty()) this->notice_("", std::to_string(previous.size()) + (restore ? " session(s) restored" : " session(s) moved to the trash"));
    this->save();
}

_cold void cluster::Manager::shutdown(void)
{
    if (this->_replica) { // an interface: the core goes on
        this->detach_();
        return;
    }
    this->keepAsks_(true); // the questions waiting and their popups, as they are: open again at the next start
    // closing: the agents that end now are not "stopped by themselves" (no notice, no restart)
    this->_closing = true;
    if (this->_orch) this->_orch->stop(); // its state saved, the jobs left to settle at the next start
    if (this->_statsUp > 0) this->statsRecord("stop");
    {
        std::lock_guard<std::mutex> lock(this->_describer->mutex); // a description being written: dropped
        this->_describer->alive = false;
    }
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        // the queues kept aside first: a session stopped empties its own, and a save after it must still write them
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_handoff.is_object()) this->_handoff = {{"turns", cluster::Json::array()}, {"queued", cluster::Json::object()}, {"at", cluster::now()}};
        for (const auto &[id, session]: this->_sessions) {
            sessions.push_back(session);
            const std::vector<cluster::Queued> waiting = session->waiting();
            if (!waiting.empty()) this->_handoff["queued"][id] = waiting;
        }
    }
    this->save();
    if (this->_upgrading) this->handOver_(sessions); // their agents go on: not stopped
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        session->retire(true); // a prompt being sent: refused, never an agent left behind
        session->stop();
    }
}

_cold void cluster::Manager::tick(void)
{
    if (this->_replica) return; // the core does it
    // the face changed (a turn ended, its happy moment over, an error, a question): the interfaces redraw now
    const cluster::AppFace face = this->appFace(false);
    const int key = static_cast<int>(face.face) * 100000 + face.badge * 2 + (face.urgent ? 1 : 0);
    if (this->_faceKey.exchange(key) != key) ++this->_version;
    static int seconds = 0;
    this->ensureGlobal_();
    this->mcpCheck_();
    if (this->_statsUp == 0) this->statsRecord("start");
    if (cluster::now() - this->_statsUp >= 60) {
        this->_statsUp = cluster::now();
        this->statsRecord("up");
        (void)cluster::stats_refresh(*this);
    }
    if (this->config().reload()) {
        if (this->config().error().empty()) this->notice_("", "config reloaded");
        else this->notice_("", "config error (previous values kept): " + this->config().error(), true);
    }
    this->handedLeft_();
    this->autonomeTick_(); // the autonomous mode: what the user away lets it decide
    this->stallTick_(); // prompts waiting behind a turn that shows no sign of life
    this->tipsTick_(); // a tip once for a feature never used, while the user is there
    this->notesTick_(); // a change of the settings told to the sessions it concerns, the ones behind started again
    this->scaleTick_(); // the % of a 5 h window the token counts show (A.k)
    this->toolsTick_(); // the tool / skill states (Settings > Tools) given the claude agents, live
    this->deferredTick_(); // a model / effort / billing asked during a turn: applied at its end
    if (!this->_holding && !this->_restoreAsk) this->contextTick_(); // the context at most of a session changed: applied once idle
    this->treeTick_(); // a change of place asked during a turn: done at its end; the splits suggested
    this->viewsApply_(); // a session whose kind changed (promoted, demoted), restored, started: the view of its kind
    if (!this->_nameApplied) this->_nameApplied = cluster::name_installed();
    if (const std::string name = this->config().uiName; name != *this->_nameApplied) { // ui.name changed (the settings, the file): its command made
        this->_nameApplied = name;
        if (const cluster::NameApplied applied = cluster::name_apply(name); !applied.ok)
            this->notice_("", "name: " + (applied.lines.empty() ? std::string("not applied") : applied.lines.front()), true);
    }
    this->pluginsSync_();
    this->skillsSync_();
    // the previous run not decided yet (its question waits, its answer runs): the sessions they name are not back, a task would fail on them, a schedule be consumed
    const bool waiting = this->_restoreAsk || !this->_startDecided;
    if (this->_holding) { // an update switching: the questions it put on hold open again at once (no turn started), kept for the new version
        try {
            this->restoreAsks_();
        } catch (const std::exception& e) {
            cluster::debug("core", std::string("the questions put on hold not opened again: ") + e.what());
        }
        this->keepAsks_(false);
    }
    if (!this->_holding && !waiting) { // an update switching: no task, group or schedule starts a turn (they go on with the new version)
        this->schedule_();
        this->groupsTick_();
        this->fireSchedules_();
        std::vector<std::shared_ptr<cluster::Session>> sessions; // the ends of tasks no turn took
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (const auto &[id, session]: this->_sessions)
                sessions.push_back(session);
        }
        for (const std::shared_ptr<cluster::Session>& session: sessions)
            session->lateWakes();
    }
    if (!this->_heldReleased && !this->_holding && !waiting && seconds >= 3) { // the prompts the version before held: sent once its sessions are back
        this->_heldReleased = true;
        this->releaseHeld_();
    }
    if (++seconds % 300 == 1) this->purge();
    this->relayFlush_();
    if (seconds % 3 == 0) this->upgradeCheck_();
    if (seconds % 5 == 0) cluster::accounts_status_set(this->accountsJson());
    const cluster::Config& config = this->config();
    const bool stay = this->stayAwake();
    if (seconds % 5 == 2 && (config.keepAwake != "off" || stay)) { // the computer kept from sleeping by itself (the idle suspend only)
        bool working = false;
        for (const cluster::Snapshot& s: this->listLight(true))
            working = working || s.state == cluster::State::Working || s.queued > 0;
        if (config.keepAwake != "off") cluster::keep_awake(config.keepAwake == "always" || working);
        // run while asleep (turned on by the user): the sleep menu and the lid blocked too while a session works; on battery under 20 %: let sleep
        const std::string battery = stay && working ? cluster::battery_low(20) : std::string();
        if (stay) cluster::stay_awake(working && battery.empty());
        if (!battery.empty() && !this->_stayBatteryTold.exchange(true))
            this->notice_("", "run while asleep: " + battery + " - the computer may sleep (it stays on while charging or above 20 %)", true);
        else if (battery.empty() && working) this->_stayBatteryTold = false;
    }
    {
        // the prompts queued while a turn runs: given to claude while one of its tools runs (its next step)
        std::vector<std::shared_ptr<cluster::Session>> sessions;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (const auto &[id, session]: this->_sessions)
                sessions.push_back(session);
        }
        for (const std::shared_ptr<cluster::Session>& session: sessions) {
            session->giveQueued(config.queueGiven == "end" ? -1 : 800, config.queueGiven, config.delegateReminder);
            session->protectQueue(config.queueProtect);
            session->nudges(config.listReminder, config.codeNudge);
            if (seconds % 60 == 17 && config.transcriptLimitMb > 0) session->limitLog(static_cast<std::uintmax_t>(config.transcriptLimitMb) * 1024 * 1024);
        }
        if (seconds % 60 == 37 && config.sleepIdleMinutes > 0) this->sleepIdle_(sessions);
        if (seconds % 60 == 19) {
            this->limitMemory_(sessions);
            cluster::memory_trim();
        }
        static std::int64_t warmAt = 0; // by time, not by the second of the tick: a slow tick would skip its second and a narrow window with it
        if (cluster::now() - warmAt >= 10) {
            warmAt = cluster::now();
            this->keepWarm_();
        }
    }
    if (seconds % 60 == 2) this->scanTranscripts_();        // the transcripts of Claude Code: what grew
    if (seconds % 30 == 3) this->refreshAccount_();         // the windows of the account (read from the shared copy, fetched once too old)
    if (seconds == 5) this->describeMissing_();
}

std::vector<cluster::Snapshot> cluster::Manager::list(const bool withGlobal) const
{
    if (this->_replica) {
        std::vector<cluster::Snapshot> all = this->replicaSessions_();
        if (!withGlobal) std::erase_if(all, [](const cluster::Snapshot& s) {return s.spec.global;});
        return all;
    }
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto global = this->_sessions.find(GLOBAL_ID);
        if (withGlobal && global != this->_sessions.end()) sessions.push_back(global->second);
        for (const std::string& id: this->_order)
            sessions.push_back(this->_sessions.at(id));
    }
    std::vector<cluster::Snapshot> snapshots;
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        snapshots.push_back(session->snapshot());
    }
    if (withGlobal && this->config().globalEnabled && (snapshots.empty() || !snapshots.front().spec.global)) {
        // the global session is always in the list: never an empty interface, never sessions without it
        snapshots.insert(snapshots.begin(), this->placeholder_());
    }
    return snapshots;
}

_cold void cluster::Manager::sleepIdle_(const std::vector<std::shared_ptr<cluster::Session>>& sessions)
{
    // [sessions] sleep_idle_minutes: never a session kept warm, nor one a schedule of xcluster is still waiting to prompt
    const cluster::Config& config = this->config();
    if (config.keepWarm == "all") return;
    const char* test = std::getenv("XCLUSTER_TEST_SLEEP_MS");
    const std::int64_t delay = test != nullptr ? std::atoll(test) : static_cast<std::int64_t>(config.sleepIdleMinutes) * 60000;
    std::set<std::string> waited;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const cluster::Schedule& s: this->_schedules)
            if (!s.archived && (s.status == "waiting" || s.status == "queued" || s.status == "running")) waited.insert(s.session);
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        const cluster::Snapshot snap = session->snapshotLight();
        if (waited.contains(snap.spec.id) || waited.contains(snap.spec.name)) continue;
        if (session->sleepIdle(delay)) cluster::debug("session", snap.spec.name + ": idle long, its agent ended until the next prompt");
    }
}

_cold cluster::Snapshot cluster::Manager::placeholder_(void) const
{
    // the global session not there yet (loading, waiting for the answer to the previous-run question, started again after a
    // crash): what it is doing
    cluster::Snapshot placeholder;
    placeholder.spec.id = GLOBAL_ID;
    placeholder.spec.name = "global";
    placeholder.spec.global = true;
    placeholder.spec.backend = this->config().globalBackend;
    placeholder.spec.cwd = this->globalDir_().string();
    placeholder.spec.panels = {"tokens", "context", "cost", "usage"};
    const bool crashed = this->_globalRetrying.load() || this->_globalEnsured.load() > 0;
    const bool asking = this->_restoreAsk.load() || this->restorable();
    placeholder.state = crashed ? cluster::State::Error : cluster::State::Starting;
    const std::string what = asking ? "waiting for your answer (restore the previous sessions: r / n / q)" : crashed ? "not running: started again…" : "loading…";
    placeholder.entries.push_back({cluster::EntryKind::System, "global session: " + what, "", cluster::now()});
    placeholder.warning = "global session " + what;
    placeholder.warningAt = cluster::now();
    return placeholder;
}

std::vector<cluster::Snapshot> cluster::Manager::listLight(const bool withGlobal) const
{
    // the sessions without their entries: what reads only their names, labels, states (the actions, the menus) never copies them
    if (this->_replica) return this->replicaLight_(withGlobal);
    std::vector<cluster::Snapshot> out;
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto global = this->_sessions.find(GLOBAL_ID);
        if (withGlobal && global != this->_sessions.end()) sessions.push_back(global->second);
        for (const std::string& id: this->_order)
            sessions.push_back(this->_sessions.at(id));
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions)
        out.push_back(session->snapshotLight());
    return out;
}

_cold std::vector<cluster::Snapshot> cluster::Manager::askers(void) const
{
    if (this->_replica) {
        std::vector<cluster::Snapshot> all = this->replicaLight_(true);
        std::erase_if(all, [](const cluster::Snapshot& s) {return s.permissions.empty();});
        return all;
    }
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto global = this->_sessions.find(GLOBAL_ID);
        if (global != this->_sessions.end()) sessions.push_back(global->second);
        for (const std::string& id: this->_order)
            sessions.push_back(this->_sessions.at(id));
    }
    std::vector<cluster::Snapshot> out;
    for (const std::shared_ptr<cluster::Session>& session: sessions)
        if (session->holds()) out.push_back(session->snapshotLight());
    return out;
}

std::optional<cluster::Snapshot> cluster::Manager::snapshot(const std::string& id) const
{
    if (this->_replica) return this->replicaFind_(id); // never every session copied to find one
    try {
        return this->get_(id)->snapshot();
    } catch (const utils::exception::IException&) {
        return std::nullopt;
    }
}

std::vector<cluster::SessionSpec> cluster::Manager::trash(void) const
{
    if (this->_replica) return this->replicaState("trash").get<std::vector<cluster::SessionSpec>>();
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_trash;
}

std::vector<cluster::SessionSpec> cluster::Manager::previous(void) const
{
    if (this->_replica) return this->replicaState("previous").get<std::vector<cluster::SessionSpec>>();
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<cluster::SessionSpec> list;
    std::copy_if(this->_previous.begin(), this->_previous.end(), std::back_inserter(list), [](const cluster::SessionSpec& s) {return !s.global;});
    return list;
}

std::vector<cluster::Notice> cluster::Manager::notices(const std::size_t max) const
{
    if (this->_replica) {
        // the ones of the core, and the core not reached (told here)
        std::vector<cluster::Notice> all = this->replicaState("notices").get<std::vector<cluster::Notice>>();
        if (const std::string error = this->replicaError(); !error.empty()) all.push_back({cluster::now(), "", error, true});
        if (all.size() > max) all.erase(all.begin(), all.end() - static_cast<std::ptrdiff_t>(max));
        return all;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::size_t start = this->_notices.size() > max ? this->_notices.size() - max : 0;
    return std::vector<cluster::Notice>(this->_notices.begin() + static_cast<long>(start), this->_notices.end());
}

std::string cluster::Manager::resolve(const std::string& idOrName) const
{
    if (this->_replica) {
        if (const std::string found = this->replicaResolve_(idOrName); !found.empty()) return found;
        if (idOrName.empty() || idOrName == GLOBAL_ID || idOrName == "global") return GLOBAL_ID;
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + idOrName + "'");
    }
    std::vector<std::pair<std::string, std::string>> sessions; // <id, name>
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            sessions.emplace_back(id, session->spec().name);
    }
    const std::string wanted = cluster::lower(cluster::trim(idOrName));
    if (wanted == "global") return GLOBAL_ID;
    for (const auto &[id, name]: sessions)
        if (id == wanted || cluster::lower(name) == wanted) return id;
    std::vector<std::string> matches;
    for (const auto &[id, name]: sessions)
        if (cluster::lower(name).starts_with(wanted)) matches.push_back(id);
    if (matches.size() == 1) return matches[0];
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId,
        matches.empty() ? "no session '" + idOrName + "'" : "'" + idOrName + "' matches several sessions");
}

std::uint64_t cluster::Manager::version(void) const
{
    if (this->_replica) return this->replicaVersion_() + this->_version;
    // not their sum: a session replaced (a new conversation, a restart: its version from 1 again) or closed made it go down, back to
    // a number an interface had already seen (its list never drawn again: a closed session still shown). What they are now (each
    // one, its object, its version) folded; another fold: the next number, never given before (from the time: after a restart too)
    std::uint64_t fold = 14695981039346656037ULL ^ this->_version;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            fold = (fold ^ (reinterpret_cast<std::uintptr_t>(session.get()) + session->version() * 2654435761ULL)) * 1099511628211ULL;
    }
    std::lock_guard<std::mutex> lock(this->_versionMutex);
    if (this->_versionGiven == 0) this->_versionGiven = static_cast<std::uint64_t>(cluster::now_ms());
    if (fold != this->_versionSeen) {
        this->_versionSeen = fold;
        ++this->_versionGiven;
    }
    return this->_versionGiven;
}

std::string cluster::Manager::ui(const std::string& key, const std::string& fallback) const
{
    if (this->_replica) {
        const cluster::Json ui = this->replicaState("ui");
        return ui.is_object() && ui.contains(key) && ui[key].is_string() ? ui[key].get<std::string>() : fallback;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = this->_ui.find(key);
    return it != this->_ui.end() ? it->second : fallback;
}

void cluster::Manager::setUi(const std::string& key, const std::string& value)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "ui_set"}, {"key", key}, {"value", value}});
        // read at once by the next step (the apply: popup after a model / mode / effort picked): not the sync of the core, a poll later
        this->replicaPatchUi(key, value);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_ui[key] = value;
    }
    ++this->_version;
    this->save();
}
