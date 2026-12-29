/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Send.cpp

File Description:
##  A live session: what it is sent: prompts, notes, the queue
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
#include "cluster/session/Origin.hpp"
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

_cold static bool agent_command_(const std::string& text)
{
    // a command of the agent (/compact, /cost, a skill): "/" then a name, alone or before its arguments - a path (/home/x) is a text
    if (text.size() < 2 || text[0] != '/') return false;
    std::size_t end = 1;
    while (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) != 0 || text[end] == '-' || text[end] == '_' || text[end] == ':'))
        ++end;
    return end > 1 && (end == text.size() || text[end] == ' ' || text[end] == '\n');
}

static constexpr int DELEGATE_WORK = 5; // the global session: an edit or a build, or this many reads / commands in a turn = the work of a project done by itself

// [agent] delegate_reminder: with each prompt of the user (prompt), at the next step once it works on a project itself (work); hidden, never in its transcript
// its last turn cut by the user (Ctrl+C, Esc, a message force-sent): claude told it "doesn't want to proceed ... STOP", which is not what happened
static constexpr const char* INTERRUPT_NOTE = "<xcluster-interrupt>The user interrupted your last turn only to send this message (Ctrl+C or a message "
    "sent at once), not because they refused or disliked what you were doing: the \"doesn't want to proceed / tool use rejected / STOP\" text of the "
    "tool cut is the generic text of the interrupt. That tool may have run in part. Read this message and go on as it says (continue the work "
    "unless it changes it).</xcluster-interrupt>";

static constexpr const char* REMIND_PROMPT = "<xcluster-reminder>You are the dispatcher: the work of a project (reading its code, edits, builds, tests, research, "
    "several commands) goes to the sub-session of that project (session_send / task_add; several projects: one session_fanout; none yet: session_spawn), then "
    "end your turn: its answer comes back by itself as [reply from ...]. Do it yourself only for an answer you already have, one or two basic commands on a known "
    "path, or when the user asked you to. Say you will come back later only when something will wake you (a reply owed, task_add on_event, a schedule)."
    "</xcluster-reminder>";

// [agent] list_reminder and code_nudge: once a turn at its next step, hidden
static constexpr const char* REMIND_LIST_NONE = "<xcluster-reminder>15 tool calls this turn and no task list: work of 3+ steps keeps one (TodoWrite / "
    "TaskCreate), the item in progress marked.</xcluster-reminder>";

static constexpr const char* REMIND_LIST_STALE = "<xcluster-reminder>Your task list has not changed for 10 tool calls: mark what is done and the item in "
    "progress.</xcluster-reminder>";

static constexpr const char* REMIND_CODE = "<xcluster-reminder>3 xcluster tool calls one by one this turn: for 3+ calls, a loop or a big result to filter, "
    "one code mode script (execute) - only what it prints comes back.</xcluster-reminder>";

static constexpr const char* REMIND_WORK = "<xcluster-reminder>You are doing the work of a project yourself (edits, builds or many reads). Unless the user asked "
    "you to do it yourself: stop here, send the rest to the sub-session of that project (session_send / task_add, session_spawn when there is none) with what "
    "you found so far, and end your turn - its answer comes back as [reply from ...].</xcluster-reminder>";

_nodiscard static bool permission_prompt_(const cluster::Queued& prompt)
{
    // a permission request told to the global session: another session is held by it
    return prompt.origin == "mcp" && (prompt.text.starts_with("[permission request") || prompt.text.starts_with("[autonomous mode: permission request"));
}

_nodiscard static bool own_turn_(const cluster::Queued& prompt)
{
    // no one waits at the other end of this prompt: the background done, a [job] / [tasks] told, a schedule: the end of its turn goes to whoever follows the session
    return prompt.origin == "wake" || prompt.origin == "schedule";
}

_nodiscard static std::string sender_(const cluster::Queued& prompt, const bool global)
{
    // who queued it, "" for the user's own: decided by its origin, set by the core (never read from its text)
    if (prompt.origin.empty() || prompt.origin == "user") return "";
    if (prompt.origin == "mcp") return global ? "from xcluster" : "from the global session";
    if (prompt.origin == "task") return "from a task";
    if (prompt.origin == "schedule") return "from a schedule";
    if (prompt.origin == "session") return "from another session";
    return "from xcluster";
}

