/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Notify.cpp

File Description:
##  Manager of the sessions: notifications, sounds, replies relayed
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

bool cluster::Manager::notifyDesktop(const std::string& title, const std::string& text, const bool urgent)
{
    return this->notify({"", title, text, urgent ? cluster::Face::Attentive : cluster::Face::Happy, urgent, urgent ? "message-new-instant" : "message"});
}

_cold static std::string markup_(const std::string& text)
{
    // the body of a notification: its markup characters escaped
    std::string out;
    for (const char c: text)
        out += c == '&' ? std::string("&amp;") : c == '<' ? std::string("&lt;") : c == '>' ? std::string("&gt;") : std::string(1, c);
    return out;
}

_cold static bool play_sound_(const std::string& sound)
{
    // a sound of the desktop theme: by what the desktop plays them with, else its file by the sound server; false: nothing here can play it
    if (cluster::has_command("canberra-gtk-play")) {
        cluster::detach({"canberra-gtk-play", "-i", sound});
        return true;
    }
    const std::string file = "/usr/share/sounds/freedesktop/stereo/" + sound + ".oga";
    if (!std::filesystem::exists(file)) return false;
    const std::string player = cluster::has_command("pw-play") ? "pw-play" : "paplay";
    if (!cluster::has_command(player)) return false;
    cluster::detach({player, file});
    return true;
}

_cold std::string cluster::Manager::playSound(const std::string& name)
{
    if (this->_replica) return this->call({{"cmd", "play_sound"}, {"sound", name}}).value("message", std::string());
    static constexpr const char* NOTHING = "nothing here can play it: canberra-gtk-play (libcanberra-gtk3), or pw-play / paplay and the sounds of the desktop (sound-theme-freedesktop)";
    if (name == "all") {
        if (!play_sound_(cluster::notify_sounds().front().first))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, NOTHING);
        cluster::guarded([]() {
            for (std::size_t at = 1; at < cluster::notify_sounds().size(); ++at) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                (void)play_sound_(cluster::notify_sounds()[at].first);
            }
        }).detach();
        return "every sound, one after the other, on this computer";
    }
    for (const auto &[sound, when]: cluster::notify_sounds())
        if (sound == name) {
            if (!play_sound_(sound)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, NOTHING);
            return "played on this computer: " + sound + " (" + when + ")";
        }
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no sound '" + name + "'");
}

