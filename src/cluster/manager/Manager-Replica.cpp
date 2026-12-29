/**************************************************************\
Edition:
##  @date 15/10/2026 by @author Tsukini

File Name:
##  @file Manager-Replica.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Embedded.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/base/Memory.hpp"
#include "cluster/voice/Voice.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/web/Web.hpp"
#include <sys/socket.h>
#include <unistd.h>
#include <thread>
#include <set>

#define SYNC_GAP 60     // ms at least between two answers to a front-end

/* the replica: an interface of another process (several terminals / windows on one core) */
struct cluster::ReplicaState {
    std::atomic<bool> running{false};
    std::string client;                         // its id for the core: <computer>:<pid>
    mutable std::mutex mutex;
    std::vector<cluster::Snapshot> sessions;    // in the order of the core (the global one first)
    cluster::Json state = cluster::Json::object();  // the rest of the last sync
    std::string error;                          // the core not reached: why
    std::uint64_t seen = 0;                     // the version of the core last seen
    std::atomic<std::uint64_t> version{1};      // changed at each sync that brought something (the interfaces redraw)
    std::atomic<int> fd{-1};                    // the socket of the sync waiting (shut down at the quit: it ends at once)
    std::thread thread;                         // the sync (joined at the quit)
    std::atomic<bool> detached{false};          // told the core it closed: once (a second detach would look like an interface back)
    std::atomic<std::int64_t> lostSince{0};     // unix ms: the core not reached since (0: in sync)
    std::atomic<int> tries{0};                  // the tries since
    std::atomic<std::int64_t> nextTry{0};       // unix ms of the next one
    std::atomic<bool> retryNow{false};          // Retry now asked (the popup)
    std::atomic<bool> starting{false};          // the core being started again (in a thread of its own)
    std::atomic<std::int64_t> follow{0};        // unix ms: the core said it is being updated (this interface follows it)
    std::mutex frontMutex;                      // session
    std::string session;                        // the session shown, sent with each sync (a core started again knows it)
    std::atomic<int> focused{-1};               // and its focus (-1: not known)
    std::uint64_t memo = 0;                     // the last answer applied: given back to the core (the sync thread only)
    cluster::ControlLink link;                  // the connection of the sync, kept open
};

// a session as an answer of the sync gives it
struct SyncItem {
    std::string id;
    std::optional<cluster::Snapshot> snapshot;  // none: unchanged
    cluster::Delta delta;                       // the entries held that stay before the ones sent
    cluster::Json kept;                         // the fields unchanged
};

_cold static std::vector<SyncItem> sync_items_(cluster::Json& sessions)
{
    // converted before the lock (big transcripts): the interface never waits on it meanwhile
    std::vector<SyncItem> items;
    for (cluster::Json& sent: sessions) {
        SyncItem item;
        item.id = sent.value("id", std::string());
        if (sent.contains("snapshot")) {
            item.kept = sent["snapshot"].value("kept", cluster::Json::array());
            item.delta = {sent.value("from", std::size_t{0}), sent.value("keep", std::size_t{0})};
            item.snapshot = sent["snapshot"].get<cluster::Snapshot>();
            sent = nullptr; // its JSON freed as it goes, not after all of them
        }
        items.push_back(std::move(item));
    }
    return items;
}

_cold static bool sync_merge_(std::vector<cluster::Snapshot>& held, std::vector<SyncItem>& items)
{
    // the sessions of the answer: the unchanged ones moved from the old list (it is replaced), never copied with their entries;
    // false: one does not fit what is held (asked whole again)
    std::vector<cluster::Snapshot> sessions;
    bool fits = true;
    sessions.reserve(items.size());
    for (SyncItem& item: items) {
        auto old = std::find_if(held.begin(), held.end(), [&item](const cluster::Snapshot& s) {return s.spec.id == item.id;});
        if (!item.snapshot) {
            if (old != held.end()) sessions.push_back(std::move(*old));
            continue;
        }
        cluster::Snapshot& sent = *item.snapshot;
        std::vector<cluster::Entry> none;
        std::vector<cluster::Entry>& entries = old != held.end() ? old->entries : none;
        if (cluster::entries_apply(entries, std::move(sent.entries), item.delta)) {
            sent.entries = std::move(entries);
        } else {
            fits = false;
            sent.version = 0;
        }
        if (old != held.end()) cluster::snapshot_keep(sent, *old, item.kept);
        sessions.push_back(std::move(sent));
    }
    held = std::move(sessions);
    return fits;
}

_cold static void sync_once_(const std::shared_ptr<cluster::ReplicaState>& replica, const bool wait)
{
    // the state of the core: what changed since the versions known (waited for up to 10 s), the sessions sent again only when
    // they changed, and then only what is new of them
    cluster::memory_trim(); // what the previous answers took, given back
    cluster::Json known = cluster::Json::object();
    std::uint64_t seen = 0;
    {
        std::lock_guard<std::mutex> lock(replica->mutex);
        for (const cluster::Snapshot& snap: replica->sessions)
            known[snap.spec.id] = snap.version;
        seen = wait ? replica->seen : 0;
    }
    std::string session;
    {
        std::lock_guard<std::mutex> lock(replica->frontMutex);
        session = replica->session;
    }
    cluster::Json response = replica->link.request({{"cmd", "sync"}, {"client", replica->client}, {"v", seen}, {"known", std::move(known)},
        {"session", session}, {"focused", replica->focused.load()}, {"build", cluster::build_id()}, {"memo", replica->memo}}, &replica->fd);
    if (!response.value("ok", false)) {
        cluster::debug("interfaces", "sync failed: " + response.value("error", std::string("sync")));
        throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, response.value("error", std::string("sync")));
    }
    cluster::Json data = std::move(response["data"]);
    if (!data.is_object()) data = cluster::Json::object();
    const std::uint64_t memo = data.value("memo", std::uint64_t{0});
    std::vector<SyncItem> items = sync_items_(data["sessions"]);
    data.erase("sessions");
    std::lock_guard<std::mutex> lock(replica->mutex);
    replica->memo = sync_merge_(replica->sessions, items) ? memo : 0;
    cluster::state_keep(data, replica->state);
    const bool changed = data.value("version", std::uint64_t{0}) != replica->seen || !replica->error.empty();
    replica->seen = data.value("version", std::uint64_t{0});
    replica->state = std::move(data);
    cluster::accounts_status_set(cluster::json_field(replica->state, "accounts", cluster::Json()));
    cluster::overview_status_set(cluster::json_field(replica->state, "overview", cluster::Json())); // Settings > Overview: the sessions told, the notes
    if (replica->state.contains("upgrade") && replica->state["upgrade"].is_object() && replica->state["upgrade"].value("upgrading", false))
        replica->follow = cluster::now_ms();
    replica->error.clear();
    if (changed) ++replica->version;
}

