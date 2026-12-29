/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Turns.cpp

File Description:
##  Manager of the sessions: prompts sent, context compacted, backend and model changed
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

_cold void cluster::Manager::send(const std::string& id, const std::string& tagged, const bool force, const std::vector<std::string>& images, const std::string& origin)
{
    const std::string text = cluster::paste_keep(tagged); // the hidden ids of the /entries picked: for the interfaces only; the marks of the pastes:
                                                          // the session gives them to the agent
    if (this->_replica) {
        (void)this->call({{"cmd", "send"}, {"session", id}, {"text", text}, {"force", force}, {"images", images}, {"prompt_origin", origin}, {"raw", true}});
        return;
    }
    if (this->_closing) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "xcluster is quitting"); // a session stopped would start again: an agent left behind
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    if (this->hold_(session->id(), text, images, origin)) return; // an update switching: sent by the new version, never a new turn now
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_origin[session->id()] = "host"; // a web device marks it after (Web: setOrigin)
    }
    if (!force) this->refuseOver_(id, session->snapshotLight());
    if (origin != "mcp" && origin != "task" && origin != "continue") this->compactCost_(id, text, session->snapshotLight());
    if (const std::string groups = cluster::session_groups_note(*this, session->id(), text); !groups.empty()) session->addContext(groups); // ::sub-session...
    this->toolsLift_(session, text); // the hidden tools / skills it names: given before it arrives
    this->deliver_(session, text, images, origin);
}

_cold std::pair<double, std::string> cluster::Manager::compactEstimate_(const cluster::Snapshot& snap) const
{
    // /compact reads its whole context again outside the cache and writes a summary: its cost (in tokens of a fresh input), against a normal prompt now
    // (its cache warm: a tenth of the context; cold: all of it written again); its price in $ when the model's price is known
    const std::int64_t context = std::max<std::int64_t>(snap.metrics.contextUsed, 0);
    if (context <= 0) return {0.0, ""};
    const std::int64_t now = cluster::now();
    const std::int64_t ttl = static_cast<std::int64_t>(snap.spec.cacheTtl > 0 ? snap.spec.cacheTtl : 5) * 60;
    const bool warm = snap.spec.cachedAt > 0 && now - snap.spec.cachedAt < ttl;
    const double summary = std::min(static_cast<double>(context) * 0.05, 20000.0) * 5.0;   // its output, priced 5 times an input
    const double compact = static_cast<double>(context) + summary;
    const double normal = static_cast<double>(context) * (warm ? 0.1 : 1.25);
    const double ratio = compact / std::max(normal, 1.0);
    char times[32];
    std::snprintf(times, sizeof(times), "%.1fx", ratio);
    std::string price;
    if (const std::optional<cluster::Price> known = cluster::price_of(this->config(), snap.spec.model); known && known->input > 0) {
        char dollars[32];
        std::snprintf(dollars, sizeof(dollars), ", ~$%.2f API", compact * known->input / 1000000.0);
        price = dollars;
    }
    return {ratio, "/compact: ~" + cluster::human_tokens(static_cast<std::int64_t>(compact)) + " tokens" + price + " (" + times + " a prompt now, its cache "
        + (warm ? "warm" : "cold") + ")"};
}

_cold void cluster::Manager::compactCost_(const std::string& id, const std::string& text, const cluster::Snapshot& snap)
{
    // its cost told each time; more than 2x a prompt: held, sent again within 2 min (or Compact now in the popup) it goes
    const std::string typed = cluster::trim(text);
    if (typed != "/compact" && !typed.starts_with("/compact ")) return;
    const auto [ratio, cost] = this->compactEstimate_(snap);
    if (cost.empty()) return;
    const std::string key = snap.spec.id;
    bool held = false;
    if (ratio > 2.0) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto asked = this->_compactAsked.find(key);
        held = asked == this->_compactAsked.end() || cluster::now_ms() - asked->second > 120000;
        if (held) this->_compactAsked[key] = cluster::now_ms();
        else this->_compactAsked.erase(asked);
    }
    if (held) { // told outside the lock (a notice takes it)
        this->notice_(id, cost + ": send /compact again within 2 min to compact", true);
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, cost + " - send /compact again within 2 min to compact (a prompt "
            "after its cache expired costs about the same)");
    }
    this->notice_(id, cost);
}

