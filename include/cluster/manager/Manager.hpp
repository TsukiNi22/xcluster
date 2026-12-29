/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Manager.hpp

File Description:
##  Every session of the cluster: spawn / close / trash / restore,
##  the global session (MCP, Remote Control), permissions, budget,
##  notifications, task queue, persistence, search & export
\**************************************************************/

#ifndef CLUSTER_MANAGER_H
    #define CLUSTER_MANAGER_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>                    // _cold, _nodiscard
    #include "cluster/manager/Report.hpp"             // cluster::report_rank
    #include "cluster/voice/VoiceLogic.hpp"       // cluster::Front
    #include "../session/PromptStash.hpp"         // cluster::StashAdd
    #include "../session/ChangeCost.hpp"          // cluster::ChangeCost
    #include "../tools/ToolManager.hpp"           // cluster::ToolsView
    #include "../session/Taxonomy.hpp"            // cluster::Taxonomy
    #include "../desktop/Machine.hpp"             // cluster::MachineProgress
    #include "../session/Session.hpp"             // cluster::Session, cluster::Event
    #include "../voice/Translate.hpp"             // cluster::Translator
    #include "sync/Delta.hpp"                     // cluster::SyncMemo
    #include "../tools/CodeMode.hpp"              // cluster::CodeMode
    #include "../config/Config.hpp"               // cluster::Config
    #include "../agent/Improve.hpp"               // cluster::Improver
    #include "../desktop/Icons.hpp"               // cluster::Notification, cluster::AppFace
    #include "../agent/Helper.hpp"                // cluster::Helper
    #include "../session/Tree.hpp"                // cluster::Forest
    #include "../usage/Usage.hpp"                 // cluster::Transcripts
    #include "../usage/Shares.hpp"                // cluster::ShareWindow
    #include "../ask/Asking.hpp"                  // cluster::Asking
    #include "../base/Types.hpp"                  // cluster::Snapshot, cluster::Task
    #include "../agent/Auth.hpp"                  // cluster::Auth
    #include <condition_variable>                 // std::condition_variable
    #include <functional>                         // std::function
    #include <optional>                           // std::optional
    #include <memory>                             // std::shared_ptr
    #include <atomic>                             // std::atomic
    #include <string>                             // std::string
    #include <vector>                             // std::vector
    #include <array>                              // std::array
    #include <mutex>                              // std::mutex
    #include <deque>                              // std::deque
    #include <set>                                // std::set
    #include <map>                                // std::map

    //----------------------------------------------------------------//
    /* DEFINE */

    #define GLOBAL_ID "g" // id of the global session
    #define TASKS_ID "tasks" // the Tasks session of the interfaces (its todo lists, the task queue, the schedules): not a session