_cold static cluster::Json upgrade_json_(const cluster::UpgradeOffer& offer)
{
    return {{"version", offer.version}, {"started", offer.started}, {"upgrading", offer.upgrading}, {"target", offer.target}, {"waiting", offer.waiting}, {"jump", offer.jump},
        {"notes", offer.notes}};
}

_cold static bool other_build_installed_(void)
{
    // the core answers, of another build, and runs the binary this interface was started from (installed again: the update)
    try {
        const cluster::Json hello = cluster::Control::request({{"cmd", "hello"}});
        const cluster::Json data = cluster::json_field(hello, "data", cluster::Json::object());
        return hello.value("ok", false) && data.value("build", cluster::build_id()) != cluster::build_id()
            && data.value("binary", std::string()) == cluster::self_exe().string();
    } catch (const std::exception&) {
        return false;
    }
}

_cold void cluster::Manager::attach(void)
{
    // this process: an interface of the core running (its state kept in sync by a thread of its own, its actions sent to it);
    // the core gone: started again (its sessions resumed), the interfaces go on
    std::array<char, 256> host{};
    (void)::gethostname(host.data(), host.size() - 1);
    this->_replica = std::make_shared<cluster::ReplicaState>();
    this->_replica->client = std::string(host.data()) + ":" + std::to_string(::getpid());
    sync_once_(this->_replica, false);
    this->_replica->running = true;
    this->_replica->thread = cluster::guarded([replica = this->_replica]() {
        int failures = 0;
        while (replica->running) {
            try {
                sync_once_(replica, true);
                if (failures > 0) ++replica->version; // back: the popup closed
                failures = 0;
                replica->lostSince = 0;
                replica->tries = 0;
            } catch (const std::exception& e) {
                const utils::exception::IException* detail = dynamic_cast<const utils::exception::IException*>(&e);
                {
                    std::lock_guard<std::mutex> lock(replica->mutex);
                    replica->error = std::string("the core of xcluster not reached (") + (detail != nullptr ? detail->info() : e.what()) + "): reconnecting";
                }
                const std::int64_t now = cluster::now_ms();
                if (replica->lostSince == 0) replica->lostSince = now;
                ++replica->tries;
                // the core being updated: never started from here; the new one up: this interface runs the new binary too. A core of
                // another build that runs the binary installed for this one (the update ended after the wait of this interface, or a
                // core started again by the new binary): followed too, never asked again and again
                const bool following = (replica->follow > 0 && now - replica->follow < 120000) || other_build_installed_();
                if (following && cluster::Control::alive()) {
                    cluster::upgrade_request(false);
                    cluster::quit_signal = true;
                    ++replica->version;
                    return;
                }
                if (following) {
                    replica->nextTry = now + 300;
                    ++replica->version;
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                    continue;
                }
                // the core gone (the last interface closed it, a crash): started again (at the first try, then every 5, Retry now), its sessions resumed
                if ((failures++ % 5 == 0 || replica->retryNow) && replica->running && !cluster::Control::alive() && !replica->starting.exchange(true))
                    cluster::guarded([replica]() { // never waited here: the tries and Retry now go on meanwhile
                        (void)cluster::start_core({"--restore"}); // its sessions resumed as they were (never asked again: nobody quit)
                        replica->starting = false;
                    }).detach();
                replica->retryNow = false;
                const int wait = std::min(10000, 1000 << std::min(failures - 1, 4)); // 1, 2, 4, 8, 10 s
                replica->nextTry = now + wait;
                ++replica->version;
                for (int i = 0; i < wait / 100 && replica->running && !replica->retryNow; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
    });
}

_cold cluster::Json cluster::Manager::call(cluster::Json request) const
{
    // a command run by the core (this process: an interface of it)
    if (this->_replica) request["client"] = this->_replica->client;
    if (std::getenv("XCLUSTER_WEB_TTY") != nullptr) request["origin"] = "web"; // the terminal of the web page: its rules
    const cluster::Json response = cluster::Control::request(request);
    if (!response.value("ok", false))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, response.value("error", std::string("refused by the core")));
    return cluster::json_field(response, "data", cluster::Json());
}

// xstyle: ignore-next CPP-SINGLE-STATEMENT (cluster::Voice is only declared in Manager.hpp)
_cold std::uint64_t cluster::Manager::syncVersion(void)
{
    // what the interfaces wait for: the sessions, the questions, the voice (its live text, its countdown)
    return this->version() + this->asking().version() * 1000003 + this->helper().version() * 15485863 + this->improver().version() * 32452843 + (this->_voice ? this->_voice.load()->version() * 7919 : 0);
}

_cold cluster::Json cluster::Manager::replicaState(const std::string& key) const
{
    if (!this->_replica) return {};
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    return this->_replica->state.value(key, cluster::Json());
}

_cold cluster::Manager::Percent cluster::Manager::percent_(void) const
{
    // the core's (scaleTick_); an interface reads it from the state of the core
    if (!this->_replica) {
        const std::lock_guard<std::mutex> lock(this->_percentMutex);
        return this->_percent;
    }
    Percent percent;
    const cluster::Json state = this->replicaState("percent");
    if (!state.is_object()) return percent;
    for (const cluster::Json& w: cluster::json_field(state, "windows", cluster::Json::array()))
        percent.windows.push_back({w.value("name", std::string()), w.value("used", -1.0), w.value("reset", std::int64_t{0}), w.value("scale", 0.0)});
    const cluster::Json spent = cluster::json_field(state, "spent", cluster::Json::object()); // named: a loop over items() of a temporary reads freed memory
    for (const auto &[session, windows]: spent.items())
        for (const auto &[name, tokens]: windows.items())
            percent.spent[session][name] = tokens.get<double>();
    return percent;
}

// the window the % are of, its place in the list (-1: none); the settings row told when it is not the one asked for
_cold static int picked_(const std::vector<cluster::BurnWindow>& windows, const std::string& wanted)
{
    const int at = cluster::window_pick(windows, wanted, cluster::now());
    cluster::percent_note_set(at >= 0 && windows[static_cast<std::size_t>(at)].name != wanted
        ? wanted + ": not reported by this account now, " + windows[static_cast<std::size_t>(at)].name + " used" : std::string());
    return at;
}

_cold double cluster::Manager::percentScale(const std::string& window) const
{
    const Percent percent = this->percent_();
    if (window.empty()) {
        const int at = picked_(percent.windows, this->config().tokensWindow);
        return at < 0 ? 0.0 : percent.windows[static_cast<std::size_t>(at)].scale;
    }
    for (const cluster::BurnWindow& w: percent.windows)
        if (w.name == window && w.reset > cluster::now()) return w.scale;
    return 0.0;
}

_cold std::string cluster::Manager::percentWindow(void) const
{
    const Percent percent = this->percent_();
    const int at = picked_(percent.windows, this->config().tokensWindow);
    return at < 0 ? std::string() : percent.windows[static_cast<std::size_t>(at)].name;
}

_cold static const std::string& model_of_(const cluster::Snapshot& s)
{
    return s.modelUsed.empty() ? s.spec.model : s.modelUsed;
}

// what a session spent inside a window: its finished turns (the ledger) and the one running; its whole count when the ledger knows
// nothing of it and its total is all of this window (< 0: not told apart, the whole count stands)
_cold static double spent_(const std::map<std::string, std::map<std::string, double>>& spent, const std::string& session, const std::string& window,
    const cluster::Metrics& m, const std::string& model)
{
    double tokens = cluster::weighted_tokens(m.current, model);
    for (const auto &[name, used]: m.agents)
        tokens += cluster::weighted_tokens(used, name);
    const auto found = spent.find(session);
    if (found == spent.end()) return tokens;
    const auto inside = found->second.find(window);
    return inside == found->second.end() ? tokens : tokens + inside->second;
}

// the counts of a turn being written are guessed until the agent tells them: marked so
_cold static std::string guessed_(const cluster::Metrics& m, const std::string& label)
{
    return m.estimated && m.current.total() > 0 && !label.starts_with("~") ? "~" + label : label;
}

_cold std::string cluster::Manager::tokensLabel(const cluster::Snapshot& session, const bool narrow) const
{
    const cluster::Usage usage = cluster::live_total(session.metrics);
    const std::string& format = this->config().tokensFormat;
    const bool split = !session.metrics.unsplit;
    // the windows of the account: of the sessions its subscription pays only (an API key, another vendor, a local model: no %)
    if (this->authKind(session.spec.backend) != "auth" || this->vendorOf(session.spec.backend) != "anthropic")
        return guessed_(session.metrics, cluster::tokens_label(usage, 0.0, narrow, format, -1.0, "", split, model_of_(session)));
    const Percent percent = this->percent_();
    const int at = picked_(percent.windows, this->config().tokensWindow);
    if (at < 0) return guessed_(session.metrics, cluster::tokens_label(usage, 0.0, narrow, format, -1.0, "", split, model_of_(session)));
    const cluster::BurnWindow& w = percent.windows[static_cast<std::size_t>(at)];
    return guessed_(session.metrics, cluster::tokens_label(usage, w.scale, narrow, format, spent_(percent.spent, session.spec.id, w.name, session.metrics, model_of_(session)),
        w.name == this->config().tokensWindow ? std::string() : w.name, split, model_of_(session)));
}

_cold std::string cluster::Manager::costLabel(const cluster::Usage& usage) const
{
    const std::string window = this->percentWindow();
    return cluster::tokens_label(usage, this->percentScale(), false, this->config().tokensFormat, -1.0,
        window == this->config().tokensWindow ? std::string() : window);
}

_cold std::string cluster::Manager::tokensTooltip(const cluster::Snapshot& session) const
{
    const cluster::Usage usage = cluster::live_total(session.metrics);
    if (this->authKind(session.spec.backend) != "auth" || this->vendorOf(session.spec.backend) != "anthropic") return cluster::tokens_tooltip(usage, 0.0, 0.0, -1.0, -1.0, model_of_(session));
    const Percent percent = this->percent_();
    return cluster::tokens_tooltip(usage, this->percentScale("5h"), this->percentScale("7d"), spent_(percent.spent, session.spec.id, "5h", session.metrics, model_of_(session)),
        spent_(percent.spent, session.spec.id, "7d", session.metrics, model_of_(session)), model_of_(session)) + (session.metrics.unsplit ? " · total from an older state: its kinds unknown" : "");
}

_cold cluster::Json cluster::Manager::percentState_(void) const
{
    const Percent percent = this->percent_();
    cluster::Json windows = cluster::Json::array();
    for (const cluster::BurnWindow& w: percent.windows)
        windows.push_back({{"name", w.name}, {"used", w.used}, {"reset", w.reset}, {"scale", w.scale}});
    return {{"windows", windows}, {"spent", percent.spent}};
}

_cold void cluster::Manager::replicaPatchUi(const std::string& key, const std::string& value)
{
    if (!this->_replica) return;
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    if (!this->_replica->state.contains("ui") || !this->_replica->state["ui"].is_object()) this->_replica->state["ui"] = cluster::Json::object();
    this->_replica->state["ui"][key] = value;
}

_cold cluster::Link cluster::Manager::link(void) const
{
    if (!this->_replica || this->_replica->lostSince == 0) return {};
    const bool upgrading = this->_replica->follow > 0 && cluster::now_ms() - this->_replica->follow < 120000;
    return {true, upgrading, this->_replica->tries, this->_replica->lostSince, this->_replica->nextTry};
}

// xstyle: ignore-next CPP-SINGLE-STATEMENT (cluster::ReplicaState is only declared in Manager.hpp)
_cold void cluster::Manager::retryNow(void)
{
    if (this->_replica) this->_replica->retryNow = true;
}

_cold std::string cluster::Manager::replicaError(void) const
{
    if (!this->_replica) return "";
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    return this->_replica->error;
}

_cold std::vector<cluster::Snapshot> cluster::Manager::replicaSessions_(void) const
{
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    return this->_replica->sessions;
}

_cold std::optional<cluster::Snapshot> cluster::Manager::replicaFind_(const std::string& idOrName) const
{
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    for (const cluster::Snapshot& snap: this->_replica->sessions)
        if (snap.spec.id == idOrName || snap.spec.name == idOrName) return snap;
    return std::nullopt;
}

_cold std::vector<cluster::Snapshot> cluster::Manager::replicaLight_(const bool withGlobal) const
{
    // its entries set aside while the rest is copied (under the lock), then put back: never copied
    std::vector<cluster::Snapshot> out;
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    for (cluster::Snapshot& snap: this->_replica->sessions) {
        if (!withGlobal && snap.spec.global) continue;
        std::vector<cluster::Entry> aside;
        aside.swap(snap.entries);
        out.push_back(snap);
        snap.entries.swap(aside);
    }
    return out;
}

_cold std::string cluster::Manager::replicaResolve_(const std::string& idOrName) const
{
    std::lock_guard<std::mutex> lock(this->_replica->mutex);
    for (const cluster::Snapshot& snap: this->_replica->sessions)
        if (snap.spec.id == idOrName || snap.spec.name == idOrName) return snap.spec.id;
    return "";
}

_cold std::uint64_t cluster::Manager::replicaVersion_(void) const
{
    // its type complete here only (not in the header)
    const std::uint64_t version = this->_replica->version;
    return version;
}

_cold void cluster::Manager::detach_(void)
{
    // this interface closed: told to the core (it stops when no interface is left, unless it is the service)
    if (!this->_replica || this->_replica->detached.exchange(true)) return;
    cluster::debug("interfaces", "this interface closes (" + this->_replica->client + ")");
    this->_replica->running = false;
    if (const int fd = this->_replica->fd; fd >= 0) (void)::shutdown(fd, SHUT_RDWR); // the sync waiting: it ends now
    if (this->_replica->thread.joinable()) this->_replica->thread.join();
    try {
        // quit: by the user (its quit key, its close button), never a signal (the session closed, a reboot) or an update: the next start asks
        (void)this->call({{"cmd", "detach"}, {"quit", !cluster::quit_requested() && !cluster::upgrade_requested()}});
    } catch (const utils::exception::IException&) {}
}

/* the core side: its interfaces, what they get */
_cold void cluster::Manager::clientSeen(const std::string& client)
{
    if (client.empty()) return;
    bool webBack = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_clients.contains(client)) cluster::debug("interfaces", "attached: " + client + (this->_background ? " (the core was in background: kept as usual again)" : ""));
        if (this->_background && (!this->_clients.contains(client) || cluster::awake_s() - this->_clients[client] > 20)) { // an interface back: kept as usual
            this->_background = false;
            webBack = this->_webBeforeBackground;
            this->_webBeforeBackground = false;
        }
        this->_clients[client] = cluster::awake_s(); // awake time: a suspend of the computer never makes its interfaces look gone
        this->_hadClients = true;
        this->_quitByUser = false;
    }
    {
        std::lock_guard<std::mutex> lock(this->_activeMutex);
        const std::map<std::string, cluster::Front>::iterator front = this->_fronts.find(client);
        if (front != this->_fronts.end()) front->second.seen = cluster::now_ms();
    }
    if (webBack && this->_web != nullptr) this->_web.load()->setOn(true); // the web access closed by the background: open again (outside the lock)
}

