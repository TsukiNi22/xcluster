/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Config.hpp

File Description:
##  config.toml of xcluster (defaults, styles, profiles,
##  providers, keys), reloaded live
\**************************************************************/

#ifndef CLUSTER_CONFIG_H
    #define CLUSTER_CONFIG_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include <filesystem>           // std::filesystem::path, std::filesystem::file_time_type
    #include <optional>             // std::optional
    #include <atomic>               // std::atomic
    #include <string>               // std::string
    #include <vector>               // std::vector
    #include <map>                  // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Style {
    std::string name;
    bool dark = true;
    std::string bg;
    std::string surface;
    std::string text;
    std::string muted;
    std::string accent;
    std::string border;
    std::string ok;
    std::string warn;
    std::string error;

    _nodiscard bool operator==(const Style&) const = default;
};

struct Profile {
    std::string name;
    std::string cwd;
    std::string backend;
    std::string mode;
    std::string prompt;
    std::vector<std::string> extraArgs;

    _nodiscard bool operator==(const Profile&) const = default;
};

struct ProviderConf {
    std::string name;
    std::string driver;         // claude | qwen | opencode | codex
    std::string baseUrl;
    std::string model;          // default model
    bool key = false;           // an API key is needed (stored by `auth login`)

    _nodiscard bool operator==(const ProviderConf&) const = default;
};

struct VoiceConf {
    bool enabled = false;
    std::string mode = "push";  // push | auto | wake
    std::string wakeWord = "ok claude"; // wake mode: phrase(s) that trigger the listening, comma separated variants
    int wakeSeconds = 8;        // wake mode: the phrase alone arms the listening this long
    std::string wakeReply;      // wake mode: spoken when armed (ex: "Oui ?"), empty: nothing
    bool onlyMe = true;
    int confirmSeconds = 3;
    std::string target = "current"; // a transcription: the session on screen when it is sent | global
    bool speak = true;
    std::size_t summaryChars = 220;
    std::string listenCommand = "voice-listen";
    std::string sayCommand = "voice-say";
    std::string sayEngine = "piper";    // voice-say -e: piper | kokoro | elevenlabs | cartesia (failing: Piper)
    std::string sayVoices;              // the voice of that engine per language: "fr=ff_siwis, en=bf_emma, es=kokoro:ef_dora"
    std::string voiceFr = "tom-medium"; // Piper voices: the engine piper, the fallback of the others
    std::string voiceEn = "en_GB-northern_english_male-medium";
    // said alone while a transcription waits: dropped / sent now (cancel: also stops the answer being read); the
    // words of voice-words.txt (edited in the editor), these ones of config.toml added
    std::vector<std::string> cancelWords;
    std::vector<std::string> sendWords;
    std::string words;              // the file of these words (empty: voice-words.txt of the config folder)
    std::string listenModel;        // voice-listen --model: parakeet | whisper | kroko-fr | groq | deepgram (empty: voice-models)
    std::string listenLanguage;     // voice-listen --language (whisper, the APIs): fr, en... (empty: found by the model)
    double endSilence = 0.0;        // voice-listen --end-silence: seconds of silence ending a sentence (0: its own, 1.0)
    std::string vocabulary;         // proper names written back in what is heard (empty: vocabulary.txt of the config folder)

    _nodiscard bool operator==(const VoiceConf&) const = default;
};

// What the user tells about themselves (asked at the first map of this computer, the settings page: User)
struct UserConf {
    std::string nickname;
    std::string email;
    std::string editor;             // the main one (Ctrl+E too when [ui] editor is empty)
    std::string language;           // of the answers: fr | en | empty (the one of the message)
    std::string notes;              // anything the global session should know

    _nodiscard bool operator==(const UserConf&) const = default;
};

// The web access: a browser of the same LAN drives xcluster after a 6-digit code (one at a time)
struct WebConf {
    bool enabled = false;           // opened at the start (else: web on, the palette, --web)
    int port = 8787;
    bool https = true;              // TLS, self-signed certificate (the microphone of the page needs it; the browser asks once)
    bool approve = true;            // a new device: the code, then the host approves it (the trusted ones: neither)
    std::string remote = "off";     // beyond the LAN: off | tailscale (its network, nothing open) | router (a port of the router, UPnP)
    std::string remoteHost;         // the name the devices use from outside (router: a dynamic DNS name; empty: its public address)
    int remotePort = 0;             // router: the port opened outside (0: the same)
    int supervisorPort = 8788;      // the web access of the supervisor (its own core: every xcluster of this computer)
    bool shell = false;             // !command / :r !command allowed from the page (a shell of this computer: off by default)
    std::vector<std::string> settings;  // the sections of the settings a device of the page may change ("all"; empty: none, read only there)
    int ttyPort = 2222;             // the terminal page (the terminal interface in a browser: its own port; 0: off)
    int ttyRemotePort = 0;          // router: the port opened outside for it (0: the same)
    bool discovery = true;          // the app searching this network answered (UDP 8789, this LAN only, nothing secret): it finds this computer
    bool app = true;                // the Android app built here by a core of a new version (the Android SDK and a JDK found): the page offers it

