/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Answer.cpp

File Description:
##  A live session: its permissions and questions answered, interrupt, rewind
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

_cold static bool wake_content_(const cluster::Json& content)
{
    // a keep-warm wake-up as claude keeps it (a text, or blocks of text): the prompt alone, its whole text
    std::string text;
    if (content.is_string()) text = content.get<std::string>();
    else if (content.is_array())
        for (const cluster::Json& block: content)
            if (block.is_object() && block.contains("text") && block["text"].is_string()) text += block["text"].get<std::string>();
    return cluster::trim(text) == KEEP_WARM_PROMPT;
}

static constexpr std::int64_t INTERRUPT_WAIT_MS = 5000; // an interrupt: the turn ends within this, else the session is idle again

static constexpr std::int64_t INTERRUPT_STUCK_MS = 30000; // a turn still running this long after it: interrupted again, its agent stopped

static constexpr std::int64_t IDLE_SETTLE_MS = 2000; // the end of a turn: what claude was given during it starts the next one within it

_nodiscard static bool took_(const std::string& line, const std::string& uuid)
{
    // a line of the transcript of claude saying it took the prompt given with that id: the command queued it absorbed at a step (attachment
    // queued_command, queue-operation remove "absorbed_mid_turn"), or its own message (taken as a turn); its enqueue never names it
    try {
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_discarded() || !json.is_object()) return false;
        const std::string type = json.value("type", std::string());
        if (type == "queue-operation")
            return json.value("operation", std::string()) == "remove" && json.value("reason", std::string()) == "absorbed_mid_turn" && json.value("commandUuid", std::string()) == uuid;
        if (type == "attachment")
            return json.contains("attachment") && json["attachment"].is_object() && json["attachment"].value("source_uuid", std::string()) == uuid;
        return type == "user" && json.value("uuid", std::string()) == uuid;
    } catch (const cluster::Json::exception&) { // a field of another type
        return false;
    }
}

_cold static std::optional<std::string> rewind_point_(const std::string& claudeId, const std::string& leaf, int back, const bool wake)
{
    // the transcript of claude (~/.claude/projects/<folder>/<id>.jsonl): from the leaf of the conversation up its
    // parents to the last prompt of the user (the `back`-th one from the end, the wake-ups not counted); the message before it is the cut ("": the start
    // of the conversation). wake: a keep-warm wake-up taken back, the first prompt found must be it: not read by the agent yet, the leaf is still on the
    // answer before it and that prompt is a real one, never cut (no take-back: the next wake-up goes after)
    std::error_code error;
    std::filesystem::path transcript;
    for (const std::filesystem::directory_entry& folder: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/projects"), error))
        if (std::filesystem::exists(folder.path() / (claudeId + ".jsonl"), error)) transcript = folder.path() / (claudeId + ".jsonl");
    if (transcript.empty()) return std::nullopt;
    // what is needed of each message only (a long conversation: hundreds of MB once parsed, every wake-up); its parents followed once each
    struct Message {
        std::string parent;
        bool hasParent = false;
        bool compact = false;
        bool prompt = false;
        bool wake = false;
    };
    std::map<std::string, Message> messages;
    std::string last;
    std::ifstream file(transcript);
    std::string line;
    while (std::getline(file, line)) {
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_discarded() || !json.is_object() || !json.contains("uuid") || !json["uuid"].is_string()) continue;
        try {
            if (json.value("isSidechain", false)) continue;
            const cluster::Json parent = json.value("parentUuid", cluster::Json());
            const cluster::Json content = json.contains("message") && json["message"].is_object() ? json["message"].value("content", cluster::Json()) : cluster::Json();
            Message message;
            message.hasParent = parent.is_string();
            if (message.hasParent) message.parent = parent.get<std::string>();
            message.compact = json.value("isCompactSummary", false);
            message.prompt = json.value("type", std::string()) == "user" && !json.value("isMeta", false) && (content.is_string()
                || (content.is_array() && std::none_of(content.begin(), content.end(), [](const cluster::Json& b) {return b.is_object() && b.value("type", std::string()) == "tool_result";})));
            message.wake = message.prompt && wake_content_(content);
            last = json["uuid"].get<std::string>();
            messages[last] = std::move(message);
        } catch (const cluster::Json::exception&) {} // a line of an unexpected shape: left out
    }
    std::string at = messages.contains(leaf) ? leaf : last;
    for (std::size_t steps = 0; steps <= messages.size() && messages.contains(at); ++steps) {
        const Message& message = messages.at(at);
        if (message.compact) return std::nullopt; // not before a compaction
        if (wake && message.prompt && !message.wake) return std::nullopt;
        if (message.prompt && (wake || (!message.wake && --back <= 0))) return message.hasParent ? message.parent : std::string();
        if (!message.hasParent) return std::nullopt;
        at = message.parent;
    }
    return std::nullopt;
}

