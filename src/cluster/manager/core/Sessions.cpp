/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Sessions.cpp

File Description:
##  Manager of the sessions: sessions closed, restored, renamed, their view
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

static constexpr int CLOSE_GRACE_MS = 1500; // between SIGTERM and SIGKILL of what a closed session left

_cold void cluster::Manager::endClosed_(cluster::Session& session)
{
    // a session closed for good: what its agent started goes with it (each command of the agent has a group of its own: found
    // under it, read before it ends), never at an update, a restart or an interrupt; what detached itself is left
    std::set<int> keep;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[other, held]: this->_sessions)
            if (held.get() != &session && held->agentPid() > 0) keep.insert(held->agentPid());
    }
    const int agent = session.agentPid();
    std::vector<cluster::ProcessInfo> started;
    std::set<int> spared;
    if (agent > 0) {
        const std::vector<cluster::ProcessInfo> table = cluster::process_table();
        spared = cluster::process_ancestors(table, static_cast<int>(::getpid()));
        started = cluster::process_tree(table, agent, keep, spared);
    }
    session.stop();
    std::erase_if(started, [](const cluster::ProcessInfo& process) {return !cluster::process_alive(process);});
    if (!started.empty()) cluster::process_end(started, keep, spared, CLOSE_GRACE_MS);
}

_cold void cluster::Manager::close(const std::string& id)
{
    if (id == GLOBAL_ID) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session can't be closed (quit xcluster)");
    // out of the lists at once, its agent stopped after (3 s at most, more when its background still holds its output): never a
    // closed session still shown by the interfaces meanwhile
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    cluster::SessionSpec spec = session->spec();
    spec.deleted = cluster::now();
    bool owed = false;              // the global session still waits for its answer
    std::set<std::string> waiting;  // the sub-sessions whose task ran in it
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        owed = this->_replies.contains(id);
        this->_replies.erase(id);
        this->_followed.erase(id);
        this->_oneShot.erase(id);
        this->_sessions.erase(id);
        std::erase(this->_order, id);
        this->_trash.push_back(spec);
        // its children go to its parent (a global closed: to g; never left without one)
        const std::string above = spec.parent.empty() ? std::string(GLOBAL_ID) : spec.parent;
        for (const auto &[child, other]: this->_sessions)
            if (const cluster::SessionSpec& o = other->spec(); o.parent == id) other->setPlace(o.kind, this->_sessions.contains(above) ? above : std::string(GLOBAL_ID));
        for (cluster::Task& task: this->_tasks)
            if (task.session == id && task.status == "running") {
                task.status = "failed";
                task.reason = "its session was closed before it finished";
                task.ended = cluster::now();
                if (!task.by.empty() && task.by != GLOBAL_ID && task.group.empty()) waiting.insert(task.by);
            }
    }
    // never left waiting for an answer that will not come
    const std::string closed = "[closed: " + spec.name + " (" + id + ")]\nclosed before it answered: no reply will come from it (restorable from the trash)";
    if (owed) cluster::guarded([this, closed]() {
        try {
            this->send(GLOBAL_ID, closed, true, {}, "mcp");
        } catch (const utils::exception::IException&) {}
    }).detach();
    for (const std::string& by: waiting)
        if (by != id) this->tell_(by, closed);
    ++this->_version;
    session->retire(true); // a prompt being sent: refused (no such session), never an agent started again on the object going away
    this->endClosed_(*session);
    this->dropFor_(id, false, spec.name); // its tasks and schedules: cancelled (closed)
    if (this->_orch) this->_orch->sessionGone(id, false); // its heavy jobs: removed (queued) or killed (running)
    this->notice_(id, spec.name + " closed (restorable " + std::to_string(this->config().trashDays) + " days)");
    this->save();
}