namespace cluster { // namespace start
class Web;
class Voice;
struct ReplicaState;                // Manager-Replica.cpp: this process an interface of another one (its core)
class Orchestrator;                // Orchestrator.hpp: the heavy jobs of the sessions queued and limited
struct Job;                        // Orchestrator.hpp: one of them
//----------------------------------------------------------------//
/* STRUCT */

struct UpgradeOffer {               // a newer xcluster installed over the running one
    std::string version;            // empty: none (or ignored); the newest installed (one may come while an update waits)
    bool started = false;           // Update chosen: the turns running end first
    bool upgrading = false;         // the core about to run the new binary (the interfaces follow it)
    std::string target;             // started: the version it switches to (a newer one offered meanwhile: Update moves it there)
    std::string waiting;            // started: what it waits for (the turns running, a permission)
    std::string jump;               // patch | minor | major (from the running version)
    std::vector<std::string> notes; // what it brings: "fix 1.4.103 the smooth update...", the newest first
};

// The release notes embedded in this binary (the commits of xcluster): "kind version text" of the versions after `since`, the newest first
_cold _nodiscard std::vector<std::string> release_notes(const std::string& since);

struct ShellJob {                   // a !command running or done (the background shells: /shells, /kill)
    std::string id;                 // b1, b2...
    std::string session;
    std::string command;
    std::string cwd;
    std::int64_t started = 0;
    std::int64_t ended = 0;
    std::atomic<int> pid{0};        // its process group
    std::atomic<bool> done{false};
    bool background = false;        // given up by its waiter: its end is told in the conversation
    std::atomic<bool> killed{false};
    int code = -1;
    std::string output;
};

struct Link {                       // an interface and its core
    bool lost = false;              // not reached: reconnecting
    bool upgrading = false;         // lost because the core is being updated: this interface follows it
    int tries = 0;
    std::int64_t since = 0;         // unix ms
    std::int64_t next = 0;          // unix ms of the next try
};

struct SpawnRequest {
    std::string cwd;
    std::string name;
    std::string backend;        // empty: config / profile
    std::string mode;           // empty: config / profile
    std::string profile;
    std::string prompt;         // first prompt (optional)
    std::string effort;         // empty: config
    bool cheap = false;         // a session of xcluster itself (Stats, showcase): the cheapest model and the lowest thinking
    std::string resume{};       // the id of a conversation of the agent to go on with (claude --resume...)
    bool fork = false;          // claude: resumed as a copy (--fork-session), the original untouched
    std::vector<cluster::Entry> history{};  // its transcript so far, shown in the session
    std::string note{};         // a line of the system after it (where it comes from)
    bool reply = false;         // its first prompt's answer (and the later wake-up turns) sent back to the global session
    bool oneShot = false;       // a session for one task: closed to the trash once its answer is relayed (sessions.archive_one_shot)
    std::string origin{};       // of its first prompt: mcp | task | schedule (empty: the user)
    std::string context{};      // its context at most (100k..1M, auto), empty: [sessions] context
    std::string lead{};         // a sub-global: the category it leads (its category too)
    std::string role{};         // its role in a team of providers (a badge; review: never reviewed itself)
    std::string kind{};         // its place in the trees (Tree.hpp): global | sub-global | sub-session | annex; empty: a lead a sub-global, a parent a sub-session, else an annex
    std::string parent{};       // the session it is under: the one that spawned it (a sub-session's own: its parent's); empty: none
    bool scratch = false;       // a neutral session: no folder given, a new one of its own (<data dir>/scratch/<id>, kept when it closes)
    std::vector<std::string> connectors{}; // the claude.ai connectors it may use ("*": all); a sub-session has none else ([agent] sub_connectors)
    bool oneTask = false;       // asked for one task (one_shot), whether archived or not: its context at most is the one of the one-shots
    std::string report{};       // what of it reaches the one that starts it (session | all | end | none), empty: [agent] report_rule
};

struct TreeSplitPart {
    std::string name;
    std::string prompt;         // its brief: the part of the work it takes, what to read (no fork of the conversation)
    std::string cwd{};          // empty: the folder of the session split
    std::string backend{};      // empty: the one of the session split
};

struct TreeChange {
    std::string id;                         // the session changed
    std::string action;                     // promote | demote | reparent | split
    std::string kind{};                     // reparent: its kind there (empty: kept when it fits)
    std::string parent{};                   // reparent: its new parent
    std::string children = "reattach";      // demote: its children reattached to its parent | close (closed with it)
    std::vector<cluster::TreeSplitPart> parts{}; // split: the sessions made under it
    std::string by{};                       // who asked (empty: the user)
};

struct Notice {
    std::int64_t time = 0;
    std::string session;
    std::string text;
    bool error = false;
};

struct Hit {
    std::string session;
    std::string name;
    std::int64_t time = 0;
    std::string text;
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold bool start_core(const std::vector<std::string>& args = {});   // the core in a process of its own (its options), false not started
// asked to be kept warm (its prompt cache never let expire): [sessions] keep_warm = all, chosen and the session marked, background and it waits on its background
// (shells / agents running, a long compilation)
_nodiscard inline bool keep_warm_asked(const cluster::Config& c, const cluster::Snapshot& s) {return c.keepWarm == "all" || (c.keepWarm == "chosen" && s.spec.keepWarm) || (c.keepWarm == "background" && cluster::background_busy(s));};
// really kept warm now: asked, and keep_warm_hours not over since its last real use (what the lists mark with ♨)
_nodiscard bool keep_warm_on(const cluster::Config& c, const cluster::Snapshot& s);
// the cache a turn wrote, from its usage: 60 (ephemeral_1h tokens), 5 (ephemeral_5m tokens), 0 (none written, or not told by the backend)
_nodiscard int cache_ttl_seen(const cluster::Json& usage);
// the seconds a session's prompt cache lives: keep_warm_ttl, auto -> the one its turns write (5 until seen); XCLUSTER_KEEP_WARM_SECONDS for the tests
_nodiscard std::int64_t cache_ttl(const cluster::Config& c, const cluster::Snapshot& s);
// its wake-up, its cache written `last`: -1 not yet, 0 now (in the last margin seconds), 1 missed (expired: left to cool)
_nodiscard int keep_warm_due(const std::int64_t ttl, const std::int64_t margin, const std::int64_t last, const std::int64_t now);
// the prompt cache of a session: seconds left before it expires (cache_ttl after its last turn; <= 0: expired that long ago),
// none before its first turn
_nodiscard std::optional<std::int64_t> cache_left(const cluster::Config& c, const cluster::Snapshot& s);
_nodiscard std::string cache_text(const cluster::Config& c, const cluster::Snapshot& s); // "3:42 left", "in use", "expired 12 min ago", "-"

struct AutonomeWindow {             // the window of the autonomous mode as typed: every night (from, to, nights), a span, until HH:MM, none
    std::string from;
    std::string to;
    int nights = 0;
    std::int64_t until = 0;
    std::int64_t minutes = 0;
};

_cold _nodiscard std::optional<cluster::AutonomeWindow> autonome_window(const std::string& text); // nullopt: not a window

//----------------------------------------------------------------//
/* CLASS */

class Manager {
    private:
        cluster::Config& _config;                       // the first object of the settings: read by config() (the version of the moment)
        cluster::Auth _auth;
        mutable std::mutex _mutex;
        std::map<std::string, std::shared_ptr<cluster::Session>> _sessions;
        std::map<std::string, std::vector<cluster::Queued>> _replacing;     // the sessions being replaced by a new object (a model, a folder, /clear): the prompts sent meanwhile, given to it
        std::condition_variable _replaced;              // (with _mutex) one replacement of a session at a time
        std::vector<std::string> _order;                // sub-sessions, in creation order
        std::vector<cluster::SessionSpec> _trash;
        std::vector<cluster::SessionSpec> _previous;    // sessions of the previous run (restore prompt)
        std::string _focus;                             // the session the interfaces are asked to show
        std::optional<cluster::MachineProgress> _scan;  // the last map of this computer (its progress)
        std::int64_t _scanEnd = 0;                      // ms of its end (0: running)
        std::atomic<std::int64_t> _globalEnsured{0};    // the last time the tick started the missing global session
        std::atomic<bool> _globalRetrying{false};       // a loop starts the global session again until it runs
        std::atomic<bool> _globalStarting{false};       // startGlobal runs: never two (only one gets its saved conversation)
        std::atomic<bool> _startDecided{false};         // startGlobal called once: no question of the previous run, or answered. Before it the tick starts nothing
        std::int64_t _globalRestart = 0;                // last time the global session was started again (its process ended)
        std::atomic<bool> _closing{false};              // xcluster quits: the agents ending are not an error
        std::mutex _olderMutex;                         // guards _olderBusy
        std::set<std::string> _olderBusy;               // sessions whose older entries are being read
        std::map<std::string, int> _replies;            // sessions whose next turn ends are sent back to the global session
        std::set<std::string> _oneShot;                 // sessions to close once their answer is relayed (untouched by the user since)
        std::set<std::pair<std::string, std::string>> _written; // (from, to): a session wrote to another one, its answer not sent yet (session_policy)
        cluster::Json _handoff;                         // handoff.json read once at the start: the turns / queued prompts not given back yet
        bool _handoffRead = false;
        cluster::Json _handed;                          // (under _mutex) the agents of the version before not taken back yet (handover.json), by session
        std::int64_t _handedAt = 0;
        std::map<std::string, std::set<std::string>> _followed; // session -> who asked it (the global session, a sub-session's task): its wake-up turns come back to them too
        struct Relay {                                  // an answer for the global session not sent yet
            std::string text;
            std::string id;                             // the session it is from
            bool finished = false;                      // a one-shot session closed after it
            std::int64_t at = 0;                        // when it came (ms)
        };
        std::vector<Relay> _relays;                     // sent together once the first is [agent] relay_batch seconds old (one turn of the global for several)
        struct Kept {                                   // the last turn of a session that was not told, or that left a background running
            std::string text;
            std::int64_t at = 0;                        // when it came (ms)
            bool awaiting = false;                      // its background ran: watched, told once when it ends without waking the session
            std::int64_t idleSince = 0;                 // ms it was first seen idle with nothing running (0: busy)
        };
        std::map<std::string, Kept> _kept;              // by session (kept in the state)
        std::map<std::string, std::map<std::string, unsigned>> _subscribed; // session -> who subscribed to it: its REPORT_* mask (kept in the state)
        std::set<std::string> _reportNext;              // sessions that asked to send up the next turn their background wakes them for
        std::set<std::string> _blockedTold;             // permission requests already told to who follows their session
        std::set<std::string> _mayAnswer;               // "<receiver>/<session>/<request id>": the requests a sub-global was given to decide
        std::int64_t _keptChecked = 0;                  // the last look at the awaited backgrounds (ms)
        bool _globalNew = false;                        // the global session starts a new conversation (marked in its transcript)
        std::atomic<std::uint64_t> _focusVersion{0};
        std::atomic<std::uint64_t> _raiseVersion{0};    // a notification clicked: the interface to the front
        std::string _active = "g";                      // the session they show (_activeMutex: every thread reads it)
        mutable std::mutex _activeMutex;
        std::vector<cluster::Task> _tasks;
        std::vector<cluster::Group> _groups;            // the requests of the global session on several sessions (this run)
        int _nextGroup = 1;
        std::vector<cluster::Schedule> _schedules;      // things to do at a time (kept in the state)
        std::thread _bgThread;                          // the checks of the tasks' events and the schedules due (commands, git): off the tick
        std::atomic<bool> _bgBusy{false};
        std::int64_t _bgPoll = 0;                       // the last pass over the events of the tasks
        int _nextSchedule = 1;
        std::deque<cluster::Notice> _notices;
        std::map<std::string, std::string> _ui;         // layout / style chosen live (state.json)
        cluster::KindViews _views;                      // the view preferences of each kind of session (state.json views; under _mutex)
        cluster::Taxonomy _taxonomy;                    // the forest of the categories / tags (taxonomy.json)
        int _next = 1;
        int _nextTask = 1;
        std::atomic<std::uint64_t> _version{1};
        mutable std::mutex _versionMutex;          // version(): its sessions as last seen, the number given for them (only grows)
        mutable std::uint64_t _versionSeen = 0;
        mutable std::uint64_t _versionGiven = 0;
        mutable std::mutex _progressMutex;        // the long operation shown (its popup)
        std::vector<cluster::Progress> _progresses; // the long operations (the oldest first), their results kept 1.5 s
        std::uint64_t _progressNext = 1;
        std::deque<std::pair<cluster::Failure, std::function<void(void)>>> _failures; // failed, their retry (under _progressMutex)
        std::map<std::string, std::function<void(void)>> _failureOther;              // their third choice, by id (under _progressMutex)
        std::uint64_t _failureNext = 1;
        std::set<std::string> _failureGone;        // the ones of the core answered here (until its next sync)
        std::atomic<int> _faceKey{-1};             // the face of the app last seen by the tick (its change: a new version)
        std::atomic<bool> _pluginsBusy{false};     // plugins of repositories: listed / installed by a thread
        std::map<std::string, std::shared_ptr<cluster::ShellJob>> _jobs;   // the !commands (the last 30)
        std::mutex _jobMutex;
        std::condition_variable _jobEnded;
        int _jobN = 0;
        cluster::Json _accountsProviders;          // the state of the providers (a keyring read starts a process: read in a thread, kept)
        std::int64_t _accountsAt = 0;
        std::string _accountsStamp;                // what the last reading depended on (Auth::stamp)
        std::int64_t _accountsForced = 0;          // the last reading asked by hand
        std::atomic<bool> _accountsBusy{false};
        std::map<std::string, std::function<void(const std::string&)>> _coreAsks;   // the questions of the core waiting for their answer
        std::map<std::string, std::function<void(const cluster::Json&)>> _coreForms;   // askForm: by request id (_mutex)
        mutable std::atomic<std::int64_t> _phoneAt{0};   // the last time a device read the notices (a phone there)
        std::atomic<int> _coreAskN{0};
        struct ToolAsk {                           // a question of an agent through the MCP tool ask (no limit of 4): waited for by its call
            std::string session;
            cluster::Json questions;               // as asked (the same ones asked again: the earlier call is dead)
            bool done = false;
            bool declined = false;
            cluster::Json answers = cluster::Json::object();
            bool restored = false;                 // kept over a restart of the core (its call died with the agent): answered, its answers sent as a prompt
            std::string told;                      // what the user wrote to the session about them (Alt+R): its call returns it, the popup stays
            cluster::Json toldAnswers = cluster::Json::object(); // the answers given when it was told
            std::int64_t polled = 0;               // the last wait of a call (ms): one waits for it (a call of the agent alive)
            bool parked = false;                   // put on hold by an update: its call returns that (once), the popup stays, answered later by a prompt
            bool cancelled = false;                // what the user told it, read then cancelled: its rewrite dropped (until its turn ends)
            bool later = false;                    // put on later by the user: its answers come as a prompt
            bool laterDue = false;                 // the call waiting is told so (once)
            cluster::Json given = cluster::Json::object(); // the answers given when it was put on later
        };
        std::map<std::string, ToolAsk> _toolAsks; // by request id (under _toolAskMutex)
        cluster::Json _asksKept = cluster::Json::array(); // the questions of the last run (asks.json) not open again yet: their session not running (under _toolAskMutex)
        bool _asksRead = false;
        std::string _asksWritten;                  // asks.json as last written (written again when it changes)
        std::int64_t _asksSince = 0;               // when they were read: a session never back in 10 min drops its own
        std::mutex _toolAskMutex;
        std::condition_variable _toolAskDone;
        bool _upgradeShowcase = false;             // the Debug page's pretend update: its popup, nothing installed / stopped
        std::string _upgradeVersion;               // a newer binary installed (offered), its version ignored, the binary seen
        std::string _upgradeTarget;                // the version an update started switches to
        std::string _upgradeWaiting;               // what it waits for (shown while it waits)
        std::string _upgradeJump;                  // patch | minor | major
        std::vector<std::string> _upgradeNotes;    // what the offered version brings (read from its binary)
        std::string _upgradeIgnored;               // read by the Update card (upgradeIgnored)
        std::int64_t _exeStamp = 0;
        std::atomic<bool> _upgradeStarted{false};
        std::atomic<bool> _upgrading{false};
        std::atomic<bool> _holding{false};              // an update waiting for the turns: what would start a turn is held (held.json), sent by the new version
        std::atomic<bool> _noHandover{false};           // the tests only (hold_cut): an update whose new version can not take the agents
        bool _heldReleased = false;                     // the prompts held by the version before: sent (once)
        bool _pluginsSeen = false;
        std::vector<std::string> _pluginRepos;     // the [plugins] last applied
        std::map<std::string, bool> _pluginSelect;
        std::map<std::string, bool> _pluginOff;
        std::map<std::string, bool> _pluginPaused;
        std::set<std::string> _pluginPull;         // the sources to pull at the next tick ("*": every one), under _mutex
        std::int64_t _pluginSyncAt = 0;            // the last pull of the auto ones (every [plugins] sync_hours)
        std::optional<std::pair<std::string, std::vector<std::string>>> _skillsApplied; // [plugins] skills_dir / skill_links last linked
        std::map<std::string, std::string> _fingerprints;  // the state of the repository of each session at its last turn (cross review auto)
        std::set<std::string> _reviewSkip;                  // a review just told: its next turn (the fixes) not reviewed again
        std::atomic<std::uint64_t> _machineRequest{0};  // the global session asked to map this computer again (the UI asks)
        std::atomic<bool> _restartAfterTurn{false};     // its system prompt changed by itself: started again after its turn
        std::deque<cluster::Json> _pushLog;             // the last notifications published to the app (100)
        std::atomic<std::uint64_t> _pushSeq{0};         // the number of the last one (a poll waits for it to grow)
        std::map<std::string, std::string> _notifyIds;  // the notification shown per session (replaced by the next one)
        std::map<std::string, std::pair<cluster::Notification, std::string>> _notifyShown;   // by its DBus id: the notification, its token when clicked
        std::thread _notifyMonitor;                     // gdbus monitor: the clicks of the notifications (ActionInvoked, ActivationToken)
        std::atomic<bool> _notifyMonitorUp{false};
        std::atomic<bool> _notifyMonitorStop{false};
        std::set<std::string> _warmMissed;                           // the keep-warm stops already told (session:time): once each
        std::set<std::string> _waking;                               // the sessions being woken up now (out of the tick: a take-back takes seconds)
        mutable std::mutex _saveMutex;                               // one save at a time, the last state last
        std::map<std::string, std::int64_t> _reported;  // the last status told by each session (report_status)
        // the changes of settings told to the sessions (Manager-Notes.cpp): what they were, who changed them, what each one is still to be told
        const cluster::Config* _notedConfig = nullptr;  // the version of the settings last compared
        std::map<std::string, std::string> _behaviour;  // section.key -> its value then (the settings that change what an agent does)
        std::pair<std::string, std::int64_t> _changedBy;    // the session whose tool changed the settings (ms): never told its own change
        std::map<std::string, std::map<std::string, cluster::Json>> _notes;     // session -> section.key -> {label, before, after, text, restart}
        std::map<std::string, std::map<std::string, std::int64_t>> _stale;     // session -> section.key -> when (ms): taken at its next start only
        std::set<std::string> _restarting;              // started again now (out of the tick): not twice
        // the changes of an agent (model, effort, billing) asked while its turn runs: applied at its end, in their order (what: shown)
        std::map<std::string, std::vector<std::pair<std::string, std::function<void(cluster::SessionSpec&)>>>> _deferred;
        std::set<std::string> _deferring;               // their new agent being made (out of the tick): not twice
        std::vector<cluster::TreeChange> _treeWaiting;  // the changes of place asked during a turn: applied at its end (Manager-Tree.cpp)
        std::map<std::string, std::int64_t> _splitSuggested; // a split suggested to the parent of a session: when (once in SPLIT_AGAIN)
        std::set<std::string> _restartIdle;             // asked to start again (Restart): as soon as it is idle, whatever its cache
        std::deque<cluster::Json> _noteLog;             // the notes given (50, the newest last): {at, session, name, text}
        std::atomic<pid_t> _notifyMonitorPid{0};        // its process: stopped with this manager (it never ends by itself: it only writes when a signal comes)
        std::string _raiseToken;                        // the activation token of the last click (XDG_ACTIVATION_TOKEN: the window to the front)
        std::map<std::string, std::string> _origin;     // who sent the last prompt of a session: "host" or "web:<device>" (notified)
        std::set<std::string> _permToGlobal;   // "<session>/<request id>" of the permissions told to the global session (each told once)
        std::atomic<std::int64_t> _mcpBeat{0};              // the last poll of the global session's MCP server (ms; 0: none since its last start)
        std::int64_t _mcpRestarted = 0;                      // the global session last started again for its lost MCP server (ms)
        std::int64_t _mcpTick = 0;                           // the last check (ms): a gap (suspend) gives the server time to poll again
        std::map<std::string, std::string> _compactLine;    // a costly /compact waiting for its popup (Compact now sends it)
        std::map<std::string, std::int64_t> _compactAsked;  // a costly /compact held once (ms): sent again within 2 min, it goes
        std::map<std::string, std::string> _contextTried;   // the context at most last applied to a session by contextTick_ (tried once)
        std::map<std::string, std::string> _contextClamped; // ... last told over the window of its model (told once)
        std::map<std::string, std::string> _contextForced;  // session -> the size asked there: applied whatever it costs
        std::map<std::string, std::string> _contextWaiting; // the size a session was last told it waits for (told once)
        std::int64_t _updateAsked = 0;                      // /update sessions over its cost threshold (ms): again within 2 min, it goes
        std::int64_t _contextAt = 0;                        // the last contextTick_
        std::map<std::string, std::set<std::string>> _toolLift; // the hidden tools / skills a prompt named: given that session until its turn ends
        std::int64_t _toolsAt = 0;                      // the last check of the tool states (toolsTick_)
        std::pair<cluster::Face, std::int64_t> _moment{cluster::Face::Idle, 0};   // a finished turn / a global answer: shown a moment
        std::map<std::string, int> _limitLevel;         // a limit close: the level already told (80, 95, 100)
        std::atomic<bool> _readyTold{false};            // "xcluster is ready" told (once a run)
        std::int64_t _startedAt = cluster::now();       // the start of this run
        std::atomic<int> _focused{-1};                  // the interface has the focus: 1, not: 0, unknown: -1 (notified)
        std::atomic<cluster::Web*> _web{nullptr};                   // the web access of this instance (owned by the App)
        std::unique_ptr<cluster::Asking> _asking;       // the question of an agent being answered (the interfaces, the voice)
        std::unique_ptr<cluster::Helper> _helper;       // the helper chat (a prompt starting with ?)
        std::unique_ptr<cluster::Improver> _improver;   // the prompt being written rewritten by a small model
        std::unique_ptr<cluster::Translator> _translator; // the translated view (its thread: stopped first, see the destructor)
        mutable std::mutex _statsMutex;                 // stats.jsonl
        std::int64_t _statsUp = 0;                      // the last sign of life written
        std::optional<std::string> _nameApplied;        // ui.name its command was made for (empty at first: what xcluster name made)
        std::vector<cluster::UsageRecord> _usage;       // the usage ledger (usage.jsonl), in time order
        cluster::CodeMode _codeMode;                    // the profile of the MCP calls of the global session (code-mode.json)
        std::map<std::string, cluster::UsageReport> _limits; // per vendor: the last limits seen (5 h / 7 d windows), the account's
        cluster::Transcripts _transcripts;              // the transcripts of Claude Code (every session of this computer)
        mutable std::mutex _percentMutex;               // _percent only (a leaf lock: the labels are drawn from anywhere)
        struct Percent {                                // what the % of the token counts are made of (scaleTick_, _percentMutex)
            std::vector<cluster::BurnWindow> windows;   // the live windows of the subscription, their scale (tokens per 1 %)
            std::map<std::string, std::map<std::string, double>> spent; // session -> window -> the counted tokens of its turns inside it
        };
        Percent _percent;
        std::map<std::string, double> _scaleKept;       // the last scale measured of each window (limits.json): one too fresh to tell
        cluster::Readings _readings;                    // the account's values of each window over its period (limits.json): the burn rate (_mutex)
        std::map<std::string, cluster::ShareWindow> _shares; // the rises of each window of the account logged in (usage-steps.json, _mutex)
        std::string _login;                             // the login seen last, account_key (_mutex)
        std::int64_t _loginSince = 0;                   // when it changed: nothing spent before counts in a window (_mutex)
        std::map<std::string, std::string> _conversations; // conversation of an agent xcluster ran -> its session (conversations.txt, _mutex)
        std::map<std::string, double> _costExcess;      // session -> what its ledger read as too high before 3.21.4 (its total repaired)
        cluster::Json _autonome = cluster::Json::object();  // the autonomous mode: on, options, counts, log... (<data>/autonome.json; _mutex)
        std::set<std::string> _autoSeen;                // the requests it decided (session/request id)
        std::map<std::string, std::pair<int, std::int64_t>> _autoRetry; // a stopped session: its retries, the time of the next one
        std::map<std::string, int> _autoHung;           // a silent agent stopped by force: how many times in a row
        std::map<std::string, std::int64_t> _autoGiven; // a request left to the global session (or the user): since when (ms), put on later past the limit
        std::atomic<std::int64_t> _userAt{0};           // the user's last prompt (the idle trigger)
        std::int64_t _scaleAt = 0;
        cluster::Json _burn;                            // burn(): the burn rate (burnTick_, burn_compute)
        std::int64_t _burnAt = 0;                       // its last computation
        std::atomic<bool> _usageBusy{false};            // a scan of the transcripts running
        std::atomic<bool> _accountBusy{false};          // a read of the account running
        std::int64_t _accountTried = 0;                 // the last look at the shared copy of the account (unix seconds)
        std::atomic<bool> _usageStop{false};            // the manager ends: the scan stops, the threads joined
        std::thread _scanThread;                        // the scan of the transcripts (joined before the next one, at the end)
        std::thread _accountThread;                     // the read of the account
        mutable std::map<std::string, std::pair<std::int64_t, cluster::UsageReport>> _usageCache;   // an interface of the core: the report of the core, 2 s
        struct Describer {                              // the descriptions being written (a thread of their own, one at a time)
            std::mutex mutex;
            bool alive = true;                          // false: xcluster quits (a description written after it: dropped)
            bool running = false;
            std::deque<std::string> queue;              // the sessions to describe
        };
        std::shared_ptr<Describer> _describer = std::make_shared<Describer>();
        std::shared_ptr<cluster::ReplicaState> _replica; // this process: an interface of another core (null: it is the core)
        std::atomic<cluster::Voice*> _voice{nullptr};               // the voice of this core (its actions run here)
        std::map<std::string, std::int64_t> _clients;   // the interfaces of other processes: last seen (sync)
        std::mutex _memoMutex;
        std::map<std::string, std::shared_ptr<cluster::SyncMemo>> _memos;   // what each was told (under _memoMutex)
        std::map<std::string, bool> _clientFocus;       // their focus (one in front: no notification)
        std::map<std::string, cluster::Front> _fronts;  // by interface ("": the core's own): session shown, focus, last input (_activeMutex)
        std::atomic<std::int64_t> _inputTold{0};        // a replica: the last input told to the core, ms
        std::atomic<bool> _hadClients{false};
        std::atomic<bool> _quitByUser{false};           // the last interface left by its quit key / close button (not a signal, not an update)
        bool _previousQuit = false;
        std::atomic<bool> _stayBatteryTold{false};      // run while asleep: the battery under 20 % said once (the PC let sleep)                      // the previous run ended by such a quit (state.json "quit"): asked at start, else restored
        std::size_t _historyWrites = 0;                 // prompts added since the history was last cut
        bool _background = false;                       // kept without interface: the web closed, stopped by itself once every session is idle
        bool _webBeforeBackground = false;              // the web access was open when the core went in background: opened again by an interface back
        std::int64_t _backgroundSince = 0;              // unix s: when it went in background (0: not)
        std::map<std::string, std::pair<std::string, std::int64_t>> _lastSender;   // by session: the interface of its last prompt, when
        std::atomic<bool> _restoreAsk{false};           // started alone (a core of its own): the previous run asked by its first interface; off once its answer is done
        std::atomic<bool> _restoreAnswered{false};      // the first answer taken: another interface showing the question changes nothing
        std::string _lastActive;                        // a replica: the session shown, told to the core once
        std::unique_ptr<cluster::Orchestrator> _orch;   // the core: the queue of the heavy jobs (null: an interface of another core)