_cold void cluster::Session::answer(const std::string& requestId, const std::string& behavior, const std::string& message)
{
    // allowed after a restart, its agent not started yet: started first, the mode switch below is written to it
    if (behavior != "deny" && this->persistent()) {
        std::unique_lock<std::mutex> peek(this->_mutex);
        const bool stopped = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(),
            [&](const cluster::Permission& p) {return p.safety && (requestId.empty() ? !p.hidden : p.requestId == requestId);});
        peek.unlock();
        if (stopped && !this->up_()) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + this->_data.spec.id + " was replaced: allow it again");
    }
    std::unique_lock<std::mutex> lock(this->_mutex);
    auto it = std::find_if(this->_data.permissions.begin(), this->_data.permissions.end(),
        [&](const cluster::Permission& p) {return requestId.empty() ? !p.hidden : p.requestId == requestId;});
    if (it == this->_data.permissions.end())
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no pending permission '" + requestId + "' in " + this->_data.spec.id);
    if (it->safety) {
        // the command the safety check stopped: allowed, the agent runs it again, out of a mode that never asks (its request
        // then allowed here at once, the mode put back after the turn); denied, it stays not run
        const cluster::Permission stopped = *it;
        this->_data.permissions.erase(it);
        if (behavior == "deny") {
            const std::string why = stopped.later ? "not run (put on later, then refused by the user): " : "not run (the safety check stopped it, the user denied it): ";
            this->entry_(cluster::EntryKind::System, why + cluster::one_line(stopped.description, 160));
            this->touch_();
            lock.unlock();
            if (stopped.later) // told with what comes next, no turn spent on a refusal
                this->tellPlace("The user refused what you asked earlier and they put on later (" + stopped.tool + ": " + cluster::one_line(stopped.description, 300)
                    + "): do without it.", "put on later: refused", "hidden");
            return;
        }
        this->_approved = stopped.input.dump(-1, ' ', false, cluster::JSON_LENIENT);
        const std::string mode = this->_data.spec.mode;
        if (mode == "auto" || mode == "dontAsk" || mode == "bypassPermissions") {
            this->_modeBack = mode;
            this->write_({{"type", "control_request"}, {"request_id", "mode-ask-" + std::to_string(cluster::now())},
                {"request", {{"subtype", "set_permission_mode"}, {"mode", "default"}}}});
        }
        this->_restoreAfter = this->_data.metrics.turns + (this->_data.state == cluster::State::Idle || this->_data.state == cluster::State::Starting ? 1 : 2);
        const std::string after = stopped.later ? "allowed by the user (put on later): " : "allowed by the user after the safety check: ";
        this->entry_(cluster::EntryKind::System, after + cluster::one_line(stopped.description, 160));
        this->touch_();
        lock.unlock();
        const std::string command = stopped.input.contains("command") ? stopped.input.value("command", std::string()) : stopped.input.dump(-1, ' ', false, cluster::JSON_LENIENT);
        (void)this->send((stopped.later ? "I allow now, myself, what you asked earlier and I had put on later (" + stopped.tool + "). If it is still needed, run it "
            "again, exactly unchanged: it is accepted at once.\n"
            : std::string("I approve, myself, the command the safety check stopped (I am the person it asked for). Run it again now, exactly unchanged: "
            "it goes through a permission prompt that I accept.\n")) + command);
        return;
    }
    if (it->tool == "AskUserQuestion" && behavior != "deny") // allowed without its answers, the agent goes on blind
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
            "a question of the agent: answer it in its popup (or session_allow with answers {question: answer})");

    cluster::Json response = {{"behavior", behavior == "deny" ? "deny" : "allow"}};
    if (behavior == "deny") response["message"] = message.empty() ? "Denied by the user (xcluster)" : message;
    else response["updatedInput"] = it->input;
    if (behavior == "always" && it->suggestions.is_array()) {
        cluster::Json rules = cluster::Json::array();
        for (const cluster::Json& suggestion: it->suggestions)
            if (suggestion.value("type", std::string()) == "addRules" || suggestion.value("type", std::string()) == "addDirectories") rules.push_back(suggestion);
        if (!rules.empty()) response["updatedPermissions"] = rules;
    }
    if (!cluster::showcase_request(it->requestId)) // the showcase: answered here only
        this->write_({{"type", "control_response"}, {"response", {{"subtype", "success"}, {"request_id", it->requestId}, {"response", response}}}});
    this->entry_(cluster::EntryKind::System, std::string(behavior == "deny" ? "denied " : behavior == "always" ? "always allowed " : "allowed ") + it->tool
        + (cluster::showcase_request(it->requestId) ? " (showcase: nothing run)" : ""));
    this->_data.permissions.erase(it);
    this->unblock_();
    this->touch_();
}

_cold void cluster::Session::unblock_(void)
{
    // over already (a question of the tool ask kept open past the end of its turn, an update): no result would come, never Working with no turn
    const bool asked = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return !p.core() && !p.later;});
    if (asked || this->_data.state != cluster::State::Waiting) return;
    if (this->persistent() && this->_turnOver) this->idle_();
    else this->_data.state = cluster::State::Working;
}