namespace cluster::session_detail { // namespace start

_cold std::filesystem::path transcript_of_(const std::string& claudeId)
{
    // the transcript of a conversation of claude: ~/.claude/projects/<the folder of its cwd>/<its id>.jsonl (empty: none)
    std::error_code error;
    if (claudeId.empty()) return {};
    for (const std::filesystem::directory_entry& folder: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/projects"), error))
        if (std::filesystem::exists(folder.path() / (claudeId + ".jsonl"), error)) return folder.path() / (claudeId + ".jsonl");
    return {};
}

} // namespace end

_cold bool cluster::Session::send(const std::string& text, const std::vector<std::string>& images, const std::string& origin)
{
    cluster::Queued prompt{cluster::unprefix_skill(text), images, {}}; // "/<link>:<skill>": the skill alone, the only name of the agent
    prompt.at = cluster::now_ms();
    prompt.origin = origin;
    return this->give_(prompt);
}

_cold void cluster::Session::keep(const cluster::Queued& prompt)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_pending.push_back(prompt);
    this->_pending.back().given = false;
    this->queue_();
    this->touch_();
}

_cold bool cluster::Session::wake(void)
{
    // known by this flag, set only here (reached by Manager::wake_ alone): a prompt written the same way by anyone else stays a prompt, told and kept
    cluster::Queued prompt{KEEP_WARM_PROMPT, {}, {}};
    prompt.at = cluster::now_ms();
    prompt.origin = "wake";
    prompt.warm = true;
    return this->give_(prompt);
}

_cold bool cluster::Session::up_(void)
{
    if (!this->down_()) return true;
    // its reader itself never joins itself (and never waits for what is joining it)
    if (std::this_thread::get_id() == this->_workerId.load()) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + this->_data.spec.id + " just stopped");
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_retired) return false; // a replacement ran meanwhile: never an agent started on the old object
    }
    if (this->down_()) { // again: a stop or a take-back was running, it has ended
        if (this->_worker.joinable()) this->_worker.join();
        this->start();
    }
    return true;
}