        // ---------- Pre-Function -------- //
        _cold _nodiscard std::shared_ptr<cluster::Session> get_(const std::string& id) const;
        _cold _nodiscard std::shared_ptr<cluster::Session> make_(cluster::SessionSpec spec);
        _cold void event_(const cluster::Event& event);
        void replyUndo_(const std::string& id);
        void archiveOneShot_(const std::string& id);        // a one-shot session whose answer was relayed: closed to the trash when nothing keeps it
        void relayFlush_(void);                         // the answers waiting for the global session sent together (each second)
        void keptWatch_(void);                          // a background that ended without waking its session: told once
        void tellOwners_(const std::set<std::string>& who, const std::string& text); // told: the global session by a prompt, a sub-session at its next step
        void jobEnded_(const cluster::Job& job, const std::string& text); // the end of a job told to its session and / or the one that started it
        void blocked_(const std::string& session, const std::string& name, const std::string& requestId, const std::string& what, const std::string& told);
        // who may decide the requests of a session: its direct parent when the session policy and its tools let it, empty: the user only
        _cold _nodiscard std::string answerer_(const cluster::Snapshot& snap);
        _cold _nodiscard std::string decider_(const cluster::Snapshot& snap); // the same while the user is away: the global session for its children
        _cold void giveAnswer_(const std::string& receiver, const std::string& session, const std::string& requestId); // (locked) kept: it may answer that one
        void replyEnd_(const cluster::Event& event, const std::string& name, const bool all = false);   // an end of turn: the global session told
        _cold bool describe_(const std::string& id, const std::string& text, const bool given); // false: no such session
        _cold void describeAuto_(const std::string& id);    // written by xcluster (its thread)
        _cold void loadTaxonomy_(void);                     // Manager-Taxonomy.cpp: taxonomy.json read
        _cold void saveTaxonomy_(void) const;               // ... written
        _cold void relabel_(const std::string& from, const std::string& to);   // a label renamed / merged / removed (to empty) on every session
        _cold void turnCounted_(const std::string& id, const bool failed);
        _cold void describeMissing_(void);
        _cold _nodiscard std::vector<cluster::Snapshot> replicaSessions_(void) const;
        _cold _nodiscard std::shared_ptr<cluster::SyncMemo> memo_(const std::string& client);
        _cold _nodiscard cluster::Snapshot placeholder_(void) const;           // the global session not there yet: what it does
        _cold void syncSessions_(cluster::Json& sessions, const cluster::Json& known, cluster::SyncMemo& memo);
        _cold _nodiscard std::optional<cluster::Snapshot> replicaFind_(const std::string& idOrName) const; // one session, the others not copied
        _cold _nodiscard std::string replicaResolve_(const std::string& idOrName) const;
        _cold _nodiscard std::vector<cluster::Snapshot> replicaLight_(const bool withGlobal) const;          // its sessions, their entries not copied                  // its id (empty: none), nothing copied
        _cold _nodiscard std::uint64_t replicaVersion_(void) const;
        _cold void notice_(const std::string& session, const std::string& text, const bool error = false);
        _cold void progressNotice_(const cluster::Notice& notice);   // an operation running: the notice under it
        _cold _nodiscard std::vector<cluster::Progress> progressQueue_(void) const; // this process's ones, then the core's ones
        _cold _nodiscard std::vector<std::string> globalArgs_(void) const;
        _cold _nodiscard std::filesystem::path globalDir_(void) const;     // global.cwd, empty: <data>/global
        _cold void writeMcpConfig_(void) const;
        _cold void ensureGlobal_(void);             // the tick: the global session started when it is missing
        _cold void retryGlobal_(void);                  // the global session started again until it runs
        _cold _nodiscard std::vector<std::string> subArgs_(const std::string& id, const bool lead) const;   // the MCP of a sub-session (its tasks / schedules): its arguments, none when closed
        _cold void fireSchedules_(void);                // the schedules due: done, then again (every) or removed
        _cold void handoff_(void);                      // what a replaced core of another version had going (handoff.json), given back here
        _cold void schedule_(void);                         // Manager-Tasks.cpp
        _cold void enforceTasks_(void);                     // the running tasks: past their timeout / budget stopped
        _cold void bgPass_(const std::vector<std::string>& due);   // Manager-Schedules.cpp, in a thread: the events, the schedules due
        _cold void runSchedule_(const std::string& id);             // one schedule due: its conditions, its action, its next time
        _cold void applySchedule_(cluster::Schedule& w, const cluster::Json& options, const bool creating, const std::int64_t now);   // its fields set (an error: why)
        _cold void pollEvents_(void);                               // the events of the queued tasks (command, git, file)
        _cold _nodiscard std::string execute_(const cluster::Schedule& w);   // its action done; what it did
        _cold _nodiscard bool conditionMet_(cluster::ScheduleIf& cond, std::string& why);
        _cold void advance_(cluster::Schedule& w, const std::int64_t now, const bool fired);    // its next time (or its end), under the lock
        _cold _nodiscard std::int64_t resetAt_(const std::string& window) const;   // the next reset of the 5h / 7d limit (0: unknown; the lock held)
        _cold _nodiscard std::size_t spawnedBy_(const std::string& by) const;      // the sessions of its tasks waiting or open (the lock held)
        _cold _nodiscard cluster::Forest forest_(void) const;                      // the trees of the open sessions (the lock held)
        _cold void place_(const cluster::SpawnRequest& request, cluster::SessionSpec& spec) const; // its kind and parent, checked (the lock held)
        _cold void pluginsSync_(void);                      // [plugins] changed: listed / installed (a thread)
        _cold void connectorsShare_(const cluster::SessionSpec& spec, cluster::Launch& launch) const; // [mcp] shared: the servers of codex / opencode / qwen
        _cold _nodiscard std::string sessionSettings_(const cluster::SessionSpec& spec) const; // claude --settings: its hooks, connectors, skills ("": none)
        _cold _nodiscard cluster::Json toolFlags_(const cluster::SessionSpec& spec, const cluster::ToolsView& view, const std::set<std::string>& lifted, const bool live) const; // refused to its agent; live: every skill told
        _cold void scaleTick_(void);                        // percentScale() computed again (every 60 s)
        _cold void burnTick_(const bool forced);            // burn() computed again: every 10 s while a turn runs, with its tokens
        _cold _nodiscard Percent percent_(void) const;      // _percent (an interface: from the state of the core)
        _cold _nodiscard cluster::Json percentState_(void) const;   // it as the state of the core tells the interfaces
        _cold void saveLimits_(void) const;                 // limits.json: the windows, the scales kept, the readings (_mutex held)
        _cold _nodiscard std::vector<cluster::UsageRecord> running_(const std::string& vendor) const; // the turns running, as records
        _cold void repairCost_(cluster::SessionSpec& spec) const;           // its total without the turns counted twice (_mutex held)
        _cold void tipsTick_(void);                         // a tip once for a feature never used ([ui] tips; Manager-Usage.cpp)
        _cold void autonomeTick_(void);                     // the autonomous mode: its decisions, retries, idle trigger, window end (Manager-Autonome.cpp)
        _cold _nodiscard bool autonomeDeciding_(void);      // on, its window not over: what is asked is its decision
        _cold void stallTick_(void);                        // prompts waiting behind a turn without a sign of life: why, one recovery (Manager-Stall.cpp)
        _cold void autonomeBrief_(const std::int64_t until, const std::string& by);    // the global session told how to run it, once per change
        _cold void autonomeEnd_(const std::string& reason); // and told its end, with what still waits for the user
        _cold void autonomeLog_(const std::string& session, const std::string& what, const std::string& decision, const std::string& rule);
        _cold void autonomeSave_(void);
        _cold void autonomeAnswered_(const cluster::Json& answers);    // the answers of its activation popup: started, or scheduled
        _cold _nodiscard std::function<void(const cluster::Json&)> takeCoreForm_(const std::string& requestId); // the callback of askForm, once
        _cold void toolsTick_(void);                        // the tool states given the claude agents when they changed (every 5 s)
        _cold void toolsLift_(const std::shared_ptr<cluster::Session>& session, const std::string& text); // a prompt naming hidden tools: given for its turn
        _cold void reviewAuto_(const std::string& id);
        _cold void reviewBaseline_(const cluster::SessionSpec& spec);    // the state of its repository when it starts (cross review auto)     // [policy] cross_review auto: a turn that changed its repository reviewed by another provider
        _cold void skillsSync_(void);                       // [plugins] skills_dir / skill_links changed (or the first tick): the skills linked again
        _cold void upgradeCheck_(void);                     // the binary on disk newer: offered (Manager-Upgrade.cpp)
        _cold bool hold_(const std::string& id, const std::string& text, const std::vector<std::string>& images, const std::string& origin); // held: true
        _cold void holdQueues_(void);                       // the prompts queued in the sessions: held too (none starts a turn before the switch)
        _cold void releaseHeld_(void);                      // the prompts held by the version before: sent now
        _cold void holdAsk_(const cluster::Snapshot& s);    // a session waiting for the user: its questions kept open (answered by a prompt after), another request held, its turn stopped
        _cold void holdAsks_(std::set<std::string>& asked); // every session waiting for the user (the ones not in asked yet): holdAsk_
        _cold void upgradeKeep_(void);                      // what is on for this run written before the switch (upgrade-keep.json)
        _cold _nodiscard std::size_t heldCount_(void) const;
        _cold void taskDone_(const std::string& session, const bool error, const bool interrupted, const std::string& text);
        _cold void groupUpdate_(const std::string& id);     // Manager-Groups.cpp: its card, the global session woken, its end
        _cold void groupsTick_(void);                       // the groups whose time is over
        _cold void loadUsage_(void);                        // Manager-Usage.cpp
        _cold void scanTranscripts_(void);                  // in a thread: what grew
        _cold void refreshAccount_(void);                   // in a thread: the windows of the account
        _cold void loginWatch_(void);                       // a change of login: every window counted from then
        _cold void shareRead_(const std::string& name, const double used, const double code, const std::int64_t reset, const std::int64_t at); // _mutex held
        _cold _nodiscard std::int64_t windowFrom_(const std::string& name, const std::int64_t reset) const; // _mutex held
        _cold void conversationSeen_(const std::string& conversation, const std::string& session);
        // the usage table from the transcripts: every part from one source, each window % shared by its rises
        _cold _nodiscard cluster::Json usageShared_(const std::string& vendor, const std::string& session, const cluster::UsageReport& report) const;
        _cold void limitMemory_(const std::vector<std::shared_ptr<cluster::Session>>& sessions);
        _cold void sleepIdle_(const std::vector<std::shared_ptr<cluster::Session>>& sessions); // long idle agents ended
        _cold void notesTick_(void);                        // Manager-Notes.cpp: the settings changed told, the sessions behind started again, the Overview
        _cold void viewsApply_(void);                       // each session given the view of its kind (a kind without one: its own kept)
        _cold void treeTick_(void);                         // Manager-Tree.cpp: the changes of place waiting applied once idle, the splits suggested
        _cold cluster::Json applyTree_(const cluster::TreeChange& change); // done now (checked again): what it did
        _cold void tellTree_(const std::string& id, const std::string& what); // its place told to its agent (hidden, at its next prompt or step)
        _cold _nodiscard std::string promptPart_(const std::string& key, const bool global) const; // the part of the system prompt a setting writes (empty: none)
        _cold void restartYoung_(std::set<std::string>& restarted);  // an update: the young safe background items stopped (run again after it), noted
        _cold void wake_(const std::string& id);                     // a keep-warm wake-up: the previous one taken back first if it is still the last prompt
        _cold void keepWarm_(void);                                  // the idle sessions kept warm woken up before their prompt cache expires // the transcripts in memory: each within its budget, all within the global one
        _cold void recordUsage_(const std::string& session); // a turn finished: in the ledger, its limits kept
        void archive_(const std::string& id);               // its transcript to logs/archive/<id>-<time>.jsonl (search only)
        _cold void relaunch_(const std::string& id, const cluster::SessionSpec& spec); // started again with this spec (same conversation)
        // a change of its agent: a new one on the same conversation now when idle, else at the end of the running turn (held); never a prompt sent again.
        // what: the change as told ("model sonnet"); its answer: what was done
        _cold std::string agentChange_(const std::string& id, const std::string& what, const std::function<void(cluster::SessionSpec&)>& change);
        _cold void deferredTick_(void);                     // each second: the changes waiting for the end of a turn, applied once it ended
        _cold void contextTick_(void);                      // the context at most changed for a session: applied once idle, when free or asked there
        // what a change costs that session now (size: its new compaction size, 0 none; tools: they change), its cache as it is
        _cold _nodiscard cluster::ChangeCost changeCost_(const cluster::Snapshot& snap, const std::int64_t size, const bool tools) const;
        // its new compaction size not applied yet (tokens), 0: none
        _cold _nodiscard std::int64_t waitingSize_(const cluster::Session& session, const cluster::Snapshot& snap) const;
        // a session replaced by a new object: its spec changed once its agent stopped; resend: its running turn and queue given to the new one. What is sent meanwhile is kept for it
        _cold std::shared_ptr<cluster::Session> replace_(const std::string& id, const std::function<void(cluster::SessionSpec&)>& change, const bool resend);
        _cold void deliver_(std::shared_ptr<cluster::Session> session, const std::string& text, const std::vector<std::string>& images, const std::string& origin); // given to it, or to the object replacing it
        _cold void giveBack_(const std::shared_ptr<cluster::Session>& session, const cluster::Queued& queued);   // a prompt kept during a replacement: held by an update, else sent (never lost: told)
        _cold void refuseOver_(const std::string& id, const cluster::Snapshot& snap);   // [limits] and the budget of a session reached: refused, told
        _cold _nodiscard std::string permissionMode_(const cluster::Snapshot& snap, const cluster::Permission& p) const;   // its extern mode outside its folder
        _cold _nodiscard std::pair<double, std::string> compactEstimate_(const cluster::Snapshot& snap) const;   // /compact: x a prompt, its cost text
        _cold void mcpCheck_(void);                          // the global session's MCP server lost (seen, then silent): the session started again
        _cold void compactCost_(const std::string& id, const std::string& text, const cluster::Snapshot& snap);    // /compact: its cost told, held once when costly