_cold void cluster::Session::idle_(void)
{
    this->_data.state = cluster::State::Idle;
    this->_idleAt = cluster::now_ms();
    if (this->_pending.empty() || this->held_() || this->_deaf || this->_in == -1) return;
    try {
        this->dispatchNext_();
    } catch (const utils::exception::IException&) {} // not written: still queued
}

_cold void cluster::Session::showcasePermission(const cluster::Permission& permission)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.permissions.push_back(permission);
    this->touch_();
}

_cold void cluster::Session::toolQuestion(const cluster::Permission& permission)
{
    // like a can_use_tool of AskUserQuestion (every interface opens its popup, a notification), but answered by the core: the call of
    // the tool ask waits for it
    std::vector<cluster::Event> events;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_data.permissions.push_back(permission);
        if (this->_data.state == cluster::State::Working) this->_data.state = cluster::State::Waiting;
        this->emit_(cluster::Event::Kind::Permission, permission.tool + ": " + cluster::one_line(permission.description, 120));
        this->touch_();
        events.swap(cluster::session_detail::pending_events_);
    }
    this->tell_(events);
}

_cold void cluster::Session::updateQuestion(const cluster::Permission& permission)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (cluster::Permission& p: this->_data.permissions)
        if (p.requestId == permission.requestId) {
            p.input = permission.input;
            p.description = permission.description;
        }
    const bool later = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [&](const cluster::Permission& p) {return p.requestId == permission.requestId && p.later;});
    if (this->_data.state == cluster::State::Working && !later) this->_data.state = cluster::State::Waiting; // its call waits on it again
    this->touch_();
}

_cold void cluster::Session::questionAside(void)
{
    // the call of the tool ask returned with its question still open (the user wrote to the session about it, or it was put on hold): the
    // agent goes on with its turn (its line, its time and tokens, the popup showing it at work), the popup open meanwhile
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_data.state != cluster::State::Waiting || (this->persistent() && this->_turnOver)) return; // its turn over: still waiting for the user
    if (std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return !p.requestId.starts_with("core-ask-");}))
        return; // a tool of claude waits on the user
    this->_data.state = cluster::State::Working;
    this->touch_();
}

_cold bool cluster::Session::putLater(const std::string& requestId, const std::string& message, const std::string& newId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = std::find_if(this->_data.permissions.begin(), this->_data.permissions.end(), [&](const cluster::Permission& p) {return p.requestId == requestId;});
    if (it == this->_data.permissions.end()) return false;
    if (it->hidden) return true;
    // a request of its agent still open: answered no now, so that its call returns (once)
    if (!it->later && !it->safety && !cluster::showcase_request(it->requestId)) {
        this->write_({{"type", "control_response"}, {"response", {{"subtype", "success"}, {"request_id", it->requestId},
            {"response", {{"behavior", "deny"}, {"message", message}}}}}});
        if (it->tool != "AskUserQuestion") it->safety = true; // allowed later: run again, accepted at once
    }
    if (!newId.empty()) it->requestId = newId;
    it->later = it->hidden = true;
    this->entry_(cluster::EntryKind::System, "put on later (in the pending list): " + it->tool + " " + cluster::one_line(it->description, 120));
    if (this->_data.state == cluster::State::Waiting) {
        const bool asked = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return !p.core() && !p.later;});
        if (!asked) this->unblock_();
    }
    this->touch_();
    return true;
}

_cold void cluster::Session::showLater(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    bool shown = false;
    for (cluster::Permission& p: this->_data.permissions)
        if (requestId.empty() || p.requestId == requestId) shown = std::exchange(p.hidden, false) || shown;
    if (shown) this->touch_();
}

_cold void cluster::Session::dropQuestion(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = std::find_if(this->_data.permissions.begin(), this->_data.permissions.end(), [&](const cluster::Permission& p) {return p.requestId == requestId;});
    if (it == this->_data.permissions.end()) return;
    this->_data.permissions.erase(it);
    this->unblock_();
    this->touch_();
}

_cold void cluster::Session::showcaseState(const cluster::State state)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.state = state;
    if (state == cluster::State::Error) this->_data.lastError = "showcase: what an error looks like";
    else this->_data.lastError.clear();
    this->touch_();
}

_cold void cluster::Session::answerQuestions(const std::string& requestId, const cluster::Json& answers)
{
    // AskUserQuestion: allowed with its input and the answers {question: label, or labels joined by ", "}
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = std::find_if(this->_data.permissions.begin(), this->_data.permissions.end(),
        [&](const cluster::Permission& p) {return p.tool == "AskUserQuestion" && (requestId.empty() ? !p.hidden : p.requestId == requestId);});
    if (it == this->_data.permissions.end())
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no pending question '" + requestId + "' in " + this->_data.spec.id);
    if (!answers.is_object()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "answers: {question: answer}");
    cluster::Json input = it->input;
    input["answers"] = answers;
    if (!cluster::showcase_request(it->requestId)) // the showcase: answered here only
        this->write_({{"type", "control_response"}, {"response", {{"subtype", "success"}, {"request_id", it->requestId},
            {"response", {{"behavior", "allow"}, {"updatedInput", input}}}}}});
    std::string said;
    for (const auto &[question, answer]: answers.items())
        said += (said.empty() ? "" : " · ") + question + " → " + (answer.is_string() ? answer.get<std::string>() : answer.dump(-1, ' ', false, cluster::JSON_LENIENT));
    this->entry_(cluster::EntryKind::System, "answered: " + said);
    this->_data.permissions.erase(it);
    this->unblock_();
    this->touch_();
}