    _nodiscard bool operator==(const WebConf&) const = default;
};

// The background service (xcluster service ...): the wake phrase opens xcluster with its voice on
struct ServiceConf {
    std::string frontend = "auto";  // auto: a window, else a terminal | gui: a window (a terminal on its failure) | tty: a terminal
    std::string terminal;           // tty: the terminal and its option to run a command (empty: the first installed)
    std::string voiceMode = "auto"; // the voice of the xcluster opened: auto (every sentence) | wake | push
    std::string wakeWord;           // empty: [voice] wake_word
    std::string python = "~/.local/share/voice/venv/bin/python"; // the python of voice-listen (sherpa-onnx)
    std::string source;             // microphone (PulseAudio / PipeWire source), empty: the default one

    _nodiscard bool operator==(const ServiceConf&) const = default;
};

struct UsageConf {
    bool account = true;            // the windows of the Claude account read from its usage endpoint (the token of Claude Code)
    int accountRefresh = 120;       // seconds: the account read again past this age (one read shared by every instance of this user)
    std::vector<std::string> transcripts = {"~/.claude/projects"};  // the transcripts of Claude Code summed (every session of this computer); empty: the ledger of xcluster only
    std::map<std::string, std::pair<double, double>> prices;        // [usage.prices] model = input $/M tokens (output 5x), or [input, output]

    _nodiscard bool operator==(const UsageConf&) const = default;
};

struct LimitsConf {                 // [limits]: what the sessions may spend together
    double dailyUsd = 0.0;          // since the local midnight (0: no limit)
    double weeklyUsd = 0.0;         // the last 7 days
    double monthlyUsd = 0.0;        // since the 1st of the local month
    std::string scope = "keys";     // keys: only the turns billed through an API key | all: every turn (the notional cost of a subscription too)
    bool block = true;              // a limit reached: the prompts are refused (false: only warned)
    int warnPercent = 80;           // warned at this share of a limit (0: never before it is reached)

    _nodiscard bool operator==(const LimitsConf&) const = default;
};

struct PolicyConf {                 // [policy]: what the global session may choose as model / thinking for the sub-sessions
    std::string defaultModel;       // the model sessions start from (empty: none)
    std::string defaultEffort;      // the thinking effort they start from (empty: the default of the agent)
    std::string modelMode = "advise";   // free (no default) | advise (the default is the start, deviate for a reason) | force (nothing else)
    std::string effortMode = "advise";
    std::vector<std::string> allowedModels;     // empty: every one
    std::vector<std::string> allowedEfforts;
    bool askCostly = true;          // the costly models / efforts: the user decides each time (Allow / Deny)
    std::vector<std::string> costlyModels = {"opus", "fable"};
    std::vector<std::string> costlyEfforts = {"xhigh", "max"};
    bool team = false;              // a team by roles: session_spawn role takes the backend the roles give it (several providers on one task)
    std::vector<std::string> roles; // role=<provider>[/<model>]: plan=anthropic/opus, code=codex, review=anthropic/sonnet, cheap=ollama/qwen3
    std::string crossReview = "off";    // off | on_demand (review_request) | auto (also after each turn that changed the files of a git repository)
    std::string reviewWith;         // the reviewer <provider>[/<model>]; empty: the review role, else another provider than the session's

    _nodiscard bool operator==(const PolicyConf&) const = default;
};

struct ImagesConf {                 // [images]: the image generation of the sessions (the MCP tool image_generate)
    bool enabled = false;           // off by default: the tool refused, not among the tools of a sub-session
    std::string provider = "openai";    // openai | google | xai | stability | replicate | fal | bfl | comfyui | ollama
    std::string model;              // empty: the default of the provider (gpt-image-2.6-flare, gemini-3.1-flash-image, the first checkpoint...)
    std::string size = "1024x1024"; // WIDTHxHEIGHT (an aspect ratio for the providers that take one)
    bool ask = true;                // each image asked to the user first (Allow / Deny), its result told back to the session
    int maxPerDay = 20;             // images a day, every session together (0: no limit)
    std::string dir;                // where they go when the session names no file (empty: <data>/images)
    std::string url;                // the address of the provider (empty: its own; comfyui http://127.0.0.1:8188, ollama
                                    // http://localhost:11434, an OpenAI-compatible server for openai: no key needed then)
    std::string workflow;           // comfyui: a workflow of the user exported in the API format (%prompt% %width% %height% %seed%)
    int timeout = 180;              // seconds for one image

    _nodiscard bool operator==(const ImagesConf&) const = default;
};