        // ---------- Function -------- //
        // that very size was asked on the session itself (under _mutex)
        _cold _nodiscard inline bool forced_(const std::string& id, const std::string& size) const {const auto it = this->_contextForced.find(id); return it != this->_contextForced.end() && it->second == size;};

    public:
        std::function<void(const std::string&)> onGlobalAnswer;   // voice: text of an answer of the global session
        std::function<void(const cluster::Notice&)> onNotice;

        // ---------- Pre-Function -------- //
        _cold void adoptProvider_(cluster::SessionSpec& spec) const; // a session of the last run on the provider of the config
        _cold void load(void);                              // state.json: trash, tasks, previous sessions, ui choices

        /* several interfaces on one core (Manager-Replica.cpp) */
        _cold void attach(void);                            // this process an interface of the core running
        _cold _nodiscard cluster::Json call(cluster::Json request) const;  // a command run by the core (throws: refused, not reached)
        _cold _nodiscard cluster::Json replicaState(const std::string& key) const;   // a part of the last sync
        _cold _nodiscard std::uint64_t syncVersion(void);          // the core: the version its interfaces wait for (sessions, questions, voice)
        _cold _nodiscard std::string replicaError(void) const;              // the core not reached ("": in sync)
        _cold _nodiscard cluster::Link link(void) const;                    // an interface: the core lost (since, tries, the next one)
        _cold void replicaPatchUi(const std::string& key, const std::string& value);   // a ui value set here, read before the next sync
        _cold void retryNow(void);                                          // an interface: the next try now (the core started again if gone)
        _cold void detach_(void);                           // this interface closed: told to the core
        _cold void clientSeen(const std::string& client);   // the core: an interface synced
        _cold void startOrchestrator_(void);                // Manager-Jobs.cpp
        _cold _nodiscard cluster::Json runHeavy_(const std::string& command, const std::string& cwd, const int timeout, const std::string& session);   // a heavy command of a schedule through the queue (null: not heavy)
        _cold _nodiscard std::vector<std::pair<std::string, std::string>> jobEnv_(const std::string& session) const;   // the PATH / variables of xcluster-run for a session
        _cold void clientGone(const std::string& client, const bool quit = false); // quit: closed by the user (its quit key, its close button)
        _cold void clientFocus(const std::string& client, const bool focused);
        _cold _nodiscard std::size_t clients(void) const;   // its interfaces alive
        _cold void setBackground(const bool on); // the core kept without interface: its web access closed; off: an interface came back
        _cold void requestBackground(void); // an interface quitting with sessions running: its core kept (a replica: told)
        _cold _nodiscard bool busy(void) const; // a session working, or with prompts queued: something to finish
        _cold void noteSender(const std::string& id, const std::string& client); // two interfaces sending at once: told
        _cold _nodiscard cluster::Json syncState(const cluster::Json& request);  // what an interface gets