_cold void cluster::Session::setMode(const std::string& mode)
{
    const std::vector<std::pair<std::string, std::string>>& modes = cluster::permission_modes();
    if (std::none_of(modes.begin(), modes.end(), [&](const std::pair<std::string, std::string>& m) {return m.first == mode;}))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "'" + mode + "': auto | manual | acceptEdits | plan | dontAsk | bypassPermissions");
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->persistent() && this->_in != -1) {
        this->write_({{"type", "control_request"}, {"request_id", "mode-" + std::to_string(cluster::now())}, {"request", {{"subtype", "set_permission_mode"}, {"mode", mode}}}});
    } else {
        this->_data.spec.mode = mode; // next start / next turn
        this->entry_(cluster::EntryKind::System, "permission mode: " + mode);
    }
    this->touch_();
}

_cold bool cluster::Session::interrupt(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const bool running = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting;
    // one line, however many times the key is pressed
    const bool said = this->_interruptAt != 0 || (!this->_data.entries.empty() && this->_data.entries.back().kind == cluster::EntryKind::System
        && this->_data.entries.back().text.starts_with("interrupted"));
    const std::int64_t now = cluster::now_ms();
    if (running && this->persistent() && !this->_turnOver && this->_data.step == "compacting") { // cut, it starts over: after it
        if (!std::exchange(this->_interruptAfterCompaction, true))
            this->entry_(cluster::EntryKind::System, "compaction running: the interrupt is sent once it is over (/kill-session stops the agent by force now)");
        this->touch_();
        return false;
    }
    if (this->persistent()) {
        if ((this->_deaf || (running && this->_interruptAt != 0 && now - this->_interruptAt > INTERRUPT_STUCK_MS)) && this->_running > 0) {
            // asked again of an agent that did not take the first one: really stuck, only a forced stop ends it
            return true;
        }
        if (running && this->_turnOver) { // no turn on its side: no result would ever come
            this->entry_(cluster::EntryKind::System, std::string("interrupted: no turn was running, the session is idle again")
                + (this->_data.permissions.empty() ? "" : " (its question stays open)"));
            this->idle_();
            this->touch_();
            return false;
        }
        if (this->_in != -1)
            this->write_({{"type", "control_request"}, {"request_id", "int-" + std::to_string(now)}, {"request", {{"subtype", "interrupt"}}}});
    } else {
        this->_pending.clear();
        if (this->_running > 0) ::kill(this->_running, SIGINT);
    }
    if (running) {
        this->_interrupted = true;
        this->_interruptNote = true;
        if (this->_interruptAt == 0) {
            this->_interruptAt = now;
            this->_interruptDue = now + INTERRUPT_WAIT_MS;
            this->_interruptAcked = false;
        }
    }
    if (!said) this->entry_(cluster::EntryKind::System, "interrupted");
    this->touch_();
    return false;
}

_cold void cluster::Session::interruptExpired(void)
{
    std::vector<cluster::Event> events;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::int64_t now = cluster::now_ms();
        // a turn over on its side, nothing left to answer, yet shown at work: no result would ever come, its queue never sent
        if (this->persistent() && this->_turnOver && this->_data.state == cluster::State::Working && !this->_takingBack
            && std::none_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return !p.core() && !p.later;})) {
            this->entry_(cluster::EntryKind::System, "no turn was running: the session is idle again");
            this->idle_();
            this->touch_();
            return;
        }
        if (this->_interruptDue == 0 || now < this->_interruptDue) return;
        if (this->_data.state != cluster::State::Working && this->_data.state != cluster::State::Waiting) {
            this->_interruptAt = this->_interruptDue = 0;
            return;
        }
        if (!this->persistent()) { // its process ignores the signal: only a forced stop ends it
            this->_interruptAt = this->_interruptDue = 0;
            this->entry_(cluster::EntryKind::System, "interrupt without effect: /kill-session stops its agent by force");
            this->touch_();
            return;
        }
        if (this->_heard > this->_interruptAt && now - this->_heard < INTERRUPT_WAIT_MS) { // still telling things: its turn not over yet
            this->_interruptDue = this->_heard + INTERRUPT_WAIT_MS;
            return;
        }
        this->_interruptAt = this->_interruptDue = 0; // given up: a later press counts from itself
        this->_turnOver = true;
        this->_deaf = !this->_interruptAcked;
        std::erase_if(this->_data.permissions, [](const cluster::Permission& p) {return !p.later && !p.safety && !p.requestId.starts_with("core-ask-");});
        this->_data.partial.clear();
        this->_data.stopped = true; // to continue (Continue / F4)
        this->_data.failure.clear();
        this->step_("");
        this->entry_(cluster::EntryKind::System, this->_deaf
            ? "interrupted: no answer from the agent, the session is idle again - /kill-session stops its agent by force (a second interrupt does it too)"
            : "interrupted: the agent ended no turn, the session is idle again (still running: /kill-session stops it by force)");
        if (!std::exchange(this->_turnDispatched, false)) {
            this->_data.turnOrigin = "agent";
            this->_data.turnTools.clear();
        }
        this->_data.state = cluster::State::Idle; // its end told first, then its queue
        this->emit_(cluster::Event::Kind::TurnDone, this->_lastText, false, true, !std::exchange(this->_prompted, false));
        this->idle_();
        events.swap(cluster::session_detail::pending_events_);
        this->touch_();
    }
    this->tell_(events);
}