_cold void cluster::Manager::clientGone(const std::string& client, const bool quit)
{
    cluster::debug("interfaces", "detached: " + client + (quit ? " (quit by the user)" : ""));
    {
        std::lock_guard<std::mutex> front(this->_activeMutex);
        this->_fronts.erase(client);
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_clients.erase(client);
    this->_quitByUser = quit && this->_clients.empty(); // the last one: the core stops by the user's quit
    this->_clientFocus.erase(client);
    {
        const std::lock_guard<std::mutex> memos(this->_memoMutex);
        this->_memos.erase(client);
    }
    this->_focused = std::any_of(this->_clientFocus.begin(), this->_clientFocus.end(), [](const std::pair<const std::string, bool>& f) {return f.second;}) ? 1 : 0;
}

_cold void cluster::Manager::clientFocus(const std::string& client, const bool focused)
{
    // the focus of xcluster: one of its interfaces in front (the notifications are for the others)
    this->frontNote(client, "", focused ? 1 : 0, false);
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_clientFocus[client] = focused;
    this->_focused = std::any_of(this->_clientFocus.begin(), this->_clientFocus.end(), [](const std::pair<const std::string, bool>& f) {return f.second;}) ? 1 : 0;
}

_cold bool cluster::Manager::busy(void) const
{
    for (const cluster::Snapshot& s: this->listLight(true))
        if (s.state == cluster::State::Working || s.queued > 0) return true;
    return false;
}

_cold void cluster::Manager::setBackground(const bool on)
{
    if (on && cluster::demo_enabled()) return; // the demo never stays behind its terminal: it stops with it
    // the web access closed meanwhile (nobody to approve a device, nothing to show); open again when an interface comes back
    if (on && !this->_background && this->_web != nullptr) {
        const bool open = this->_web.load()->status().on;
        this->_web.load()->setOn(false);
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_webBeforeBackground = open;
    }
    if (on && !this->_background) this->_backgroundSince = cluster::now();
    if (on != this->_background) cluster::debug("core", on ? "in background: it stops once every session is idle and no interface is left" : "background left");
    this->_background = on;
}

_cold void cluster::Manager::requestBackground(void)
{
    if (this->_replica) {
        try {
            (void)this->call({{"cmd", "background"}});
        } catch (const utils::exception::IException&) {} // the core gone already: nothing to keep
        return;
    }
    this->setBackground(true);
}

_cold std::size_t cluster::Manager::clients(void) const
{
    // the interfaces seen in the last 20 s awake (a crashed one forgotten; the time of a sleep not counted)
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::int64_t now = cluster::awake_s();
    return static_cast<std::size_t>(std::count_if(this->_clients.begin(), this->_clients.end(), [now](const std::pair<const std::string, std::int64_t>& c) {return now - c.second <= 20;}));
}

_cold void cluster::Manager::noteSender(const std::string& id, const std::string& client)
{
    // two interfaces sending to one session at the same moment: told on it (the second prompt waits behind the first)
    const std::int64_t now = cluster::now();
    std::string other;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        auto it = this->_lastSender.find(id);
        if (it != this->_lastSender.end() && it->second.first != client && now - it->second.second <= 3) other = it->second.first;
        this->_lastSender[id] = {client, now};
    }
    if (other.empty()) return;
    const std::string text = "two prompts at once from two interfaces (" + other + ", " + client + "): the second one waits behind the first";
    this->notice_(id, text, true);
    try {
        this->get_(id)->warn(text); // on the session itself, a minute
    } catch (const utils::exception::IException&) {}
}