_cold bool cluster::Session::give_(cluster::Queued prompt)
{
    // the !commands run since the last prompt: given with it (like Claude Code), never with a wake-up (taken back, they would be lost for the agent)
    const std::function<void(void)> context = [this, &prompt]() {
        // a command of the agent: first in its message or the agent reads it as a text (the model answering it cannot run /compact) - what
        // is hidden (the !commands, the reminder, a note) waits for the next prompt
        if (prompt.warm || agent_command_(prompt.text)) return;
        prompt.context.swap(this->_context);
        // the global session: what it is for, with each prompt of the user (hidden) - [agent] delegate_reminder prompt | both
        const bool typed = prompt.origin != "mcp" && prompt.origin != "task" && prompt.origin != "wake" && prompt.origin != "schedule" && prompt.origin != "continue" && prompt.origin != "session";
        if (this->_data.spec.global && typed && (this->_delegate == "prompt" || this->_delegate == "both"))
            prompt.context += (prompt.context.empty() ? "" : "\n\n") + std::string(REMIND_PROMPT);
        if (!this->_placeNote.empty()) { // its place in the trees changed: told first, hidden
            prompt.context = this->_placeNote + (prompt.context.empty() ? std::string() : "\n\n" + prompt.context);
            this->placeGiven_();
        }
        if (std::exchange(this->_interruptNote, false) && prompt.origin != "continue") // its turn cut by the user: the "doesn't want to proceed / STOP" set right
            prompt.context = std::string(INTERRUPT_NOTE) + (prompt.context.empty() ? std::string() : "\n\n" + prompt.context);
        if (this->_note.empty()) return; // a change of settings not told yet: before it, hidden from the transcript
        prompt.context = this->_note + (prompt.context.empty() ? std::string() : "\n\n" + prompt.context);
        this->noteGiven_();
    };
    {
        // stopped by force by the user: only a prompt of theirs starts it again, the rest waits in the queue (no agent started)
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_retired) return false;
        if (this->_data.spec.halted) {
            const std::string from = cluster::prompt_origin(prompt.origin, prompt.text);
            if (prompt.warm) return true;
            if (from != "user" && from != "continue") {
                context();
                this->_pending.push_back(prompt);
                this->queue_();
                this->touch_();
                return true;
            }
            this->_data.spec.halted = false;
        }
    }
    if (this->persistent()) {
        if (!this->up_()) return false;
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_retired) return false;
        const bool running = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting || this->_takingBack || this->_hold;
        if (prompt.warm && running) return true; // its turn keeps the cache (a change of its agent waiting: never a wake-up of the old one)
        context();
        // a turn runs (or a wake-up is being taken back): kept here (editable) until its end, then written
        if (running) {
            // a permission request: before the other prompts waiting, the requests in their order
            const auto at = !permission_prompt_(prompt) ? this->_pending.end() : std::find_if(this->_pending.begin(), this->_pending.end(),
                [](const cluster::Queued& q) {return !q.given && !permission_prompt_(q);});
            this->_pending.insert(at, prompt);
            this->queue_();
        } else {
            this->dispatch_(prompt);
        }
    } else {
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_retired) return false;
            if (prompt.warm && this->_data.state == cluster::State::Working) return true; // its turn keeps the cache
            context();
            if (this->_data.state == cluster::State::Working) this->_pending.push_back(prompt);
            else this->_pending.push_front(prompt); // none running: it first, before what a forced stop kept
            this->queue_();
            if (this->_data.state != cluster::State::Working) this->_data.state = cluster::State::Working;
        }
        if (!this->_busy) { // (its turns running, what they tell sending a prompt: never waiting for a stop that joins them)
            const std::lock_guard<std::recursive_mutex> life(this->_life);
            if (!this->_busy) {
                if (this->_worker.joinable()) this->_worker.join();
                this->_busy = true;
                this->_stopping = false;
                this->_worker = cluster::guarded(&cluster::Session::runTurns_, this);
            }
        }
    }
    this->touch_();
    return true;
}

_cold static std::string uuid_(void)
{
    // a random uuid (version 4): the id of a prompt written here, carried by its replay; a generator per thread (the sessions write side by side)
    thread_local std::mt19937_64 random{std::random_device{}()};
    const std::uint64_t high = random();
    const std::uint64_t low = random();
    char out[37] = {};
    std::snprintf(out, sizeof(out), "%08x-%04x-4%03x-%04x-%012llx", static_cast<unsigned>(high >> 32), static_cast<unsigned>((high >> 16) & 0xFFFF),
        static_cast<unsigned>(high & 0x0FFF), static_cast<unsigned>(0x8000 | ((low >> 48) & 0x3FFF)), static_cast<unsigned long long>(low & 0xFFFFFFFFFFFFULL));
    return out;
}