_cold bool cluster::Session::park(const std::string& requestId, const std::string& message)
{
    // a question of the agent put on hold (an update switching): answered no with why and its turn stopped at once (the interrupt of the answer:
    // no reply of the model, never an error); its popup kept by the core, its answers given later as a prompt
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = std::find_if(this->_data.permissions.begin(), this->_data.permissions.end(), [&requestId](const cluster::Permission& p) {return p.requestId == requestId;});
    if (it == this->_data.permissions.end()) return false;
    if (!cluster::showcase_request(requestId) && this->_in != -1)
        this->write_({{"type", "control_response"}, {"response", {{"subtype", "success"}, {"request_id", requestId},
            {"response", {{"behavior", "deny"}, {"message", message}, {"interrupt", true}}}}}});
    this->_data.permissions.erase(it);
    if (this->persistent() && this->_turnOver) this->unblock_(); // no turn to end: idle
    else if (this->_data.state == cluster::State::Waiting) {
        this->_interrupted = true;
        if (std::all_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return p.later;}))
            this->_data.state = cluster::State::Working; // its turn ends with the interrupt
    }
    this->entry_(cluster::EntryKind::System, "its questions put on hold for the update of xcluster: kept open in their popup, their answers sent after it");
    this->touch_();
    return true;
}

_cold void cluster::Session::protectQueue(const bool on)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_protectQueue == on) return;
    this->_protectQueue = on;
    this->queue_();
    this->touch_();
}

_cold void cluster::Session::sendNext(const int at)
{
    // the turn stopped, the next queued prompt sent at once (a persistent agent: the end of the interrupted turn sends it;
    // one process per turn: the next one starts with it); not running: sent now, its agent started again first (the queue untouched until it is written)
    if (this->persistent() && this->down_()) {
        if (std::this_thread::get_id() == this->_workerId.load()) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + this->_data.spec.id + " just stopped");
        const std::lock_guard<std::recursive_mutex> life(this->_life);
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_pending.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "nothing queued in " + this->_data.spec.name);
            if (this->_retired) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + this->_data.spec.id + " is being replaced");
        }
        if (this->down_()) {
            if (this->_worker.joinable()) this->_worker.join();
            this->start();
        }
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_pending.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "nothing queued in " + this->_data.spec.name);
    this->_data.spec.halted = false; // the user sends one: the queue flows again
    if (this->_takingBack) return; // a wake-up being taken back: it goes out right after
    // the one asked (a click on its line): first of the ones not given yet, the others in their order
    const std::size_t first = static_cast<std::size_t>(std::count_if(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return q.given;}));
    if (at > 0 && static_cast<std::size_t>(at) > first && static_cast<std::size_t>(at) < this->_pending.size()) {
        std::rotate(this->_pending.begin() + static_cast<std::ptrdiff_t>(first), this->_pending.begin() + at, this->_pending.begin() + at + 1);
        this->queue_();
    }
    const bool running = (this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting) && !(this->persistent() && this->_turnOver);
    if (this->persistent()) {
        if (!running) {
            if (!this->_hold) this->dispatchNext_(); // held: the new agent takes it in a moment
        } else if (this->_data.step == "compacting") { // cut, it starts over at the next prompt: the queued one goes out right after it
            if (!std::exchange(this->_cutAfterCompaction, true))
                this->entry_(cluster::EntryKind::System, "compaction running: the queued prompt is sent right after it (the compaction is not cut)");
            this->touch_();
            return;
        } else if (this->_in != -1) {
            this->cutTurn_();
        }
    } else if (running && this->_running > 0) {
        (void)::kill(this->_running, SIGINT); // its queue kept: the next turn takes it
        this->_interrupted = true;
        this->_interruptNote = true;
    }
    this->entry_(cluster::EntryKind::System, "interrupted: the next queued prompt sent now");
    this->touch_();
}

