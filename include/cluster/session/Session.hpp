/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Session.hpp

File Description:
##  One agent session: its process (claude stream-json, or one
##  process per turn for qwen / opencode / codex), the parsing of
##  its events, its state, metrics, transcript and permissions
\**************************************************************/

#ifndef CLUSTER_SESSION_H
    #define CLUSTER_SESSION_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #define _Encapsulation
    #include <utils/utils.hpp>        // _cold, _nodiscard, utils::encapsulation::Process
    #include "../base/Types.hpp"      // cluster::Snapshot, cluster::Json
    #include "../agent/Auth.hpp"      // cluster::Backend, cluster::Env
    #include "../manager/sync/Delta.hpp" // cluster::Delta
    #include "../base/Tools.hpp"      // cluster::ProcessInfo
    #include "../usage/Usage.hpp"     // cluster::CodexReport
    #include <functional>             // std::function
    #include <filesystem>             // std::filesystem::path
    #include <optional>               // std::optional
    #include <fstream>                // std::ofstream
    #include <atomic>                 // std::atomic
    #include <thread>                 // std::thread
    #include <memory>                 // std::unique_ptr
    #include <string>                 // std::string
    #include <vector>                 // std::vector
    #include <mutex>                  // std::mutex
    #include <deque>                  // std::deque
    #include <set>                    // std::set

    //----------------------------------------------------------------//
    /* DEFINE */

    #define KEEP_WARM_MARK "[xcluster keep-warm:" // the start of a keep-warm prompt
    // a keep-warm wake-up, its whole text: how one is known in a transcript (its text never gives it a silent turn or a take-back: Queued::warm does; said by anyone else it asks nothing)
    #define KEEP_WARM_PROMPT KEEP_WARM_MARK " nothing to do: reply with just: ok]"

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Event {
    enum class Kind {Init, TurnDone, Permission, Exited, Prompt, Tool, Nudge}; // Prompt: one sent from elsewhere (claude.ai); Nudge: a reminder given (list | code)
    Kind kind = Kind::Init;
    std::string session;
    std::string text;
    bool error = false;
    bool interrupted = false;   // TurnDone: stopped by an interrupt (not an error, nothing to notify)
    bool spontaneous = false;   // TurnDone: no prompt started it (a background task or a Monitor woke the agent up)
    bool warm = false;          // TurnDone: a keep-warm wake-up (no notification, sound, face, notice nor reply)
    bool asked = false;         // TurnDone: a prompt of the global session or of a task was in this turn
    bool askedLater = false;    // TurnDone: one still waits its turn in the queue (the callback owed is for that turn, not this one)
};

struct Queued {
    std::string text;
    std::vector<std::string> images;
    std::string context{};      // given to the agent before the text, not shown (the !commands run since the last prompt)
    std::int64_t at = 0;        // unix ms when it was queued
    bool given = false;         // written to the agent while its turn runs (taken at its next step): no longer editable
    std::string origin{};       // user (empty) | mcp | task | schedule | wake (xcluster woke the agent for itself: its background
                                // done, a [job] / [tasks] told - a turn of its own): shown as the colour of the prompt
    bool warm = false;          // a keep-warm wake-up (Session::wake only, never from its text, never saved): its turn silent, itself taken back by the next one
    std::string uuid{};         // claude: the id it was given with during a turn (its transcript names it once claude took it), never saved
};

struct Launch {
    cluster::SessionSpec spec;
    cluster::Backend backend;
    cluster::Env env;
    std::string command;                    // program of the driver
    bool allowBypass = true;                // claude: --allow-dangerously-skip-permissions (bypassPermissions possible)
    std::vector<std::string> extraArgs;     // added by the manager (global session: MCP, system prompt)
    std::vector<std::string> driverArgs;    // codex: its -c options (the shared MCP servers), right after exec
    std::filesystem::path log;              // JSONL of the transcript
    int transcriptLimitMb = 0;              // its size kept under it (MB, 0: no limit)
    std::uintmax_t memoryBytes = 1 << 20;   // its entries in memory within this size (the older ones on demand from the log)
    std::size_t memoryEntries = 0;          // and at most this number of them (0: no count)
    std::function<void(const cluster::Event&)> listener;
    std::string remoteName;                 // claude: Remote Control on at every start under this name (empty: off)
    std::string contextCap = "auto";        // claude: the context at most its agent was started with (Context.hpp)
};