_cold void cluster::Session::dispatch_(const cluster::Queued& prompt)
{
    const cluster::session_detail::Prepared prepared = cluster::session_detail::prepare_(prompt, true);
    const std::string uuid = uuid_();
    // written first: refused (the agent gone, its stdin full), nothing of it recorded as sent, the caller still has it
    this->write_({{"type", "user"}, {"uuid", uuid}, {"message", {{"role", "user"}, {"content", prepared.content.empty() ? cluster::Json(prepared.prompt) : prepared.content}}}});
    this->_sent.insert(uuid);
    if (!prompt.warm) this->_lastPrompt = prompt; // the one Esc takes back (never sent again by a change of model): never a wake-up
    this->_data.spec.resumeAt.clear(); // the conversation goes on from the cut: its new messages are the latest
    this->entry_(cluster::EntryKind::User, prepared.shown, prepared.pastes, prompt.origin);
    this->_prompted = !own_turn_(prompt); // a wake-up: a turn of its own, like the ones claude starts by itself
    this->_data.warming = prompt.warm; // a keep-warm wake-up: nothing to tell of this turn
    // what the turn is for (the statistics): its origin, the tokens its tools bring
    this->_data.turnOrigin = prompt.warm ? "warm" : !prompt.origin.empty() ? prompt.origin : prompt.text.starts_with("/compact") ? "compact" : "user";
    this->_data.turnTools.clear();
    this->_data.turnCompacted = 0;
    this->_worked = 0; // the work it does itself: counted again this turn
    this->_reminded = false;
    this->_turnCalls = 0;
    if (!own_turn_(prompt)) this->_data.todoRemoved.clear(); // told with the reply of the turn before
    this->_mcpCalls = 0;
    this->_listNudged = false;
    this->_codeNudged = false;
    this->_remind.clear();
    this->_turnDispatched = true;
    this->_turnAsked = cluster::session_detail::asked_(prompt);
    this->_data.state = cluster::State::Working;
    this->_turnOver = this->_interrupted = false; // a late result of the turn before: never this one's
    this->_interruptAt = this->_interruptDue = 0;
    this->_cutAfterCompaction = false;
    this->_turn = {};
    this->clearRunning_();
    this->turnStart_();
    this->_addedChars += static_cast<std::int64_t>(prepared.prompt.size() + prompt.images.size() * 1600 * 4); // the prompt in the context: guessed until it is read
    this->estimate_();
}

_cold void cluster::Session::dispatchNext_(void)
{
    const cluster::Queued next = this->_pending.front();
    this->dispatch_(next); // not written: still queued
    this->_pending.pop_front();
    this->queue_();
}

_cold void cluster::Session::queue_(void)
{
    this->_data.queue.clear();
    this->_data.queueFrom.clear();
    this->_data.queueGiven = 0;
    for (const cluster::Queued& queued: this->_pending) {
        const std::string resume = cluster::resume_line(queued.text);
        this->_data.queue.push_back(resume.empty() ? queued.text : resume);
        this->_data.queueFrom.push_back(this->_protectQueue ? sender_(queued, this->_data.spec.global) : std::string());
        if (queued.given) ++this->_data.queueGiven;
    }
    this->_data.queued = static_cast<int>(this->_pending.size());
}

_cold void cluster::Session::scrub(void)
{
    // the sensitive wipe: what it was told and answered never left in the memory of the core once it goes (zeros, then freed)
    const std::function<void(std::string&)> zero = [](std::string& text) {
        if (!text.empty()) explicit_bzero(text.data(), text.size());
        std::string().swap(text);
    };
    const std::function<void(std::vector<cluster::Entry>&)> zeroAll = [&zero](std::vector<cluster::Entry>& entries) {
        for (cluster::Entry& entry: entries) {
            zero(entry.text);
            zero(entry.tool);
        }
        std::vector<cluster::Entry>().swap(entries);
    };
    std::lock_guard<std::mutex> lock(this->_mutex);
    zeroAll(this->_data.entries);
    for (cluster::SubAgent& agent: this->_data.agents)
        zeroAll(agent.entries);
    for (cluster::Queued& queued: this->_pending)
        zero(queued.text);
    this->_pending.clear();
    zero(this->_lastText);
    zero(this->_lastPrompt.text);
    zero(this->_data.partial);
    zero(this->_data.thinking);
    this->_inputs.clear();
}

_cold void cluster::Session::askContext_(const std::int64_t every)
{
    // what fills its context, by part (what /context shows): a control request, nothing written in the conversation, nothing sent to the model;
    // at its start, after a compaction, at the end of each turn and while a turn runs (at a request of the model, once every 15 s at most)
    if (this->_contextAsked < 0 || !this->persistent() || this->_launch.backend.provider.driver != "claude" || this->_in == -1) return;
    const std::int64_t now = cluster::now_ms();
    if (now - this->_contextAsked < every) return;
    this->_contextAsked = now;
    try {
        this->write_({{"type", "control_request"}, {"request_id", "ctx-" + std::to_string(now)}, {"request", {{"subtype", "get_context_usage"}}}});
    } catch (const utils::exception::IException&) {}
}