        /* usage (Manager-Usage.cpp) */
        _cold _nodiscard std::string vendorOf(const std::string& backend) const;   // its provider ("" unknown)
        _cold _nodiscard cluster::UsageReport usage(const std::string& vendor) const;
        _cold void pluginsRefresh(const std::string& source = "");   // a plugin source (empty: every one) pulled / listed again, the ticks applied
        _cold _nodiscard cluster::Json pluginsJson(void);        // the sources: their settings, dates, counts, items (the plugins page of every interface)
        _cold void pluginsSet(const cluster::Json& changes);    // [{"table": select|off|auto|paused, "key", "value": bool}], {"repos": [...]}: written at once
        _cold void askUser(const std::string& session, const std::string& header, const std::string& question, const std::vector<std::pair<std::string, std::string>>& options,
            const std::function<void(const std::string&)>& onAnswer, const std::vector<std::string>& previews = {}); // the core asks the user (a popup on every
                                                                                // interface): the label chosen, or "deny"; previews: beside each option (a diff...)
        // supports: the controls its popup has beyond choosing and typing (Ask::supports)
        _cold void askForm(const std::string& session, const std::string& notice, const cluster::Json& questions,
            const std::function<void(const cluster::Json&)>& onAnswers, const std::set<std::string>& supports = {});     // several questions of the core at once: their answers (null: declined)
        _cold _nodiscard cluster::Json modelsPolicyJson(void);        // the policy + the models (tier, price, the user's cost), the efforts, the limits: the tool of the global session
        _cold std::string reviewRequest(const std::string& id, const std::string& focus, const std::string& backend); // a cross review: its task id
        _cold _nodiscard std::size_t imagesToday(void) const;                  // the images made today ([images] max_per_day)
        _cold cluster::Json imageRun(const cluster::Json& args, const std::string& session); // one image now: {path, provider, model, bytes, mime, note}
        _cold std::string modelChange(const std::string& id, const std::string& model, const std::string& effort, const bool gated); // gated: the policy of the global session
        _cold std::function<void(const std::string&)> takeCoreAsk_(const std::string& requestId);   // the callback of a question of the core, once
        _cold _nodiscard std::string askTool(const std::string& session, const cluster::Json& questions, const std::string& update = {}, const std::string& reply = {},
            const cluster::Json& categories = {}); // the MCP tool ask: shown like AskUserQuestion (its request id); update: its popup open rewritten; categories: its questions sorted (a menu)
        _cold _nodiscard std::string askToolTell(const std::string& requestId, const std::string& text, const cluster::Json& answers); // Alt+R: told to the session asking ("" done)
        // what the popup of requestId sent that session, cancelled: not read yet taken back; read: note given to it between two steps
        _cold std::string askLater(const std::string& session, const std::string& requestId = {}); // the pending list: its call returns at once
        _cold std::string askOpen(const std::string& session, const std::string& requestId = {});  // one of the pending list, asked again now
        _cold void askWithdraw(const std::string& session, const std::string& requestId, const std::string& note);
        _cold void askTurnOver(const std::string& session); // its turn ended: a rewrite it makes from now on is taken again
        _cold _nodiscard cluster::Json askToolWait(const std::string& requestId, const int seconds, const std::string& owner); // {done, declined, answers}, waited up to seconds
        _cold void askToolCancel(const std::string& requestId, const std::string& owner);   // its call cancelled (the turn stopped): its popup closed
        _cold void toolAnswered_(const std::string& requestId, const bool declined, const cluster::Json& answers); // a question of the tool ask answered: its call told
        _cold void keepAsks_(const bool force);    // the questions waiting and what the popup holds, in asks.json (a restart, an update: open again)
        _cold void restoreAsks_(void);             // asks.json: each question open again once its session runs, its popup as it was
        _cold void handOver_(std::vector<std::shared_ptr<cluster::Session>>& sessions); // (update) the claude agents kept for the new version, taken out of the ones to stop
        _cold void takeOver_(void);                                                   // (start) what the version before handed over
        _cold void hand_(const std::shared_ptr<cluster::Session>& session);           // a restored session given its agent of before
        _cold _nodiscard bool handable_(const std::string& id) const;                 // its agent goes on through an update
        _cold void handedLeft_(void);                                                 // (tick) the agents no session took back: ended
        _cold _nodiscard bool askKeptFor_(const std::string& session); // a question of the last run open again (or to be) there: its answers continue it
        _cold _nodiscard double spent(const std::int64_t since) const;      // what the sessions spent since then (the scope of [limits])
        _cold _nodiscard std::string limitReached(void) const;               // [limits]: the one reached (empty: none)
        _cold void limitsWarn(void);                                         // the share of a limit reached: told once
        _cold _nodiscard cluster::Json accountsJson(void);                   // the providers (state) and the spending, read again once they changed
        _cold void refreshAccounts(void);                                     // the providers asked again (the accounts page opened), once a minute at most
        _cold _nodiscard std::string authKind(const std::string& backend) const;   // api (an API key: billed per token) | auth (a login: a subscription) | local
        _cold std::string reportStatus(const std::string& id, const std::string& text, const std::string& kind = "", bool next = false); // a sub-session tells whoever follows it now (MCP report_status); its message
        _cold std::string playSound(const std::string& name);               // the soundboard of the Debug page: a sound of the notifications (all: each one, one after the other) played on this computer, whatever the settings; its message
        _cold void showcaseUpgrade(void);                                   // the Debug page: a pretend newer version offered
        _cold _nodiscard cluster::UpgradeOffer upgradeOffer(void) const;    // a newer xcluster installed (the core's)
        _cold std::string upgradeAct(const std::string& action);            // update | ignore | quit
        _cold void upgradeKept(cluster::Web* web);                          // just updated: what was on before the switch on again (the web access, background)
        _cold _nodiscard std::vector<std::string> usageVendors(void) const;         // the ones in the ledger
        _cold _nodiscard std::vector<std::pair<std::string, std::string>> usageLines(const cluster::Snapshot& snap) const; // panel "usage"
        _cold _nodiscard cluster::Json usageJson(const std::string& vendor) const;  // every vendor when empty
        // the usage by scope (a session, this run of the core, the windows of the account, today, 7 days, lifetime): its tokens, the ones
        // the limits count, its cost, its share of each window of the account (an estimate: its counted tokens among every use of the window)
        _cold _nodiscard cluster::Json usageScopes(const std::string& vendor, const std::string& session) const;
        _cold void usageRefresh(void);              // now: the transcripts, the account (a panel opened, the command)
        _cold void save(void) const;
        _cold void restorePrevious(const bool restore);     // restore the previous sessions, or move them to the trash
        _cold void answerRestore(const bool restore);       // the question at start: + the global session (resumed or new)
        _nodiscard bool restorable(void) const;              // sessions of the previous run, or a global conversation
        _cold std::string setStayAwake(const std::string& value);   // on | off | toggle: its message (the popup that confirms it)
        _cold void startGlobal(void);
        _cold void shutdown(void);                          // stop every session (kept for the next run)
        _cold void tick(void);                              // every second: config reload, tasks, schedules, purge of the trash
        _cold void changedBy(const std::string& session);   // the next change of settings made by the tool of this session (never told to it)
        // what waits (a change taken at a start only, a compaction size over what the session holds) applied now (the idle ones now, the others once
        // idle); apply false: what it would do. only: one session ("": all); ask: over [sessions] update_ask_tokens, applied the second time only
        // {sessions, now, later, tokens (re-read at their next turn), message}
        _cold cluster::Json restartBehind(const bool apply, const std::string& only = "", const bool ask = false);