_cold std::shared_ptr<cluster::SyncMemo> cluster::Manager::memo_(const std::string& client)
{
    std::lock_guard<std::mutex> lock(this->_memoMutex);
    std::shared_ptr<cluster::SyncMemo>& memo = this->_memos[client];
    if (memo == nullptr) {
        memo = std::make_shared<cluster::SyncMemo>();
        memo->serial = static_cast<std::uint64_t>(cluster::now_ms()) << 12; // never one of a core before: everything sent again
    }
    return memo;
}

_cold void cluster::Manager::syncSessions_(cluster::Json& sessions, const cluster::Json& known, cluster::SyncMemo& memo)
{
    // every session named; one that changed: what the front-end lacks of it (its new entries, its fields that moved)
    std::vector<std::pair<std::string, std::shared_ptr<cluster::Session>>> present;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto global = this->_sessions.find(GLOBAL_ID);
        if (global != this->_sessions.end()) present.emplace_back(global->first, global->second);
        for (const std::string& id: this->_order)
            present.emplace_back(id, this->_sessions.at(id));
    }
    std::set<std::string> ids;
    if (this->config().globalEnabled && (present.empty() || present.front().first != GLOBAL_ID)) {
        const cluster::Snapshot placeholder = this->placeholder_();
        sessions.push_back({{"id", placeholder.spec.id}, {"snapshot", placeholder}, {"from", 0}, {"keep", 0}});
    }
    for (const auto &[id, session]: present) {
        ids.insert(id);
        cluster::Json item = {{"id", id}};
        if (!known.contains(id) || known[id] != session->version()) {
            cluster::SyncSession& told = memo.sessions[id];
            std::vector<std::uint64_t> now;
            cluster::Delta delta;
            cluster::Snapshot copy = session->snapshotSince(told.entries, now, delta);
            if (memo.whole) // it cannot read what was left in the log: not updated yet (until its restart)
                for (cluster::Entry& entry: copy.entries)
                    if (entry.kind == cluster::EntryKind::Display) entry.text = cluster::embedded_text(entry.text);
            cluster::Json snapshot = copy;
            cluster::snapshot_omit(snapshot, told.fields);
            told.entries = std::move(now);
            item["snapshot"] = std::move(snapshot);
            item["from"] = delta.from;
            item["keep"] = delta.keep;
        }
        sessions.push_back(std::move(item));
    }
    std::erase_if(memo.sessions, [&ids](const std::pair<const std::string, cluster::SyncSession>& s) {return !ids.contains(s.first);});
}

