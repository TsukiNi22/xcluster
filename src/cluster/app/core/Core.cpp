/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Core.cpp

File Description:
##  The core: started, stopped, set up, run
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#define _IOManip
#include <utils/utils.hpp>
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/desktop/Icons.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/app/Core.hpp"
#include "cluster/app/Apk.hpp"
#include "cluster/web/Web.hpp"
#include <unordered_map>
#include <unordered_set>
#include <sys/wait.h>
#include <iostream>
#include <unistd.h>
#include <cstring>
#include <csignal>
#include <fstream>
#include <iomanip>
#include <cstdlib>
#include <cerrno>
#include <thread>
#include <chrono>
#include <set>

/* tools */
_cold static std::optional<std::string> choice_(const std::string& value, const std::vector<std::string>& choices)
{
    if (std::find(choices.begin(), choices.end(), value) != choices.end()) return std::nullopt;
    std::string list;
    for (const std::string& choice: choices)
        list += (list.empty() ? "" : " | ") + choice;
    return "'" + value + "' is not one of: " + list;
}

_cold std::vector<int> cluster::interface_pids(void)
{
    // the terminals / windows of this install and this core (the same binary path, the same socket), not this one; not the
    // core itself, its service, its MCP servers nor a headless command
    std::vector<int> found;
    const std::string mine = cluster::self_exe().string();
    const char* env = std::getenv("XCLUSTER_SOCKET");
    const std::string socket = env != nullptr ? env : "";
    std::error_code error;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator("/proc", error)) {
        const std::string name = entry.path().filename().string();
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](const char c) {return std::isdigit(static_cast<unsigned char>(c));})) continue;
        const int pid = std::stoi(name);
        if (pid == ::getpid()) continue;
        if (std::filesystem::exists(cluster::runtime_dir() / "supervisors" / name, error)) continue; // a supervisor: it watches, it is not one of its interfaces
        std::string exe = std::filesystem::read_symlink(entry.path() / "exe", error).string();
        if (error) continue;
        if (exe.ends_with(" (deleted)")) exe.resize(exe.size() - 10);
        if (exe != mine) continue;
        std::ifstream args(entry.path() / "cmdline", std::ios::binary);
        std::vector<std::string> argv;
        for (std::string arg; std::getline(args, arg, '\0');)
            argv.push_back(arg);
        if (argv.size() > 1 && !argv[1].starts_with("-")) continue; // serve, service, mcp, list...
        std::ifstream variables(entry.path() / "environ", std::ios::binary);
        std::string theirs;
        for (std::string var; std::getline(variables, var, '\0');)
            if (var.starts_with("XCLUSTER_SOCKET=")) theirs = var.substr(22);
        if (theirs == socket) found.push_back(pid);
    }
    return found;
}

/* app */
_cold void cluster::App::start(void)
{
    // 1 s tick: config reload, task queue, trash purge, voice confirmations
    this->ticker = cluster::guarded([this]() {
        int ms = 0;
        // what one of them throws stays here (a state of an unexpected shape, a file gone): this thread ending ends the core and every session
        const std::function<void(const char*, const std::function<void(void)>&)> guarded = [](const char* what, const std::function<void(void)>& run) {
            try {
                run();
            } catch (const std::exception& e) {
                cluster::debug("core", std::string("the tick of ") + what + ": " + e.what());
            }
        };
        while (this->running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (this->voice) guarded("the voice", [this]() {this->voice->tick();});
            if ((ms += 100) < 1000) continue;
            ms = 0;
            (void)guarded("the manager", [this]() {this->manager->tick();});
            if (this->web) guarded("the web access", [this]() {this->web->tick();});
        }
    });
}