        /* sessions */
        _cold _nodiscard std::string spawn(const cluster::SpawnRequest& request);
        _cold _nodiscard cluster::Forest forest(void) const;   // the trees of the open sessions (Tree.hpp: kinds and parents)
        _cold void wrote(const std::string& from, const std::string& to);              // a message of one session to another (its answer allowed later)
        _cold _nodiscard bool answers(const std::string& from, const std::string& to); // from answers a message to it of to (taken: once)
        _cold _nodiscard bool mayAnswer(const std::string& receiver, const std::string& session, const std::string& requestId); // a request it was given to decide
        _cold _nodiscard std::string treeCheck(const cluster::TreeChange& change) const; // why it can't be done ("": it can)
        // a change of place (Manager-Tree.cpp): now when the session is idle, else at the end of its turn; {id, action, when: now | end of turn, ...}
        _cold cluster::Json treeChange(const cluster::TreeChange& change);
        _cold void send(const std::string& id, const std::string& text, const bool force = false,
            const std::vector<std::string>& images = {}, const std::string& origin = {}); // origin: mcp | task | schedule (empty: the user); not in the history: the prompts typed by the user only (addHistory)
        _cold _nodiscard std::string compactAsk(const std::string& id, const std::string& line); // a costly /compact: its cost for the popup ("": cheap, send it)
        _cold void compactGo(const std::string& id);                      // Compact now (the popup): the /compact kept sent
        _cold void clear(const std::string& id);                         // /clear: a new conversation, the transcript archived (empty)
        _cold void setBackend(const std::string& id, const std::string& provider); // the session again on another provider (anthropic: the login, anthropic-api: an API key), same model and conversation
        _cold void setModel(const std::string& id, const std::string& model);   // /model: the session again on this model (same conversation)
        _cold void setEffort(const std::string& id, const std::string& effort); // /effort: thinking / reasoning (default, low... max)
        _cold void close(const std::string& id);
        _cold _nodiscard std::string restore(const std::string& id);
        _cold void purge(const std::string& id = "");       // delete for good from the trash (empty: the expired ones, "*": all)
        _cold cluster::Json wipe(void);                     // the sensitive wipe: every session and the trash deleted, their files and Claude Code's overwritten with zeros, their texts zeroed in memory ({sessions, files, bytes})
        _cold void rename(const std::string& id, const std::string& name);
        _cold void askGlobal(const std::string& id, const std::string& requestId, const cluster::Json& questions); // its questions answered by the global session
        _cold void chatAbout(const cluster::Ask& ask);
        // the helper chat: its model asked for the last message of told (the ones before as its context); focus: the session looked at
        _cold void helperRun(const std::uint64_t turn, const std::vector<cluster::HelperMessage>& told, const std::string& chosen, const std::string& focus,
            const std::shared_ptr<cluster::Abort>& abort);
        // one rewrite of a prompt (Improver): its model asked, its doubt asked to the user once (mayAsk), its answer checked
        _cold void improveRun(const std::string& id, const cluster::Masked& masked, const std::string& session, const bool translate,
            const cluster::Json& answers = cluster::Json(), const bool mayAsk = true);
        _cold _nodiscard std::string sessionAbout(const cluster::Ask& ask); // a whole session about the questions (Alt+S): its id
        _cold _nodiscard std::string resume(const std::string& id);   // retry now / continue (what it did)
        _cold _nodiscard cluster::Json shell(const std::string& id, const std::string& command);  // !command in its folder: {code, lines, output, share}; {interactive}; {background}
        _cold _nodiscard cluster::Json shells(void);                                            // the !commands (running first): id, session, command, seconds, code, lines, tail
        _cold std::string shellKill(const std::string& which);                                   // a job by its id, or all: stopped with what it started
        _cold cluster::Json shellRecord_(const std::shared_ptr<cluster::Session>& session, const std::string& command, std::string output, const int code, const std::string& note);
        _cold _nodiscard std::string shareShell(const std::string& id, const std::string& choice); // the !command held: yes | no | always | never
        // a model / mode / effort where asked: here (the session given), global, subs (every sub-session), all, new (the default
        // of the next sub-sessions) or a session id; what it did
        _cold _nodiscard std::string applyTo(const std::string& kind, const std::string& value, const std::string& scope, const std::string& current);      // "Chat about this": its last message answered by the model of the session (background)
        _cold void describe(const std::string& id, const std::string& text); // its short description (empty: written again)
        // the work method: what the global session reads, the sample of the habits of the user it may judge (no model), its proposal (the user
        // answers Allow / Deny: the question returned) and a session it started counted (true: the detection is due)
        _cold _nodiscard cluster::Json methodJson(void);
        _cold _nodiscard cluster::Json methodSample(const std::size_t max);
        _cold _nodiscard std::string methodPropose(const std::string& preset, const std::string& text, const std::string& reason);
        _cold _nodiscard bool methodSpawned(void);
        // its category (none given: kept; "" removes it) and tags (tags: replaces them; add / remove: changes them), the trash too
        _cold std::string connectors(const std::string& id, const std::vector<std::string>& names); // the claude.ai connectors it may use (its agent again: --settings)
        _cold void label(const std::string& id, const std::optional<std::string>& category, const std::optional<std::vector<std::string>>& tags,
            const std::vector<std::string>& add = {}, const std::vector<std::string>& remove = {});
        _cold void setMode(const std::string& id, const std::string& mode);
        _cold void setModeExtern(const std::string& id, const std::string& mode);   // /mode-extern: the mode of its requests on files outside its folder
        _cold _nodiscard cluster::Queued rewind(const std::string& id, const int back = 1); // the last `back` prompts removed from the conversation, the oldest of them back (Esc)
        _cold void cd(const std::string& id, const std::string& cwd);
        _cold void togglePanel(const std::string& id, const std::string& panel);  // a section of the side panel: for every session of its kind
        _cold void pinFold(const std::string& id, const bool folded);              // the pinned item folded: for every session of its kind
        _cold cluster::Json loadOlder(const std::string& id, const std::size_t count); // older entries of its transcript loaded again from its log ({loaded, older})
        _cold std::string setKeepWarm(const std::string& id, const std::string& value); // on | off | toggle: the session kept warm (the mode chosen if off)
        _cold std::string setContext(const std::string& id, const std::string& value); // its own context at most (200k; default / auto: the settings)
        _cold _nodiscard bool warmExpired(const std::string& id, const std::string& value);  // turned on by it while its prompt cache already expired (asked first)
        _cold std::string warmNow(const std::string& id);                                    // kept warm anyway: one wake-up now, its context cached again
        _cold void setRemote(const bool on);