_cold cluster::Json cluster::Manager::syncState(const cluster::Json& request)
{
    // everything an interface of another process shows: its sessions (what changed of them), the notices, the trash, the tasks,
    // the ui choices, the question being answered, the face, the requests of focus / raise, the map
    const std::shared_ptr<cluster::SyncMemo> memo = this->memo_(request.value("client", std::string()));
    const std::lock_guard<std::mutex> told(memo->mutex);
    if (request.value("v", std::uint64_t{0}) != 0) // a session streaming: its answers grouped
        if (const std::int64_t early = memo->answered + SYNC_GAP - cluster::now_ms(); early > 0 && early <= SYNC_GAP)
            std::this_thread::sleep_for(std::chrono::milliseconds(early));
    memo->whole = !request.contains("memo");
    if (request.value("memo", std::uint64_t{0}) != memo->serial) { // its last answer lost, a front-end just attached: all again
        memo->sessions.clear();
        memo->fields.clear();
    }
    const std::uint64_t version = this->syncVersion(); // taken first: a change made while this is built answers the next one
    cluster::Json sessions = cluster::Json::array();
    this->syncSessions_(sessions, cluster::json_field(request, "known", cluster::Json::object()), *memo);
    std::map<std::string, std::string> ui;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        ui = this->_ui;
    }
    const bool listening = this->_voice && this->_voice.load()->listening();
    cluster::Json machine = nullptr;
    if (const std::optional<std::pair<cluster::MachineProgress, std::int64_t>> progress = this->machineProgress()) machine = {{"progress", progress->first}, {"end", progress->second}};
    cluster::Json state = {{"version", version}, {"voice", this->_voice ? this->_voice.load()->json() : cluster::Json()}, {"notices", this->notices(50)},
        {"trash", this->trash()}, {"previous", this->previous()}, {"tasks", this->tasks()}, {"schedules", this->schedules()}, {"taxonomy", this->taxonomyJson()}, {"ui", ui}, {"asking", this->asking().json()},
        {"face", this->appFace(listening)}, {"focus", {this->_focusVersion.load(), this->_focus}}, {"raise", this->_raiseVersion.load()}, {"raise_token", this->raiseToken()},
        {"machine_request", this->_machineRequest.load()}, {"machine_ask", this->machineAsk()}, {"machine", machine},
        {"restore_ask", this->_restoreAsk.load() && !this->_restoreAnswered.load() && this->restorable()}, {"listening", listening},
        {"progress", this->progressAll()}, {"jobs", this->jobsState()}, {"failures", this->failures()}, {"upgrade", upgrade_json_(this->upgradeOffer())}, {"accounts", this->accountsJson()}, {"overview", cluster::overview_status_get()}, {"autonome", this->autonome()},
        {"percent", this->percentState_()}, {"burn", this->burn()}, {"helper", this->helper().json()}, {"improve", this->improver().all()}};
    cluster::state_omit(state, memo->fields);
    state["sessions"] = std::move(sessions);
    state["memo"] = ++memo->serial;
    memo->answered = cluster::now_ms();
    return state;
}