_cold std::string cluster::Manager::restore(const std::string& id)
{
    if (this->_replica) return this->call({{"cmd", "restore"}, {"session", id}}).value("id", id); // an interface: its core restores it (a ::name clicked)
    cluster::SessionSpec spec;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto it = std::find_if(this->_trash.begin(), this->_trash.end(), [&](const cluster::SessionSpec& s) {return s.id == id || s.name == id;});
        if (it == this->_trash.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + id + "' in the trash");
        spec = *it;
        this->_trash.erase(it);
    }
    const std::int64_t deleted = spec.deleted;
    spec.deleted = 0;
    {
        std::lock_guard<std::mutex> lock(this->_mutex); // its parent closed meanwhile: under g (a sub-session, a sub-global), never in a tree that is gone
        if (const cluster::SessionKind kind = cluster::kind_of(spec); !cluster::tree_parent_error(this->forest_(), kind, spec.parent).empty()) {
            spec.kind = cluster::kind_name(kind);
            spec.parent = kind == cluster::SessionKind::Global || kind == cluster::SessionKind::Annex ? std::string() : std::string(GLOBAL_ID);
        }
    }
    std::shared_ptr<cluster::Session> session;
    try {
        session = this->make_(spec);
    } catch (const std::exception&) { // its agent not there any more: still in the trash, never lost
        spec.deleted = deleted;
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_trash.push_back(spec);
        throw;
    }
    session->loadHistory();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_sessions[spec.id] = session;
        this->_order.push_back(spec.id);
    }
    session->start();
    this->notice_(spec.id, spec.name + " restored");
    this->save();
    return spec.id;
}

_cold void cluster::Manager::purge(const std::string& id)
{
    std::vector<std::string> removed;
    std::map<std::string, std::string> names; // <id, name>: its tasks / schedules found by either
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::int64_t limit = cluster::now() - static_cast<std::int64_t>(this->config().trashDays) * 86400;
        std::erase_if(this->_trash, [&](const cluster::SessionSpec& spec) {
            const bool gone = id == "*" || (id.empty() ? spec.deleted < limit : (spec.id == id || spec.name == id));
            if (gone) removed.push_back(spec.id);
            if (gone) names[spec.id] = spec.name;
            return gone;
        });
    }
    if (!id.empty() && id != "*" && removed.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + id + "' in the trash");
    for (const std::string& gone: removed)
        this->dropFor_(gone, true, names[gone]); // deleted for good: its tasks and schedules too
    if (this->_orch)
        for (const std::string& gone: removed)
            this->_orch->sessionGone(gone, true); // its heavy jobs forgotten
    std::error_code error;
    for (const std::string& gone: removed) {
        std::filesystem::remove(cluster::manager_detail::log_file_(gone), error);
        cluster::attach_purge(this->config(), gone); // its attachments
        for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(cluster::manager_detail::log_file_(gone).parent_path() / "archive", error))
            if (file.path().stem().string().starts_with(gone + "-")) std::filesystem::remove(file.path(), error); // its old conversations
    }
    if (!removed.empty()) this->save();
}