_cold void cluster::App::stop(void)
{
    // stopped, never destroyed: the threads of the requests still running (a long poll of an interface, a slow page, a wait of 110 s) use them to
    // the end; nothing is freed under them (a crash at the quit, the watcher then starting a core nobody wants), main ends the process at once after
    this->running = false;
    if (this->ticker.joinable()) this->ticker.join();
    if (this->manager) this->manager->closing();
    if (this->manager) this->manager->setWeb(nullptr);
    if (this->manager) this->manager->setVoice(nullptr);
    if (this->web) this->web->stop();
    if (this->voice) this->voice->halt();
    if (this->control) this->control->stop();
    if (this->manager) this->manager->shutdown();
    cluster::end_captures(2000); // a notification waiting for its click, a command still running: ended before the quit
}

/* setup */
_cold void cluster::Core::setup_(void)
{
    const std::function<std::optional<std::string>(const std::string&)> any = utils::arguments::defaultTrueParsingHook;
    const std::function<std::optional<std::string>(const std::string&)> modes = [](const std::string& v) {
        std::vector<std::string> names;
        for (const auto &[mode, description]: cluster::permission_modes())
            names.push_back(mode);
        return choice_(v, names);
    };
    const std::function<std::optional<std::string>(const std::string&)> layouts = [](const std::string& v) {return choice_(v, {"list", "grid", "graph", "hub", "tree", "tabs"});};
    const std::function<std::optional<std::string>(const std::string&)> shells = [](const std::string& v) {return choice_(v, {"bash", "zsh", "fish"});};

    /* front-end */
    this->_parser.setFlag("tty", {"t", "", "tty", ""}, {}, "Terminal interface (fails when stdin / stdout are not a terminal)");
    this->_parser.setFlag("gui", {"g", "", "gui", ""}, {}, "Window interface (fails when it is not built or there is no display)");
    this->_parser.setFlag("ttymode", {"", "", "tty-mode", ""}, {}, "-g: the window shows the terminal interface (a real terminal inside it; [ui] gui_mode = tty keeps it)");
    this->_parser.setFlag("simple", {"", "", "simple", ""}, {}, "The simple interface: what needs you first, a card per session, the same prompt, the useful settings ([ui] mode = simple keeps it)");
    this->_parser.setFlag("ipadkid", {"", "", "ipad-kid", ""}, {}, "The same as --simple");
    this->_parser.setFlag("backend", {"b", "", "backend", "XCLUSTER_BACKEND"}, {{"provider[/model]", true, any}},
        "Backend of the new sessions: claude (default), ollama/<model>, openai/<model>, opencode/<p>/<m>, codex... (auth list)");
    this->_parser.setFlag("instance", {"", "", "instance", ""}, {{"name", true, any}}, "The xcluster to use: main, or an independent instance (created when new); "
        "no start menu");
    this->_parser.setFlag("restore", {"", "", "restore", ""}, {}, "Restore the sessions of the previous run without asking");
    this->_parser.setFlag("fresh", {"", "", "fresh", ""}, {}, "Start clean: the previous sessions go to the trash");
    this->_parser.setFlag("noglobal", {"", "", "no-global", ""}, {}, "No global session for this run");
    this->_parser.setFlag("layout", {"", "", "layout", ""}, {{"layout", true, layouts}}, "list | grid | graph | hub | tree (tabs: the window)");
    this->_parser.setFlag("style", {"", "", "style", ""}, {{"name", true, any}}, "Style of the interface (see the palette)");
    this->_parser.setFlag("voice", {"", "", "voice", ""}, {{"mode", true, [](const std::string& v) {return choice_(v, {"auto", "wake", "push"});}}},
        cluster::display_named("Voice on for this run: auto (every sentence) | wake | push (the service opens xcluster with --voice auto)"));
    this->_parser.setFlag("fork", {"", "", "fork", ""}, {}, "import: a copy of the conversation (Claude Code), the original untouched");
    this->_parser.setFlag("web", {"", "", "web", ""}, {}, "Web access on for this run: a browser of the same LAN drives it after the code shown");
    this->_parser.setFlag("verbose", {"v", "", "verbose", ""}, {}, "service run: the end of the text of every sound heard (tests)");
    this->_parser.setFlag("debug", {"", "", "debug", ""}, {}, "service setup / enable / run: the whole text heard in the journal (tests only)");
    this->_parser.setFlag("follow", {"", "", "follow", ""}, {}, "service logs: the new lines as they come");
    this->_parser.setFlag("yes", {"y", "", "yes", ""}, {}, "machine sync: no question (the scan accepted)");
    this->_parser.setFlag("rescan", {"", "", "rescan", ""}, {}, "Ask at start to sync the map of this computer (even recent or refused)");
    this->_parser.setFlag("linger", {"", "", "linger", ""}, {}, "serve: the core of the interfaces (started by them): it stops when the last one closes");
    this->_parser.setFlag("supervisor", {"", "", "supervisor", ""}, {}, "The supervisor: every xcluster of this computer at a glance (the main one, the "
        "independent ones: their sessions, version, update), F2 details; open, update (smooth / forced, one / all), stop, start them; w: its web access");
    this->_parser.setFlag("every", {"", "", "every", ""}, {{"minutes", true, any}}, "schedule add: repeated every N minutes");
    this->_parser.setFlag("notify", {"", "", "notify", ""}, {}, "schedule add: a desktop notification (not a prompt)");
    this->_parser.setFlag("cron", {"", "", "cron", ""}, {{"expr", true, any}}, "schedule add: a cron expression (\"*/15 9-17 * * mon-fri\")");
    this->_parser.setFlag("days", {"", "", "days", ""}, {{"mon-fri", true, any}}, "schedule add: only these days");
    this->_parser.setFlag("window", {"", "", "window", ""}, {{"09:00-18:00", true, any}}, "schedule add: only inside these hours");
    this->_parser.setFlag("quiet", {"", "", "quiet", ""}, {{"22:00-07:00", true, any}}, "schedule add: never inside these hours");
    this->_parser.setFlag("tz", {"", "", "tz", ""}, {{"zone", true, any}}, "schedule add: the timezone of the above (Europe/Paris)");
    this->_parser.setFlag("until", {"", "", "until", ""}, {{"when", true, any}}, "schedule add: ended after this time");
    this->_parser.setFlag("max-runs", {"", "", "max-runs", ""}, {{"n", true, any}}, "schedule add: ended after N runs");
    this->_parser.setFlag("dry-run", {"", "", "dry-run", ""}, {}, "schedule add: only show when it would fire");
    this->_parser.setFlag("priority", {"", "", "priority", ""}, {{"n", true, any}}, "task add: higher first");
    this->_parser.setFlag("retry", {"", "", "retry", ""}, {{"n", true, any}}, "task add: tried again N times after an error");
    this->_parser.setFlag("timeout", {"", "", "timeout", ""}, {{"minutes", true, any}}, "task add: stopped when running longer");

    /* headless */
    this->_parser.setFlag("name", {"n", "", "name", ""}, {{"name", true, any}}, "spawn: name of the session");
    this->_parser.setFlag("mode", {"m", "", "mode", ""}, {{"mode", true, modes}}, "spawn: permission mode");
    this->_parser.setFlag("profile", {"p", "", "profile", ""}, {{"name", true, any}}, "spawn: profile of the config");
    this->_parser.setFlag("prompt", {"", "", "prompt", ""}, {{"text", true, any}}, "spawn: first prompt");
    this->_parser.setFlag("target", {"", "", "target", ""}, {{"session|folder", true, any}}, "task add: session or folder");
    this->_parser.setFlag("after", {"", "", "after", ""}, {{"t1,t2", true, any}}, "task add: tasks to finish first");
    this->_parser.setFlag("category", {"", "", "category", ""}, {{"category", true, any}}, "list: only this category; label: the category of the session (empty: removed)");
    this->_parser.setFlag("tag", {"", "", "tag", ""}, {{"a,b", true, any}}, "list: only the sessions with these tags; label: the tags of the session (empty: removed)");
    this->_parser.setFlag("state", {"", "", "state", ""}, {{"state", true, any}}, "list: open (default) | archived | all | working | idle...");
    this->_parser.setFlag("force", {"f", "", "force", ""}, {}, "send: ignore the budget");
    this->_parser.setFlag("noreply", {"", "", "no-reply", ""}, {}, "send / spawn typed by the global session in its shell: its answer not sent back to it");
    this->_parser.setFlag("demo", {"", "", "demo", ""}, {}, "A demo: fictional projects, sessions, tasks and schedules in an instance of its own (nothing real is touched or spent; with --web: read only)");
    this->_parser.setFlag("rtk", {"", "", "rtk", "XCLUSTER_RTK"}, {}, "Compact output for an AI (headless commands)");
    this->_parser.setFlag("json", {"j", "", "json", ""}, {}, "Raw JSON output (headless commands)");

    /* misc */
    this->_parser.setFlag("version", {"V", "", "version", ""}, {}, "Print the version");
    this->_parser.setFlag("notes", {"", "", "notes", ""}, {{"version", true, any}}, "Print what this version brings since <version> (its release notes)");
    this->_parser.setFlag("completion", {"", "", "completion", ""}, {{"shell", true, shells}}, "Print the completion script (bash | zsh | fish)");
    this->_parser.setDefaultUsage();
    this->_parser.setHelpHook([this](const utils::arguments::ArgParser&) {this->help_();});
}