bool cluster::Manager::notify(const cluster::Notification& given, const std::string& kind)
{
    // failsafe: no notification daemon, no desktop... nothing said; by DBus (gdbus) when it is there - its clicks come
    // back with their activation token (the window takes the focus with it); else notify-send, its buttons waited for
    cluster::Notification n = given; // its texts with the name of xcluster on this computer
    n.title = cluster::display_named(n.title);
    n.body = cluster::display_named(n.body);
    if (n.face == cluster::Face::Grin || n.face == cluster::Face::Happy) this->_moment = {n.face, cluster::now()};
    bool away = false; // the autonomous mode: the user told of a real block only
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        away = this->_autonome.is_object() && this->_autonome.value("on", false);
    }
    if (away && kind != "autonome" && kind != "reminder" && kind != "showcase") return false;
    this->pushNotice_(n, kind);
    const bool demo = kind == "showcase"; // the Debug page: shown whatever the settings (what a notification looks like)
    const cluster::Config& c = this->config();
    if (!c.notify && !demo) return false;
    const std::map<std::string, bool> kinds = {{"global", c.notifyGlobal}, {"done", c.notifyDone}, {"permission", c.notifyPermission}, {"question", c.notifyQuestion},
        {"error", c.notifyError}, {"limit", c.notifyLimits}, {"web", c.notifyWeb}, {"task", c.notifyTasks}, {"reminder", c.notifyReminders},
        {"ready", c.notifyReady}};
    if (kinds.contains(kind) && !kinds.at(kind)) return false;
    if (away && kind == "autonome" && c.notifyApp && cluster::now() - this->_phoneAt.load() < 180) return true; // a phone there (it asks every 40 s at least): it has it
    // the last prompt of this session came from a web device: its page (or its app) notifies, not the desktop here
    if (kind != "web" && kind != "ready" && !n.session.empty() && this->origin(n.session).starts_with("web:")) return false;
    if (c.notifyWhen != "always" && this->_focused == 1 && !demo && !away) return false; // in front of the user: its popups there
    const std::string key = n.session.empty() ? "-" : n.session;
    if (c.notifySound && !n.sound.empty()) (void)play_sound_(n.sound);
    static const bool dbus = cluster::has_command("gdbus");
    if (dbus) {
        // org.freedesktop.Notifications.Notify: the one of this session replaced, the body clickable (default), its buttons
        std::string replaces = "0";
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_notifyIds.contains(key)) replaces = this->_notifyIds.at(key);
        }
        const std::function<std::string(const std::string&)> quoted = [](const std::string& text) {
            std::string out = "'";
            for (const char ch: text)
                out += ch == '\'' ? std::string("\\'") : ch == '\\' ? std::string("\\\\") : std::string(1, ch);
            return out + "'";
        };
        std::string actions = "[" + quoted("default") + ", " + quoted("Open");
        for (const auto &[action, label]: n.actions)
            actions += ", " + quoted(action) + ", " + quoted(label);
        actions += "]";
        const std::string hints = "{'desktop-entry': <'xcluster'>, 'urgency': <byte " + std::string(n.urgent ? "2" : "1") + ">}";
        const cluster::Captured got = cluster::capture({"gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications",
            "--method", "org.freedesktop.Notifications.Notify", "--", cluster::display_name(), replaces, cluster::face_file(n.face).string(), n.title, markup_(cluster::one_line(n.body, 400)),
            actions, hints, n.urgent ? "0" : "-1"}, "", 10); // "--": the -1 (the default timeout) is an argument, never read as an option
        std::string id;
        for (const char ch: got.out)
            if (ch >= '0' && ch <= '9') id += ch;
            else if (!id.empty()) break;
        if (got.code != 0 || id.empty()) return false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_notifyIds[key] = id;
            this->_notifyShown[id] = {n, ""};
            if (this->_notifyShown.size() > 50) this->_notifyShown.erase(this->_notifyShown.begin());
        }
        if (!this->_notifyMonitorUp.exchange(true)) {
            if (this->_notifyMonitor.joinable()) this->_notifyMonitor.join(); // gdbus monitor ended (the session bus restarted...): that thread has just ended; assigned over it: std::terminate
            this->_notifyMonitor = cluster::guarded(&cluster::Manager::notifyMonitor_, this);
        }
        return true;
    }
    std::vector<std::string> args = {"notify-send", "-a", cluster::display_name(), "-i", cluster::face_file(n.face).string(), "-h", "string:desktop-entry:xcluster",
        "-u", n.urgent ? "critical" : "normal", "-p"};
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_notifyIds.contains(key)) args.insert(args.end(), {"-r", this->_notifyIds.at(key)});
    }
    args.insert(args.end(), {"-A", "default=Open"}); // its body clicked: its session, the interface to the front
    for (const auto &[action, label]: n.actions)
        args.insert(args.end(), {"-A", action + "=" + label});
    args.push_back("--"); // a title / body starting with "-" (a list of questions) is text, never an option
    args.push_back(n.title);
    args.push_back(markup_(cluster::one_line(n.body, 400)));
    cluster::guarded([this, args, n, key]() {
        const cluster::Captured out = cluster::capture(args, "", 3600); // its buttons (and its body): waited for
        std::string chosen;
        for (const std::string& raw: cluster::split(out.out, '\n')) {
            const std::string line = cluster::trim(raw);
            if (!line.empty() && std::all_of(line.begin(), line.end(), [](const char ch) {return ch >= '0' && ch <= '9';})) {
                std::lock_guard<std::mutex> lock(this->_mutex);
                this->_notifyIds[key] = line;
            } else if (line == "default" || std::any_of(n.actions.begin(), n.actions.end(), [&line](const std::pair<std::string, std::string>& a) {return a.first == line;})) {
                chosen = line;
            }
        }
        if (!chosen.empty()) this->notifyAction_(n, chosen, "");
    }).detach();
    return true;
}