_cold void cluster::Session::cutTurn_(void)
{
    // the running turn of a persistent agent interrupted for its next queued prompt (lock held)
    const std::int64_t now = cluster::now_ms();
    this->write_({{"type", "control_request"}, {"request_id", "int-" + std::to_string(now)}, {"request", {{"subtype", "interrupt"}}}});
    this->_interrupted = true;
    this->_interruptNote = true;
    this->_interruptAt = now;
    this->_interruptDue = now + INTERRUPT_WAIT_MS;
    this->_interruptAcked = false;
}

_cold void cluster::Session::compacted_(void)
{
    // (lock held) the compaction over: what waited for it goes out
    if (this->_data.step == "compacting") this->step_("model");
    const bool asked = std::exchange(this->_interruptAfterCompaction, false);
    const bool next = std::exchange(this->_cutAfterCompaction, false) && !this->_pending.empty();
    if ((!asked && !next) || this->_turnOver || this->_in == -1) return;
    try {
        this->cutTurn_();
    } catch (const utils::exception::IException&) {
        return; // not written: sent at the end of the turn
    }
    this->entry_(cluster::EntryKind::System, next ? "interrupted: the next queued prompt sent now" : "interrupted");
}

_cold std::optional<cluster::Stall> cluster::Session::stalled(const std::int64_t limit)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const bool running = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting;
    if (limit <= 0 || !running || this->_turnOver || !this->persistent()) return std::nullopt;
    const auto oldest = std::find_if(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return !q.warm;});
    if (oldest == this->_pending.end()) return std::nullopt;
    cluster::Stall stall;
    std::int64_t since = oldest->at;
    bool waits = false;
    for (const cluster::Permission& p: this->_data.permissions) {
        if (p.later || p.hidden) continue;
        waits = true;
        since = std::max(since, p.time * 1000);
        if (!p.safety) stall.requests.push_back(p.requestId);
    }
    const auto tool = std::find_if(this->_data.tools.begin(), this->_data.tools.end(),
        [this](const cluster::ToolRun& run) {return !run.done && run.time * 1000 >= this->_data.turnSince - 2000;});
    if (waits) stall.kind = cluster::Stall::Kind::Question;
    else if (this->_data.step == "compacting") {
        stall.kind = cluster::Stall::Kind::Compacting;
        since = std::max(since, this->_data.stepSince);
    } else {
        since = std::max({since, this->_heard, this->_data.turnSince});
        if (tool != this->_data.tools.end()) {
            stall.kind = cluster::Stall::Kind::Tool;
            stall.tool = tool->name;
        }
    }
    const std::int64_t now = cluster::now_ms();
    if (now - since < limit || since == this->_stallSeen) return std::nullopt;
    this->_stallSeen = since;
    stall.forMs = now - since;
    stall.again = this->_stallRecovered;
    return stall;
}

_cold void cluster::Session::stallSaid(const std::string& text, const bool recovered)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_stallRecovered = this->_stallRecovered || recovered;
    this->entry_(cluster::EntryKind::System, text);
    this->touch_();
}

_cold void cluster::Session::unstall(const std::string& note)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_in == -1 || this->_turnOver) return;
    const auto next = std::find_if(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return !q.given && !q.warm;});
    if (next != this->_pending.end()) next->context = note + (next->context.empty() ? std::string() : "\n\n" + next->context);
    this->cutTurn_();
    this->_interruptNote = false; // not the user's interrupt: its own note
    this->touch_();
}

_cold static std::size_t taken_back_(const std::vector<cluster::Entry>& entries, const int back, const bool byUser, int* real)
{
    // the entry of the prompt taken back (entries.size(): none): the `back`-th from the end; by the user, never a wake-up: not a prompt of theirs, cut with the real one
    // before it. real: how many prompts from it on are not wake-ups
    int seen = 0;
    int reals = 0;
    for (std::size_t i = entries.size(); i-- > 0;) {
        if (entries[i].kind != cluster::EntryKind::User) continue;
        const bool wake = entries[i].text == KEEP_WARM_PROMPT;
        reals += wake ? 0 : 1;
        if (++seen < back || (byUser && wake)) continue;
        if (real != nullptr) *real = reals;
        return i;
    }
    return entries.size();
}