struct AttachConf {                 // [attachments]: files, images and photos attached to a prompt
    bool enabled = true;
    int maxMb = 20;                 // per file
    int maxFiles = 10;              // per prompt
    int keep = 200;                 // kept per session (the oldest go)
    int maxPixels = 2048;           // an image larger is downscaled to this side (0: as it is)
    bool stripExif = true;          // images re-encoded without EXIF (location, camera); needs magick
    std::string dir;                // stored where (empty: <data>/attachments)
    bool link = true;               // a file of this computer linked by its path, nothing copied (window, terminal, a page on this computer)
    bool globalAttach = true;       // the global session may attach a file to a prompt (MCP session_send attachments): project folder / home only
    int globalMax = 5;              // files per prompt of the global session

    _nodiscard bool operator==(const AttachConf&) const = default;
};

struct OrchConf {                   // [orchestrator]: the heavy jobs of the sessions queued and limited (readme/orchestrator.md)
    bool enabled = true;
    std::string profile = "low";    // low (1 thread, nice 19, ionice idle) | normal | max
    int maxJobs = 0;                // heavy jobs running at once (0: from the hardware, the profile and the live load)
    int maxPerSession = 2;          // running at once for one session (0: no limit)
    int reservedCpu = 2;            // cores left to the user and the interface
    int reservedRamMb = 3072;       // memory left to them
    int threads = 0;                // parallelism granted to a job (0: from the profile)
    int classMax[5] = {0, 0, 2, 1, 0};  // per class (build, tests, container, gpu, custom): running at once (0: auto)
    int classRam[5] = {2000, 1200, 1500, 2000, 1000};   // per class: memory of a job (MB)
    std::vector<std::string> patterns;  // "text" or "text = class": a command containing it is heavy
    bool heavyShims = true;         // cmake, make, cargo... of the sessions through xcluster-run by themselves (<runtime>/heavy first in their PATH)
    bool shortLane = true;          // a command that took seconds before runs beside the slots, one at a time, with memory free
    std::vector<std::string> sessionPrio;   // "s3=5": priority of a session
    std::vector<std::string> sessionQuota;  // "s3=1": jobs of a session running at once
    int detectCpuSeconds = 60;      // a command outside the queue burning this many CPU seconds is told (0: off)
    std::string detectAction = "notice";    // off | notice (the interfaces) | tell (its session too)
    double holdLoad = 1.5;          // load per core: nothing new starts
    double reduceLoad = 3.0;        // load per core: the running jobs are slowed (reniced, the lowest stopped)
    int holdMemMb = 3000;           // MemAvailable: nothing new starts
    int reduceMemMb = 1200;
    int oomMemMb = 500;             // MemAvailable: the newest job is killed (kill_on_oom)
    int holdSwapMb = 4096;          // swap used, with the memory short: nothing new starts
    int psiCpuHold = 80;            // pressure stall (avg10, %)
    int psiCpuReduce = 95;
    int psiMemHold = 20;
    int psiMemReduce = 40;
    int psiIoHold = 50;
    int psiIoReduce = 80;
    int resumeAfter = 20;           // seconds under the thresholds before a stopped job resumes
    bool killOnOom = false;
    bool memoryGuard = true;        // under guard_free_mb available: the biggest of what xcluster runs killed (never the core), told
    int guardFreeMb = 0;            // the memory kept free (0: 5 % of the RAM, at least 500 MB)
    int guardMinMb = 100;           // a command smaller than this is never the one killed
    int agingSeconds = 30;          // a waiting job gains one point of priority every so many seconds
    int focusBoost = 15;            // points of the session the user looks at
    bool subAdd = true;             // a sub-session may queue heavy jobs (MCP heavy_run, jobs_add), asked like a shell command; its Bash xcluster-run is not concerned
    bool subKillOwn = true;         // ... kill its own
    bool subSeeOthers = false;      // ... see the jobs of the others
    bool notifyKilled = true;       // a notification when a job is killed
    bool notifyDone = false;        // ... when one finishes
    int history = 200;              // finished jobs kept
    std::string procDir = "/proc";  // a fake tree for the tests
    std::string sysDir = "/sys";

    _nodiscard bool operator==(const OrchConf&) const = default;
};

struct ServicesConf {
    std::string refresh = "live";   // the Services tab: live (what changes, at once) | interval (every delay s) | manual (R)
    int delay = 2;                  // seconds: interval; the slow parts (systemd, its journal, tailscale) kept so long

    _nodiscard bool operator==(const ServicesConf&) const = default;
};

//----------------------------------------------------------------//
/* CLASS */

// Read by every thread without a lock: never changed once in use. A reload parses a new version and publishes it (current()), the old ones stay
// alive for the life of the process (a reference handed out stays valid, a few KB each); the first object is never written again: read it by current()
class Config {
    private:
        struct Published {                  // a copy of a Config is a config of its own (nothing published yet); a copy of a version: the same first object
            std::atomic<cluster::Config*> version{nullptr};     // on the first object of a config: the version to read (none: itself)
            cluster::Config* first = nullptr;                   // on a version: the object it follows (none: this one is it)