_cold std::string cluster::Manager::compactAsk(const std::string& id, const std::string& line)
{
    // a costly /compact typed in an interface: its cost given back for the Cancel / Compact popup, the line kept for compactGo; cheap: "" (sent as usual)
    if (this->_replica) return this->call({{"cmd", "compact_ask"}, {"session", id}, {"text", line}, {"only_cost", line.empty()}}).value("cost", std::string());
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    const auto [ratio, cost] = this->compactEstimate_(session->snapshotLight());
    if (ratio <= 2.0 || cost.empty()) return "";
    if (line.empty()) return cost; // only its cost (the popup's text)
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_compactLine[session->id()] = line;
    return cost;
}

_cold void cluster::Manager::compactGo(const std::string& id)
{
    // Compact now in the popup: the line kept sent, its hold already answered
    if (this->_replica) {
        (void)this->call({{"cmd", "compact_go"}, {"session", id}});
        return;
    }
    const std::string sid = this->resolve(id);
    std::string line = "/compact";
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (const auto kept = this->_compactLine.find(sid); kept != this->_compactLine.end()) {
            line = kept->second;
            this->_compactLine.erase(kept);
        }
        this->_compactAsked[sid] = cluster::now_ms();
    }
    this->send(sid, line);
}

_cold void cluster::Manager::refuseOver_(const std::string& id, const cluster::Snapshot& snap)
{
    const cluster::Config& config = this->config();
    if (config.limits.block) {
        if (const std::string why = this->limitReached(); !why.empty()) {
            this->notice_(id, why + ": prompt refused", true);
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why + " (force it, or raise it in Settings > Accounts & limits)");
        }
    }
    if (config.budget > 0 && snap.metrics.costKnown && snap.metrics.cost >= config.budget) {
        this->notice_(id, "budget reached (" + cluster::human_cost(snap.metrics.cost) + "): prompt refused", true);
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
            "budget of " + cluster::human_cost(config.budget) + " reached for " + snap.spec.name + " (force it, or raise sessions.budget_usd)");
    }
}

_cold void cluster::Manager::deliver_(std::shared_ptr<cluster::Session> session, const std::string& text, const std::vector<std::string>& images, const std::string& origin)
{
    // the object of a session refuses what is sent once it is replaced (a model, a folder, /clear, a quit): kept for the new one (never answered ok and lost,
    // never waited for here: the reader of the old object, joined by the replacement, may be the one sending), or the new one once it is there
    const std::string id = session->id();
    for (int tries = 0; tries < 3; ++tries) { // a replacement that has just ended: the object of the moment
        if (session->send(text, images, origin)) return;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (const auto replacing = this->_replacing.find(id); replacing != this->_replacing.end()) {
                cluster::Queued kept{text, images, {}};
                kept.at = cluster::now_ms();
                kept.origin = origin;
                replacing->second.push_back(std::move(kept));
                return;
            }
        }
        session = this->get_(id);
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + id + " is closing");
}

_cold void cluster::Manager::giveBack_(const std::shared_ptr<cluster::Session>& session, const cluster::Queued& queued)
{
    try {
        if (!this->hold_(session->id(), queued.text, queued.images, queued.origin) && !session->send(queued.text, queued.images, queued.origin))
            this->notice_(session->id(), "a prompt not given, the session closing: " + cluster::one_line(queued.text, 120), true);
    } catch (const std::exception& e) { // its agent not started again: the others still given, the user told
        this->notice_(session->id(), "a prompt not given (" + cluster::manager_detail::why_(e) + "): " + cluster::one_line(queued.text, 120), true);
    }
}

_cold std::shared_ptr<cluster::Session> cluster::Manager::replace_(const std::string& id, const std::function<void(cluster::SessionSpec&)>& change, const bool resend)
{
    // one at a time for a session; from here its old object refuses what is sent (kept in _replacing): before it, its queue or its running turn are read below
    {
        std::unique_lock<std::mutex> lock(this->_mutex);
        this->_replaced.wait(lock, [this, &id]() {return !this->_replacing.contains(id);});
        this->_replacing[id];
    }
    std::shared_ptr<cluster::Session> old;
    std::shared_ptr<cluster::Session> session;
    std::vector<cluster::Queued> unfinished;
    std::exception_ptr failed;
    try {
        old = this->get_(id);
        old->retire(true);
        if (resend) unfinished = old->unfinished();
        old->stop();
        cluster::SessionSpec spec = old->spec();
        change(spec);
        const std::shared_ptr<cluster::Session> made = this->make_(spec);
        made->loadHistory();
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (!this->_sessions.contains(id)) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "session '" + id + "' closed meanwhile");
            this->_sessions[id] = made;
        }
        session = made;
        session->start();
    } catch (...) { // what waits still goes somewhere (not replaced: its old object, its agent started again), the caller told after
        failed = std::current_exception();
    }
    if (!session && old) {
        old->retire(false);
        old->hold(false); // a change that waited for its turn: its queue given again to it
        session = old;
    }
    if (session) {
        const bool halted = session->spec().halted; // stopped by force by the user: what waited before never starts it
        for (const cluster::Queued& queued: unfinished)
            if (halted) session->keep(queued);
            else this->giveBack_(session, queued);
    }
    for (;;) { // in their order; a prompt sent while they are given goes after them
        std::vector<cluster::Queued> kept;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            const auto replacing = this->_replacing.find(id);
            if (replacing->second.empty()) {
                this->_replacing.erase(replacing);
                break;
            }
            kept.swap(replacing->second);
        }
        if (session)
            for (const cluster::Queued& queued: kept)
                this->giveBack_(session, queued);
    }
    this->_replaced.notify_all();
    if (failed) std::rethrow_exception(failed);
    return session;
}