_cold cluster::Queued cluster::Session::rewind(const int back, std::vector<std::string>* dropped, const bool byUser)
{
    // like Esc in Claude Code: the `back` last prompts leave the conversation (claude goes on from the message before the
    // oldest of them: --resume-session-at, kept until the next prompt) and the transcript; that prompt comes back to be
    // edited. What was removed is kept in rewind/ of the data folder (claude keeps its own transcript whole: its old leaf
    // is there to go back to)
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    const int count = std::max(1, back);
    std::string claudeId;
    std::string leaf;
    cluster::Queued prompt;
    int real = 0;   // of the prompts taken back, the ones that are not wake-ups
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_launch.backend.provider.driver != "claude" || !this->persistent())
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "rewind: only for the sessions of Claude Code");
        if (this->_retired) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "rewind: the session is being replaced");
        const std::size_t at = taken_back_(this->_data.entries, count, byUser, &real);
        if (at == this->_data.entries.size() || this->_data.spec.claudeId.empty())
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "rewind: no prompt to take back");
        claudeId = this->_data.spec.claudeId;
        leaf = this->_data.spec.leaf;
        prompt = real == 1 && !this->_lastPrompt.text.empty() ? this->_lastPrompt : cluster::Queued{this->_data.entries[at].text, {}};
    }
    const std::optional<std::string> point = rewind_point_(claudeId, leaf, real, !byUser);
    if (!point) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "rewind: that prompt is not in the transcript of claude (compacted?)");
    if (!byUser) {
        // the transcript was read without the lock (seconds on a long one): a prompt may have come meanwhile. Checked again; from here what is
        // sent waits, kept (a real prompt never stopped, its entry never taken for the wake-up)
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->wakeLast_()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "rewind: no longer a wake-up");
        this->_takingBack = true;
    }
    struct Release { // whatever happens below: the prompts sent are never held for ever
        cluster::Session& session;
        explicit Release(cluster::Session& s): session(s) {};
        Release(const Release&) = delete;
        Release& operator=(const Release&) = delete;
        ~Release()
        {
            std::lock_guard<std::mutex> lock(this->session._mutex);
            this->session._takingBack = false;
        };
    } release(*this);
    this->stop();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        // the entries from that prompt on, removed
        const std::size_t at = taken_back_(this->_data.entries, count, byUser, nullptr);
        std::vector<std::string> later;    // the prompts after the one taken back
        if (at < this->_data.entries.size()) {
            for (std::size_t i = at + 1; i < this->_data.entries.size(); ++i)
                if (this->_data.entries[i].kind == cluster::EntryKind::User && this->_data.entries[i].text != KEEP_WARM_PROMPT) later.push_back(this->_data.entries[i].text);
            this->_data.entries.erase(this->_data.entries.begin() + static_cast<std::ptrdiff_t>(at), this->_data.entries.end());
        }
        if (dropped != nullptr) *dropped = later;
        this->_data.partial.clear();
        this->_data.thinking.clear();
        std::erase_if(this->_data.permissions, [](const cluster::Permission& p) {return !p.later;});
        // the log of the session: from that prompt on, removed (and kept in the backup)
        this->_log.close();
        std::vector<std::string> lines;
        {
            std::ifstream in(this->_launch.log);
            for (std::string line; std::getline(in, line);)
                lines.push_back(line);
        }
        std::size_t keep = lines.size();
        int seen = 0;
        for (std::size_t i = lines.size(); i-- > 0;) {
            const cluster::Json json = cluster::json_parse(lines[i], nullptr, false);
            if (!json.is_object() || json.value("kind", cluster::Json(-1)) != cluster::Json(static_cast<int>(cluster::EntryKind::User))) continue;
            if (++seen >= count && (!byUser || !wake_content_(json.value("text", cluster::Json())))) {
                keep = i;
                break;
            }
        }
        if (byUser) { // a keep-warm wake-up taken back: nothing worth keeping (the backups of the user's rewinds not pushed out)
            std::error_code error;
            const std::filesystem::path folder = cluster::data_dir() / "rewind";
            std::filesystem::create_directories(folder, error);
            cluster::Json backup = {{"session", this->_data.spec.id}, {"time", cluster::now()}, {"claude_id", claudeId}, {"leaf", leaf}, {"resume_at", *point},
                {"prompt", prompt.text}, {"later_prompts", later}, {"log", cluster::Json::array()}};
            for (std::size_t i = keep; i < lines.size(); ++i)
                backup["log"].push_back(lines[i]);
            cluster::write_json(folder / (this->_data.spec.id + "-" + std::to_string(cluster::now()) + ".json"), backup);
            std::vector<std::filesystem::path> files; // the newest 20 kept
            for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(folder, error))
                files.push_back(file.path());
            std::sort(files.begin(), files.end(), [&](const std::filesystem::path& a, const std::filesystem::path& b) {
                return std::filesystem::last_write_time(a, error) > std::filesystem::last_write_time(b, error);
            });
            for (std::size_t i = 20; i < files.size(); ++i)
                std::filesystem::remove(files[i], error);
        }
        std::string kept;
        for (std::size_t i = 0; i < keep; ++i)
            kept += lines[i] + "\n";
        try {
            cluster::write_text(this->_launch.log, kept); // whole or not at all (a crash here never loses the transcript)
        } catch (const utils::exception::IException& e) {
            cluster::debug("session", this->_data.spec.name + ": its log not cut: " + e.info());
        }
        this->_log.open(this->_launch.log, std::ios::app);
        this->_data.spec.leaf = *point;
        this->_data.spec.resumeAt = *point;
        this->_data.warming = false;
        if (byUser) {
            this->_data.spec.usedAt = cluster::now(); // the user went back: the session is in use (a keep-warm wake-up taken back is not)
            this->_lastPrompt = {};
        }
        if (point->empty()) this->_data.spec.claudeId.clear(); // its first prompt: a new conversation
    }
    this->start();
    if (!byUser) { // what came meanwhile: sent now, in its order
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_takingBack = false;
        if (!this->_pending.empty() && this->_data.state == cluster::State::Idle && !this->held_()) this->dispatchNext_();
    }
    return prompt;
}