_cold void cluster::Manager::notifyMonitor_(void)
{
    // the signals of the daemon, for the life of the core: ActivationToken (id, token) just before ActionInvoked (id, key)
    int ends[2] = {-1, -1};
    if (::pipe2(ends, O_CLOEXEC) != 0) { // xstyle: ignore LU-SYSCALL (a child that dies with this process: prctl between its fork and its exec)
        this->_notifyMonitorUp = false;
        return;
    }
    const pid_t child = ::fork(); // xstyle: ignore LU-SYSCALL (as above)
    if (child < 0) {
        (void)::close(ends[0]);
        (void)::close(ends[1]);
        this->_notifyMonitorUp = false;
        return;
    }
    if (child == 0) {
        (void)::prctl(PR_SET_PDEATHSIG, SIGKILL); // whatever ends this process, even a crash: never left behind
        (void)::dup2(ends[1], STDOUT_FILENO); // xstyle: ignore LU-SYSCALL (as above)
        const int nothing = ::open("/dev/null", O_WRONLY);
        if (nothing >= 0) (void)::dup2(nothing, STDERR_FILENO); // xstyle: ignore LU-SYSCALL (as above)
        (void)::execlp("gdbus", "gdbus", "monitor", "--session", "--dest", "org.freedesktop.Notifications", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    (void)::close(ends[1]);
    this->_notifyMonitorPid = child;
    if (this->_notifyMonitorStop) (void)::kill(child, SIGKILL); // the manager going while this one started
    const int fd = ends[0];
    std::array<char, 4096> buffer{};
    std::string pending;
    for (;;) {
        const std::size_t end = pending.find('\n');
        if (end == std::string::npos) {
            const ssize_t size = ::read(fd, buffer.data(), buffer.size());
            if (size <= 0) break;
            pending.append(buffer.data(), static_cast<std::size_t>(size));
            continue;
        }
        const std::string line = pending.substr(0, end + 1);
        pending.erase(0, end + 1);
        // "/org/freedesktop/Notifications: org.freedesktop.Notifications.ActionInvoked (uint32 623, 'default')"
        const std::size_t signal = line.find("org.freedesktop.Notifications.");
        if (signal == std::string::npos) continue;
        const std::string rest = line.substr(signal + 30);
        const std::string name = rest.substr(0, rest.find(' '));
        const std::size_t number = rest.find("uint32 ");
        if (number == std::string::npos) continue;
        std::string id;
        for (std::size_t i = number + 7; i < rest.size() && rest[i] >= '0' && rest[i] <= '9'; ++i)
            id += rest[i];
        std::string text;
        if (const std::size_t open = rest.find('\'', number); open != std::string::npos) {
            const std::size_t close = rest.rfind('\'');
            if (close > open) text = rest.substr(open + 1, close - open - 1);
        }
        if (name == "ActivationToken") {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_notifyShown.contains(id)) this->_notifyShown[id].second = text;
        } else if (name == "ActionInvoked") {
            std::optional<std::pair<cluster::Notification, std::string>> shown;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                if (this->_notifyShown.contains(id)) shown = this->_notifyShown[id];
            }
            if (shown) this->notifyAction_(shown->first, text, shown->second);
        } else if (name == "NotificationClosed") {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_notifyShown.erase(id);
        }
    }
    (void)::close(fd);
    this->_notifyMonitorPid = 0;
    (void)::waitpid(child, nullptr, 0);
    this->_notifyMonitorUp = false;
}

_cold void cluster::Manager::notifyAction_(const cluster::Notification& n, const std::string& chosen, const std::string& token)
{
    // its button: its owner (a device to approve...), else the session shown, its permission or question answered;
    // the body (default) or Open: the interface to the front (with the token of the click on Wayland)
    try {
        if (n.onAction && chosen != "default") {
            n.onAction(chosen);
            ++this->_version;
            return;
        }
        if (!n.session.empty() && n.session != "ready" && n.session != "map" && n.session != "voice" && this->snapshot(n.session)) this->requestFocus(n.session);
        if (chosen == "default" || chosen == "open") this->requestRaise(token);
        if (chosen == "allow" || chosen == "deny" || chosen == "always") {
            this->answer(n.session, n.requestId, chosen);
        } else if (chosen == "global") {
            const std::optional<cluster::Ask> ask = this->asking().current();
            if (ask && ask->session == n.session) (void)this->asking().toGlobal();
            else if (const std::optional<cluster::Snapshot> s = this->snapshot(n.session); s && !s->permissions.empty() && !s->permissions.back().hidden)
                this->askGlobal(n.session, s->permissions.back().requestId, s->permissions.back().input.value("questions", cluster::Json::array()));
        } else if (chosen.starts_with("opt")) {
            const std::optional<cluster::Ask> ask = this->asking().current();
            if (ask && ask->session == n.session) {
                this->asking().choose(std::stoi(chosen.substr(3)));
                (void)this->asking().next();
            }
        }
    } catch (const std::exception& e) {
        this->notice_(n.session.empty() ? GLOBAL_ID : n.session, std::string("notification: ") + e.what(), true);
    }
    ++this->_version;
}