_cold void cluster::Manager::clear(const std::string& id)
{
    // a new conversation (like /clear of Claude Code): the session again without --resume, an empty transcript (the old
    // one archived: found by the search, not shown)
    const std::shared_ptr<cluster::Session> session = this->replace_(id, [this, &id](cluster::SessionSpec& spec) {
        cluster::busy_step("its transcript archived (found by the search)");
        spec.claudeId.clear();
        spec.leaf.clear();
        spec.resumeAt.clear();
        this->archive_(id);
        spec.pin = nullptr; // the pinned item belonged to the old transcript
        spec.held = 0;
        spec.cost = 0.0;   // the figures of the list follow the conversation (the usage ledger keeps the spent ones): zero BEFORE the new session reads them
        spec.tokens = 0;
    }, false);
    this->notice_(id, session->spec().name + ": new conversation (the transcript before archived)");
    this->save();
}

_cold void cluster::Manager::setBackend(const std::string& id, const std::string& provider)
{
    // api | auth: the same agent, billed through an API key or through its login - the session started again on it (--resume)
    cluster::SessionSpec spec = this->get_(id)->spec();
    const std::string model = spec.backend.find('/') != std::string::npos ? spec.backend.substr(spec.backend.find('/') + 1) : spec.model;
    (void)this->_auth.resolve(provider + (model.empty() ? "" : "/" + model)); // an unknown provider: refused here
    spec.backend = provider + (model.empty() ? "" : "/" + model);
    const std::string backend = spec.backend;
    const std::string billing = this->authKind(spec.backend) == "api" ? "api (an API key)" : "auth (the login)";
    const std::string done = this->agentChange_(id, "billing " + billing, [backend](cluster::SessionSpec& now) {now.backend = backend;});
    this->save();
    this->notice_(id, spec.name + ": billing " + billing + done);
}

_cold void cluster::Manager::setModel(const std::string& id, const std::string& model)
{
    // the same conversation on another model: claude takes it live (from its next request, its turn goes on); else a new agent on it (--resume),
    // now when idle or at the end of its turn - never its last prompt sent again
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    const cluster::SessionSpec spec = session->spec();
    const std::string backend = spec.backend.substr(0, spec.backend.find('/')) + "/" + model;
    const cluster::Backend resolved = this->_auth.resolve(backend);
    const bool anthropic = resolved.provider.name == "anthropic" || resolved.provider.name == "anthropic-api"; // its env never names the model
    if (anthropic && !resolved.model.empty() && session->liveModel(resolved.model, resolved.model, backend)) {
        this->save();
        this->notice_(id, spec.name + ": model " + model + " (the same agent, from its next request)");
        return;
    }
    const std::string done = this->agentChange_(id, "model " + model, [model](cluster::SessionSpec& now) {
        now.backend = now.backend.substr(0, now.backend.find('/')) + "/" + model;
        now.model = model;
    });
    this->save();
    this->notice_(id, spec.name + ": model " + model + done);
}

_cold void cluster::Manager::setEffort(const std::string& id, const std::string& effort)
{
    // thinking / reasoning effort (default: the one of the agent): the same conversation started again
    cluster::SessionSpec spec = this->get_(id)->spec();
    const cluster::Backend backend = this->_auth.resolve(spec.backend);
    const std::string model = !spec.model.empty() ? spec.model : backend.model;
    const std::vector<std::string> levels = cluster::effort_levels_of(backend.provider, model);
    if (levels.empty() && effort != "default") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument,
        "no thinking level for " + (model.empty() ? "the " + backend.provider.name + " provider" : model));
    if (effort != "default" && std::find(levels.begin(), levels.end(), effort) == levels.end()) {
        std::string list = "default";
        for (const std::string& level: levels)
            list += ", " + level;
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "effort '" + effort + "': " + list);
    }
    const std::string done = this->agentChange_(id, "effort " + effort, [effort](cluster::SessionSpec& now) {now.effort = effort;});
    this->save();
    this->notice_(id, spec.name + ": effort " + effort + done);
}