_cold bool cluster::start_core(const std::vector<std::string>& args)
{
    // the core of xcluster in a process of its own (setsid: no terminal); it stops when its last interface closes
    // its output in <data>/core.log (why it stopped)
    // put in the background by sh (which ends at once): nothing of this process waits for it
    std::vector<std::string> command = {"sh", "-c", "log=\"$1\"; shift; setsid \"$@\" >>\"$log\" 2>&1 </dev/null &", "sh", (cluster::data_dir() / "core.log").string(),
        cluster::self_exe().string(), "serve", "--linger"};
    command.insert(command.end(), args.begin(), args.end());
    cluster::detach(command);
    for (int i = 0; i < 100 && !cluster::Control::alive(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    return cluster::Control::alive();
}

/* the replica: its reads from the last sync, its actions run by the core */
_cold void cluster::Manager::setFocused(const bool focused)
{
    if (!this->_replica) {
        this->_focused = focused ? 1 : 0;
        this->frontNote("", "", focused ? 1 : 0, false);
        return;
    }
    if (this->_focused == (focused ? 1 : 0)) return;
    this->_focused = focused ? 1 : 0;
    this->_replica->focused = focused ? 1 : 0;
    try {
        (void)this->call({{"cmd", "client_focus"}, {"focused", focused}});
    } catch (const utils::exception::IException&) {}
}

_cold void cluster::Manager::noteActive(const std::string& id)
{
    {
        std::lock_guard<std::mutex> lock(this->_activeMutex);
        this->_active = id;
        if (!this->_replica) {
            cluster::Front& front = this->_fronts[""];
            front.session = id;
            front.seen = cluster::now_ms();
        }
    }
    if (!this->_replica || id == this->_lastActive) return;
    this->_lastActive = id;
    {
        std::lock_guard<std::mutex> lock(this->_replica->frontMutex);
        this->_replica->session = id;
    }
    try {
        (void)this->call({{"cmd", "active"}, {"session", id}});
    } catch (const utils::exception::IException&) {}
}

_cold void cluster::Manager::noteInput(void)
{
    if (!this->_replica) {
        this->frontNote("", "", -1, true);
        return;
    }
    const std::int64_t now = cluster::now_ms();
    if (now - this->_inputTold.load() < 1000) return; // once a second is enough to know which front-end is used
    this->_inputTold = now;
    try {
        (void)this->call({{"cmd", "input"}});
    } catch (const utils::exception::IException&) {}
}

_cold void cluster::Manager::clientActive(const std::string& client, const std::string& id)
{
    {
        std::lock_guard<std::mutex> lock(this->_activeMutex);
        this->_active = id;
    }
    this->frontNote(client, id, -1, false);
}

_cold void cluster::Manager::frontNote(const std::string& client, const std::string& session, const int focused, const bool input)
{
    std::lock_guard<std::mutex> lock(this->_activeMutex);
    const std::int64_t now = cluster::now_ms();
    std::erase_if(this->_fronts, [now](const std::pair<const std::string, cluster::Front>& f) {return !f.first.empty() && now - f.second.seen > 600000;}); // pages closed
    cluster::Front& front = this->_fronts[client];
    if (!session.empty()) front.session = session;
    if (focused >= 0) front.focused = focused;
    front.seen = now;
    if (input) front.input = now;
}

std::string cluster::Manager::frontSession(void) const
{
    std::lock_guard<std::mutex> lock(this->_activeMutex);
    return cluster::front_session(this->_fronts, cluster::now_ms());
}

std::pair<std::uint64_t, std::string> cluster::Manager::focusRequest(void) const
{
    if (!this->_replica) return {this->_focusVersion, this->_focus};
    const cluster::Json focus = this->replicaState("focus");
    return focus.is_array() && focus.size() == 2 ? std::pair<std::uint64_t, std::string>{focus[0].get<std::uint64_t>(), focus[1].get<std::string>()}
        : std::pair<std::uint64_t, std::string>{0, ""};
}

std::uint64_t cluster::Manager::raiseRequest(void) const
{
    if (!this->_replica) return this->_raiseVersion;
    const cluster::Json raise = this->replicaState("raise");
    return raise.is_number() ? raise.get<std::uint64_t>() : 0;
}

std::string cluster::Manager::raiseToken(void) const
{
    if (this->_replica) {
        const cluster::Json token = this->replicaState("raise_token");
        return token.is_string() ? token.get<std::string>() : "";
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_raiseToken;
}

std::uint64_t cluster::Manager::machineRequest(void) const
{
    if (!this->_replica) return this->_machineRequest;
    const cluster::Json request = this->replicaState("machine_request");
    return request.is_number() ? request.get<std::uint64_t>() : 0;
}

_cold void cluster::Manager::answer(const std::string& id, const std::string& requestId, const std::string& behavior, const std::string& message)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "allow"}, {"session", id}, {"request_id", requestId}, {"behavior", behavior}});
        return;
    }
    const std::function<void(const std::string&)> callback = this->takeCoreAsk_(requestId); // a question of the core: its answer
    for (const cluster::Permission& asked: this->get_(id)->snapshot().permissions)
        if (asked.requestId == requestId) this->statsRecord("perm", {{"tool", asked.tool}, {"decision", behavior}, {"session", id}});
    this->get_(id)->answer(requestId, behavior, message);
    if (const std::function<void(const cluster::Json&)> form = this->takeCoreForm_(requestId)) cluster::guarded([form]() {form(cluster::Json());}).detach(); // declined
    if (requestId.starts_with("core-ask-")) this->toolAnswered_(requestId, true, cluster::Json::object()); // the tool ask: declined
    if (callback) cluster::guarded([callback, behavior]() {callback(behavior == "deny" ? "deny" : behavior);}).detach();
}