_cold bool cluster::Session::wakeLast_(void) const
{
    // (under the lock) nothing but a keep-warm wake-up over: idle, nothing waits, its background not running (stopping the agent stops it), its last turn that wake-up
    // (warming: what the agent did by itself after it, a prompt from claude.ai, is real), its last prompt that wake-up and after it nothing but its answer.
    // Unsure: no take-back, the next wake-up goes after
    if (this->_retired || !this->_data.warming || this->_data.state != cluster::State::Idle || !this->_pending.empty() || !this->_data.permissions.empty() || this->_takingBack
        || std::any_of(this->_data.agents.begin(), this->_data.agents.end(), [](const cluster::SubAgent& a) {return a.status == "running";})) return false;
    const auto user = std::find_if(this->_data.entries.rbegin(), this->_data.entries.rend(), [](const cluster::Entry& e) {return e.kind == cluster::EntryKind::User;});
    if (user == this->_data.entries.rend() || user->text != KEEP_WARM_PROMPT) return false;
    int answers = 0;
    for (auto it = this->_data.entries.rbegin(); it != user; ++it) {
        if (it->kind == cluster::EntryKind::Assistant) ++answers;
        else if (it->kind != cluster::EntryKind::Thinking && it->kind != cluster::EntryKind::System) return false;
    }
    return answers <= 1;
}

_cold bool cluster::Session::takeBackWake(void)
{
    if (this->_launch.backend.provider.driver != "claude" || !this->persistent()) return false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->wakeLast_()) return false;
    }
    (void)this->rewind(1, nullptr, false);
    return true;
}

_cold void cluster::Session::taken_(void)
{
    // the prompts given to claude while its turn runs that it took (at a step: its transcript names their id - its queued_command, their removal
    // "absorbed_mid_turn" - or as a turn of their own: its message carries it): no longer waiting, never sent again by a restart; what is not named
    // there is still in its own queue (kept). Its transcript read from where it was left: only what claude added since
    if (std::none_of(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return q.given && !q.uuid.empty();})) return;
    if (this->_transcriptOf != this->_data.spec.claudeId || this->_transcript.empty()) {
        if (this->_transcriptOf != this->_data.spec.claudeId) this->_transcriptRead = 0;
        this->_transcript = cluster::session_detail::transcript_of_(this->_data.spec.claudeId).string();
        this->_transcriptOf = this->_data.spec.claudeId;
        if (this->_transcript.empty()) return;
    }
    std::error_code error;
    if (std::filesystem::file_size(this->_transcript, error) < this->_transcriptRead || error) this->_transcriptRead = 0; // written again
    std::ifstream file(this->_transcript, std::ios::binary);
    if (!file) return;
    file.seekg(static_cast<std::streamoff>(this->_transcriptRead));
    bool changed = false;
    std::string line;
    while (std::getline(file, line) && !file.eof()) { // a last line without its end: being written, read again next time
        this->_transcriptRead += line.size() + 1;
        changed = std::erase_if(this->_pending, [&line](const cluster::Queued& q) {return q.given && !q.uuid.empty() && line.find(q.uuid) != std::string::npos
            && took_(line, q.uuid);}) > 0 || changed;
    }
    if (changed) {
        this->queue_();
        this->touch_();
    }
}

_cold std::vector<cluster::Queued> cluster::Session::waiting(void)
{
    // given to the agent during its turn too, as long as it has not taken them: a turn stopped by a quit or an update has not read them yet (the
    // ones it took leave the queue then, never sent twice; the others once the turn ends)
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->taken_();
    std::vector<cluster::Queued> out;
    for (const cluster::Queued& queued: this->_pending)
        if (!queued.warm) out.push_back(queued); // a wake-up never outlives its moment
    for (cluster::Queued& queued: out)
        queued.given = false;
    return out;
}

_cold std::vector<cluster::Queued> cluster::Session::unfinished(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<cluster::Queued> out;
    // the prompt of the running turn is never in it: claude has it in its conversation (sent again, the agent would do the work twice)
    for (const cluster::Queued& queued: this->_pending)
        if (!queued.given && !queued.warm) out.push_back(queued);
    return out;
}

_cold bool cluster::Session::busy(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting || this->_takingBack) return true;
    return cluster::now_ms() - this->_idleAt < IDLE_SETTLE_MS; // the prompts claude was given during its turn start the next one at once
}

_cold void cluster::Session::hold(const bool on)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_hold = on;
    if (on || !this->persistent() || this->_retired) return;
    if (!this->_pending.empty() && this->_data.state == cluster::State::Idle && !this->held_()) this->dispatchNext_();
    this->touch_();
}
