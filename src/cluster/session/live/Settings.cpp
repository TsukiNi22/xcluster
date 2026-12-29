/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.cpp

File Description:
##  A live session: its model, names, context, view set from outside
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/session/Session.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/epoll.h>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cctype>
#include <random>
#include <regex>
#include <tuple>
#include <array>
#include <cmath>
#include <set>
#include <map>

_cold void cluster::Session::seenModel_(const std::string& model)
{
    // "<synthetic>": a message claude made itself; opus[1m] and opus: the same model
    if (model.empty() || model.front() == '<' || model.substr(0, model.find('[')) == this->_data.modelUsed.substr(0, this->_data.modelUsed.find('['))) return;
    if (!this->_data.modelUsed.empty() && this->_turn.total() > 0) {
        cluster::Usage segment = this->_turn;
        for (const auto &[name, before]: this->_data.metrics.earlier) {
            segment.input -= before.input;
            segment.output -= before.output;
            segment.cacheRead -= before.cacheRead;
            segment.cacheCreation -= before.cacheCreation;
            segment.cacheCreation1h -= before.cacheCreation1h;
            segment.thinking -= before.thinking;
        }
        if (segment.total() > 0) this->_data.metrics.earlier.emplace_back(this->_data.modelUsed, segment);
    }
    this->_data.modelUsed = model;
    this->_data.spec.modelSeen = model;
}

_cold bool cluster::Session::liveModel(const std::string& model, const std::string& specModel, const std::string& backend)
{
    // claude takes another model from its next request (its turn, conversation and cache go on): no new agent, nothing sent again
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->persistent() || this->_launch.backend.provider.driver != "claude" || this->_in == -1 || this->_retired || model.empty()) return false;
    const std::string id = "live-model-" + std::to_string(cluster::now_ms());
    try {
        this->write_({{"type", "control_request"}, {"request_id", id}, {"request", {{"subtype", "set_model"}, {"model", model}}}});
    } catch (const utils::exception::IException&) {
        return false;
    }
    this->_liveAsked[id] = {{"model", specModel}, {"backend", backend}, {"launch", model}, {"before_model", this->_data.spec.model},
        {"before_backend", this->_data.spec.backend}, {"before_launch", this->_launch.backend.model}};
    this->_data.spec.model = specModel;
    this->_data.spec.modelSeen.clear(); // the one of before: not of this choice
    this->_data.spec.backend = backend;
    this->_launch.backend.model = model;
    this->_launch.spec.model = specModel;
    this->_launch.spec.backend = backend;
    this->touch_();
    return true;
}

_cold std::vector<cluster::Json> cluster::Session::liveFailed(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return std::exchange(this->_liveFailed, {});
}

_cold void cluster::Session::stop(void)
{
    cluster::busy_step("stopping " + this->_data.spec.name + " (its agent)");
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    this->_stopping = true;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_takingBack) this->_pending.clear(); // a wake-up taken back: what was sent meanwhile goes out after it
        if (this->_in != -1) {
            ::close(this->_in);
            this->_in = -1;
        }
        if (this->_running > 0) ::kill(this->_running, SIGTERM);
    }
    if (this->_worker.joinable()) {
        // a stubborn agent is killed after 3 s
        for (int i = 0; i < 30 && this->_running > 0; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (this->_running > 0) ::kill(this->_running, SIGKILL);
        this->_goneAt = cluster::now_ms(); // a process it left may hold its pipes: never waited for
        this->_worker.join();
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.state = cluster::State::Stopped;
    this->touch_();
}

_cold bool cluster::Session::sleepIdle(const std::int64_t idleMs)
{
    // its conversation is on disk: the agent ends, send() finds it down and starts it again (--resume). Never one that would
    // be lost with it (a background task, a wake-up of its own) or has to stay (global, kept warm, reached from afar)
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->persistent() || this->_retired || this->_stopping || this->_in == -1 || this->_running <= 0 || this->_data.state != cluster::State::Idle) return false;
    if (this->_data.spec.global || this->_data.spec.keepWarm || this->_data.spec.claudeId.empty()) return false;
    if (!this->_launch.remoteName.empty() || !this->_data.remoteUrl.empty()) return false;
    if (this->_timers || this->_hold || this->_takingBack || !this->_pending.empty() || !this->_data.permissions.empty()) return false;
    if (cluster::now_ms() - this->_heard < idleMs) return false;
    if (std::any_of(this->_data.agents.begin(), this->_data.agents.end(), [](const cluster::SubAgent& a) {return a.status == "running";})) return false;
    this->_killing = true; // its end is no failure: idle
    this->_data.asleep = true;
    ::close(this->_in);
    this->_in = -1;
    (void)::kill(this->_running, SIGTERM);
    this->touch_();
    return true;
}

_cold void cluster::Session::mark(const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->entry_(cluster::EntryKind::System, text);
    this->touch_();
}

_cold void cluster::Session::setClaudeId(const std::string& id)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.claudeId = id;
    this->_data.spec.leaf.clear();
    this->_data.spec.resumeAt.clear();
    this->touch_();
}