        /* tasks (Manager-Tasks.cpp) */
        _cold _nodiscard std::string addTask(const std::string& prompt, const std::string& target, const std::vector<std::string>& after, const std::string& by = "");
        // task_add with every option (after_sessions, on_event, spawn, priority, timeout, retry, budget, expect...), a session (by) capped
        _cold _nodiscard std::string addTaskJson(const cluster::Json& options, const std::string& by = "");
        // schedule_add with every option; dry: nothing made, only when it would fire; returns {id, next, next_runs}
        _cold _nodiscard cluster::Json addScheduleJson(const cluster::Json& options, const std::string& by = "", const bool dry = false);
        _cold _nodiscard cluster::Json scheduleEdit(const std::string& id, const cluster::Json& patch);   // when, text, every, cron, days, window... changed
        _cold _nodiscard std::string taskSet(const std::string& id, const cluster::Json& patch);          // priority, timeout, retry... of a task not ended
        _cold _nodiscard cluster::Json taskJson(const cluster::Task& task) const;           // for a model (task_list)
        _cold _nodiscard cluster::Json scheduleJson(const cluster::Schedule& w) const;      // for a model: its rules, next times, last runs (schedule_list)
        _cold _nodiscard std::string addSchedule(const std::string& when, const std::string& action, const std::string& session, const std::string& text, const int every, const std::string& by = "");
        _cold _nodiscard std::vector<cluster::Schedule> schedules(void) const;
        _cold void cancelSchedule(const std::string& id);
        _cold void cancelTask(const std::string& id);
        // cancel | delete | archive | unarchive | force (started now) | retry (a failed one again); caller: the session doing it ("": the user);
        // a cancel / delete: told to the session that made it (another than the caller), with the reason or "no reason given"
        _cold _nodiscard std::string taskAct(const std::string& id, const std::string& action, const std::string& reason = "", const std::string& caller = "");
        // cancel | delete | archive | unarchive | trigger / run (now) | pause | resume | snooze (reason: minutes) | ack; caller: as above
        _cold _nodiscard std::string scheduleAct(const std::string& id, const std::string& action, const std::string& reason = "",
            const std::string& caller = "");
        _cold void dropFor_(const std::string& session, const bool gone, const std::string& name = ""); // its tasks / schedules: cancelled (closed) or removed
        _cold void endClosed_(cluster::Session& session);                  // its agent stopped, what it started with it
        _cold void tell_(const std::string& by, const std::string& text);    // a session told (a prompt), else a notice
        // "cancelled by <the user|the global session|the session x>, reason: \"r\"" (or ", no reason given")
        _cold _nodiscard std::string endedBy_(const std::string& what, const std::string& caller, const std::string& reason) const;
        _cold _nodiscard cluster::Json fanout(const cluster::Json& args);           // several prompts as a group (tasks), woken with their answers
        _cold _nodiscard cluster::Json groupStatus(const std::string& id) const;   // "": every group
        _cold void groupCancel(const std::string& id, const bool interrupt);
        _cold _nodiscard std::vector<cluster::Task> tasks(void) const;

        /* history (Store.cpp) */
        _cold _nodiscard std::vector<cluster::Hit> search(const std::string& text, const std::size_t max = 50) const;
        _cold _nodiscard std::string exportMarkdown(const std::string& id) const;
        // the conversations of the agents opened outside, forks, transcripts (Manager-External.cpp)
        _cold _nodiscard std::vector<std::string> conversationIds(void) const;     // the ones opened here (not offered again)
        _cold _nodiscard std::string importConversation(const std::string& agent, const std::string& id, const std::string& name, const bool fork);
        _cold _nodiscard std::string forkSession(const std::string& id, const std::string& name);
        _cold _nodiscard cluster::Json transcript(const std::string& id, const long from, const std::size_t count) const;
        _cold void loadContext(const std::string& id, const std::string& source, const bool summary = false, const std::string& focus = "");  // session:<id> | <agent>:<id> | a file; summary: its gist only (a small model)
        _cold _nodiscard std::string contextText(const std::string& source, std::string& label, const std::size_t kept) const; // the text of a source (its last kept bytes)
        // the gist of a text by a small model (haiku for Anthropic, the provider of the session asker else): at most words words, focus: what matters
        _cold _nodiscard std::string oneShotText(const std::string& model, const std::string& prompt); // one question to a model (its own process, nothing kept; "" failed)
        _cold _nodiscard std::string summarize(const std::string& asker, const std::string& text, const std::string& focus, const int words);
        _cold _nodiscard cluster::Json conversationMessages(const std::string& id) const;
        _cold _nodiscard std::string editConversation(const std::string& id, const cluster::Json& edits);
        _cold _nodiscard std::string display(const std::string& id, const cluster::Json& display); // a rich display in its transcript, no prompt: its id
        _cold void displayUpdate(const std::string& id, const std::string& displayId, const cluster::Json& display);  // replaced (its id kept)
        // the user on a display: tick (checklist), click (actions: its prompt sent), submit (form: its values to the global
        // session), play (audio, on this computer); what it did
        _cold _nodiscard std::string displayAct(const std::string& id, const std::string& displayId, const cluster::Json& act);
        _cold _nodiscard std::optional<cluster::Json> displayOf(const std::string& id, const std::string& displayId) const;
        _cold _nodiscard cluster::Json toJson(const cluster::Snapshot& snapshot, const bool full) const;
        _cold void addHistory(const cluster::Draft& draft, const std::string& session); // prompts sent (history.jsonl)
        _cold _nodiscard std::vector<cluster::Draft> drafts(const std::size_t max = 500, const std::string& session = "") const; // newest first, no
                                                            // duplicate; a session: its prompts only (the arrows), none: every one (Ctrl+R)
        _cold _nodiscard std::vector<std::string> history(const std::size_t max = 500, const std::string& session = "") const; // their texts
        _cold cluster::StashAdd stashPush(const cluster::Draft& draft, const std::string& session = "", const bool force = true); // prompt put aside (stash.json); force: a copy, never refused for [ui] stash_max
        _cold _nodiscard std::optional<cluster::Draft> stashPop(const std::string& session = "");    // the newest of this session first, else the newest
        _cold void draftSave(const std::string& key, const cluster::Draft& draft) const;         // the prompt typed, not sent (drafts.json): kept over a quit / crash
        _cold _nodiscard std::optional<cluster::Draft> draftLoad(const std::string& key) const;  // key: the interface (tty, gui...)
        _cold _nodiscard std::size_t stashSize(void) const;

        /* state */
        _nodiscard std::vector<cluster::Snapshot> list(const bool withGlobal = true) const;
        _nodiscard std::vector<cluster::Snapshot> listLight(const bool withGlobal = true) const; // the same, their entries not copied
        _cold _nodiscard std::vector<cluster::Snapshot> askers(void) const;    // the sessions holding a request, without their entries
        _nodiscard std::vector<cluster::Snapshot> shown(void) const;    // list(), in the order of the interfaces: by tree, the annexes last (Tree.hpp)
        // the header bar over each row of shown(): the name of its tree's global, "Annexes", "" (the group of the row before; one group only: none)
        _cold _nodiscard std::vector<std::string> shownHeads(const std::vector<cluster::Snapshot>& shown) const;
        // the taxonomy of the categories / tags (Manager-Taxonomy.cpp): categories and tags form a forest under the root "global"; replicated
        _cold _nodiscard cluster::Taxonomy taxonomy(void) const;
        _cold _nodiscard bool globalBypass(void) const;     // the global session runs in bypassPermissions (configured when it is not running)
        _cold _nodiscard cluster::Json taxonomyJson(void) const;        // {root, parents: {node: parent}, edit: the global session may edit it}
        // action: set_parent (node, other = the parent, "" / global: the root) | rename (other = the new name) | delete (strip: the label removed from the sessions too)
        // | merge (other = the node it joins); throws why (a cycle, a bad name)
        _cold void taxonomyEdit(const std::string& action, const std::string& node, const std::string& other, const bool strip = false);
        _cold _nodiscard std::vector<std::string> groupPath(const cluster::SessionSpec& spec) const;   // its group in the list: the path of its category / first tag (empty: none)
        /* heavy jobs (Manager-Jobs.cpp) */
        _cold _nodiscard cluster::Json jobsCommand(const std::string& cmd, const cluster::Json& request = cluster::Json::object());  // job_list, job_kill...: the core's orchestrator (a replica: through the core)
        _cold _nodiscard cluster::Json jobsState(void) const;                      // the gauges, limits and jobs the interfaces show

