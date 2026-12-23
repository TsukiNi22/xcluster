/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Warm.cpp

File Description:
##  Manager of the sessions: the prompt cache kept warm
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

/* the prompt cache */
_nodiscard static std::int64_t cache_at_(const cluster::Snapshot& s)
{
    // the last request of the agent that was answered: its last message got back (kept over a rewind: the entries after the cut are gone, not
    // the cache of its prefix). A prompt sent and never answered (a wake-up that failed, an error, a process that died) wrote nothing: it does
    // not count, until the session has no answer at all (then its last prompt stands for it)
    if (s.spec.cachedAt > 0) return s.spec.cachedAt;
    for (auto it = s.entries.rbegin(); it != s.entries.rend(); ++it)
        if (it->kind == cluster::EntryKind::User) return it->time;
    return 0;
}

_nodiscard bool cluster::keep_warm_on(const cluster::Config& c, const cluster::Snapshot& s) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::keep_warm_asked(c, s) && (c.keepWarmHours <= 0 || s.spec.usedAt <= 0 || cluster::now() - s.spec.usedAt <= static_cast<std::int64_t>(c.keepWarmHours) * 3600);
}

_nodiscard int cluster::cache_ttl_seen(const cluster::Json& usage)
{
    // the tiers of the cache written (Claude Code: usage.cache_creation); nothing written (all read) or no tiers told: unknown
    if (!usage.is_object() || !usage.contains("cache_creation") || !usage["cache_creation"].is_object()) return 0;
    const cluster::Json& tiers = usage["cache_creation"];
    const std::function<std::int64_t(const char*)> count = [&tiers](const char* key) {
        return tiers.contains(key) && tiers[key].is_number_integer() ? tiers[key].get<std::int64_t>() : std::int64_t{0};
    };
    return count("ephemeral_1h_input_tokens") > 0 ? 60 : count("ephemeral_5m_input_tokens") > 0 ? 5 : 0;
}

_nodiscard std::int64_t cluster::cache_ttl(const cluster::Config& c, const cluster::Snapshot& s)
{
    static const std::int64_t test = [] { // the tests: a cache of a few seconds, never waited 5 min
        const char* seconds = std::getenv("XCLUSTER_KEEP_WARM_SECONDS");
        return seconds != nullptr ? std::max<std::int64_t>(0, std::atoll(seconds)) : std::int64_t{0};
    }();
    if (test > 0) return test;
    const int minutes = c.keepWarmTtl > 0 ? c.keepWarmTtl : s.spec.cacheTtl > 0 ? s.spec.cacheTtl : 5; // auto, nothing seen yet: the short one (never late)
    return static_cast<std::int64_t>(minutes) * 60;
}

_nodiscard int cluster::keep_warm_due(const std::int64_t ttl, const std::int64_t margin, const std::int64_t last, const std::int64_t now)
{
    // checked every 10 s: a window under 16 s could fall between two checks (the cache then lost, the session left to cool)
    const std::int64_t window = std::clamp<std::int64_t>(margin, 16, std::max<std::int64_t>(16, ttl - 5));
    if (now - last > ttl) return 1;
    return now - last < ttl - window ? -1 : 0;
}

_nodiscard std::optional<std::int64_t> cluster::cache_left(const cluster::Config& c, const cluster::Snapshot& s)
{
    const std::int64_t at = cache_at_(s);
    if (at == 0) return std::nullopt;
    return cluster::cache_ttl(c, s) - (cluster::now() - at);
}

_nodiscard std::string cluster::cache_text(const cluster::Config& c, const cluster::Snapshot& s)
{
    if (s.state == cluster::State::Working) return "in use";
    const std::optional<std::int64_t> left = cluster::cache_left(c, s);
    if (!left) return "-";
    if (*left > 0) return std::to_string(*left / 60) + ":" + (*left % 60 < 10 ? "0" : "") + std::to_string(*left % 60) + " left";
    return -*left < 60 ? "expired just now" : -*left < 7200 ? "expired " + std::to_string(-*left / 60) + " min ago" : "expired " + std::to_string(-*left / 3600) + " h ago";
}

_cold bool cluster::Manager::warmExpired(const std::string& id, const std::string& value)
{
    // on (or a toggle to on) while its last turn is older than the cache: left to cool unless the user wants it anyway
    const std::optional<cluster::Snapshot> s = this->snapshot(this->resolve(id));
    if (!s || value == "off" || (value == "toggle" && cluster::keep_warm_on(this->config(), *s)) || s->state == cluster::State::Working) return false;
    const std::optional<std::int64_t> left = cluster::cache_left(this->config(), *s);
    return left && *left <= 0;
}

_cold std::string cluster::Manager::warmNow(const std::string& id)
{
    const std::string done = this->setKeepWarm(id, "on");
    this->wake_(this->resolve(id));
    return done + " - woken up now: its context read again and cached";
}