_cold std::string cluster::Manager::setContext(const std::string& id, const std::string& value)
{
    // the context of one session at most, over every setting; "", default, auto: back to the settings. Applied by contextTick_
    if (this->_replica) return this->call({{"cmd", "set_context"}, {"session", id}, {"value", value}}).value("message", std::string());
    const std::string session = this->resolve(id);
    const std::shared_ptr<cluster::Session> target = this->get_(session);
    const std::optional<std::string> size = cluster::context_session_choice(value);
    if (!size) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "context: default, or " + cluster::context_expected());
    target->setContext(*size);
    const cluster::SessionSpec spec = target->spec();
    const cluster::ContextCap cap = cluster::context_cap(this->config(), spec);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_contextForced[session] = cap.size; // asked there: applied whatever it costs, the cost told below
        this->_contextTried.erase(session);
    }
    this->save();
    std::string done = "context at most " + cluster::context_text(cap);
    if (this->_auth.resolve(spec.backend).provider.driver != "claude") done += " (only Claude Code sessions are compacted at a size)";
    else if (cap.size != target->contextCap()) {
        done += target->busy() ? " - applied at the end of its turn" : " - applied now (same conversation)";
        const cluster::ChangeCost cost = this->changeCost_(target->snapshotLight(), cluster::context_tokens(cap.size), false);
        if (cost.tokens > 0) done += " - ~" + cluster::human_tokens(cost.tokens) + " tokens: " + cost.why;
    }
    this->notice_(session, spec.name + ": " + done);
    return done;
}

_nodiscard cluster::ChangeCost cluster::Manager::changeCost_(const cluster::Snapshot& snap, const std::int64_t size, const bool tools) const
{
    const bool warm = snap.spec.cachedAt > 0 && cluster::now() - snap.spec.cachedAt <= cluster::cache_ttl(this->config(), snap);
    return cluster::change_cost(snap.held(), warm, size, tools);
}

_nodiscard std::int64_t cluster::Manager::waitingSize_(const cluster::Session& session, const cluster::Snapshot& snap) const
{
    const cluster::ContextCap cap = cluster::context_cap(this->config(), snap.spec);
    return cap.size != session.contextCap() && this->_auth.resolve(snap.spec.backend).provider.driver == "claude" ? cluster::context_tokens(cap.size) : 0;
}

_cold void cluster::Manager::contextTick_(void)
{
    // the context at most as the rules give it now (a setting, a label, its type changed) against the one its agent runs with: a new agent on the
    // same conversation once it is idle, never while a background task of its own is about to wake it; already past the new size: compacted then
    if (cluster::now() - this->_contextAt < 2) return;
    this->_contextAt = cluster::now();
    const cluster::Config& config = this->config();
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            sessions.push_back(session);
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions) {
        const cluster::SessionSpec spec = session->spec();
        const cluster::ContextCap cap = cluster::context_cap(config, spec);
        const std::int64_t tokens = cluster::context_tokens(cap.size);
        const bool changed = cap.size != session->contextCap();
        if (!changed) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->forced_(spec.id, cap.size)) this->_contextForced.erase(spec.id); // applied - never one asked meanwhile, this spec read before it
        }
        if (!changed && tokens <= 200000) continue; // nothing to apply, and under every window
        try {
            if (this->_auth.resolve(spec.backend).provider.driver != "claude") continue;
            const cluster::Snapshot snap = session->snapshotLight();
            // the window its agent tells holds the cap it was started with: told only once that one is the cap of now
            if (!changed && snap.context.window > 0 && tokens > snap.context.window && this->_contextClamped[spec.id] != cap.size) {
                this->_contextClamped[spec.id] = cap.size;
                this->notice_(spec.id, spec.name + ": context at most " + cluster::context_text(cap) + " is over the window of its model: kept at "
                    + cluster::human_tokens(snap.context.window));
            }
            if (!changed) continue;
            if (snap.state != cluster::State::Idle || session->busy() || snap.asked() > 0 || cluster::background_busy(snap)) continue;
            const bool costly = this->changeCost_(snap, tokens, false).tokens > 0;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                // a setting never compacts a session: its size waits for a /clear, a compaction of its own, or to be asked there
                if (costly && !this->forced_(spec.id, cap.size)) continue;
                if (this->_deferred.contains(spec.id) || this->_deferring.contains(spec.id) || this->_contextTried[spec.id] == cap.size) continue;
                this->_contextTried[spec.id] = cap.size;
            }
            session->hold(true); // no prompt for the old agent from here: the new one takes them
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                this->_deferred[spec.id].emplace_back("context at most " + cluster::context_text(cap), [](cluster::SessionSpec&) {});
            }
            if (costly) { // asked there
                {
                    std::lock_guard<std::mutex> lock(this->_mutex);
                    this->_compactAsked[spec.id] = cluster::now_ms(); // asked by a setting of the user: no cost popup
                }
                this->send(spec.id, "/compact", false, {}, "mcp");
            }
        } catch (const utils::exception::IException& e) {
            this->notice_(spec.id, spec.name + ": context at most not applied (" + e.info() + ")", true);
        } catch (const std::exception& e) {
            this->notice_(spec.id, spec.name + ": context at most not applied (" + std::string(e.what()) + ")", true);
        }
    }
}