_cold cluster::Json cluster::Manager::wipe(void)
{
    // like start over, but nothing kept: every sub-session and the trash deleted for good, a new conversation for the global session, what
    // they said overwritten with zeros on the disk (the files of xcluster, the conversations Claude Code kept of them, the memory of the
    // global session) and in the memory of the core (then given back to the system)
    if (this->_replica) return this->call({{"cmd", "wipe"}});
    std::set<std::string> claudeIds;
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    std::size_t gone = 0;
    bool global = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions) {
            sessions.push_back(session);
            global = global || id == GLOBAL_ID;
        }
        for (const cluster::SessionSpec& spec: this->_trash)
            claudeIds.insert(spec.claudeId);
        gone = this->_trash.size();
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions)
        claudeIds.insert(session->spec().claudeId);
    std::error_code error;
    for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(cluster::data_dir() / "rewind", error)) { // the conversations rewound
        const std::optional<cluster::Json> backup = cluster::read_json(file.path());
        if (backup && backup->is_object()) claudeIds.insert(backup->value("claude_id", std::string()));
    }
    claudeIds.erase("");
    // stopped: the groups, the queued tasks, then every sub-session (zeroed, closed, deleted for good)
    for (const cluster::Json& group: this->groupStatus(""))
        if (!group.value("finished", false)) {
            try {
                this->groupCancel(group.value("group", std::string()), true);
            } catch (const utils::exception::IException&) {}
        }
    for (const cluster::Task& task: this->tasks())
        if (task.status == "queued") this->cancelTask(task.id);
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        const std::string id = session->spec().id;
        if (id == GLOBAL_ID) continue;
        try {
            this->close(id);
            ++gone;
        } catch (const utils::exception::IException&) {}
        session->scrub();
    }
    this->purge("*");
    if (global) {
        this->clear(GLOBAL_ID);
        const std::shared_ptr<cluster::Session> session = this->get_(GLOBAL_ID);
        session->scrub();
        claudeIds.erase(session->spec().claudeId); // its new conversation
    }
    // on the disk: the files of xcluster that hold what was said (the log of the global session goes on: emptied, kept)
    cluster::Shredded done;
    const std::filesystem::path data = cluster::data_dir();
    for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(data / "logs", error))
        cluster::shred(file.path(), done, file.path() != cluster::manager_detail::log_file_(GLOBAL_ID));
    for (const char* name: {"attachments", "pictures", "rewind", "jobs", "history.jsonl", "drafts.json", "stash.json", "prompt-edit.md", "handoff.json", "held.json"})
        cluster::shred(data / name, done);
    for (const char* name: {"core.log", "debug.log"}) // still written: emptied
        cluster::shred(data / name, done, false);
    // the conversations Claude Code kept of these sessions, and the memory of the global session (its own folder only)
    const std::filesystem::path claude = cluster::expand_home("~/.claude");
    for (const std::filesystem::directory_entry& project: std::filesystem::directory_iterator(claude / "projects", error))
        for (const std::string& id: claudeIds) {
            cluster::shred(project.path() / (id + ".jsonl"), done);
            cluster::shred(project.path() / id, done);
        }
    for (const std::string& id: claudeIds) {
        cluster::shred(claude / "file-history" / id, done);
        cluster::shred(claude / "session-env" / id, done);
        for (const std::filesystem::directory_entry& todo: std::filesystem::directory_iterator(claude / "todos", error))
            if (todo.path().filename().string().starts_with(id)) cluster::shred(todo.path(), done);
    }
    if (this->config().globalCwd.empty()) {
        std::string slug = (data / "global").string();
        std::replace_if(slug.begin(), slug.end(), [](const char c) {return !std::isalnum(static_cast<unsigned char>(c));}, '-');
        cluster::shred(claude / "projects" / slug / "memory", done);
    }
    this->save();
    ::malloc_trim(0); // the memory freed given back to the system
    ++this->_version;
    return {{"sessions", gone}, {"files", done.files}, {"bytes", done.bytes}};
}