_cold void cluster::Manager::answerQuestions(const std::string& id, const std::string& requestId, const cluster::Json& answers)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "allow"}, {"session", id}, {"request_id", requestId}, {"answers", answers}});
        return;
    }
    std::string asked = requestId; // none given (session_allow): the first question waiting there
    if (asked.empty())
        for (const cluster::Permission& p: this->get_(id)->snapshot().permissions)
            if (p.tool == "AskUserQuestion") {
                asked = p.requestId;
                break;
            }
    if (asked.starts_with("core-q"))
        for (const cluster::Permission& p: this->get_(id)->snapshot().permissions)
            if (p.requestId == asked)
                if (const std::string why = cluster::ask_refused(cluster::json_field(p.input, "questions", cluster::Json::array()), answers); !why.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    const std::function<void(const std::string&)> callback = this->takeCoreAsk_(asked); // a question of the core: its answer
    this->get_(id)->answerQuestions(asked, answers);
    if (const std::function<void(const cluster::Json&)> form = this->takeCoreForm_(asked)) cluster::guarded([form, answers]() {form(answers);}).detach();
    if (asked.starts_with("core-ask-")) this->toolAnswered_(asked, false, answers); // the tool ask: its call gets them
    if (callback) {
        std::string label = "deny";
        for (const auto &[question, answer]: answers.items()) {
            label = answer.is_string() ? answer.get<std::string>() : answer.dump(-1, ' ', false, cluster::JSON_LENIENT);
            break;
        }
        cluster::guarded([callback, label]() {callback(label);}).detach();
    }
}

_cold void cluster::Manager::interrupt(const std::string& id)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "interrupt"}, {"session", id}});
        return;
    }
    if (this->_orch) this->_orch->interrupted(id); // before its shells die: what they waited for is given up
    if (this->get_(id)->interrupt()) (void)this->killSession(id); // a second interrupt of an agent that takes none
}

_cold std::optional<cluster::Queued> cluster::Manager::unqueue(const std::string& id)
{
    if (this->_replica) {
        const cluster::Json queued = this->call({{"cmd", "unqueue"}, {"session", id}});
        return queued.is_object() ? std::optional<cluster::Queued>(queued.get<cluster::Queued>()) : std::nullopt;
    }
    return this->get_(id)->unqueue();
}

/* !command: the shell of the user in the folder of a session */
_cold cluster::Json cluster::Manager::shellRecord_(const std::shared_ptr<cluster::Session>& session, const std::string& command, std::string output, const int code,
    const std::string& note)
{
    // a !command done: its output in the conversation and, like Claude Code, given to the agent with the next prompt (asked: held until chosen)
    if (output.size() > 20000) output = "[...]\n" + cluster::tail_utf8(output, 20000);
    while (!output.empty() && output.back() == '\n') output.pop_back();
    const std::int64_t lines = output.empty() ? 0 : std::count(output.begin(), output.end(), '\n') + 1;
    if (!session) return {{"code", code}, {"lines", lines}, {"output", output}, {"shown", false}};
    const std::int64_t now = cluster::now();
    session->append({{cluster::EntryKind::Tool, "$ " + command + note, "Shell", now},
        {cluster::EntryKind::ToolResult, (output.empty() ? std::string("(no output)") : output) + (code == 0 ? "" : "\n[exit " + std::to_string(code) + "]"), "Shell", now}});
    const std::string context = "<bash-input>" + command + "</bash-input>\n<bash-stdout>" + (output.size() > 6000 ? cluster::tail_utf8(output, 6000) : output)
        + "</bash-stdout>" + (code == 0 ? "" : "\n<bash-exit-code>" + std::to_string(code) + "</bash-exit-code>");
    const std::string share = this->config().shellContext;
    if (share == "always") session->addContext(context);
    else if (share != "never") session->holdContext(context);
    ++this->_version;
    return {{"code", code}, {"lines", lines}, {"output", output}, {"shown", true}, {"share", share == "always" || share == "never" ? share : "ask"}};
}