_cold bool cluster::Session::hidden_(const std::string& text)
{
    // (locked) a message of the user written to claude while a tool runs: taken at its next step; its replay never shown; not written: false (with the next prompt)
    const std::string uuid = uuid_();
    try {
        this->write_({{"type", "user"}, {"uuid", uuid}, {"message", {{"role", "user"}, {"content", text}}}});
    } catch (const utils::exception::IException&) {
        return false;
    }
    this->_sent.insert(uuid);
    return true;
}

_cold void cluster::Session::delegateWork_(const std::string& name, const cluster::Json& input)
{
    // (locked) the global session doing the work of a project itself - an edit out of its folder, a build or a test, many reads or commands: reminded once a
    // turn at its next step ([agent] delegate_reminder work | both); its own commands of xcluster never count
    if (!this->_data.spec.global || (this->_delegate != "work" && this->_delegate != "both") || this->_reminded || this->_data.warming) return;
    static const std::regex build(R"((^|[\s;&|(])(cmake|make|ninja|meson|cargo|npm|pnpm|yarn|pytest|tox|gradle|mvn|go (build|test|run))\b)");
    const cluster::Json path = input.value("file_path", input.value("notebook_path", cluster::Json()));
    const std::string command = name == "Bash" && input.value("command", cluster::Json()).is_string() ? input["command"].get<std::string>() : std::string();
    const bool edit = name == "Edit" || name == "Write" || name == "MultiEdit" || name == "NotebookEdit";
    if (edit && path.is_string() && !path.get<std::string>().starts_with(this->_data.spec.cwd)) this->_worked += DELEGATE_WORK;
    else if (!command.empty() && std::regex_search(command, build)) this->_worked += DELEGATE_WORK;
    else if ((name == "Read" || name == "Grep" || name == "Glob" || name == "Bash") && command.find("xcluster") == std::string::npos) ++this->_worked;
    if (this->_worked < DELEGATE_WORK) return;
    this->_reminded = true;
    this->_remind = REMIND_WORK;
}

_cold void cluster::Session::nudge_(const std::string& name)
{
    // (locked) P3: a turn of 15 tool calls with no task list, or a list with an item open not changed for 10 calls; P4: the 3rd call of xcluster's tools one
    // by one in a turn (its questions, reports and waits not counted). Each once a turn, at its next step, never over another reminder
    static const std::set<std::string> single = {"ask", "report_status", "job_wait", "session_wait", "execute"};
    const bool list = name == "TodoWrite" || name == "TaskCreate" || name == "TaskUpdate";
    this->_data.todoCalls = list ? 0 : this->_data.todoCalls + 1;
    ++this->_turnCalls;
    if (this->_data.warming || !this->_remind.empty()) return;
    const bool open = std::any_of(this->_data.todos.begin(), this->_data.todos.end(), [](const cluster::Todo& todo) {return todo.status != "completed";});
    const std::vector<std::string>& args = this->_launch.extraArgs; // its task tools taken away: no list to ask for
    const bool lists = std::find(args.begin(), args.end(), "TaskCreate") == args.end();
    if (this->_listNudge && lists && !this->_listNudged && ((this->_data.todos.empty() && this->_turnCalls >= 15) || (open && this->_data.todoCalls >= 10))) {
        this->_listNudged = true;
        this->_remind = this->_data.todos.empty() ? REMIND_LIST_NONE : REMIND_LIST_STALE;
        this->emit_(cluster::Event::Kind::Nudge, "list"); // the Features page: a turn without a list
        return;
    }
    if (name.starts_with("mcp__xcluster__") && !single.contains(name.substr(15)) && ++this->_mcpCalls >= 3 && this->_codeNudge && !this->_codeNudged) {
        this->_codeNudged = true;
        this->_remind = REMIND_CODE;
        this->emit_(cluster::Event::Kind::Nudge, "code");
    }
}