_cold std::vector<std::string> cluster::Core::extract_(const int argc, char* argv[])
{
    // ArgParser has no positional arguments: the command and its words are taken out before the parsing
    static const std::unordered_set<std::string> values = {"b", "backend", "layout", "style", "n", "name", "m", "mode", "p", "profile",
        "prompt", "target", "after", "completion", "voice", "every", "category", "tag", "state", "instance"};
    std::vector<std::string> arguments = {argc > 0 ? argv[0] : "xcluster"};
    bool rest = false;

    for (int i = 1; i < argc; ++i) {
        const std::string token = argv[i];
        if (rest || token.size() < 2 || token[0] != '-') {
            this->_words.push_back(token);
            continue;
        }
        if (token == "--") {
            rest = true;
            continue;
        }
        arguments.push_back(token);
        if (token.find('=') != std::string::npos) continue;
        std::string name = token.substr(token.starts_with("--") ? 2 : 1);
        if (!token.starts_with("--")) name = name.substr(name.size() - 1);
        if (values.contains(name) && i + 1 < argc) arguments.push_back(argv[++i]);
    }
    return arguments;
}

_cold void cluster::Core::init(const int argc, char* argv[])
{
    cluster::complete_path(); // its agents found whoever started it
    this->setup_();
    const std::vector<std::string> arguments = this->extract_(argc, argv);
    const utils::arguments::ParsedUsages usages = this->_parser.parse(arguments);
    if (usages.empty()) return;
    if (std::find(arguments.begin(), arguments.end(), "--demo") != arguments.end()) // before anything reads a path: the demo folder, its own socket
        cluster::demo_prepare(std::find(arguments.begin(), arguments.end(), "--web") != arguments.end());

    for (const auto &[id, option, values]: usages[0].arguments) {
        const std::string value = values.empty() ? "" : values[0];
        if (id == "tty") this->_options.frontend = "tty";
        else if (id == "gui") this->_options.frontend = "gui";
        else if (id == "backend") this->_options.backend = value;
        else if (id == "restore") this->_options.restore = "always";
        else if (id == "fresh") this->_options.restore = "never";
        else if (id == "noglobal") this->_options.global = false;
        else if (id == "layout") this->_options.layout = value;
        else if (id == "style") this->_options.style = value;
        else if (id == "rtk") this->_options.rtk = true;
        else if (id == "json") this->_options.json = true;
        else if (id == "version") this->_version = true;
        else if (id == "completion") this->_completion = value;
        else if (id == "force") this->_options.values["force"] = "1";
        else this->_options.values[id] = value;
    }
    const char* rtk = std::getenv("XCLUSTER_RTK");
    if (rtk && std::string(rtk) != "0" && std::string(rtk) != "") this->_options.rtk = true;
    // an instance named: its environment before anything reads a path (the commands too: xcluster list --instance work)
    if (const auto named = this->_options.values.find("instance"); named != this->_options.values.end() && !cluster::demo_enabled()) {
        const std::string& name = named->second;
        if (name.empty() || name.size() > 32 || name == "." || name == ".."
            || !std::all_of(name.begin(), name.end(), [](const unsigned char c) {return std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.';}))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "--instance " + name + ": main, or letters, digits, - _ . (32 at most)");
        // named from inside another instance: its environment left first
        if (std::getenv("XCLUSTER_INSTANCE") != nullptr)
            for (const char* variable: {"XCLUSTER_SOCKET", "XCLUSTER_DATA_DIR", "XCLUSTER_INSTANCE"})
                (void)::unsetenv(variable);
        if (name != "main") cluster::start_instance(name);
    }
}

/* the core watched */
static volatile sig_atomic_t watched_ = 0; // the core of this watcher: its signals passed on to it

_cold static bool supervise_(std::string& restore, int& code)
{
    // serve runs under a small watcher: the core ended by a crash (a signal of a fault, an abort) is started again with its sessions
    // restored; a normal end (its quit, its last interface gone, a stop: SIGTERM / SIGINT / SIGKILL) ends the watcher too; an update runs
    // the new binary in place (the same pid): still watched. Another core answering already, or 5 crashes in 10 minutes: no more restarts.
    // true: this process was the watcher (code: its exit); false: this process is the core
    if (std::getenv("XCLUSTER_SUPERVISED") != nullptr || std::getenv("XCLUSTER_NO_SUPERVISOR") != nullptr || cluster::demo_enabled()) return false;
    {
        cluster::Config config; // [ui] restart_core off: no watcher
        config.load();
        if (!config.restartCore) return false;
    }
    std::vector<std::int64_t> crashes;
    if (const char* before = std::getenv("XCLUSTER_CRASHES"); before != nullptr) { // started again by itself after a crash: the ones before
        for (const std::string& at: cluster::split(before, ','))
            if (!at.empty()) crashes.push_back(std::atoll(at.c_str()));
        (void)::unsetenv("XCLUSTER_CRASHES");
    }
    for (;;) {
        const pid_t child = ::fork(); // xstyle: ignore LU-SYSCALL (the watcher: a process of its own around the core)
        if (child < 0) return false; // no watcher: the core runs here
        if (child == 0) {
            (void)::setenv("XCLUSTER_SUPERVISED", "1", 1); // the core (and the binaries it runs in place): never watched twice
            if (!crashes.empty()) restore = "always";
            return false;
        }
        (void)::unsetenv("XCLUSTER_UPGRADED_FROM"); // said once, by this core only
        watched_ = child;
        for (const int signal: {SIGTERM, SIGINT, SIGHUP, SIGQUIT})
            (void)std::signal(signal, [](const int s) {
                if (watched_ > 0) (void)::kill(watched_, s);
            });
        int status = 0;
        while (::waitpid(child, &status, 0) == -1 && errno == EINTR) {}
        watched_ = 0;
        const int signal = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
        const bool crashed = signal == SIGSEGV || signal == SIGABRT || signal == SIGBUS || signal == SIGFPE || signal == SIGILL;
        if (!crashed) {
            code = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
            return true;
        }
        const std::int64_t now = cluster::now();
        std::erase_if(crashes, [now](const std::int64_t at) {return now - at > 600;});
        crashes.push_back(now);
        if (crashes.size() > 5) {
            std::cerr << cluster::display_named("xcluster: the core crashed ") << crashes.size() << " times in 10 minutes (signal " << signal << "): not started again" << std::endl;
            code = 1;
            return true;
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (cluster::Control::alive()) { // an interface started another one meanwhile: it is the core now
            code = 0;
            return true;
        }
        std::cerr << cluster::display_named("xcluster: the core (pid ") << child << ") crashed (signal " << signal << "): started again from the binary on disk, its sessions restored" << std::endl;
        // the binary on disk, never this image in memory: a core that crashed while stopping for an update comes back on the new version
        std::string list;
        for (const std::int64_t at: crashes)
            list += (list.empty() ? "" : ",") + std::to_string(at);
        cluster::restart_exec(list); // back: the exec failed, this image forked again
    }
}

/* run */
_cold void cluster::Core::run(void)
{
    if (this->_version) {
        std::cout << "xcluster " << CLUSTER_VERSION << std::endl; // always xcluster: read by binary_version (the updates), whatever its name here
        return;
    }
    if (this->_options.values.contains("notes")) { // what this binary brings since a version (read by an older core for its update popup)
        for (const std::string& note: cluster::release_notes(this->_options.values.at("notes")))
            std::cout << note << "\n";
        std::cout << std::flush;
        return;
    }
    if (!this->_completion.empty()) {
        this->completion_();
        return;
    }
    if (this->_words.empty()) {
        this->_exit = this->ui_();
        return;
    }
    const std::string& cmd = this->_words[0];
    if (cmd == "mcp") this->_exit = cluster::mcp_serve();
    else if (cmd == "mcp-call") this->_exit = cluster::mcp_call_cli(this->_words.size() > 1 ? this->_words[1] : "");
    else if (cmd == "mcp-run") this->_exit = cluster::mcp_run(this->_words.size() > 1 ? this->_words[1] : "");
    else if (cmd == "demo-agent") this->_exit = cluster::demo_agent();
    else if (cmd == "__complete") this->complete_(this->_words.size() > 1 ? this->_words[1] : "");
    else if (cmd == "serve") {
        int code = 0;
        if (supervise_(this->_options.restore, code)) { // the watcher: done when its core ended for good
            this->_exit = code;
            return;
        }
        this->_exit = this->ui_(true);
    } else if (cmd == "auth") this->_exit = this->auth_();
    else if (cmd == "engines") this->_exit = this->engines_();
    else if (cmd == "docs") this->_exit = this->docs_();
    else if (cmd == "app") this->_exit = this->app_();
    else if (cmd == "name") this->_exit = this->name_();
    else if (cmd == "vt-test") this->_exit = cluster::vt_test(this->_words);
    else if (cmd == "__pdf") { // a page to a PDF, by the window's toolkit (the token statistics export)
        #ifdef CLUSTER_GUI
            this->_exit = this->_words.size() > 2 ? cluster::gui_pdf(this->_words[1], this->_words[2]) : 1;
        #else
            this->_exit = 1;
        #endif
    } else if (cmd == "icon") this->_exit = this->icon_();
    else if (cmd == "web" && this->_words.size() > 1 && (this->_words[1] == "trust-ca" || this->_words[1] == "untrust-ca")) this->_exit = this->trustCa_();
    else if (cmd == "machine") this->_exit = this->machine_();
    else if (cmd == "service") this->_exit = cluster::service_command(this->_words, {this->_options.values.contains("verbose"),
        this->_options.values.contains("debug"), this->_options.values.contains("follow")});
    else if (cmd == "help") this->help_();
    else this->_exit = this->headless_();
}

_cold bool cluster::Core::otherBuild_(const bool window)
{
    // the core running is of another build (installed again, older or newer): asked - replace it (its interfaces and it
    // stopped, this build started) or quit without anything; true: go on (the same build, or replaced)
    std::string theirs = "an older one (before 1.4.0)";
    std::string build;
    bool older = false; // it answered without hello: a version before it
    for (int i = 0; i < 30; ++i) {
        try {
            const cluster::Json r = cluster::Control::request({{"cmd", "hello"}});
            if (r.value("ok", false)) {
                build = r["data"].value("build", std::string());
                theirs = r["data"].value("version", std::string()) + " (" + build + ")";
                break;
            }
            older = r.value("error", std::string()).find("unknown command") != std::string::npos;
            if (older) break;
        } catch (const utils::exception::IException&) {}
        // not answered (a core stopping, starting): asked again a moment; gone: this one starts its own, nothing asked
        if (!cluster::Control::alive()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    if (build == cluster::build_id()) return true;
    if (build.empty() && !older) return true; // never answered (stuck): left to the attach, which tells it
    const std::vector<int> interfaces = cluster::interface_pids();
    const std::string question = cluster::display_named("xcluster " + theirs + " runs the core of your sessions; this one is " + cluster::build_id() + ".\n\n"
        "Replace it: its terminals / windows (" + std::to_string(interfaces.size()) + ") and its core stopped (the sessions kept: resumed by this one), "
        "this version started.\nForce the switch: nothing waited for - its turns and its background shells / agents stopped now, then continued / run "
        "again by this version; its terminals / windows kept, they follow the new core (an Updating popup on them meanwhile).\nQuit: nothing changed "
        "(open the other version, or close it first).\n\nIts service, if any, runs on: xcluster service restart.");
    int choice = -1;
    #ifdef CLUSTER_GUI
        if (window) choice = cluster::gui_choice(cluster::display_named("xcluster: another version runs"), question, {"Replace it", "Force the switch", "Quit"});
    #endif
    if (!window) {
        std::cout << question << "\n\n[r] replace it   [f] force the switch   [q] quit (default) > " << std::flush;
        std::string answer;
        (void)std::getline(std::cin, answer);
        const std::string picked = cluster::lower(cluster::trim(answer));
        choice = picked == "r" ? 0 : picked == "f" ? 1 : 2;
    }
    if (choice != 0 && choice != 1) {
        if (!window) std::cout << "nothing changed" << std::endl;
        return false;
    }
    const bool force = choice == 1;
    // what it has going, handed to this version (handoff.json, applied by the new core) - never waited for: its web access open, the
    // turns it runs (stopped now, continued by the new core), the prompts of its queues (taken out of it, sent again)
    cluster::Json handoff = {{"web", false}, {"turns", cluster::Json::array()}, {"queued", cluster::Json::object()}, {"at", cluster::now()}};
    try {
        const cluster::Json web = cluster::Control::request({{"cmd", "web"}});
        if (web.value("ok", false)) handoff["web"] = web["data"].value("on", false);
    } catch (const utils::exception::IException&) {}
    try {
        const cluster::Json list = cluster::Control::request({{"cmd", "list"}});
        for (const cluster::Json& s: list.value("data", cluster::Json::array())) {
            const std::string id = s.value("id", std::string());
            const std::string state = s.value("state", std::string());
            if (id.empty()) continue;
            if (state == "working" || state == "permission") handoff["turns"].push_back(id);
            cluster::Json taken = cluster::Json::array();
            for (int n = std::min(50, s.value("queued", 0)); n > 0; --n) { // the newest first: put back in order
                const cluster::Json q = cluster::Control::request({{"cmd", "unqueue"}, {"session", id}});
                if (!q.value("ok", false) || !q["data"].is_object()) break;
                taken.insert(taken.begin(), q["data"]);
            }
            if (!taken.empty()) handoff["queued"][id] = taken;
        }
    } catch (const utils::exception::IException&) {}
    if (force) {
        // forced: its background shells / agents stopped (run again by the sessions after the switch), its turns stopped (continued)
        handoff["background"] = cluster::Json::object();
        try {
            const cluster::Json agents = cluster::Control::request({{"cmd", "agents"}});
            for (const cluster::Json& a: agents.value("data", cluster::Json::array())) {
                if (a.value("status", std::string()) != "running" || a.value("taskId", std::string()).empty()) continue;
                const std::string session = a.value("session", std::string());
                handoff["background"][session].push_back({{"kind", a.value("kind", std::string("agent"))}, {"description", a.value("description", std::string())},
                    {"prompt", a.value("prompt", std::string())}});
                (void)cluster::Control::request({{"cmd", "agent_stop"}, {"session", session}, {"task", a.value("taskId", std::string())}});
            }
        } catch (const utils::exception::IException&) {}
        for (const cluster::Json& id: handoff["turns"])
            try {
                (void)cluster::Control::request({{"cmd", "interrupt"}, {"session", id.get<std::string>()}});
            } catch (const utils::exception::IException&) {}
    }
    try {
        cluster::write_json(cluster::data_dir() / "handoff.json", handoff);
    } catch (const utils::exception::IException&) {}
    if (force) {
        // the old core asked to update itself to the binary on disk (this one): its terminals / windows follow it with its Updating popup,
        // nothing left running holds it back; refused (another binary, ignored...) or too long: stopped by hand below
        bool asked = false;
        try {
            const cluster::Json hello = cluster::Control::request({{"cmd", "hello"}});
            if (hello.value("ok", false) && hello["data"].value("binary", std::string()) == cluster::self_exe().string())
                asked = cluster::Control::request({{"cmd", "upgrade"}, {"action", "update"}}).value("ok", false);
        } catch (const utils::exception::IException&) {}
        if (!window) std::cout << (asked ? "switching: the old core updates itself to this version, its terminals / windows follow it…" : "switching: the old core stopped…") << std::flush;
        for (int i = 0; asked && i < 150; ++i) { // 15 s at most (a turn that ignores its interrupt): then stopped by hand below
            try {
                const cluster::Json hello = cluster::Control::request({{"cmd", "hello"}});
                if (hello.value("ok", false) && hello["data"].value("build", std::string()) == cluster::build_id()) {
                    if (!window) std::cout << " done (" << handoff["turns"].size() << " turn(s) continued, " << handoff["background"].size()
                        << " session(s) asked to run their background again)" << std::endl;
                    return true;
                }
            } catch (const utils::exception::IException&) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!window) std::cout << (asked ? " still busy: stopped by hand" : "") << std::endl;
    }
    if (!window) std::cout << "taken over: " << handoff["turns"].size() << " running turn(s) (continued), " << handoff["queued"].size()
        << " session(s) with queued prompts" << (handoff["web"].get<bool>() ? ", the web access (opened again)" : "") << std::endl;
    // its interfaces first (they would start their core again), then its watcher (it would start it again) and the core; waited for
    // (10 s, then killed). Forced: the interfaces of this binary kept (they follow the new core by themselves, same terminal / window)
    std::vector<int> stopped;
    for (const int pid: interfaces) {
        std::error_code same;
        if (force && std::filesystem::read_symlink("/proc/" + std::to_string(pid) + "/exe", same).string().starts_with(cluster::self_exe().string())) continue;
        (void)::kill(pid, SIGTERM);
        stopped.push_back(pid);
    }
    const int core = cluster::Control::corePid();
    if (core > 0) {
        std::ifstream stat("/proc/" + std::to_string(core) + "/stat");
        std::string line;
        std::getline(stat, line);
        const std::size_t close = line.rfind(')');
        int parent = 0;
        if (close != std::string::npos) std::istringstream(line.substr(close + 2)) >> std::ws >> line >> parent; // "S <ppid>"
        std::error_code error;
        const std::string exe = parent > 1 ? std::filesystem::read_symlink("/proc/" + std::to_string(parent) + "/exe", error).filename().string() : "";
        if (exe.starts_with("xcluster")) (void)::kill(parent, SIGTERM); // its watcher (restart_core): ends with it, never restarts it
        (void)::kill(core, SIGTERM);
    }
    for (int i = 0; i < 100 && (cluster::Control::alive() || (core > 0 && ::kill(core, 0) == 0)); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (core > 0 && ::kill(core, 0) == 0) (void)::kill(core, SIGKILL);
    for (const int pid: stopped)
        if (::kill(pid, 0) == 0) (void)::kill(pid, SIGKILL);
    std::error_code error;
    if (!cluster::Control::alive()) std::filesystem::remove(cluster::socket_path(), error); // left by a killed one
    if (!window) std::cout << "replaced: this version starts" << std::endl;
    return true;
}