            Published(void) = default;
            Published(const Published& other): first(other.first) {};
            Published& operator=(const Published&)                {return *this;};
            _nodiscard bool operator==(const Published&) const    {return true;};
        };
        std::filesystem::path _path;
        std::filesystem::file_time_type _mtime{};
        std::string _error;
        Published _published;

        // ---------- Pre-Function -------- //
        _cold void defaults_(void);

    public:
        /* ui */
        std::string frontend = "auto";
        std::string matching = "c2dmp";   // completions, palette, settings search: c2dmp (c2dmp-hsm, typos found) | raw (a prefix, contained)
        bool promptOrigin = true;         // the prompts of a transcript coloured by their origin (you / mcp / task + scheduled); false: all as before
        std::string promptColorUser;      // "#rrggbb" of the prompts you typed (empty: the accent of the style)
        std::string promptColorMcp;       // of the prompts of the global session / the cluster (empty: violet)
        std::string promptColorTask;      // of the prompts of the tasks and the schedules (empty: magenta)
        std::string shellContext = "ask"; // !command given to the agent: ask (after it ran) | always | never
        bool sharedCore = true;         // several terminals / windows at once on one core of its own (false: the first one is the core)
        bool restartCore = true;        // a core that crashed started again by its watcher, its sessions restored (false: no watcher)
        std::string quitBackground = "ask"; // quit with sessions running: ask (keep them in background / stop) | always (kept) | never (stopped)
        bool debug = false;             // [debug] enabled: <data>/debug.log written by every process (core, terminals, windows)
        std::vector<std::string> debugTopics = {"core", "interfaces", "render", "voice", "service", "web", "platform"}; // [debug] topics
        std::string layout = "list";
        std::string guiMode = "gui";            // the window: gui (its own interface) | tty (the terminal interface in it)
        std::string uiMode = "classic";         // classic (every view, every setting) | simple (what needs you, cards, the useful settings: --simple)
        std::string uiLanguage = "en";          // the words of the simple mode: en | fr
        std::string uiName;                     // the name of xcluster on this computer: shown everywhere, a command of its own (empty: xcluster)
        std::string style = "html-dark";
        std::vector<std::string> panels = {"skills", "tokens", "context", "cost", "usage", "git"};
        std::string restore = "ask";
        bool notify = true;                     // desktop notifications at all
        bool startMenu = true;                  // the menu at each start of a terminal: open / independent instance / restore / new / quit
        std::string startInstance = "main";       // the instance of a bare start: main, last (the one opened last, opt-in)
        bool notifyGlobal = true;               // the global session answered
        bool notifyDone = true;                 // a sub-session finished its turn
        bool notifyPermission = true;           // a permission waits
        bool notifySound = true;                // a short sound with the notifications (one per kind)
        std::string notifyWhen = "unfocused";   // unfocused: only when xcluster is not in front (its popups there) | always
        bool notifyQuestion = true;             // a question of an agent
        bool notifyError = true;                // an error, a crash, the safety check
        bool notifyLimits = true;               // a limit close / reached (5 h, 7 d, the budget)
        // [autonome] the autonomous mode (the user away): the defaults of its popup
        std::string autonomePermissions = "global";     // allow | deny | global | auto
        std::string autonomeModels = "deny";            // costly models / efforts: allow | deny | global
        std::string autonomeQuestions = "later";        // the sub-sessions' questions: later | recommended | global | mixed
        std::string autonomeGlobalQuestions = "wait";   // the global's own questions: wait | answer
        int autonomeRetries = 0;                        // a stopped session started again: 0 = no limit
        int autonomeIdleMinutes = 60;                   // on by itself after so long without the user while work runs (0: never)
        int autonomeSilentMinutes = 10;                 // an agent silent this long, while on: stopped by force, started again (0: never)
        std::string languageAnswers = "english";        // [language] answers: english (every session, the translated view for you) | user (your language)
        std::string languageView = "hybrid";            // [language] view: off | local | model | hybrid (local at once, the model on what you read) | fallback (the model where the engine failed)
        std::string languageTarget = "fr";              // [language] target: the language you read
        std::string languageEngine = "bergamot";        // [language] engine: bergamot | opus-base | opus-big | argos | nllb-600m (local, <mt_dir>/models)
        std::string languageModel = "haiku";            // [language] model: the model of the view (and of the prompts on model)
        double languageCapUsd = 0.5;                    // [language] daily_cap_usd: the model's spending a day at most (then local only)
        std::string languageMtDir;                      // [language] mt_dir: the folder of the local engines (models/, venv/, venv310/); empty: <data>/mt
        bool languageAnswersPart = true;                // [language] translate_answers: the answers of the sessions
        bool languageTitles = true;                     // [language] translate_titles: names, descriptions, task names, statuses
        bool languagePopups = true;                     // [language] translate_popups: the questions and their options
        bool languageReports = true;                    // [language] translate_reports: the .md files opened in xcluster
        bool languageTerminal = true;                   // [language] in_terminal: the translated view in the terminal
        bool languageWindow = true;                     // [language] in_window: the translated view in the window
        bool languageWeb = true;                        // [language] in_web: the translated view in the web page and the app
        bool languagePrompts = false;                   // [language] prompts: your prompts translated to English before the model (off)
        std::string languagePromptEngine = "local";     // [language] prompt_engine: local | model
        std::vector<std::string> languageGlossary;              // [language] glossary: your terms of the view (templates/glossary.txt), over the shipped ones
        std::string tokensFormat = "both";      // [ui] tokens_format: the token counts of the sessions - both (raw + weighted), raw, weighted
        std::string tokensWindow = "5h";        // [ui] tokens_window: the % beside them on a subscription - of the 5 h window or the week (7d)
        bool burnRate = true;                   // [ui] burn_rate: the spending per hour and the time a limit runs out (Cost panels, usage, web)
        int burnMinutes = 30;                   // [ui] burn_minutes: the readings and turns the rate is measured on (5..300)
        bool notifyWeb = true;                  // a device of the web access: asks to connect, connected
        bool notifyTasks = true;                // the task queue done
        bool notifyReminders = true;            // a reminder (schedule add --notify)
        bool notifyApp = true;                  // the Android app: the notifications published to it (the kinds below apply; each device opts in)
        bool notifyReady = true;                // something slow ready: xcluster started, the speech model loaded, the map written
        bool vim = false;                       // vim mode of the prompt (Insert / Normal / Visual)
        bool groupByCategory = false;           // the session list grouped under the category of its sessions (the palette, /group, a click on the list title)
        int pasteLines = 3;                     // a paste of more lines becomes [Pasted text #N +L lines] (0: never)
        int pasteChars = 800;                   // or of more characters
        int stashMax = 10;                      // prompts kept in the stash (Ctrl+S, the list: Ctrl+L)
        std::string stashFull = "refuse";       // the stash is full: refuse (the prompt stays in the editor) | drop_oldest
        bool stashRewound = false;              // the prompts a rewind (Esc) drops are put in the stash too
        std::string editor;                     // Ctrl+E (empty: nvim, vim, vi, $VISUAL, $EDITOR, emacs -nw, nano)
        std::string imageViewer;                // right click on an image chip (empty: xdg-open)
        std::string imagePreview = "blocks";    // terminal preview: blocks (pixels as half blocks) | chafa (symbols)
        bool pathPreviews = true;               // question popup: an option that names an image shows it as its preview
        bool typewriter = true;                 // the answers typed as they come (also when they arrive at once)
        int typewriterSpeed = 400;              // characters per second (faster when a long text is behind)