cluster::AppFace cluster::Manager::appFace(const bool listening) const
{
    if (this->_replica) {
        const cluster::Json face = this->replicaState("face");
        cluster::AppFace shown = face.is_object() ? face.get<cluster::AppFace>() : cluster::AppFace{};
        // its own voice listening: attentive, like the core would show it
        if (listening && (shown.face == cluster::Face::Idle || shown.face == cluster::Face::Squint)) shown.face = cluster::Face::Attentive;
        return shown;
    }
    // what needs the user first: an error or the safety check, a question / permission, a turn just finished, the voice
    // listening, something running, nothing
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            sessions.push_back(session);
    }
    int waiting = 0;
    int working = 0;
    bool alarm = false;
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        const auto [state, permissions, safety] = session->brief();
        alarm |= state == cluster::State::Error || safety;
        waiting += permissions > 0 ? 1 : 0;
        working += state == cluster::State::Working ? 1 : 0;
    }
    cluster::AppFace face;
    const std::pair<cluster::Face, std::int64_t> moment = this->_moment;
    if (alarm) face.face = cluster::Face::Waiting;
    else if (waiting > 0) face.face = cluster::Face::Attentive;
    else if (cluster::now() - moment.second < 20) face.face = moment.first;
    else if (listening) face.face = cluster::Face::Attentive;
    else if (working > 0) face.face = cluster::Face::Squint;
    else face.face = cluster::Face::Idle;
    face.urgent = waiting > 0 || alarm;
    face.badge = waiting > 0 ? waiting : working;
    return face;
}

void cluster::Manager::archive_(const std::string& id)
{
    // the transcript of a conversation that ends: out of the display, kept for the search (purged with the session)
    const std::filesystem::path log = cluster::manager_detail::log_file_(id);
    std::error_code error;
    if (std::filesystem::file_size(log, error) == 0 || error) return;
    const std::filesystem::path archive = log.parent_path() / "archive";
    std::filesystem::create_directories(archive, error);
    std::filesystem::rename(log, archive / (id + "-" + std::to_string(cluster::now()) + ".jsonl"), error);
    if (error) this->notice_(id, "transcript not archived: " + error.message(), true);
}

void cluster::Manager::replyTo(const std::string& id, const std::string& by)
{
    // saved with the state: a callback still owed survives a restart of the core (an update, a crash)
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (by == GLOBAL_ID) ++this->_replies[id];
        if (by != id) this->_followed[id].insert(by); // a task of a sub-session for itself: never told to itself
    }
    this->save();
}

void cluster::Manager::userTouched(const std::string& id)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_oneShot.erase(id);
}

void cluster::Manager::replyUndo_(const std::string& id)
{
    // the prompt that was to be answered was not sent: its callback forgotten
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto it = this->_replies.find(id);
        if (it != this->_replies.end() && --it->second <= 0) this->_replies.erase(it);
    }
    this->save();
}