//----------------------------------------------------------------//
/* CLASS */

/* why this backend has no Remote Control (empty: it has) */
_cold _nodiscard std::string remote_unavailable(const cluster::Backend& backend);
/* an open descriptor of a pipe (what an agent handed over is checked for) */
_cold _nodiscard bool is_pipe(const int fd);

/* what a forced stop of an agent did */
struct ForceStop {
    bool agent = false;                             // an agent ran
    bool turn = false;                              // a turn was cut
    std::vector<cluster::ProcessInfo> stopped;      // signaled: the agent and what it started
    std::vector<cluster::ProcessInfo> survivors;    // started by it, detached from it: left running
    std::vector<std::string> asks;                  // the questions of its turn closed (the tool ask)
};

class Session {
    private:
        mutable std::mutex _mutex;
        cluster::Snapshot _data;
        cluster::Launch _launch;
        std::unique_ptr<utils::encapsulation::Process> _process;
        int _in = -1;                       // write end of the stdin of the process
        int _outFd = -1;                    // read ends of its stdout / stderr
        int _errFd = -1;
        std::thread _worker;
        std::atomic<std::thread::id> _workerId{};   // its thread (the reader: never joined by itself)
        std::atomic<int> _running{-1};      // the pid of its process while it runs (-1: none)
        std::recursive_mutex _life;         // one start / stop / take-back at a time: _worker is touched under it, never under _mutex (a reader may wait for _mutex)
        bool _takingBack = false;           // a keep-warm wake-up being taken back (under _mutex): the prompts sent meanwhile wait, kept
        bool _hold = false;                 // a change of its agent waits for the end of the turn (under _mutex): its queue kept for the new agent
        std::int64_t _idleAt = 0;           // when its last turn ended (ms): what claude was given during it may start the next one at once
        std::map<std::string, cluster::Json> _liveAsked;    // the models asked live (set_model) by request id: {model, backend, before...}
        std::vector<cluster::Json> _liveFailed;             // the ones claude refused: {model, backend} (a new agent on them instead)
        bool _retired = false;              // replaced by a new object, or closing (under _mutex): what is sent is refused (Manager::deliver_), its agent never started again
        std::atomic<bool> _stopping{false};
        std::atomic<bool> _busy{false};     // per-turn drivers: a process is running
        std::atomic<std::uint64_t> _version{1};
        std::deque<cluster::Queued> _pending;   // prompts waiting for the end of the running turn (kept here: editable)
        std::string _stderr;                // tail of the error output
        std::string _lastText;              // last assistant text of the turn
        std::string _context;               // given with the next prompt (the !commands run since the last one)
        std::string _note;                  // a change of settings to tell its agent (hidden): with its next prompt, or at a step of its turn
        std::string _noteLine;              // what the transcript shows of it: [agent] change_notes line (full: the note itself)
        std::string _noteShow = "hidden";   // [agent] change_notes: hidden | line | full
        std::string _placeNote;             // its place in the trees changed (session_promote...): told its agent like a change of settings (hidden)
        std::string _placeLine;             // what the transcript shows of it ([agent] change_notes line)
        std::int64_t _made = 0;             // when this object was made (ms): its launch (args, system prompt) is the settings of then
        std::string _delegate = "off";      // [agent] delegate_reminder (the global session): off | prompt | work | both
        std::string _remind;                // a reminder to give its agent at the next step of its turn (hidden)
        int _worked = 0;                    // the global session: the project work it did itself this turn (edits, builds, reads)
        bool _reminded = false;             // its reminder of this turn given (once a turn)
        bool _listNudge = true;             // [agent] list_reminder: no task list in a long turn, a list left as it is, reminded once a turn
        bool _codeNudge = true;             // [agent] code_nudge: the 3rd direct call of xcluster's tools in a turn, code mode reminded once a turn
        int _turnCalls = 0;                 // its tool calls this turn
        std::string _flagsSent;             // the tool states last given its agent (apply_flag_settings): never sent twice
        int _mcpCalls = 0;                  // ... of xcluster's tools, called one by one
        bool _listNudged = false;
        bool _codeNudged = false;
        std::string _heldContext;           // a !command waiting for its choice (given or not)
        bool _interrupted = false;          // an interrupt was asked: the end of the turn is not an error
        bool _turnOver = false;             // its last turn ended (result), nothing of a new one since: never Working again for an answer given now
        bool _cutAfterCompaction = false;   // a queued prompt asked while it compacts: its turn interrupted once it is done
        std::int64_t _interruptAt = 0;      // an interrupt asked during a turn (ms, 0: none): the turn over by _interruptDue, else the session idle again
        std::int64_t _interruptDue = 0;
        bool _interruptAcked = false;       // the agent answered it
        bool _interruptAfterCompaction = false;   // interrupt asked while it compacts: sent once that is over
        std::int64_t _stallSeen = 0;        // the last sign of life a stall was told for (each told once)
        bool _stallRecovered = false;       // a stall recovered since its last normal end: no second one
        bool _deaf = false;                 // it answered nothing: interrupted again, it is stopped (started again by the next prompt)
        bool _killing = false;              // stopped on purpose for that: its end is no failure
        std::atomic<std::int64_t> _forcedAt{0};   // a forced stop under way since (ms): nothing its agent says is read any more
        std::atomic<std::int64_t> _goneAt{0};     // stop(): its agent ended or killed since (ms), its pipes read a moment more at most
        std::string _marker;                // XCLUSTER_AGENT of its agent: what it started, even detached from it
        std::uint64_t _agentStart = 0;      // the start time of that process: never another one that took its pid
        std::int64_t _heard = 0;            // the last line read from its agent (ms), its start before the first one
        bool _timers = false;               // its agent set a wake-up of its own (ScheduleWakeup, CronCreate): never put to sleep
        struct LateWake {                   // the end of a task never seen starting (a Monitor?): claude may start a turn by itself; if not, woken
            cluster::Queued prompt;
            std::int64_t due = 0;
            std::int64_t turns = 0;
        };
        std::vector<LateWake> _lateWakes;
        bool _turnAsked = false;            // a prompt of the global session or of a task in the turn running (its end owes the callback)
        bool _prompted = false;             // a prompt was written since the last end of turn (else the next one is a wake-up of the agent)
        cluster::Queued _lastPrompt;        // last prompt sent (rewind: back in the prompt with its images)
        std::int64_t _contextAsked = 0;     // the last get_context_usage asked (ms), -1: refused by this claude (never again)
        std::string _transcript;            // claude: its transcript (~/.claude/projects/<folder>/<claudeId>.jsonl), found once
        std::string _transcriptOf;          // the claudeId it is the transcript of
        std::uintmax_t _transcriptRead = 0; // how far it was read (the prompts given during a turn that claude took)
        int _giveDelay = -1;                // [sessions] queue_given: the age a queued prompt is given to claude at (ms), -1: at the end of the turn
        std::string _giveMode = "auto";     // [sessions] queue_given: auto | one | step (how many are given at a step)
        bool _protectQueue = true;          // [sessions] queue_protect: only the user's own queued prompts come back to the prompt line
        bool _turnDispatched = false;       // the running turn was started by a prompt of xcluster (else by claude itself)
        std::set<std::string> _sent;        // uuids of the prompts written here (their replay is not shown twice)
        std::uintmax_t _memBytes = 1 << 20; // the entries in memory within this size, at most _memEntries of them (0: no count)
        std::size_t _memEntries = 0;
        std::int64_t _keepUntil = 0;        // older entries loaded on demand: kept until then (unix seconds), the budget raised to _keptBytes
        std::uintmax_t _keptBytes = 0;
        std::map<std::string, cluster::Json> _inputs;   // the input of the tools running (by tool_use id): a command stopped
        std::string _approved;              // a command the user allowed after the safety check stopped it: allowed when asked again
        std::string _modeBack;              // the mode it is run out of (auto: never asks), put back after
        std::int64_t _restoreAfter = 0;     // that mode put back once the turns reach this count
        int _noVerdict = 0;                 // the auto mode classifier without a verdict, in a row
        cluster::Usage _turn;               // finished messages of the running turn
        cluster::Usage _live;               // message being streamed
        std::size_t _liveFrom = 0;          // characters streamed in the turn when the API told its tokens last: the output after them guessed
        std::int64_t _liveThinking = 0;     // tokens of its thinking guessed by claude (its text not sent)
        std::map<std::string, std::pair<std::string, cluster::Usage>> _agentRequests; // running turn: model, usage by sub-agent message
        std::map<std::string, std::string> _agentParents;           // a call made by a sub-agent -> the call of that agent (its tree)
        std::int64_t _addedChars = 0;       // characters put in the context since the last request (the prompt, the results of the tools)
        std::int64_t _contextReal = 0;      // the context the API told last (the base of the guess)
        bool _interruptNote = false;        // its turn cut by the user (Ctrl+C, a message sent): the next prompt says it was no refusal
        bool _compactFresh = false;         // just compacted: the next context answer sets its fill (not the next turn)
        double _costBase = 0.0;             // cost before the current process (claude resets its total)
        std::filesystem::path _codexRollout; // the rollout file of its Codex thread, once found
        double _processCost = 0.0;          // last total_cost_usd of the current process
        double _baseline = 0.0;             // its part spent before the process (a resume may bring it back), < 0: not yet known
        double _told = 0.0;                 // last total_cost_usd told for the conversation _toldOf (kept with the session)
        std::string _toldOf;
        cluster::Usage _codexTold;          // codex: the total of the thread _codexToldOf at its last turn, as it tells it (kept with the session)
        std::string _codexToldOf;
        double _toldBefore = 0.0;           // the one of the conversation the current process resumes
        std::ofstream _log;
        std::string _outBuffer;             // what its reader has of a line not ended yet (stdout, stderr): handed over with its pipes
        std::string _errBuffer;
        std::atomic<bool> _detach{false};   // its reader asked to stop, its agent and pipes left as they are (an update)
        cluster::Json _handed;              // the agent of the version before (Manager::hand_): taken by start() instead of a new one