_cold std::string cluster::Manager::applyTo(const std::string& kind, const std::string& value, const std::string& scope, const std::string& current)
{
    if (kind != "model" && kind != "mode" && kind != "effort")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "model | mode | effort, not " + kind);
    if (cluster::trim(value).empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no value");
    if (scope == "new") {
        // the next new sub-sessions: the default of [agent] (a model: on the provider of the session shown)
        std::string key = kind == "mode" ? "permission_mode" : kind == "effort" ? "effort" : "provider";
        std::string setting = value;
        if (kind == "model") {
            const std::optional<cluster::Snapshot> snap = this->snapshot(this->resolve(current));
            const std::string provider = snap ? snap->spec.backend.substr(0, snap->spec.backend.find('/')) : std::string("claude");
            setting = value.find('/') == std::string::npos ? provider + "/" + value : value;
        }
        (void)cluster::settings_set(this->config(), "agent", key, setting); // what it answers: applied at the next start or not, never a failure (that one throws)
        (void)this->config().reload();
        return kind + " " + setting + " for the next new sub-sessions";
    }
    std::vector<std::string> ids;
    if (scope.empty() || scope == "here") ids.push_back(this->resolve(current));
    else if (scope == "global") ids.push_back(GLOBAL_ID);
    else if (scope == "subs" || scope == "all")
        for (const cluster::Snapshot& snap: this->list(scope == "all"))
            ids.push_back(snap.spec.id);
    else ids.push_back(this->resolve(scope));
    std::string failed;
    for (const std::string& id: ids) {
        try {
            if (kind == "model") this->setModel(id, value);
            else if (kind == "mode") this->setMode(id, value);
            else this->setEffort(id, value);
        } catch (const utils::exception::IException& e) {
            failed += (failed.empty() ? "" : ", ") + id + " (" + e.info() + ")";
        }
    }
    return kind + " " + value + ": " + std::to_string(ids.size()) + " session(s)" + (failed.empty() ? std::string() : ", not for " + failed);
}

_cold std::string cluster::Manager::resume(const std::string& id)
{
    // Retry now: the turn waiting for a retry of the API stopped, then "continue" (sent as soon as it stopped: the same
    // conversation, it goes on where it was); Continue: a turn stopped (interrupted, an error): "continue" sent
    const std::shared_ptr<cluster::Session> session = this->get_(this->resolve(id));
    cluster::Snapshot snap = session->snapshot();
    const bool running = snap.state == cluster::State::Working || snap.state == cluster::State::Starting;
    const bool waiting = running && snap.step == "retry"; // the API retried after a wait
    if (running) this->interrupt(snap.spec.id);
    if (running && !waiting) { // stopped here, by the user: nothing of an older turn told
        snap.stopped = true;
        snap.failure.clear();
    }
    const std::string text = cluster::continue_text(snap, waiting);
    const std::string done = waiting ? "retried now" : text.starts_with("[retry] ") ? "retried" : "continued";
    if (this->hold_(snap.spec.id, text, {}, "continue")) return "held: continued by the new version (an update is switching)";
    this->deliver_(session, text, {}, "continue");
    this->notice_(snap.spec.id, snap.spec.name + ": " + done);
    return done;
}

_cold void cluster::Manager::askGlobal(const std::string& id, const std::string& requestId, const cluster::Json& questions)
{
    // the user lets the global session answer the questions of an agent for them (its options, a text of its own allowed)
    if (!this->snapshot(GLOBAL_ID)) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no global session");
    const std::optional<cluster::Snapshot> asking = this->snapshot(id);
    const std::string name = asking ? asking->spec.name : id;
    const bool sorted = !cluster::ask_categories(questions).empty(); // sorted in categories by the agent: shown so, answered by question text all the same
    this->send(GLOBAL_ID, "[questions from " + name + " (" + id + "), the user asks you to answer them for them" + (sorted ? ", sorted in categories" : "") + "] "
        + cluster::ask_grouped(questions).dump(-1, ' ', false, cluster::JSON_LENIENT) + "\nAnswer all of them at once" + (sorted ? " (every question of every category)" : "")
        + " with session_allow {session: \"" + id + "\", request_id: \"" + requestId + "\", answers: {<question>: <label>}} "
        "(several labels: \"a, b\"; none fits: a short text of your own): choose what the user would want from this conversation, the project and "
        "machine.md; ask the user first (AskUserQuestion) only when it may destroy data. " + cluster::ASK_CRITICAL + " A note on an option: notes "
        "{<question>: {<label>: <note>}} in the same call. Your answers fill the user's popup on its review (nothing is sent: the user checks, changes "
        "any and submits). Then tell them in one line what you answered and why.", false, {}, "mcp");
    this->notice_(id, name + ": its questions given to the global session");
}