        /* agent */
        std::string provider = "claude";    // [agent] provider: the one of EVERY session (global, existing, new, imported), <provider>[/<model>]
        std::string backend = "claude";     // the backend spec of the new sessions (= provider; --backend overrides it for one run)
        std::string mode = "auto";      // permission mode of the new sessions (empty: the default of the agent)
        std::string externMode = "auto";    // mode of the requests on files outside a session's folder (bypassPermissions: allowed, auto: the global decides, else asked)
        std::string effort;             // thinking / reasoning effort of the new sessions (empty: the default of the agent)
        std::string orchestration = "hybrid"; // how readily the global session splits work into sub-sessions: compact | hybrid | ultra
        bool workflow = false;          // the model may (and should, on a big task) use its own multi-agent workflows (Claude Code: its Workflow tool, ultracode); off: never
        std::string interpretBy = "session"; // who reads a free text of a popup of xcluster: session (the one shown) | global
        std::string questions = "xcluster";   // the questions of the agents: xcluster (its MCP tool ask, any number of options / questions) | claude (AskUserQuestion: 4 at most)
        int questionOptions = 12;       // the options of one question at most (0: no limit, the popup scrolls)
        int questionCount = 8;          // the questions of one call at most, of one category with categories (0: no limit)
        int questionCategories = 8;     // the categories of one call at most (0: no limit): their questions held to questionCount each
        std::string keepAwake = "working";    // the computer kept from sleeping by itself (idle) : off | working (a turn runs) | always
        std::string workMethod = "free";    // the work method: free | list-review | one-task | plan-first | plan-verify | tasks-verify | custom (Method.hpp)
        std::string workMethodText;         // what the user adds to it (short: injected in the prompts of the sessions)
        std::string changeNotes = "hidden"; // a change of settings told to the sessions it concerns: hidden | line (a line in their transcript) | full (the note shown)
        std::string delegateReminder = "both"; // the global session reminded to dispatch (hidden): off | prompt (with each prompt of the user) | work (when it works on a project itself) | both
        bool workMethodDetect = false;      // the global session may propose a method from the habits of the user (the user answers Allow / Deny)
        bool listReminder = true;           // a long turn with no task list, or a list left as it is: reminded once a turn (hidden)
        bool codeNudge = true;              // the 3rd direct call of xcluster's tools in a turn: code mode reminded once a turn (hidden)
        std::string reportRule = "session"; // what of a session reaches who started it: session (its ends, what it sends up) | all | end | none
        std::string reportMax = "all";      // the highest rule a session or a global session may choose
        std::string jobReport = "self";     // whom the end of a job of the queue wakes: self | parent | both
        bool reportEverything = false;      // every turn of every session told (as before 3.24.1)
        bool repliesWait = false;           // an interim answer that asks nothing goes with the next prompt of its reader (no turn of its own)
        std::string aliasRights = "undecided"; // what a session decides of the aliases: undecided (those nobody decided) | ask (it proposes) | off
        int relayBatch = 3;                 // seconds the answers for the global session wait to go together (0: at once)
        bool compactWait = false;           // a sub-session whose turn ends on a long background job, its context over half full: compacted meanwhile
        bool pollHint = true;               // a Bash call of an agent that waits by polling (sleep > 20 s, until loops) gets one line of advice (a PostToolUse hook)
        bool rtkHook = true;                // rtk rewrites the commands of the sessions it compresses (installed, not a hook of ~/.claude/settings.json already, not in auto mode)
        bool subConnectors = false;         // the claude.ai connectors in every sub-session (off: only in the ones they are given to, at the spawn or by session_connectors)
        bool leanProfile = true;            // a sub-session starts without the tools of [agent] lean_deny and with the skills of other kinds of projects listed by name only
        std::vector<std::string> leanDeny = {"ListAgents", "SendFeedback", "Artifact", "ScheduleWakeup"}; // the tools a sub-session never gets (lean profile)
        std::string taskTools = "all";      // who has the task list tools: all | global (the global and sub-global sessions only)
        int subBashMax = 8000;              // characters of a command output a sub-session reads inline (the rest in a file), 0: as claude does
        bool subShortSkills = false;        // a sub-session with half the room for the skill list (the least used by name only)
        std::string toolsMode = "manual";   // [tools] mode: manual (the states set by hand only) | auto (also hides what the period shows unused: manual only)
        int toolsPeriod = 30;               // [tools] period_days: the window of the calls counted (7, 30, 90)
        int toolsHideBelow = 1;             // [tools] hide_below: auto hides a tool / skill called fewer times over the period (never named either)
        int toolsRareBelow = 3;             // [tools] rare_below: tagged rare under this count
        int toolsOftenFrom = 20;            // [tools] often_from: tagged often from this count
        int toolsMinHistory = 14;           // [tools] min_history_days: auto acts once the stats hold that many days
        int toolsBackUnused = 7;            // [tools] back_unused_days: a tool hidden unused comes back on trial after that many days (0: never)
        int toolsBackRare = 14;             // [tools] back_rare_days: a tool hidden rare (a few calls) comes back on trial after that many days (0: never)
        int workMethodEvery = 20;           // sessions started between two checks of the detection (0: only when asked)
        std::map<std::string, std::vector<std::string>> models; // [models] <provider> = [...]: offered in the palette, /model
        bool allowBypass = true;
        std::vector<std::string> extraArgs;
        std::map<std::string, std::string> commands = {{"claude", "claude"}, {"qwen", "qwen"}, {"opencode", "opencode"}, {"codex", "codex"}};