_cold void cluster::Session::applyFlags(const cluster::Json& flags)
{
    // the tool manager (ToolManager.cpp): what the agent is refused, live; a claude agent running only, once per change
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_launch.backend.provider.driver != "claude" || this->_in == -1) return;
    std::string dump = flags.dump();
    if (dump == this->_flagsSent) return;
    this->write_({{"type", "control_request"}, {"request_id", "tools-" + std::to_string(cluster::now_ms())}, {"request", {{"subtype", "apply_flag_settings"}, {"settings", flags}}}});
    this->_flagsSent = std::move(dump);
}

_cold void cluster::Session::nudges(const bool list, const bool code)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_listNudge = list;
    this->_codeNudge = code;
}

_cold void cluster::Session::giveQueued(const int delayMs, const std::string& mode, const std::string& delegate)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_giveDelay = delayMs;
    this->_giveMode = mode;
    this->_delegate = delegate;
    this->taken_(); // the ones it took since: out of the queue (shown given until the turn ends otherwise)
    this->giveQueued_();
}

_cold void cluster::Session::setNote(const std::string& text, const std::string& line, const std::string& show)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_note = text;
    this->_noteLine = line;
    this->_noteShow = show;
    this->giveQueued_(); // a tool running: at its next step
}

_cold bool cluster::Session::notePending(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return !this->_note.empty();
}

_cold void cluster::Session::noteGiven_(void)
{
    if (this->_noteShow != "hidden") this->entry_(cluster::EntryKind::System, this->_noteShow == "full" ? this->_note : this->_noteLine);
    this->_note.clear();
    this->_noteLine.clear();
}

_cold void cluster::Session::placeGiven_(void)
{
    if (this->_noteShow != "hidden") this->entry_(cluster::EntryKind::System, this->_noteShow == "full" ? this->_placeNote : this->_placeLine);
    this->_placeNote.clear();
    this->_placeLine.clear();
}

_cold void cluster::Session::tellPlace(const std::string& text, const std::string& line, const std::string& show)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_placeNote += (this->_placeNote.empty() ? "" : "\n\n") + text; // several before it is given: all of them, in their order
    this->_placeLine += (this->_placeLine.empty() ? "" : " · ") + line;
    this->_noteShow = show;
    if (this->_data.state != cluster::State::Waiting) this->giveQueued_(); // a tool running: at its next step; waiting on the user: all together after
}

_cold void cluster::Session::noteTaken_(void)
{
    // (lock held) no interrupt after all: its note out of the prompts not given yet
    this->_interruptNote = false;
    const std::string note = INTERRUPT_NOTE;
    for (cluster::Queued& queued: this->_pending)
        if (const std::size_t at = queued.context.find(note); !queued.given && at != std::string::npos)
            queued.context.erase(at, note.size() + (queued.context.compare(at + note.size(), 2, "\n\n") == 0 ? 2 : 0));
}

_cold bool cluster::Session::placePending(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return !this->_placeNote.empty();
}