_cold void cluster::Manager::rename(const std::string& id, const std::string& name)
{
    if (cluster::trim(name).empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "empty name");
    this->get_(id)->rename(cluster::trim(name));
    this->save();
}

_cold void cluster::Manager::setMode(const std::string& id, const std::string& mode)
{
    this->get_(id)->setMode(mode);
    this->save();
}

_cold void cluster::Manager::setModeExtern(const std::string& id, const std::string& mode)
{
    // /mode-extern: what its requests on files outside its folder get (the agent's own mode untouched)
    const std::vector<std::pair<std::string, std::string>>& modes = cluster::permission_modes();
    if (!mode.empty() && std::none_of(modes.begin(), modes.end(), [&mode](const std::pair<std::string, std::string>& m) {return m.first == mode;}))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "'" + mode + "': auto | manual | bypassPermissions (empty: the setting)");
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    session->setModeExtern(mode);
    session->mark("extern mode (files outside its folder): " + (mode.empty() ? this->config().externMode + " (the setting)" : mode));
    this->save();
}

_cold std::string cluster::Manager::permissionMode_(const cluster::Snapshot& snap, const cluster::Permission& p) const
{
    // the mode a request is decided by: its extern mode when it names a file outside its folder, else its own
    std::string path;
    for (const char* key: {"file_path", "path", "notebook_path"})
        if (p.input.is_object() && p.input.contains(key) && p.input[key].is_string()) path = p.input[key].get<std::string>();
    if (path.empty()) return snap.spec.mode;
    const std::string cwd = cluster::expand_home(snap.spec.cwd).lexically_normal().string();
    std::string file = cluster::expand_home(path).string();
    if (!file.starts_with("/")) return snap.spec.mode; // relative: in its folder
    file = std::filesystem::path(file).lexically_normal().string();
    if (file == cwd || file.starts_with(cwd.ends_with("/") ? cwd : cwd + "/")) return snap.spec.mode;
    return snap.spec.modeExtern.empty() ? this->config().externMode : snap.spec.modeExtern;
}

_cold cluster::Json cluster::Manager::loadOlder(const std::string& id, const std::size_t count)
{
    // an interface scrolled to the top of a transcript: its older entries back in memory (the core keeps them; every interface sees them).
    // One read per session at a time: an interface waiting at the top asks again every few seconds, and reads of a big log piling up
    // would starve everything else (the answer it waits for included)
    {
        const std::lock_guard<std::mutex> lock(this->_olderMutex);
        if (!this->_olderBusy.insert(id).second) return {{"loaded", 0}, {"busy", true}};
    }
    const std::shared_ptr<void> done(nullptr, [this, &id](void*) {
        const std::lock_guard<std::mutex> lock(this->_olderMutex);
        this->_olderBusy.erase(id);
    });
    if (this->_replica) return this->call({{"cmd", "older"}, {"session", id}, {"count", count}});
    const std::shared_ptr<cluster::Session> session = this->get_(this->resolve(id));
    const std::size_t loaded = session->loadOlder(std::clamp<std::size_t>(count, 1, 5000));
    ++this->_version;
    return {{"loaded", loaded}, {"older", session->snapshotLight().older}};
}