        // ---------- Pre-Function -------- //
        _cold _nodiscard bool adopt_(void);     // that agent taken back (false: none, or gone: started as usual)
        _cold void startReader_(void);          // the worker of a claude agent
        _cold _nodiscard std::vector<std::string> args_(const std::string& prompt, const std::vector<std::string>& images = {}) const;
        _cold void spawn_(const std::vector<std::string>& args, const bool input);   // starts the process (env -C ...)
        _cold void read_(void);             // loop of the worker: lines of stdout / stderr until the end
        _cold void runTurns_(void);         // worker of the per-turn drivers
        _cold void finished_(int code);     // the process ended
        _cold void tell_(const std::vector<cluster::Event>& events);   // the listener told (what it throws stays here)
        _cold void write_(const cluster::Json& message);
        _cold void line_(const std::string& line);
        _cold void claude_(const cluster::Json& event);    // claude & qwen stream-json
        _cold void opencode_(const cluster::Json& event);
        _cold void codex_(const cluster::Json& event);
        _cold void codexRollout_(void);                 // the context, window and plan limits of a Codex thread
        _cold _nodiscard std::optional<cluster::CodexReport> codexReport_(void);  // what its rollout tells now
        _cold void entry_(const cluster::EntryKind kind, const std::string& text, const std::string& tool = "", const std::string& origin = "");
        _cold void noteGiven_(void);    // the note handed to its agent: shown as [agent] change_notes says, then cleared (the lock held)
        _cold void placeGiven_(void);   // the note of its place handed to its agent (the lock held)
        _cold bool hidden_(const std::string& text);    // a message of the user claude takes at its next step, its replay never shown (the lock held)
        _cold void delegateWork_(const std::string& name, const cluster::Json& input); // the global session working on a project itself: reminded once a turn
        _cold void nudge_(const std::string& name); // a tool call counted: its task list (P3) and code mode (P4) reminded once a turn
        _cold void tool_(const std::string& id, const std::string& name, const cluster::Json& input);
        _cold void giveQueued_(void);   // giveQueued, the lock held
        _cold void taken_(void);        // the prompts given during the turn that claude took (its transcript): out of the queue, the lock held
        _cold void askContext_(std::int64_t every); // its context by part asked to claude (get_context_usage) if not asked for that long (ms), the lock held
        _cold cluster::SubAgent& agent_(const std::string& toolUseId, const std::string& taskId);  // the sub-agent of this call / task (made when new)
        _cold void agentTask_(const std::string& subtype, const cluster::Json& event);       // task_started / progress / updated / notification
        _cold void agentMessage_(const cluster::Json& event);                                 // what a sub-agent says and does
        _cold void agentUsage_(const cluster::Json& message, const std::string& model);       // one of its requests: in the running cost
        _cold void clearRunning_(void);                                                      // what only the running turn keeps: dropped
        _cold void picture_(const std::string& id, const cluster::Json& block, const bool error); // a picture in a tool result (or made by its command): kept on the call
        _cold void turnDone_(const std::string& text, const bool error);
        _cold void dispatch_(const cluster::Queued& prompt);  // claude: written now, recorded once written (lock held)
        _cold void dispatchNext_(void);                         // the next queued one, out of the queue once written (lock held)
        _cold _nodiscard bool up_(void);                        // its agent running, started when it is not; false: retired
        _cold bool give_(cluster::Queued prompt);               // written or queued; false: retired, nothing taken
        _cold _nodiscard bool down_(void) const;                // its agent not running: started again by what needs it
        _cold void queue_(void);                                // snapshot of the queue
        _cold void emit_(const cluster::Event::Kind kind, const std::string& text = "", const bool error = false, const bool interrupted = false, const bool spontaneous = false);
        _cold void agentEnded_(cluster::SubAgent& agent, const std::string& status, const bool unseen); // (locked) a task of claude over, the first time: said, told
        _cold _nodiscard bool wakeLast_(void) const;       // (locked) nothing but a keep-warm wake-up over: it can be taken back
        _cold void cutTurn_(void);                         // (locked) the running turn interrupted for the next queued prompt
        _cold void compacted_(void);                       // (locked) a compaction over: what waited for it goes out
        _cold void noteTaken_(void);                        // its turn was not cut after all: the interrupt note taken back
        _cold void unblock_(void);                         // (locked) nothing left waiting on the user: its turn goes on, idle when it is over already
        _cold void idle_(void);                            // (locked) no turn runs: idle, its queue sent
        _cold void trim_(void);                            // (locked) the entries in memory within the budget: the oldest ones dropped, counted in older
        _cold void log_(const cluster::Entry& entry, const std::string& text); // (locked) a line of its log, not flushed
        _cold void logDisplay_(const std::string& text);   // (locked) the newest entry, a display: logged whole, its bytes then left in the log