_cold std::string cluster::Manager::agentChange_(const std::string& id, const std::string& what, const std::function<void(cluster::SessionSpec&)>& change)
{
    // held first: from here no prompt of xcluster starts a turn of the old agent (they wait, given to the new one); then idle: the new agent now,
    // a turn running (or one just ended): at its end, the turn never dropped and its prompt never sent again
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    session->hold(true);
    bool later = session->busy();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        later = later || this->_deferred.contains(id) || this->_deferring.contains(id); // after the ones waiting, in their order
        if (later) this->_deferred[id].emplace_back(what, change);
    }
    if (later) return " - at the end of its running turn (then a new agent on the same conversation; nothing sent again)";
    (void)this->replace_(id, change, true);
    return "";
}

_cold void cluster::Manager::deferredTick_(void)
{
    std::vector<std::shared_ptr<cluster::Session>> sessions;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, session]: this->_sessions)
            sessions.push_back(session);
    }
    for (const std::shared_ptr<cluster::Session>& session: sessions)
        session->interruptExpired(); // an interrupt no turn ended for, even while an update waits
    // a model claude refused live (an older claude, a model it does not take): a new agent on it instead, the same way
    for (const std::shared_ptr<cluster::Session>& session: sessions)
        for (const cluster::Json& failed: session->liveFailed()) {
            const std::string model = failed.value("model", std::string());
            const std::string backend = failed.value("backend", std::string());
            this->notice_(session->id(), session->spec().name + ": model " + model + " not taken live (" + failed.value("error", std::string()) + "): a new agent on it once idle");
            session->hold(true);
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_deferred[session->id()].emplace_back("model " + model, [backend, model](cluster::SessionSpec& now) {
                now.backend = backend;
                now.model = model;
            });
        }
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, changes]: this->_deferred)
            if (!this->_deferring.contains(id)) ids.push_back(id);
    }
    for (const std::string& id: ids) {
        std::shared_ptr<cluster::Session> session;
        try {
            session = this->get_(id);
        } catch (const std::exception&) { // closed meanwhile: nothing to change
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_deferred.erase(id);
            continue;
        }
        if (session->busy()) continue;
        std::vector<std::pair<std::string, std::function<void(cluster::SessionSpec&)>>> changes;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            changes.swap(this->_deferred[id]);
            this->_deferred.erase(id);
            this->_deferring.insert(id);
        }
        cluster::guarded([this, id, changes]() { // out of the tick (an agent stopped takes a moment), the same conversation
            std::string what;
            for (const auto &[label, change]: changes)
                what += (what.empty() ? "" : ", ") + label;
            try {
                (void)this->replace_(id, [&changes](cluster::SessionSpec& spec) {
                    for (const auto &[label, change]: changes)
                        change(spec);
                }, true);
                this->save();
                this->notice_(id, what + ": applied at the end of its turn (a new agent on the same conversation, nothing sent again)");
            } catch (const utils::exception::IException& e) {
                this->notice_(id, what + ": not applied (" + e.info() + ")", true);
            } catch (const std::exception& e) {
                this->notice_(id, what + ": not applied (" + std::string(e.what()) + ")", true);
            }
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_deferring.erase(id);
        }).detach();
    }
}

_cold void cluster::Manager::relaunch_(const std::string& id, const cluster::SessionSpec& spec)
{
    // the session started again with this spec (its conversation: --resume), its transcript kept
    // prompts queued: not lost, given to the new one (the change applies to them); the prompt of a running turn never sent again
    (void)this->replace_(id, [&spec](cluster::SessionSpec& now) {now = spec;}, true);
    this->save();
}