_cold void cluster::Manager::limitMemory_(const std::vector<std::shared_ptr<cluster::Session>>& sessions)
{
    // the settings of the moment for each transcript, then all of them together: past the global budget, each keeps its share
    // (its newest entries), the older ones stay in its log (loaded again when its top is reached)
    const cluster::Config& config = this->config();
    const std::uintmax_t own = static_cast<std::uintmax_t>(std::max(1, config.memoryMb)) * 1024 * 1024;
    const std::uintmax_t total = static_cast<std::uintmax_t>(std::max(1, config.memoryTotalMb)) * 1024 * 1024;
    std::uintmax_t used = 0;
    std::vector<std::uintmax_t> each;
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        session->limitMemory(own, static_cast<std::size_t>(std::max(0, config.memoryEntries)));
        each.push_back(session->memoryUsed());
        used += each.back();
    }
    if (used <= total) return;
    for (std::size_t i = 0; i < sessions.size(); ++i)
        sessions[i]->trimTo(static_cast<std::uintmax_t>(static_cast<long double>(each[i]) * static_cast<long double>(total) / static_cast<long double>(used)));
    cluster::debug("core", "transcripts in memory: " + std::to_string(used / 1024 / 1024) + " MB past " + std::to_string(total / 1024 / 1024) + " MB, the oldest entries dropped");
}

_cold std::string cluster::Manager::setKeepWarm(const std::string& id, const std::string& value)
{
    // a session kept warm or not; marked while the mode is off: the mode becomes chosen (the marked ones only)
    if (this->_replica) return this->call({{"cmd", "keep_warm"}, {"session", id}, {"value", value}}).value("message", std::string());
    const std::string session = this->resolve(id);
    const std::shared_ptr<cluster::Session> target = this->get_(session);
    const bool on = value == "on" || (value != "off" && !cluster::keep_warm_on(this->config(), target->snapshotLight())); // past keep_warm_hours: not warm any more, on again
    target->setKeepWarm(on);
    std::string mode = this->config().keepWarm;
    if (on && mode == "off") {
        (void)cluster::settings_set(this->config(), "sessions", "keep_warm", "chosen");
        (void)this->config().reload();
        mode = "chosen";
    }
    this->save();
    ++this->_version;
    return std::string(on ? "kept warm ♨" : "no longer kept warm") + " (mode " + mode + (mode == "all" ? ": every session is kept warm whatever its mark" : "")
        + "; woken up " + std::to_string(this->config().keepWarmMargin) + " s before its " + std::to_string(cluster::cache_ttl(this->config(), target->snapshotLight()) / 60)
        + " min cache expires" + (this->config().keepWarmTtl == 0 ? ", as its turns write it" : "") + ")";
}

_cold void cluster::Manager::togglePanel(const std::string& id, const std::string& panel)
{
    // a view preference: the one of its kind changed (from this session's when its kind has none yet), every session of the kind follows
    if (this->_replica) {
        (void)this->call({{"cmd", "ui_panel"}, {"session", id}, {"panel", panel}});
        return;
    }
    const cluster::SessionSpec spec = this->get_(id)->spec();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        cluster::KindView& view = this->_views.try_emplace(cluster::kind_name(cluster::kind_of(spec)), cluster::KindView{spec.panels, spec.pinFolded}).first->second;
        if (!view.panels.erase(panel)) view.panels.insert(panel);
    }
    this->viewsApply_();
    this->save();
}

_cold void cluster::Manager::pinFold(const std::string& id, const bool folded)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "ui_pin_fold"}, {"session", id}, {"folded", folded}});
        return;
    }
    const cluster::SessionSpec spec = this->get_(id)->spec();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_views.try_emplace(cluster::kind_name(cluster::kind_of(spec)), cluster::KindView{spec.panels, spec.pinFolded}).first->second.pinFolded = folded;
    }
    this->viewsApply_();
    this->save();
}

_cold void cluster::Manager::viewsApply_(void)
{
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    cluster::KindViews views;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_views.empty()) return;
        views = this->_views;
        for (const std::pair<const std::string, std::shared_ptr<cluster::Session>>& session: this->_sessions)
            sessions.push_back(session.second);
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        const cluster::KindViews::const_iterator view = views.find(cluster::kind_name(cluster::kind_of(session->spec())));
        if (view != views.end()) (void)session->setView(view->second.panels, view->second.pinFolded);
    }
}