// claude inherits this environment: a variable of it that takes claude off its claude.ai login (empty: none)
_cold static std::string other_login_(void)
{
    const std::function<std::string(const char*)> value = [](const char* name) -> std::string {
        const char* found = std::getenv(name);
        return found != nullptr ? found : "";
    };

    for (const char* name: {"ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN"})
        if (!value(name).empty()) return name;
    for (const char* name: {"CLAUDE_CODE_USE_BEDROCK", "CLAUDE_CODE_USE_VERTEX", "CLAUDE_CODE_USE_FOUNDRY"})
        if (const std::string set = value(name); !set.empty() && set != "0" && set != "false") return name;
    const std::string url = value("ANTHROPIC_BASE_URL");
    if (!url.empty() && url != "https://api.anthropic.com" && url != "https://api.anthropic.com/") return "ANTHROPIC_BASE_URL";
    return "";
}

// why this backend has no Remote Control, empty: it has (claude on its own login only: not with a key, another endpoint or a cloud)
_cold std::string cluster::remote_unavailable(const cluster::Backend& backend)
{
    if (backend.provider.driver != "claude") return "only for the sessions of Claude Code";
    if (backend.provider.name != "anthropic")
        return "only with the claude.ai login of Claude Code, not with the provider " + backend.provider.name + " (API key or another endpoint)";
    if (const std::string set = other_login_(); !set.empty())
        return "only with the claude.ai login of Claude Code: " + set + " is set in the environment of xcluster (API key or another endpoint)";
    return "";
}

_cold void cluster::Session::remoteControl(const bool on, const std::string& name)
{
    // the session itself on claude.ai (control_request remote_control of the SDK): the prompts of both sides go to this
    // claude, its events come here (live); kept over the restarts of the process (Launch::remoteName)
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (const std::string why = cluster::remote_unavailable(this->_launch.backend); on && (!why.empty() || !this->persistent()))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
            "Remote Control: " + (why.empty() ? std::string("only for the sessions of Claude Code") : why));
    this->_launch.remoteName = on ? name : "";
    if (this->_in != -1) {
        cluster::Json request = {{"subtype", "remote_control"}, {"enabled", on}};
        if (on) request["name"] = name;
        this->write_({{"type", "control_request"}, {"request_id", std::string(on ? "rc-on-" : "rc-off-") + std::to_string(cluster::now())}, {"request", request}});
    }
    if (!on) {
        this->_data.remoteUrl.clear();
        this->_data.bridgeState.clear();
    }
    this->entry_(cluster::EntryKind::System, on ? "Remote Control: connecting…" : "Remote Control off");
    this->touch_();
}

_cold void cluster::Session::rename(const std::string& name)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<std::string>& former = this->_data.spec.formerNames;    // the name left kept: a ::name written before still finds it
    std::erase_if(former, [&name](const std::string& n) {return cluster::lower(n) == cluster::lower(name);});
    if (!this->_data.spec.name.empty() && this->_data.spec.name != name) former.push_back(this->_data.spec.name);
    if (former.size() > 10) former.erase(former.begin(), former.end() - 10);
    this->_data.spec.name = name;
    this->touch_();
}

_cold void cluster::Session::describe(const std::string& text, const bool given)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!given && !this->_data.spec.summaryAuto) return;
    this->_data.spec.summary = text;
    this->_data.spec.summaryAuto = !given || text.empty();
    this->_data.spec.summaryTurns = this->_data.spec.turns;
    this->touch_();
}

_cold void cluster::Session::setPin(const cluster::Json& pin)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.pin = pin;
    this->touch_();
}

_cold void cluster::Session::label(const std::string& category, const std::vector<std::string>& tags)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.category = category;
    this->_data.spec.tags = tags;
    this->_data.spec.labelsAuto = false; // set by someone: no longer a guess
    this->touch_();
}

_cold void cluster::Session::setModeExtern(const std::string& mode)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.modeExtern = mode;
    this->touch_();
}

_cold void cluster::Session::addContext(const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_context += (this->_context.empty() ? "" : "\n") + text;
}

_cold void cluster::Session::holdContext(const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_heldContext = text;
}

_cold bool cluster::Session::shareContext(const bool give)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_heldContext.empty()) return false;
    if (give) this->_context += (this->_context.empty() ? "" : "\n") + this->_heldContext;
    this->_heldContext.clear();
    return true;
}

_cold void cluster::Session::warn(const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.warning = text;
    this->_data.warningAt = cluster::now();
    this->touch_();
}

_cold std::int64_t cluster::Session::countTurn(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return ++this->_data.spec.turns;
}

_cold void cluster::Session::setKeepWarm(const bool on)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.keepWarm = on;
    if (on) this->_data.spec.usedAt = cluster::now(); // asked now: a use (keep_warm_hours counts from here, never a mark that stops at once)
    this->touch_();
}

_cold void cluster::Session::setContext(const std::string& size)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.context = size;
    this->touch_();
}

_cold void cluster::Session::setReport(const std::string& rule, const std::string& jobs)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.report = rule;
    this->_data.spec.jobReport = jobs;
    this->touch_();
}

_cold void cluster::Session::setPlace(const std::string& kind, const std::string& parent)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.spec.kind = kind;
    this->_data.spec.parent = parent;
    if (kind != "sub-global") this->_data.spec.lead.clear(); // a lead demoted: it drives its category no more
    this->touch_();
}

_cold bool cluster::Session::setView(const std::set<std::string>& panels, const bool pinFolded)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_data.spec.panels == panels && this->_data.spec.pinFolded == pinFolded) return false;
    this->_data.spec.panels = panels;
    this->_data.spec.pinFolded = pinFolded;
    this->touch_();
    return true;
}