_cold cluster::Json cluster::Manager::shell(const std::string& id, const std::string& command)
{
    if (this->_replica) return this->call({{"cmd", "shell"}, {"session", id}, {"command", command}});
    // no session (the global one off): in the folder of xcluster, its output only told
    std::shared_ptr<cluster::Session> session;
    try {
        session = this->get_(this->resolve(id));
    } catch (const utils::exception::IException&) {}
    const std::string cwd = session ? cluster::expand_home(session->spec().cwd).string() : std::filesystem::current_path().string();
    // a program that needs a terminal (vim, less, top, ssh...): not run here (no terminal, it would wait for keys for ever): the interface hands it its terminal
    if (const std::string program = cluster::interactive_program(command); !program.empty())
        return {{"interactive", program}, {"command", command}, {"cwd", cwd}, {"code", 0}, {"lines", 0}, {"shown", false}};
    // the others: a job, waited for a few seconds (its output in the conversation as before), then left in the background
    const std::shared_ptr<cluster::ShellJob> job = std::make_shared<cluster::ShellJob>();
    {
        std::lock_guard<std::mutex> lock(this->_jobMutex);
        job->id = "b" + std::to_string(++this->_jobN);
        job->session = session ? session->id() : std::string();
        job->command = command;
        job->cwd = cwd;
        job->started = cluster::now();
        this->_jobs[job->id] = job;
        while (this->_jobs.size() > 30) { // the oldest ended ones forgotten
            const std::map<std::string, std::shared_ptr<cluster::ShellJob>>::iterator old = std::find_if(this->_jobs.begin(), this->_jobs.end(), [](const std::pair<const std::string, std::shared_ptr<cluster::ShellJob>>& item) {return item.second->done.load();});
            if (old == this->_jobs.end()) break;
            this->_jobs.erase(old);
        }
    }
    const char* env = std::getenv("SHELL");
    const std::string shell = env != nullptr ? env : "/bin/sh";
    cluster::guarded([this, job, shell, session]() {
        const cluster::Captured out = cluster::capture({shell, "-c", job->command}, job->cwd, 6 * 3600, &job->pid);
        bool background = false;
        {
            std::lock_guard<std::mutex> lock(this->_jobMutex);
            job->code = job->killed ? -1 : out.code;
            job->output = out.out;
            job->ended = cluster::now();
            job->done = true;
            background = job->background;
        }
        this->_jobEnded.notify_all();
        if (!background) return; // its waiter takes the result
        const std::string note = std::string("  (background ") + job->id + (job->killed ? ", stopped" : "") + ")";
        (void)this->shellRecord_(session, job->command, job->output, job->code, note);
        this->notice_(job->session, "shell " + job->id + " (" + cluster::one_line(job->command, 40) + ") " + (job->killed ? "stopped" : "ended: exit " + std::to_string(job->code)), job->code != 0 && !job->killed);
    }).detach();
    {
        std::unique_lock<std::mutex> lock(this->_jobMutex);
        this->_jobEnded.wait_for(lock, std::chrono::seconds(8), [&job]() {return job->done.load();});
        if (!job->done) { // still running: in the background, its end told in the conversation
            job->background = true;
            return {{"background", job->id}, {"command", command}, {"code", 0}, {"lines", 0}, {"shown", false}};
        }
    }
    return this->shellRecord_(session, command, job->output, job->code, "");
}

_cold cluster::Json cluster::Manager::shells(void)
{
    if (this->_replica) return this->call({{"cmd", "shells"}});
    cluster::Json list = cluster::Json::array();
    std::lock_guard<std::mutex> lock(this->_jobMutex);
    for (const auto &[id, job]: this->_jobs) {
        const std::vector<std::string> lines = cluster::split(job->output, '\n');
        std::string tail;
        for (std::size_t i = lines.size() > 3 ? lines.size() - 3 : 0; i < lines.size(); ++i)
            tail += (tail.empty() ? "" : " | ") + cluster::one_line(lines[i], 60);
        list.push_back({{"id", id}, {"session", job->session}, {"command", job->command}, {"running", !job->done}, {"code", job->code}, {"killed", job->killed.load()},
            {"seconds", (job->done ? job->ended : cluster::now()) - job->started}, {"lines", job->output.empty() ? 0 : lines.size()}, {"tail", tail}});
    }
    return list;
}

_cold std::string cluster::Manager::shellKill(const std::string& which)
{
    if (this->_replica) return this->call({{"cmd", "shell_kill"}, {"id", which}}).value("done", std::string());
    std::vector<std::shared_ptr<cluster::ShellJob>> targets;
    {
        std::lock_guard<std::mutex> lock(this->_jobMutex);
        for (const auto &[id, job]: this->_jobs)
            if (!job->done && (which == "all" || which == id)) {
                job->killed = true;
                targets.push_back(job);
            }
    }
    if (targets.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, which == "all" ? "no shell running" : "no shell '" + which + "' running (/shells)");
    for (const std::shared_ptr<cluster::ShellJob>& job: targets) {
        cluster::stop_group(job->pid, false);
        cluster::guarded([job]() { // still there after 2 s: killed
            std::this_thread::sleep_for(std::chrono::seconds(2));
            if (!job->done) cluster::stop_group(job->pid, true);
        }).detach();
    }
    return std::to_string(targets.size()) + " shell(s) stopped";
}

/* the !command held: given to the agent or not (yes / no: this time; always / never: written in [ui] shell_context) */
_cold std::string cluster::Manager::shareShell(const std::string& id, const std::string& choice)
{
    if (this->_replica) return this->call({{"cmd", "shell_share"}, {"session", id}, {"choice", choice}}).value("done", std::string());
    if (choice != "yes" && choice != "no" && choice != "always" && choice != "never")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "yes | no | always | never");
    const bool give = choice == "yes" || choice == "always";
    const bool held = this->get_(this->resolve(id))->shareContext(give);
    std::string done = held ? (give ? "given to the agent with your next prompt" : "not given to the agent") : "no !command waiting";
    if (choice == "always" || choice == "never") {
        (void)cluster::settings_set(this->config(), "ui", "shell_context", choice);
        done += std::string(" · from now: ") + (give ? "always given" : "never given") + " (Settings > Interface to be asked again)";
    }
    return done;
}

/* the next queued prompt of a session: now */
_cold void cluster::Manager::stopAgent(const std::string& id, const std::string& task)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "agent_stop"}, {"session", id}, {"task", task}});
        return;
    }
    this->get_(this->resolve(id))->stopAgent(task);
    ++this->_version;
}

_cold void cluster::Manager::sendNext(const std::string& id, const int at)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "send_next"}, {"session", id}, {"at", at}});
        return;
    }
    this->get_(this->resolve(id))->sendNext(at);
    ++this->_version;
}