_cold void cluster::Session::giveQueued_(void)
{
    // like the queue of Claude Code: a prompt typed while the turn runs is given to claude (its stdin) once a tool of the turn runs
    // (at its start, or a moment after it was typed), claude takes it at its next step - the request after the tool; editable here
    // until then (a turn that only writes: sent at its end, as a turn of its own)
    if (!this->persistent() || this->_launch.backend.provider.driver != "claude") return;
    if (this->_in == -1 || (this->_data.state != cluster::State::Working && this->_data.state != cluster::State::Waiting)) return;
    if (std::none_of(this->_data.tools.begin(), this->_data.tools.end(), [](const cluster::ToolRun& t) {return !t.done;})) return;
    if (!this->_note.empty() && !this->_data.warming && this->hidden_(this->_note)) this->noteGiven_(); // a change of settings: at its next step too (never into a wake-up)
    if (!this->_placeNote.empty() && !this->_data.warming && this->hidden_(this->_placeNote)) this->placeGiven_();
    if (!this->_remind.empty() && !this->_data.warming && this->hidden_(this->_remind)) this->_remind.clear();
    if (this->_giveDelay < 0 || this->_hold) return; // a change of its agent waiting: its queue goes to the new one
    const std::int64_t delayMs = this->_giveDelay;
    // how many at a step: step - every one ready; one - the next only once claude took the previous one; auto - every one when they go
    // together (one origin, 2000 characters at most, its context under 70 %, no compaction running), else one a step
    bool one = this->_giveMode == "one";
    if (this->_giveMode == "auto") {
        std::size_t chars = 0;
        std::set<std::string> origins;
        int ready = 0;
        for (const cluster::Queued& queued: this->_pending) // the ones given and not taken yet count too (a long one given: the next waits for it)
            if (queued.given || cluster::now_ms() - queued.at >= delayMs) {
                chars += queued.text.size();
                origins.insert(queued.origin);
                ++ready;
            }
        const cluster::Metrics& metrics = this->_data.metrics;
        const bool room = metrics.contextWindow <= 0 || metrics.contextUsed * 10 < metrics.contextWindow * 7;
        one = ready > 1 && (origins.size() > 1 || chars > 2000 || !room || this->_data.step == "compacting");
    }
    if (one && std::any_of(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return q.given;})) return; // the previous one not taken yet
    bool changed = false;
    for (cluster::Queued& queued: this->_pending) {
        if (changed && one) break;
        if (queued.given || cluster::now_ms() - queued.at < delayMs) continue;
        const cluster::session_detail::Prepared prepared = cluster::session_detail::prepare_(queued, true);
        const std::string uuid = uuid_();
        this->_sent.insert(uuid);
        try {
            this->write_({{"type", "user"}, {"uuid", uuid}, {"message", {{"role", "user"}, {"content", prepared.content.empty() ? cluster::Json(prepared.prompt) : prepared.content}}}});
        } catch (const utils::exception::IException&) {
            return; // not written: kept, sent at the end of the turn
        }
        if (std::none_of(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return q.given;})) {
            // the first one given: its transcript read from here (what claude writes once it takes it), never its whole past
            std::error_code error;
            const std::filesystem::path transcript = cluster::session_detail::transcript_of_(this->_data.spec.claudeId);
            this->_transcript = transcript.string();
            this->_transcriptOf = this->_data.spec.claudeId;
            this->_transcriptRead = transcript.empty() ? 0 : std::filesystem::file_size(transcript, error);
            if (error) this->_transcriptRead = 0;
        }
        queued.given = true;
        queued.uuid = uuid;
        this->_prompted = this->_prompted || !own_turn_(queued);
        this->_turnAsked = this->_turnAsked || cluster::session_detail::asked_(queued);
        this->_data.warming = false; // a real prompt given during a wake-up: a real turn
        this->_lastPrompt = queued;
        this->entry_(cluster::EntryKind::User, prepared.shown, prepared.pastes, queued.origin);
        changed = true;
    }
    if (changed) {
        this->queue_();
        this->touch_();
    }
}

_cold std::optional<cluster::Queued> cluster::Session::unqueue(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    // protected: the last one of the user's own, the others left where they are
    std::size_t at = this->_pending.size();
    while (at > 0 && this->_protectQueue && !sender_(this->_pending[at - 1], false).empty())
        --at;
    if (at == 0 || this->_pending[at - 1].given || this->_pending[at - 1].warm) return std::nullopt; // given to the agent: no longer here to edit
    const cluster::Queued last = this->_pending[at - 1];
    this->_pending.erase(this->_pending.begin() + static_cast<std::ptrdiff_t>(at - 1));
    this->queue_();
    this->touch_();
    return last;
}

_cold bool cluster::Session::withdraw(const std::string& mark)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    bool any = false;
    for (std::size_t i = this->_pending.size(); i-- > 0;) {
        const cluster::Queued& queued = this->_pending[i];
        if (queued.given || queued.warm || queued.text.find(mark) == std::string::npos) continue;
        // what was to go with it (notes, !commands): with the next one
        this->_context = queued.context + (queued.context.empty() || this->_context.empty() ? "" : "\n\n") + this->_context;
        this->_pending.erase(this->_pending.begin() + static_cast<std::ptrdiff_t>(i));
        any = true;
    }
    if (any) {
        this->queue_();
        this->touch_();
    }
    return any;
}