        /* global */
        bool globalEnabled = true;
        std::string globalBackend = "claude";
        std::string globalCwd;                  // empty: a folder of its own (<data>/global, trusted for Remote Control)
        std::string globalModel;
        std::string globalMode = "bypassPermissions"; // never asked (empty: the mode of [agent])
        std::string globalEffort;               // empty: the one of [agent]
        std::string globalContext = "auto";     // its context at most: auto (the window of the model) | 100k..1M, compacted past it (claude: CLAUDE_CODE_AUTO_COMPACT_WINDOW)

        /* compaction, by type of session: root [global] context, sub-session [sessions] context, the others here ("same as <type>") */
        std::string compactGlobal = "same as sub-session";    // [compaction] global: a global that is not the root
        std::string compactSubGlobal = "same as sub-session"; // [compaction] sub_global
        std::string compactOneShot = "same as sub-session";   // [compaction] one_shot
        std::string compactAnnex = "same as sub-session";     // [compaction] annex (scratch)
        std::vector<std::string> compactByLabel;              // [compaction] by_label: "<category or tag>=<size>", over the type
        std::vector<std::string> compactByProject;            // [compaction] by_project: "<folder name or path>=<size>"
        std::vector<std::string> compactByModel;              // [compaction] by_model: "<provider, model or family>=<size>"
        std::string globalLeads = "ask";        // sub-globals (a lead per category): ask (the user decides each one) | auto (within maxLeads) | off
        int maxLeads = 3;                       // sub-globals alive at once at most
        std::string globalPrompt{};              // empty here, <config dir>/global.md when load() finds no [global] prompt (never a path built from HOME)
        std::string remoteName = "xcluster";