_cold void cluster::Manager::wake_(const std::string& id)
{
    // the previous wake-up still the last prompt (nothing real since, its background not running: stopping the agent would stop it): taken back
    // first, then the same prompt sent again on the same cached prefix (read, almost nothing written), so the conversation holds one wake-up at
    // most instead of one more each time (its context and the cost of every later turn growing with them). Not a session of Claude Code, its
    // background running, or that prompt not found in its transcript (compacted): sent after it as before.
    // Given to the session directly (Session::wake), never by send: known as a wake-up by this path only, whatever anyone writes as a prompt; never held by an
    // update, a tiny turn that must not wait (the update waits for it, as for any turn running: the sessions would cool for as long as it waits on the agents of another);
    // the device of the last real prompt stays the one told of the next turn
    if (this->_closing) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "xcluster is quitting");
    const std::shared_ptr<cluster::Session> session = this->get_(id);
    try {
        if (session->takeBackWake()) {
            this->save();
            ++this->_version;
        }
    } catch (const utils::exception::IException& e) {
        cluster::debug("keepwarm", id + ": the last wake-up not taken back: " + e.info());
    }
    if (session->state() != cluster::State::Idle) return; // a real prompt came meanwhile: its turn keeps the cache
    this->refuseOver_(id, session->snapshotLight());
    (void)session->wake();
}

_cold void cluster::Manager::keepWarm_(void)
{
    // an idle session kept warm, its last answered request close to the end of its prompt cache (ttl - margin): a tiny turn now, the cache read
    // again (and kept), its background running or not (an idle session waiting on a long compilation loses its context as any other). Never when
    // it works, asks or queues; never after the cache expired (the core was down: left to cool) nor past keep_warm_hours after its last real use
    const cluster::Config& config = this->config();
    if (this->_replica || this->_closing || config.keepWarm == "off") return; // an update switching too: it can wait an hour on the agents of a session, the others cooling
    const std::int64_t now = cluster::now();
    const std::function<bool(const std::string&)> first = [this](const std::string& key) { // told once (its wake-ups, in their threads, too)
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_warmMissed.size() > 2000) this->_warmMissed.clear();
        return this->_warmMissed.insert(key).second;
    };
    for (const cluster::Snapshot& s: this->listLight(true)) { // without their entries: nothing copied every 10 s
        if (!cluster::keep_warm_asked(config, s) || s.spec.cachedAt <= 0) continue;
        if (!cluster::keep_warm_on(config, s)) { // the mark stays, the ♨ goes: told once, its next turn warms it again by itself
            if (first(s.spec.id + ":hours:" + std::to_string(s.spec.usedAt)))
                this->notice_(s.spec.id, "keep warm: paused, no turn for " + std::to_string(config.keepWarmHours) + " h (keep_warm_hours, 0: never pauses); its next turn (a prompt, a task, a monitor) "
                    "warms it again by itself");
            continue;
        }
        if (s.state != cluster::State::Idle || !s.permissions.empty() || s.queued > 0) continue;
        const std::int64_t last = s.spec.cachedAt; // answered requests only: a wake-up sent and failed is tried again until the cache expires
        const std::int64_t ttl = cluster::cache_ttl(config, s); // 5 or 60 min, auto: as its turns write it
        const int due = cluster::keep_warm_due(ttl, config.keepWarmMargin, last, now);
        if (due < 0) continue;
        if (due > 0) { // the window missed (the core down, a wake-up failed): told once when it just happened, left to cool
            if (now - last - ttl < 120 && first(s.spec.id + ":" + std::to_string(last))) {
                cluster::debug("keepwarm", s.spec.name + ": cache expired " + std::to_string(now - last - ttl) + " s ago, no wake-up (left to cool)");
                this->notice_(s.spec.id, "keep warm: its prompt cache expired before a wake-up could run (the PC asleep, a wake-up failed); kept warm again by itself from its next turn "
                    "(a prompt, a task, a monitor)", true);
            }
            continue;
        }
        const std::string id = s.spec.id;
        const std::string name = s.spec.name;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (!this->_waking.insert(id).second) continue; // the one before still running
        }
        // out of the tick: a take-back reads its transcript and starts its agent again (seconds), the tick of every session never waits for it
        const std::function<void(void)> wake = [this, id, name, last, ttl, now]() {
            try {
                cluster::debug("keepwarm", name + ": wake-up, cache " + std::to_string(ttl - (now - last)) + " s left");
                this->wake_(id);
            } catch (const std::exception& e) {
                const std::string why = cluster::manager_detail::why_(e);
                cluster::debug("keepwarm", name + ": wake-up refused: " + why);
                bool told = false;
                {
                    std::lock_guard<std::mutex> lock(this->_mutex);
                    told = !this->_warmMissed.insert(id + ":refused:" + std::to_string(last)).second;
                }
                try {
                    if (!told) this->notice_(id, "keep warm: the wake-up was refused (" + why + "), tried again until the cache expires", true);
                } catch (const std::exception&) {} // whatever happens: the next wake-up of this session stays possible
            }
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_waking.erase(id);
        };
        try {
            cluster::guarded(wake).detach();
        } catch (const std::system_error&) { // no thread left: here
            (void)wake();
        }
    }
}