_cold void cluster::Manager::cd(const std::string& id, const std::string& cwd)
{
    if (id == GLOBAL_ID) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the folder of the global session is set by global.cwd");
    const std::filesystem::path path = cluster::resolve_folder(cwd); // a folder, or a project of the map by its name

    // A conversation belongs to its project: the session starts a new one in the new folder (same id / name / log)
    const std::shared_ptr<cluster::Session> session = this->replace_(id, [&path](cluster::SessionSpec& spec) {
        spec.cwd = path.string();
        spec.claudeId.clear();
    }, false);
    this->notice_(id, session->spec().name + " moved to " + cluster::short_path(path.string()));
    this->save();
}

_cold void cluster::Manager::showcasePermission(const std::string& id, const cluster::Permission& permission)
{
    this->get_(id)->showcasePermission(permission);
    ++this->_version;
}

_cold void cluster::Manager::showcaseState(const std::string& id, const cluster::State state)
{
    this->get_(id)->showcaseState(state);
    ++this->_version;
}

void cluster::Manager::requestFocus(const std::string& id)
{
    const std::string resolved = this->resolve(id);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_focus = resolved;
    }
    ++this->_focusVersion;
    ++this->_version;
}

_cold cluster::Queued cluster::Manager::rewind(const std::string& id, const int back)
{
    if (this->_replica) return this->call({{"cmd", "rewind"}, {"session", id}, {"back", back}}).get<cluster::Queued>();
    std::vector<std::string> dropped;
    const cluster::Queued prompt = this->get_(id)->rewind(back, &dropped);
    if (this->config().stashRewound) // [ui] stash_rewound: the prompts after the one taken back are not lost
        for (const std::string& text: dropped)
            (void)this->stashPush({text, {}, {}}, id, true);
    this->save(); // the cut is kept over a restart (until the next prompt)
    ++this->_version;
    return prompt;
}

_cold std::string cluster::Manager::setStayAwake(const std::string& value)
{
    // never automatic: the user turns it on by hand (Ctrl+K, /awake), it stays on until turned off
    const bool on = value == "on" || (value != "off" && !this->stayAwake());
    this->setUi("stay_awake", on ? "on" : "");
    this->_stayBatteryTold = false;
    return on ? "Run while asleep: ON - while a session works the computer never sleeps (idle, the sleep menu, the lid closed); on battery under 20 % "
            "it may sleep. ☾ awake shows it; /awake or Ctrl+K turns it off"
        : "Run while asleep: off - the computer sleeps as usual";
}

bool cluster::Manager::restorable(void) const
{
    if (this->_replica) return this->replicaState("restore_ask") == true;
    std::lock_guard<std::mutex> lock(this->_mutex);
    return std::any_of(this->_previous.begin(), this->_previous.end(), [](const cluster::SessionSpec& s) {return !s.global || !s.claudeId.empty();});
}

_cold void cluster::Manager::answerRestore(const bool restore)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "restore_answer"}, {"restore", restore}});
        return;
    }
    // once: every interface shows the question, each may answer it. _restoreAsk stays on until its answer is done: the tick starts nothing of its own meanwhile
    // (a second global session on a blank spec, a task or a schedule failing on a session not back yet)
    if (this->_restoreAnswered.exchange(true)) return;
    try {
        // "start clean": the sessions to the trash, the global session on a new conversation (its transcript archived)
        this->restorePrevious(restore);
        if (!restore) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (cluster::SessionSpec& spec: this->_previous) {
                if (!spec.global) continue;
                spec.claudeId.clear();
                spec.leaf.clear();
                spec.resumeAt.clear();
                spec.cost = 0.0;
                spec.tokens = 0;
                spec.pin = nullptr;
            }
            this->_globalNew = true;
        }
        this->startGlobal();
    } catch (...) {
        this->_startDecided = true;
        this->_restoreAsk = false;
        throw;
    }
    this->_restoreAsk = false;
}