        /* sessions */
        int trashDays = 14;
        int stallMinutes = 10;                          // prompts waiting behind a turn without a sign of life: told why, one recovery (0: never)
        std::string describe = "model";         // the short description of a session: model (a small model) | prompt (its first one) | off
        bool autoLabel = true;                  // [sessions] auto_label: a session started without labels gets a category (keywords of its prompt) and its folder as tag
        bool labelHints = true;                 // [sessions] label_hints: the session lists / spawns of the global session say which sessions have no label
        bool tips = true;                       // [ui] tips: a tip once for a feature never used (at most one an hour, while you are there)
        std::string describeModel;              // the <provider>/<model> or the model alone writing them (empty: the provider of the session, haiku for Anthropic)
        std::string chatModel;                  // the chat about a question (Alt+C): empty a small model (haiku for Anthropic), "session" its model, else <provider>/<model> or a model alone
        std::string helperModel;                // the helper chat (?): empty follows chatModel
        int maxParallel = 4;                    // the parallel sessions: sub-sessions working at the same time (the tasks wait past it)
        int taskQueue = 100;                    // the task queue: tasks waiting for a free place, at most
        int taskResultChars = 6000;             // the answer kept in a task (its result), at most this many characters
        bool notifyTaskEach = false;            // a notification at the end of each task (not only of the whole queue)
        bool subRead = true;                    // the sub-sessions list their own tasks / schedules (MCP task_list, schedule_list)
        bool subTasks = true;                   // ... queue tasks for themselves (MCP task_add)
        bool subSchedules = false;              // ... create schedules (MCP schedule_add)
        bool subSpawn = false;                  // ... queue tasks / schedules that start sessions
        int subSpawnCap = 2;                    // the sessions of its tasks / schedules a sub-session may have open at once
        int historyLimit = 1000;                // the prompt history (↑, Ctrl+R): its newest prompts kept (0: all)
        bool subPin = true;                     // a sub-session may pin an item on itself
        bool pinGlobal = true;                  // the global session may pin an item on any session (MCP session_pin)
        bool taxonomyEdit = true;               // the global session may edit the taxonomy of the categories / tags (MCP taxonomy)
        int transcriptLimitMb = 25;             // each session transcript (logs/<id>.jsonl): its newest entries within this size (0: no limit)
        int memoryMb = 1;                       // each transcript in memory (what the interfaces show): its newest entries within this size, the older ones loaded on demand
        int memoryTotalMb = 100;                // every transcript in memory together: past it, the oldest entries of each dropped (on demand again)
        int sleepIdleMinutes = 0;               // idle this long, the agent of a session ends until its next prompt (0: never, else 60 at least)
        int memoryEntries = 0;                  // also at most this number of entries in memory per transcript (0: off, the size only)
        std::string sessionsContext = "auto";   // the context of the other sessions at most (the spawn of the global session may ask its own), like globalContext
        std::string keepWarm = "off";           // off | chosen (the sessions marked, /keepwarm) | all: an idle session woken up before its prompt cache expires
        std::string sessionPolicy = "parent-child";  // who acts on whom (Tree.hpp): parent-child-strict | parent-child | siblings | all-levels | cross-tree
        std::string annexToGlobal = "none";      // what an annex session reaches: none | globals | sub-globals (globals and sub-globals)
        int keepWarmTtl = 5;                    // minutes the prompt cache of the agent lives: 5 or 60 (a 1 h cache); 0: auto (as each session's turns write it)
        int keepWarmMargin = 45;                // seconds before it expires: the wake-up then
        int keepWarmHours = 2;                  // kept warm for so long after the last real prompt (0: always)
        int updateAskTokens = 100000;           // /update sessions reading more than that again: asked first
        bool queueProtect = true;               // queued prompts not typed by the user never taken back from the prompt line (↑, Esc)
        std::string queueGiven = "auto";        // a prompt queued while the turn runs: given to claude while a tool runs, taken at its next step - auto (all of them when they go
                                                // together, else one a step) | one (one a step) | step (all at once) - | end (kept here, editable, F8 sends it now; after the turn)
        double budget = 0.0;
        bool questionsToGlobal = true;          // the questions of the sub-sessions shown on the global session (their own one: greyed)
        bool globalAnswers = false;             // the global session may choose the answer of a question of a sub-session
        bool bypassToGlobal = true;             // what a sub-session that never asks (bypassPermissions, auto, dontAsk) still asks: decided by the global session
        bool globalFork = false;                // the global session may fork a sub-session (MCP session_fork)
        bool archiveOneShot = true;             // a session the global session started for one task (session_spawn one_shot) is closed to the trash once its answer is relayed
        bool globalEdit = false;                // the global session may rewrite the conversation of a sub-session (MCP session_edit)
        bool globalPromptWrite = false;         // the global session may rewrite its own system prompt (MCP config_write global_prompt)
        bool sessionsPromptWrite = true;        // the global session may rewrite the system prompt of the sub-sessions (MCP config_write sessions_prompt)
        std::string sessionsPrompt{};           // system prompt of the sub-sessions: <config dir>/sessions.md when load() finds no [sessions] prompt (empty in the file: none)