        // ------------ Function ---------- //
        _nodiscard inline bool held_(void) const {return this->_hold || this->_data.spec.halted;}; // (locked) its queue not to be sent: a change of its agent waits, or the user stopped it
        _cold inline void touch_(void)           {++this->_version;};

    public:
        // ---------- Pre-Function -------- //
        _cold void start(void);
        _cold void startParked(void); // restored: its agent started with its first prompt, unless something needs it now
        _cold bool sleepIdle(const std::int64_t idleMs); // idle longer and nothing waiting on its agent: the agent ended
        _cold _nodiscard bool handable(void) const;          // a claude agent running: an update hands it over, never waits for it
        _cold _nodiscard cluster::Json detach(void);         // (update) its reader stopped, what it is at returned; never destroyed after (empty: not handed)
        _cold void hand(const cluster::Json& kept);          // what detach() gave, before start()
        _cold void restart(void);                           // its reader done (process ended): started again
        _cold void interruptExpired(void);                  // an interrupt the agent ended no turn for: the session idle again, told why
        _cold _nodiscard std::optional<cluster::Stall> stalled(const std::int64_t limit); // prompts wait, no sign of life for limit ms: why (each once)
        _cold void stallSaid(const std::string& text, const bool recovered);                 // what was done about it, in the transcript
        _cold void unstall(const std::string& note);        // nothing heard from the provider: its turn interrupted, the queue goes on
        _cold _nodiscard bool send(const std::string& text, const std::vector<std::string>& images = {}, const std::string& origin = {}); // images: [Image #N] of the text; false: retired, not taken (Manager::deliver_)
        _cold bool wake(void);                              // a keep-warm wake-up (a turn running keeps the cache: nothing); false: retired
        _cold void scrub(void);                             // a wipe: every text it holds overwritten with zeros, then freed
        _cold void retire(const bool on);                   // on: replaced or closing, what is sent from now on refused (off: not replaced after all). Before its stop, then what it holds is read
        _cold void answer(const std::string& requestId, const std::string& behavior, const std::string& message = ""); // allow | always | deny (its message to the agent)
        _cold void answerQuestions(const std::string& requestId, const cluster::Json& answers); // AskUserQuestion: {question: answer}
        _cold void showcasePermission(const cluster::Permission& permission); // the showcase: a permission / question answered here, never sent
        _cold void toolQuestion(const cluster::Permission& permission);       // a question of its agent through the MCP tool ask: shown, told, answered by the core
        _cold void updateQuestion(const cluster::Permission& permission); // a question of the tool ask rewritten by its agent: the same request, its new questions
        _cold void dropQuestion(const std::string& requestId);                // that call cancelled: its popup closed, nothing sent to the agent
        _cold void questionAside(void);                                       // that call returned, its question still open (told, on hold): its turn goes on
        // put on later: out of the way, kept in the pending list; a request of its agent is answered no with that message (a question
        // takes the id given, a tool request then runs again when allowed); false: no such request, or already there
        _cold bool putLater(const std::string& requestId, const std::string& message, const std::string& newId = {});
        _cold void showLater(const std::string& requestId = {});             // pending ones asked again: one, or all (empty)
        _cold void showcaseState(const cluster::State state);
        _cold void limitLog(const std::uintmax_t maxBytes);                    // its transcript kept within maxBytes (its oldest entries dropped)                 // the showcase: its state shown (its icon, the titles)
        _cold void setMode(const std::string& mode);
        _cold bool interrupt(void);                                           // true: its agent takes no interrupt, only a forced stop ends it
        _cold _nodiscard cluster::ForceStop forceStop(const std::set<int>& keep, const bool hold); // its agent and what it started ended, never waiting for it; hold: its queue kept
        _cold void keep(const cluster::Queued& prompt);                       // queued again without starting anything (restored, the session stopped by the user)
        _cold bool park(const std::string& requestId, const std::string& message); // its question put on hold (an update): answered no with why, its turn stopped
        _cold void sendNext(const int at = 0);                             // the next queued prompt (at > 0: that one) now: the turn interrupted, it sent
        _cold void protectQueue(const bool on);                            // [sessions] queue_protect
        _cold void lateWakes(void);                                        // each second: the ends of tasks no turn took after a moment
        _cold void stopAgent(const std::string& task);                     // one of its sub-agents stopped (its task id or its Agent call id)
        _cold void nudges(const bool list, const bool code);   // [agent] list_reminder, code_nudge
        _cold void applyFlags(const cluster::Json& flags);    // the tool states of the manager given its claude agent live (apply_flag_settings), when they changed
        _cold void giveQueued(const int delayMs, const std::string& mode, const std::string& delegate = "off"); // a tool of a claude turn running: the prompts queued for delayMs given to it (its next step: all of
                                                                           // them, one, or auto); < 0: never; the ones it took out of the queue
        _cold _nodiscard std::optional<cluster::Queued> unqueue(void);   // the last queued prompt, removed (to edit it)
        _cold _nodiscard bool withdraw(const std::string& mark);         // the queued prompts naming it, not given to the agent yet, taken back (true: any)
        // A change of settings told to its agent (replaces the one not given yet; empty: none): with its next prompt, or at the next step of
        // a claude turn running (a tool running); line: what the transcript shows (show: hidden | line | full)
        _cold void setNote(const std::string& text, const std::string& line, const std::string& show);
        _cold _nodiscard bool notePending(void) const;
        _cold void stop(void);
        _cold void rename(const std::string& name);
        _cold void describe(const std::string& text, const bool given);     // its short description (written by xcluster: not over one given)
        _cold _nodiscard std::vector<cluster::Queued> unfinished(void) const;  // the queued prompts its agent never had (a restart: given to the new one); never one it handled
        _cold _nodiscard bool busy(void) const;    // a turn runs, a permission waits, or its last turn just ended (a change of its agent waits)
        _cold void hold(const bool on);            // its queue kept (not given) until its agent is replaced; off: given again
        // claude on another model without a new agent (control request set_model, from its next request): false when it can't be asked
        _cold bool liveModel(const std::string& model, const std::string& specModel, const std::string& backend);
        _cold _nodiscard std::vector<cluster::Json> liveFailed(void);   // the models claude refused live, taken: {model, backend}
        _cold _nodiscard std::vector<cluster::Queued> waiting(void);           // the queued prompts (given during the turn and not taken yet, or not given): saved, a quit keeps them
        _cold void setPin(const cluster::Json& pin);   // the pinned item of its view (null: none), kept with the session
        _cold void label(const std::string& category, const std::vector<std::string>& tags);  // its category and tags (kept by /clear, the trash, a restore)
        _cold std::int64_t countTurn(void);                                // a turn finished: its count
        _cold void warn(const std::string& text);                           // a problem of its interfaces, shown a minute on it
        _cold void taskTool_(const cluster::Json& tool, const std::string& result); // its todo list from TaskCreate / TaskList
        _cold void setModeExtern(const std::string& mode);                  // the mode of its requests on files outside its folder (saved with it)
        _cold void addContext(const std::string& text);                     // given to the agent with its next prompt (a !command and its output)
        _cold void holdContext(const std::string& text);                    // kept until shareContext() (the choice asked); a new one replaces it
        _cold bool shareContext(const bool give);                           // the one held given (or dropped); false: none held
        _cold void setClaudeId(const std::string& id);     // the conversation goes on under this id
        _cold void mark(const std::string& text);          // a line of the system in its transcript (and its log)
        _cold void append(const std::vector<cluster::Entry>& entries); // a transcript from elsewhere, shown and logged
        _cold void updateDisplay(const std::string& displayId, const std::string& text);
        void step_(const std::string& name);    // the turn goes to this step (under the lock)
        void turnStart_(void);                  // its steps from zero
        void seenModel_(const std::string& model);  // the model a request is answered by: shown, and the turn so far priced at the one before
        void estimate_(void);                   // the context and the tokens of the turn guessed while it streams (under the lock)
        void real_(void);                       // the API told the real ones: the guess dropped
        void noVerdict_(const std::string& tool);   // the auto mode classifier answered nothing for this tool (under the lock)  // a display replaced (its log written again)
        _cold void remoteControl(const bool on, const std::string& name); // claude: Remote Control of this session (claude.ai)
        _cold bool setView(const std::set<std::string>& panels, const bool pinFolded);  // the view of its kind (its panels, its pin folded): changed or not
        _cold void setKeepWarm(const bool on);
        _cold void setContext(const std::string& size);                    // its own context at most ("": the settings)
        _cold void setReport(const std::string& rule, const std::string& jobs); // what of it reaches who started it ("": the settings)
        _cold void setPlace(const std::string& kind, const std::string& parent); // its place in the trees (Tree.hpp)
        _cold void tellPlace(const std::string& text, const std::string& line, const std::string& show); // told with its next prompt or at a step (hidden; added to the ones not given yet)
        _cold _nodiscard bool placePending(void) const;
        _cold void loadHistory(void);                      // the last entries of the log within the memory budget (restored session)
        _cold std::size_t loadOlder(const std::size_t count);  // up to count entries of the log before the first one in memory: loaded again (returns how many)
        _cold void limitMemory(const std::uintmax_t bytes, const std::size_t entries); // the memory budget of its entries (the settings of the moment)
        _cold _nodiscard std::uintmax_t memoryUsed(void) const; // the size of its entries in memory
        _cold void trimTo(const std::uintmax_t bytes);     // its oldest entries in memory dropped down to this size (the global budget)
        _cold _nodiscard bool takeBackWake(void); // the last prompt still a keep-warm wake-up, nothing else going on: taken back (false: left as it is; its background running: never stopped for a wake-up)
        _cold _nodiscard cluster::Queued rewind(const int back = 1, std::vector<std::string>* dropped = nullptr, const bool byUser = true); // claude: the last `back` prompts removed from the conversation, the oldest of them returned (dropped: the prompts after it; byUser: a take-back of the user, what was removed kept in rewind/; false: a keep-warm wake-up)
        _nodiscard cluster::Snapshot snapshot(void) const;
        _nodiscard cluster::Snapshot snapshotLight(void) const; // without its entries (never copied): its name, labels, state, metrics
        _nodiscard bool holds(void) const;                      // a request waiting
        // for a front-end that holds these entries (their hashes): only the ones it lacks; now: the hashes of all of them
        _nodiscard cluster::Snapshot snapshotSince(const std::vector<std::uint64_t>& held, std::vector<std::uint64_t>& now, cluster::Delta& delta) const;
        _nodiscard cluster::SessionSpec spec(void) const;
        _nodiscard cluster::State state(void) const;
        _nodiscard std::tuple<cluster::State, std::size_t, bool> brief(void) const; // state, permissions waiting, one of them a safety check

        // ---------- Function -------- //
        _cold _nodiscard inline std::string contextCap(void) const {return this->_launch.contextCap;}; // the one its agent runs with, never changed once it runs
        _nodiscard inline int agentPid(void) const                 {return this->_running.load();};
        _nodiscard inline std::uint64_t version(void) const        {return this->_version;};
        _nodiscard inline bool persistent(void) const              {return this->_launch.backend.provider.driver == "claude";};   // claude driver: one process for the whole session
        _nodiscard inline const std::string& id(void) const        {return this->_launch.spec.id;};
        _nodiscard inline std::int64_t madeAt(void) const          {return this->_made;};                 // when this object was made (its launch: the settings of then)

        // ------------ Operator ---------- //
        Session& operator=(const Session&) = delete;

        // ---------- Constructor -------- //
        _cold Session(cluster::Launch launch);
        Session(const Session&) = delete;

        // ----------- Destructor --------- //
        _cold ~Session();
};

} // namespace end

#endif /* CLUSTER_SESSION_H */