        _nodiscard std::optional<cluster::Snapshot> snapshot(const std::string& id) const;
        _nodiscard std::vector<cluster::SessionSpec> trash(void) const;
        _nodiscard std::vector<cluster::SessionSpec> previous(void) const;
        _nodiscard std::vector<cluster::Notice> notices(const std::size_t max = 50) const;
        _nodiscard std::string resolve(const std::string& idOrName) const;   // id from an id or a name
        _nodiscard std::uint64_t version(void) const;
        _nodiscard std::string ui(const std::string& key, const std::string& fallback) const;
        void setUi(const std::string& key, const std::string& value);
        void requestFocus(const std::string& id);           // the interfaces show this session (the global session asks it)
        void userTouched(const std::string& id);            // the user typed in this session: a one-shot one stays
        // the pinned item of a session's view (one at most): a display (its id, an inline one put in the transcript first) or a message (its index);
        // by: user | global | sub (the settings may refuse the last two); unpin: removed; pinOf: {kind, id, title...} or null
        _cold _nodiscard cluster::Json pin(const std::string& id, const cluster::Json& what, const std::string& by = "user");
        _cold void unpin(const std::string& id, const std::string& by = "user");
        _cold _nodiscard cluster::Json pinOf(const std::string& id) const;
        // what a session reports up, changed by who started it or by the user. rule: session | all | end | none | default; subscribe: steps,errors,ends |
        // all | none (of by, the rule untouched); jobs: self | parent | both | default. An empty one: left as it is. Returns what now applies
        _cold std::string setReport(const std::string& id, const std::string& by, const std::string& rule, const std::string& subscribe, const std::string& jobs);
        _nodiscard cluster::Json reportInfo(const std::string& id); // {rule, jobs, subscribers, kept: {at, text}}
        void replyTo(const std::string& id, const std::string& by = GLOBAL_ID); // the end of its next turn sent to the global session; by a sub-session: its wake-up turns told to it
        bool notifyDesktop(const std::string& title, const std::string& text, const bool urgent = false); // false: notifications off
        // its face, buttons, sound; one per session (replaced); kind: global | done | permission | question | error | limit | web | task |
        // reminder (its setting, [ui] notify_when); false: not shown
        bool notify(const cluster::Notification& notification, const std::string& kind = "");
        // the notifications published to the Android app ([ui] notify_app): its long poll asks the ones after a number (Manager-Push.cpp)
        _nodiscard cluster::Json pushSince(const std::int64_t since) const;    // {seq, events: [{seq, time, kind, session, title, body, urgent}]}
        _nodiscard cluster::AppFace appFace(const bool listening) const;   // the face of the app now, its badge
        void setOrigin(const std::string& id, const std::string& origin);  // its last prompt from a web device: "web:<device>"
        _nodiscard std::string origin(const std::string& id) const;         // "host" (default) or "web:<device>"
        _cold void scanMachine(void);                       // the map of this computer written again (in the background, a notice)
        _nodiscard int machineAsk(void) const;              // asked at start: 0 no, 1 no map yet (not refused), 2 an old map (sync proposed)
        _nodiscard std::optional<std::pair<cluster::MachineProgress, std::int64_t>> machineProgress(void) const; // the last scan, ms of its end (0: running)
        _cold void restartGlobal(void);                     // its system prompt read again, the same conversation
        _cold void setFocused(const bool focused);          // the window / terminal has the focus (a replica: told to the core)
        _cold void noteActive(const std::string& id);       // the session shown (ui_state; a replica: told to the core when it changes)
        _cold void noteInput(void);                         // a key / a click of the user here: this front-end is the one used
        _cold void clientActive(const std::string& client, const std::string& id);                                   // the core: an interface shows it
        _cold void frontNote(const std::string& client, const std::string& session, const int focused, const bool input);   // session "" / focused -1: kept
        _nodiscard std::string frontSession(void) const;    // the session of the front-end the user is on ("": none)
        _nodiscard std::pair<std::uint64_t, std::string> focusRequest(void) const;
        _nodiscard std::uint64_t raiseRequest(void) const;  // a notification clicked: to the front
        _nodiscard std::string raiseToken(void) const;      // its activation token (Wayland: the window may take the focus with it; empty: none)
        _cold void pushNotice_(const cluster::Notification& n, const std::string& kind);   // a notification of the desktop, also for the app
        _cold void notifyAction_(const cluster::Notification& n, const std::string& chosen, const std::string& token);  // a button / the body clicked
        _cold void notifyMonitor_(void);                    // the signals of the notification daemon, for the life of the core
        _nodiscard std::uint64_t machineRequest(void) const;
        _cold void answer(const std::string& id, const std::string& requestId, const std::string& behavior, const std::string& message = "");
        _cold void answerQuestions(const std::string& id, const std::string& requestId, const cluster::Json& answers);
        _cold void showcasePermission(const std::string& id, const cluster::Permission& permission); // the showcase (Showcase.cpp)
        _cold void showcaseState(const std::string& id, const cluster::State state);
        _cold void interrupt(const std::string& id);
        // /kill-session: its agent and what it started ended without waiting for it, the session kept open; hold: its queue waits for the user. What was done
        _cold std::string killSession(const std::string& id, const bool hold = true);
        _cold void sendNext(const std::string& id, const int at = 0); // its next queued prompt (at > 0: that one) now (the running turn interrupted)
        _cold void stopAgent(const std::string& id, const std::string& task);   // one sub-agent of the session stopped (the session goes on)
        // a long operation: its popup in every interface (begin, what it does now, a line of its log, its end)
        _cold std::uint64_t progressBegin(const std::string& title, const std::string& session = "");
        _cold void progressStep(const std::uint64_t id, const std::string& now, const int percent = -1);
        _cold void progressAdvance(const std::uint64_t id, const std::string& now);    // the step before in its log (done)
        _cold void progressLog(const std::uint64_t id, const std::string& line);
        _cold void progressEnd(const std::uint64_t id, const bool ok, const std::string& text, const bool notice = true);
        _cold void progressDrop(const std::uint64_t id);
        // what failed of what the user did: its popup in every interface (OK, Retry: run again), answered once
        _cold std::string fail(const std::string& action, const std::string& source, const std::string& error, const std::function<void(void)>& retry = {},
            const std::string& otherLabel = "", const std::function<void(void)>& other = {});  // other: a third choice (its label on its button)
        _cold _nodiscard std::vector<cluster::Failure> failures(void) const;
        _cold void failureAnswer(const std::string& id, const std::string& answer);   // ok | retry | other
        _cold _nodiscard std::optional<cluster::Progress> progress(void) const;    // the one shown (the first of the queue running 0.4 s, or its result)
        _cold _nodiscard std::vector<cluster::Progress> progressAll(void) const;   // this process's ones (running, results < 1.5 s)
        _cold _nodiscard std::optional<cluster::Queued> unqueue(const std::string& id); // last queued prompt (of the user when protected), removed
        _nodiscard std::vector<cluster::UsageRecord> usageLedger(void) const;                               // a copy of the usage ledger
        // a subscription: the weighted tokens (counted_tokens) worth 1 % of its 5 h window, from the account's % and the transcripts of the window
        // (scaleTick_ every 60 s); 0: an API key, no window known yet or too little used to tell - no % shown then
        _cold _nodiscard double percentScale(const std::string& window = "") const;   // "": the window percentWindow() picked
        // the window the % are of: [ui] tokens_window when it is live, else another live one (5h, 7d, 7d of a model); "": none
        _cold _nodiscard std::string percentWindow(void) const;
        // a session's token count as every place shows it (task 10): live (its total + the turn running), [ui] tokens_format, the share
        // of that window it spent inside it (its own turns since the window opened), on an anthropic subscription only; its tooltip:
        // the exact numbers and both windows
        _cold _nodiscard std::string tokensLabel(const cluster::Snapshot& session, const bool narrow) const;
        _cold _nodiscard std::string tokensTooltip(const cluster::Snapshot& session) const;
        _cold _nodiscard std::string costLabel(const cluster::Usage& usage) const;   // a call of its own (helper, description)
        // one window of a vendor, as the account or its last turn told it (over: 0 used, no reset; nullopt: not told)
        _cold _nodiscard std::optional<cluster::UsageWindow> limitWindow(const std::string& vendor, const std::string& name) const;
        _cold _nodiscard cluster::Json burn(void) const;   // the burn rate (Usage.hpp burn_compute), null: not measured yet
        // the autonomous mode (the user away): its state, started (the options of the popup over the settings [autonome]), quit (the user's
        // second confirmation only: its recap back)
        _cold _nodiscard cluster::Json usageByAccount(const std::string& vendor) const;  // h: the ledger by account (today, 7 d, lifetime)
        _cold _nodiscard cluster::Json autonome(void) const;
        _cold cluster::Json autonomeStart(const cluster::Json& options, const std::string& by);
        _cold cluster::Json autonomeStop(const bool confirmed);
        _cold std::string autonomeAsk(const std::string& session);      // its activation popup (the options of [autonome] first), on that session
        _cold std::string autonomeAside(const std::string& session, const std::string& requestId, const std::string& why); // mixed: left to the user
        _cold std::string autonomeNightly(const std::string& from, const std::string& to, const int nights, const cluster::Json& options, const std::string& by); // a schedule each night
        _cold void statsRecord(const std::string& kind, const cluster::Json& fields = cluster::Json::object()); // one event of the activity (core only)
        _nodiscard std::vector<cluster::Json> statsEvents(const std::int64_t since) const;                  // the events since (unix s)

        // ---------- Function -------- //
        _nodiscard inline cluster::Orchestrator* orchestrator(void) const                                       {return this->_orch.get();};
        _cold inline void failureAnswer(const std::string& id, const bool retry)                                {this->failureAnswer(id, std::string(retry ? "retry" : "ok"));};
        _nodiscard inline cluster::CodeMode& codeMode(void)                                                     {return this->_codeMode;}; // the code mode of its MCP: profile and rules
        _nodiscard inline bool replica(void) const                                                              {return this->_replica != nullptr;};
        _nodiscard inline bool hadClients(void) const                                                           {return this->_hadClients.load();};
        _nodiscard inline bool background(void) const                                                           {return this->_background;};
        _nodiscard inline std::int64_t backgroundSince(void) const                                              {return this->_background ? this->_backgroundSince : 0;};
        inline void closing(void)                                                                               {this->_closing = true;};  // the quit begins: nothing starts a turn any more
        inline void askRestoreLater(void)                                                                       {this->_restoreAsk = true;};   // its first interface asks the previous run
        inline void setVoice(cluster::Voice* voice)                                                             {this->_voice = voice;};
        _nodiscard inline cluster::Voice* voice(void) const                                                     {return this->_voice.load();};
        _nodiscard inline std::int64_t startedAt(void) const                                                    {return this->_startedAt;};   // the start of this run (unix s)
        _cold _nodiscard inline bool progressActive(void) const                                                 {return !this->progressQueue_().empty();}; // one running or its result shown (the interfaces redraw)
        _cold inline void notice(const std::string& session, const std::string& text, const bool error = false) {this->notice_(session, text, error);}; // the notices of the interfaces
        inline void requestMachineSync(void)                                                                    {++this->_machineRequest; ++this->_version;};  // the interfaces ask the user (its popup)
        _nodiscard inline bool previousQuit(void) const                                                         {return this->_previousQuit;};              // the previous run quit by the user (else: stopped under it, restored)
        _nodiscard inline bool stayAwake(void) const                                                            {return this->ui("stay_awake", "") == "on";}; // run while asleep: on (by the user only: Ctrl+K, /awake)
        inline void markQuitByUser(void)                                                                        {this->_quitByUser = true;};                // the interface that is the core quit by the user (its quit key)
        inline void mcpBeat(const std::int64_t at)                                                              {this->_mcpBeat = at;};                     // the MCP server of the global session alive (its watcher's poll, ms)
        inline void restartGlobalAfterTurn(void)                                                                {this->_restartAfterTurn = true;};          // after the turn running (it asked it)
        inline void machineLater(void)                                                                          {this->setUi("machine_later", std::to_string(cluster::now()));}; // an old map: proposed again machine_days later
        inline void machineDecline(void)                                                                        {this->setUi("machine", "no");};
        inline void requestRaise(const std::string& token = "")                                                 {{std::lock_guard<std::mutex> lock(this->_mutex); this->_raiseToken = token;} ++this->_raiseVersion; ++this->_version;};
        _nodiscard inline std::string active(void) const                                                        {std::lock_guard<std::mutex> lock(this->_activeMutex); return this->_active;};
        _nodiscard inline cluster::Auth& auth(void)                                                             {return this->_auth;};
        _nodiscard inline cluster::Config& config(void) const                                                   {return this->_config.current();}; // the settings of the moment (a reference stays valid, a reload makes a new version)
        _nodiscard inline bool remote(void) const                                                               {return this->ui("remote", "false") == "true";}; // Remote Control of the global session
        inline void setWeb(cluster::Web* web)                                                                   {this->_web = web;};
        _nodiscard inline cluster::Asking& asking(void)                                                         {return *this->_asking;};
        _nodiscard inline cluster::Helper& helper(void)                                                         {return *this->_helper;};
        _nodiscard inline cluster::Improver& improver(void)                                                     {return *this->_improver;};
        _nodiscard inline cluster::Translator& translator(void)                                                 {return *this->_translator;}; // the translated view ([language])
        inline void bump(void)                                                                                  {++this->_version;}; // the interfaces draw again (a translation known)
        _nodiscard inline cluster::Web* web(void) const                                                         {return this->_web.load();};
        _nodiscard inline std::uint64_t pushSeq(void) const                                                     {return this->_pushSeq.load();};   // the last notification published to the app

        // ---------- Constructor -------- //
        _cold Manager(cluster::Config& config);

        // ----------- Destructor --------- //
        _cold ~Manager();
};

} // namespace end

#endif /* CLUSTER_MANAGER_H */