        /* mcp */
        std::map<std::string, bool> mcpTools;   // [mcp_tools] <tool> = false: a tool of the global session off (missing: on)
        std::vector<std::string> mcpServers;    // [mcp] servers: "name: command args" | "name: https://url", given to the global session
        std::string mcpShared = "off";          // [mcp] shared: off | custom (the servers above to every sub-session, of every agent) | all (xcluster's own too)
        std::string mcpCodeMode = "auto";       // [mcp] code_mode: xcluster's tools through scripts - auto (learned from use) | on | off
        bool mcpCodeExternal = true;            // [mcp] code_external: the custom servers through scripts (execute), their tools out of its list
        std::vector<std::string> mcpDirectServers = {"blender", "roblox", "rbx"}; // [mcp] direct_servers: custom servers kept direct (a name containing one)
        std::string mcpCodeDefault = "auto";    // [mcp] code_default: the route of a custom server - auto | internal | external | direct
        std::map<std::string, std::string> mcpSources; // [mcp_sources] name = route: the route of one server (over code_default)
        std::string mcpStatsPeriod = "7d";      // [mcp] code_stats_period: the period of the stats of the Code mode page - 1d | 7d | 30d | all
        std::vector<std::string> pluginRepos;   // [plugins] repos: links of repositories (plugins / skills offered)
        std::map<std::string, bool> pluginSelect; // [plugins.select] "<repository>:<name>" ("<repository>:*": all) = installed
        std::map<std::string, bool> pluginOff;  // [plugins.off] "<repository>:<name>" = installed but turned off
        std::map<std::string, bool> pluginAuto; // [plugins.auto] "<slug>" = false: never pulled by itself (synced by hand only)
        std::map<std::string, bool> pluginPaused; // [plugins.paused] "<slug>" = true: every item of the source turned off, kept installed
        int pluginSyncHours = 24;               // [plugins] sync_hours: the sources pulled again every N hours (0: at the start of the core only)
        std::string pluginSkillsDir;            // [plugins] skills_dir: the skills of the sessions (skill_create / skill_install); empty: <data>/skills
        std::vector<std::string> pluginSkillLinks = {"claude", "codex"}; // [plugins] skill_links: the agents they are linked for (claude | codex |
                                                // opencode | qwen | gemini | agents | a folder)

        cluster::VoiceConf voice;
        cluster::ServiceConf service;
        cluster::ServicesConf services;
        cluster::UsageConf usage;
        cluster::LimitsConf limits;
        cluster::PolicyConf policy;
        cluster::ImagesConf images;
        cluster::WebConf web;
        cluster::AttachConf attach;
        cluster::UserConf user;
        int machineDays = 30;                   // the map of this computer older: a sync proposed at start (0: never)
        std::string voiceForce;                 // --voice <mode>: the voice on in this mode for this run (over the file)
        std::map<std::string, std::string> keys;
        std::map<std::string, cluster::Style> styles;
        std::map<std::string, cluster::Profile> profiles;
        std::map<std::string, cluster::ProviderConf> providers;
        cluster::OrchConf orch;

        // ---------- Pre-Function -------- //
        _cold void load(void);                              // this object read from the file, in place: not yet in use by other threads (creates the default files on the first run)
        _cold _nodiscard bool reload(void);                 // true when the file changed and was loaded again: a new version published, any thread at any time
        _nodiscard cluster::Config& current(void) const;    // the version to read now (from any version of this config)
        _cold _nodiscard const cluster::Style& currentStyle(void) const;
        _cold _nodiscard std::string command(const std::string& driver) const;
        _cold _nodiscard static std::optional<std::string> contextWindow(const std::string& value); // auto | a size in contextBounds() (200 = 200k, 500000, 1M): "auto" or "<n>k" / "1M"; nullopt: not one
        _cold _nodiscard static std::string contextBounds(void); // "100k to 1M": the sizes contextWindow takes
        _cold _nodiscard static std::string check(const std::string& text);   // a config.toml text: its parse error ("" valid)

        // ---------- Function -------- //
        _nodiscard inline const std::filesystem::path& path(void) const {return this->_path;};
        _nodiscard inline const std::string& error(void) const          {return this->_error;};   // last parse error (the previous values are kept)
        _nodiscard inline bool mcpTool(const std::string& tool) const   {return !this->mcpTools.contains(tool) || this->mcpTools.at(tool);};  // on for the global session

        // ------------ Operator ---------- //
        _nodiscard bool operator==(const Config&) const = default;

        // ---------- Constructor -------- //
        _cold Config(void);

        // ----------- Destructor --------- //
        _cold ~Config() = default;
};

// [sessions] keep_warm_ttl as written: 5 / 60 (minutes; "5m", "1h" too), auto -> 0, an old number -> the nearest of 5 / 60, else fallback
_nodiscard int keep_warm_ttl_parse(const std::string& value, const int fallback);

} // namespace end

#endif /* CLUSTER_CONFIG_H */