void cluster::Manager::replyEnd_(const cluster::Event& event, const std::string& name, const bool all)
{
    // an end of turn (done, error, interrupted, agent exited) of a session the global session started a turn on: one message back to it.
    // A turn no prompt started (a Monitor / background task woke the agent up) of a followed session is answered too.
    // A sub-session that queued a task on it is told its wake-up turns the same way (its first end: by the task).
    bool reply = false;
    bool owed = false;  // a callback owed was given: the saved state follows
    std::vector<std::string> subs;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto it = this->_replies.find(event.session);
        const auto followers = this->_followed.find(event.session);
        // the callback owed goes with the turn it is for: a turn of the user ending while the prompt of the global session waits in the queue is not its answer
        if (it != this->_replies.end() && it->second > 0 && (event.kind == cluster::Event::Kind::Exited || event.asked || !event.askedLater)) {
            reply = true;
            owed = true;
            if (all || --it->second == 0) this->_replies.erase(it);
        } else if (event.spontaneous && followers != this->_followed.end() && followers->second.contains(GLOBAL_ID)) {
            reply = true;
        }
        if (event.spontaneous && followers != this->_followed.end())
            for (const std::string& by: followers->second)
                if (by != GLOBAL_ID) subs.push_back(by);
    }
    if (owed) this->save();
    if (!reply && subs.empty()) return;
    const std::optional<cluster::Snapshot> snap = this->snapshot(event.session);
    const bool waiting = snap && cluster::background_busy(*snap); // its result not there yet: said, so nobody polls it
    const char* kind = event.kind == cluster::Event::Kind::Exited ? "[stopped: " : event.error ? "[error from " : event.interrupted ? "[interrupted: " : "[reply from ";
    const std::string text = std::string(kind) + name + " (" + event.session + ")]\n"
        + (event.spontaneous && event.kind != cluster::Event::Kind::Exited ? "(a turn woken up by its background task / Monitor done: its result)\n" : "")
        + (waiting && event.kind != cluster::Event::Kind::Exited ? "(its background still runs: its result comes back to you by itself as another [reply from ...] when it is done - no need to poll it)\n" : "")
        + cluster::head_utf8(event.text, 6000);
    for (const std::string& by: subs)
        this->tell_(by, text);
    const cluster::Config& config = this->config();
    if (config.compactWait && waiting && snap && !snap->spec.global && snap->context.window > 0 && snap->context.total * 2 > snap->context.window) {
        {   // xcluster's own choice (the setting on): never held by the cost confirmation of a /compact typed by hand
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_compactAsked[event.session] = cluster::now_ms();
        }
        try { // its wake-up turn re-reads less: compacted while its job runs
            this->send(event.session, "/compact", false, {}, "mcp");
        } catch (const utils::exception::IException& e) {
            cluster::debug("core", "compact_wait: " + std::string(e.info()));
        }
    }
    if (!reply) return;
    const bool finished = !event.error && !event.interrupted; // a one-shot session closed after it (never while its background runs)
    const std::int64_t now = cluster::now_ms();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (config.relay == "final" && !owed && event.spontaneous && waiting && finished && event.kind != cluster::Event::Kind::Exited) {
            this->_heldRelays[event.session] = {text, event.session, false, now}; // a step of its wait: its next turn says more
            return;
        }
        this->_heldRelays.erase(event.session); // this turn says more
        this->_relays.push_back({text, event.session, finished, now});
    }
    if (config.relayBatch == 0) this->relayFlush_();
}

void cluster::Manager::relayFlush_(void)
{
    // the answers waiting for the global session, once the first is relay_batch seconds old: one prompt (one turn of it); a held turn of a sub-session
    // whose background never ends: given after 10 minutes
    std::vector<Relay> ready;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::int64_t now = cluster::now_ms();
        for (auto it = this->_heldRelays.begin(); it != this->_heldRelays.end();) {
            if (now - it->second.at < 600000) {
                ++it;
                continue;
            }
            this->_relays.push_back({it->second.text, it->second.id, false, 0});
            it = this->_heldRelays.erase(it);
        }
        if (this->_relays.empty() || now - this->_relays.front().at < static_cast<std::int64_t>(this->config().relayBatch) * 1000) return;
        ready.swap(this->_relays);
    }
    std::string text;
    std::vector<std::string> archive;
    for (const Relay& relay: ready) {
        text += (text.empty() ? "" : "\n\n") + relay.text;
        if (relay.finished) archive.push_back(relay.id);
    }
    cluster::guarded([this, text, archive]() {
        for (int tries = 0;; ++tries) {
            try {
                this->send(GLOBAL_ID, text, true, {}, "mcp");
                break;
            } catch (const utils::exception::IException& e) {
                // the global session not there right now (starting, restarting, its agent stopped): a callback is not dropped for that, 2 minutes for it to come back
                if (tries >= 24 || this->_closing) {
                    this->notice_(GLOBAL_ID, std::string("reply not given to the global session: ") + e.info(), true);
                    return;
                }
                std::this_thread::sleep_for(std::chrono::seconds(5));
            }
        }
        if (archive.empty()) return;
        std::this_thread::sleep_for(std::chrono::seconds(2)); // the state settles, a prompt typed just after the answer is seen
        for (const std::string& id: archive)
            this->archiveOneShot_(id);
    }).detach();
}

void cluster::Manager::archiveOneShot_(const std::string& id)
{
    // a session started for one task, its answer relayed: closed to the trash (restorable) unless it is still of use - another prompt
    // waits, the agent asks something, the user typed in it or shows it right now
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_oneShot.contains(id) || this->_replies.contains(id) || (this->active() == id && this->_focused != 0)) return;
    }
    if (!this->config().archiveOneShot) return;
    const std::optional<cluster::Snapshot> snap = this->snapshot(id);
    if (!snap || snap->state != cluster::State::Idle || snap->queued > 0 || snap->asked() > 0 || cluster::background_busy(*snap)) return; // its background
                                                                                     // still runs: its result to come (woken)
    try {
        this->close(id);
    } catch (const utils::exception::IException&) {}
}
