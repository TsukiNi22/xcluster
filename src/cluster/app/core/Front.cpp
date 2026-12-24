/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Front.cpp

File Description:
##  The core: the front-ends run (interfaces, headless, print)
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

_cold static bool tty_(void)
{
    return ::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO);
}

_cold static bool foreground_(void)
{
    // the process group the terminal reads for: not started with & (nor sent to the background)
    const pid_t group = ::tcgetpgrp(STDIN_FILENO);
    return group == -1 || group == ::getpgrp();
}

_cold static bool display_(void)
{
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    const char* x11 = std::getenv("DISPLAY");
    return (wayland && *wayland) || (x11 && *x11);
}

_cold static bool interrupted_run_(void)
{
    // the previous run of this instance left sessions (or a global conversation) and did not end by a quit of the user (state.json "quit")
    try {
        const std::optional<cluster::Json> state = cluster::read_json(cluster::data_dir() / "state.json");
        if (!state || !state->is_object() || state->value("quit", false)) return false;
        for (const cluster::Json& s: state->value("sessions", cluster::Json::array()))
            if (s.is_object() && (!s.value("global", false) || !s.value("claude_id", std::string()).empty())) return true;
    } catch (const std::exception&) {} // a state of another shape: the usual start (its menu)
    return false;
}

_cold int cluster::Core::ui_(const bool serve)
{
    (void)cluster::build_id(); // its build read now (the binary may be installed again while it runs)
    cluster::App& app = *new cluster::App(); // never destroyed (App::stop): what still runs at the quit uses it until the end of the process
    app.options = this->_options;
    if (this->_options.values.contains("voice")) app.config.voiceForce = this->_options.values.at("voice");
    app.config.load();
    if (!app.config.error().empty()) std::cerr << cluster::display_named("xcluster: config error (defaults used): ") << app.config.error() << std::endl;
    if (!this->_options.backend.empty()) app.config.backend = this->_options.backend;
    if (!this->_options.global) app.config.globalEnabled = false;
    (void)app.config.currentStyle();
    const bool supervisorCore = serve && std::getenv("XCLUSTER_SUPERVISOR") != nullptr; // the web access of the supervisor: its own port
    if (std::getenv("XCLUSTER_INSTANCE") != nullptr) app.config.web.enabled = false; // an independent instance: no port taken from the main one
    if (supervisorCore) {
        app.config.web.enabled = true;
        app.config.web.port = app.config.web.supervisorPort;
        // its supervisor gone (quit, crash): this core with it, its web access never left open
        if (const char* owner = std::getenv("XCLUSTER_SUPERVISOR_PID"); owner != nullptr && std::atoi(owner) > 1) {
            const int pid = std::atoi(owner);
            cluster::guarded([pid]() {
                const std::function<bool(void)> alive = [pid]() { // there, and not a zombie waiting for its parent (a crash)
                    if (::kill(pid, 0) != 0 && errno != EPERM) return false;
                    std::ifstream stat("/proc/" + std::to_string(pid) + "/stat");
                    std::string line;
                    std::getline(stat, line);
                    const std::size_t close = line.rfind(')');
                    return close == std::string::npos || close + 2 >= line.size() || line[close + 2] != 'Z';
                };
                while (alive())
                    std::this_thread::sleep_for(std::chrono::seconds(2));
                (void)::kill(::getpid(), SIGTERM);
            }).detach();
        }
    }
    cluster::install_icon(); // the menu, the dock and the notifications show it

    // Front-end: forced (fails when impossible) or auto (terminal first, then window)
    std::string frontend = this->_options.frontend.empty() ? app.config.frontend : this->_options.frontend;
    #ifdef CLUSTER_GUI
        const bool gui = true;
    #else
        const bool gui = false;
    #endif
    if (!serve && frontend == "tty" && !tty_())
        throw utils::exception::ErrorException(utils::exception::InternalCode::CliTTY, "--tty: stdin / stdout are not a terminal");
    if (!serve && frontend == "gui" && !gui)
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "--gui: the window front-end is not built (Qt6 Widgets missing at build time)");
    if (!serve && frontend == "gui" && !display_())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "--gui: no display ($WAYLAND_DISPLAY / $DISPLAY)");
    if (!serve && frontend != "tty" && frontend != "gui") {
        // started with &: a window (it runs fine in the background), never a terminal interface left stopped there
        if (tty_() && (foreground_() || !gui || !display_())) frontend = "tty";
        else if (gui && display_()) frontend = "gui";
        else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no terminal and no window available");
    }
    if (!serve && frontend == "tty" && !foreground_())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the terminal interface runs in the foreground only (not with &): "
            "xcluster alone; in the background: xcluster --gui & or xcluster serve &");

    // the supervisor (--supervisor, or chosen in the menu): its view first; an instance chosen there opened as usual after it
    bool supervise = !serve && (this->_options.values.contains("supervisor") || std::getenv("XCLUSTER_SUPERVISOR") != nullptr)
        && std::getenv("XCLUSTER_INSTANCE") == nullptr;
    const std::function<bool(void)> supervisor = [&]() {
        (void)::unsetenv("XCLUSTER_SUPERVISOR"); // what it starts (the cores of the instances) never thinks it is the supervisor
        // known as a supervisor: a core it stops never closes it with its own interfaces
        const std::filesystem::path mark = cluster::runtime_dir() / "supervisors" / std::to_string(::getpid());
        std::error_code marked;
        std::filesystem::create_directories(mark.parent_path(), marked);
        std::ofstream(mark) << "supervisor";
        struct Unmark {
            std::filesystem::path path;
            ~Unmark() {std::error_code e; std::filesystem::remove(this->path, e);}
        } unmark{mark};
        std::string open;
        #ifdef CLUSTER_GUI
            if (frontend == "gui") (void)cluster::supervisor_gui(open);
            else (void)cluster::supervisor_tty(open);
        #else
            (void)cluster::supervisor_tty(open);
        #endif
        if (cluster::upgrade_requested() || open.empty()) return false;
        cluster::supervisor_env(open);
        app.options = this->_options;
        return true;
    };
    if (supervise && !supervisor()) return 0;
    // the opt-in [ui] start_instance = last: a bare start of an interface (nothing named, nothing isolated or headless) goes to the one opened last
    const bool upgraded = std::getenv("XCLUSTER_UPGRADED_FROM") != nullptr;
    if (!supervise && !serve && !upgraded && app.config.startInstance == "last" && this->_options.restore.empty() && !cluster::demo_enabled() && std::getenv("XCLUSTER_SOCKET") == nullptr
        && std::getenv("XCLUSTER_NO_MENU") == nullptr && !this->_options.values.contains("voice") && !this->_options.values.contains("instance")
        && (frontend == "gui" || std::getenv("XCLUSTER_WEB_TTY") == nullptr))
        if (const std::string last = cluster::last_instance(); last != "main") cluster::start_instance(last);
    // the previous run stopped under it (an update, a reboot, a logout, a restart, a crash), not quit by the user: its sessions come back by
    // themselves, as an independent instance's do, never the menu of the start in between (an interface run again by an update: the same)
    if (!supervise && !serve && this->_options.restore.empty() && app.config.restore != "never"
        && (upgraded || (!cluster::Control::alive() && interrupted_run_()))) {
        cluster::debug("core", "the previous run stopped without a quit of the user: its sessions restored, no start menu");
        this->_options.restore = "always";
        app.options = this->_options;
    }
    // the menu of the start (always, in a terminal that is really there): what to open or start; an isolated run (tests, the demo, a web terminal) has none
    if (!supervise && !serve && frontend == "tty" && app.config.startMenu && this->_options.restore.empty() && !cluster::demo_enabled() && std::getenv("XCLUSTER_SOCKET") == nullptr
        && std::getenv("XCLUSTER_WEB_TTY") == nullptr && std::getenv("XCLUSTER_NO_MENU") == nullptr && !this->_options.values.contains("voice") && !this->_options.values.contains("instance")) {
        const cluster::StartChoice choice = cluster::start_menu(CLUSTER_VERSION);
        if (choice.kind == cluster::StartChoice::Kind::Quit) return 0;
        if (choice.kind == cluster::StartChoice::Kind::Supervisor && !supervisor()) return 0;
        if (choice.kind == cluster::StartChoice::Kind::Restore) this->_options.restore = "always";
        else if (choice.kind == cluster::StartChoice::Kind::New) this->_options.restore = "never";
        else if (choice.kind == cluster::StartChoice::Kind::Independent) cluster::start_instance(choice.instance);
        app.options = this->_options;
    }
    #ifdef CLUSTER_GUI
        // the window: the same choices in its dialog (connect / restore / start new / an independent instance / quit), never opened silently
        if (!supervise && !serve && frontend == "gui" && app.config.startMenu && this->_options.restore.empty() && !cluster::demo_enabled() && std::getenv("XCLUSTER_SOCKET") == nullptr
            && std::getenv("XCLUSTER_NO_MENU") == nullptr && !this->_options.values.contains("voice") && !this->_options.values.contains("instance")) {
            const cluster::StartChoice choice = cluster::start_menu_buttons(CLUSTER_VERSION, [](const std::string& title, const std::string& text, const std::vector<std::string>& buttons) {
                return cluster::gui_choice(title, text, buttons);
            });
            if (choice.kind == cluster::StartChoice::Kind::Quit) return 0;
            if (choice.kind == cluster::StartChoice::Kind::Supervisor && !supervisor()) return 0;
            if (choice.kind == cluster::StartChoice::Kind::Restore) this->_options.restore = "always";
            else if (choice.kind == cluster::StartChoice::Kind::New) this->_options.restore = "never";
            else if (choice.kind == cluster::StartChoice::Kind::Independent) cluster::start_instance(choice.instance);
            app.options = this->_options;
        }
    #endif
    // the instance opened, for [ui] start_instance = last
    if (!serve && !upgraded && !cluster::demo_enabled() && std::getenv("XCLUSTER_WEB_TTY") == nullptr
        && (std::getenv("XCLUSTER_SOCKET") == nullptr || std::getenv("XCLUSTER_INSTANCE") != nullptr))
        cluster::record_instance();

    // Core: one per user (control socket), previous sessions, global session. An interface attaches to the core running, or to
    // one started for it (a process of its own: several terminals / windows at once, all in sync; the core goes on until the
    // last one closes); a core already running for serve: told before anything starts (no session, no thread left behind)
    const bool linger = serve && this->_options.values.contains("linger");
    if (serve && cluster::Control::alive())
        throw utils::exception::ErrorException(utils::exception::InternalCode::AlreadyRunning, cluster::display_named("xcluster already runs (") + cluster::socket_path().string()
            + "): its terminal or window is open elsewhere, or its service runs (xcluster service status); drive it with the headless commands "
            "(xcluster list, send...) or its web access, or close it first");
    std::vector<std::string> coreArgs; // the options of this run that are the core's
    if (this->_options.restore == "always") coreArgs.push_back("--restore");
    if (this->_options.restore == "never") coreArgs.push_back("--fresh");
    if (!this->_options.global) coreArgs.push_back("--no-global");
    if (this->_options.values.contains("web")) coreArgs.push_back("--web");
    if (this->_options.values.contains("voice")) coreArgs.insert(coreArgs.end(), {"--voice", this->_options.values.at("voice")});
    if (!serve && app.config.sharedCore && cluster::Control::alive() && !this->otherBuild_(frontend == "gui"))
        return 0; // a core of another build kept: quit without anything
    const bool attached = !serve && app.config.sharedCore && (cluster::Control::alive() || cluster::start_core(coreArgs));
    cluster::debug_role(serve ? "core" : attached ? (std::getenv("XCLUSTER_WEB_TTY") != nullptr ? "web terminal" : frontend == "gui" ? "window" : "terminal")
        : (frontend == "gui" ? "window+core" : "terminal+core"));
    cluster::debug("core", serve ? std::string("started (") + (linger ? "by an interface: it stops with the last one" : cluster::display_named("xcluster serve")) + ")"
        : attached ? "interface attached to the core " + cluster::socket_path().string() : "this interface is the core (shared core off)");
    try {
    if (attached) {
        // an interface of the core: its state kept in sync, its actions run by the core (its voice, its web access, its sessions)
        app.manager = std::make_unique<cluster::Manager>(app.config);
        try {
            app.manager->attach();
        } catch (const utils::exception::IException& e) {
            // a xcluster of a version before the shared core: it can't take interfaces
            throw utils::exception::ErrorException(utils::exception::InternalCode::AlreadyRunning, cluster::display_named("a xcluster of an older version runs (")
                + std::string(e.info()) + cluster::display_named("): close it (its service: xcluster service restart), then open it again"));
        }
        if (!this->_options.layout.empty()) app.manager->setUi("layout", this->_options.layout);
        if (!this->_options.style.empty()) app.manager->setUi("style", this->_options.style);
        if (this->_options.values.contains("simple") || this->_options.values.contains("ipadkid")) app.manager->setUi("mode", "simple"); // this run (every interface of it)
        app.askRestore = app.manager->restorable();
        app.askMachine = cluster::demo_enabled() ? 0 : this->_options.values.contains("rescan") ? 3 : app.manager->machineAsk();
        app.voice = std::make_unique<cluster::Voice>(*app.manager);
        app.start();
    } else {
    app.manager = std::make_unique<cluster::Manager>(app.config);
    app.control = std::make_unique<cluster::Control>(*app.manager);
    app.manager->load();
    if (!this->_options.layout.empty()) app.manager->setUi("layout", this->_options.layout);
    if (!this->_options.style.empty()) app.manager->setUi("style", this->_options.style);
    // the interface of this run: --simple / --ipad-kid, else the one of the settings (a flag of an earlier run never kept)
    app.manager->setUi("mode", this->_options.values.contains("simple") || this->_options.values.contains("ipadkid") ? "simple" : app.config.uiMode);
    const std::string restore = this->_options.restore.empty() ? app.config.restore : this->_options.restore;
    bool askedLater = false;
    if (app.manager->restorable()) {
        if (restore == "always") app.manager->restorePrevious(true);
        else if (restore == "never") app.manager->restorePrevious(false);
        else if (!app.manager->previousQuit()) app.manager->restorePrevious(true); // stopped under it (not quit by the user): back as it was
        else if (linger) { // the core of the interfaces: its first interface asks
            app.manager->askRestoreLater();
            askedLater = true;
        } else if (serve) app.manager->restorePrevious(true); // nobody to ask
        else app.askRestore = true;
    }
    // the socket opened once the question is set: an interface attached before saw no question, and the core waited for its answer forever
    app.control->start();
    if (!app.askRestore && !askedLater) app.manager->startGlobal(); // asked: started by the answer (resumed or new); the tick starts it if it is missing anyway
    app.askMachine = serve || cluster::demo_enabled() ? 0 : this->_options.values.contains("rescan") ? 3 : app.manager->machineAsk(); // 3: forced (--rescan)
    app.voice = std::make_unique<cluster::Voice>(*app.manager);
    app.web = std::make_unique<cluster::Web>(*app.manager, app.voice.get(), this->_options.values.contains("web") ? std::optional<bool>(true) : std::nullopt);
    app.manager->setWeb(app.web.get());
    if (std::getenv("XCLUSTER_UPGRADED_FROM") != nullptr) app.manager->upgradeKept(app.web.get()); // a smooth update: what was on, on again
    app.manager->setVoice(app.voice.get());
    app.start();
    cluster::apk_auto(app.config.web.app); // a new version: its Android app built in the background (the web access offers it)
    if (cluster::demo_enabled()) cluster::demo_seed(*app.manager); // the fictional sessions, one after the other
    }
    } catch (...) { // a start failing: what it started stopped (its sessions, its threads)
        app.stop();
        throw;
    }

    int code = 0;
    cluster::catch_quit_signals(); // Ctrl+C, kill, the terminal closed: a normal quit (sessions saved, terminal restored)
    if (serve) {
        // Headless instance: the commands and the MCP server drive it, until a quit signal
        std::cerr << cluster::display_named("xcluster: serving on ") << cluster::socket_path().string() << " (Ctrl+C to stop)" << std::endl;
        const std::int64_t started = cluster::awake_s(); // awake seconds: a suspend of the computer is not a minute without interface
        std::int64_t idleSince = 0;
        while (!cluster::quit_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            // the core of the interfaces: gone with its last one (none came within a minute: gone too); kept in background by
            // its last interface: gone once every session is idle for 5 s (an interface back meanwhile: kept as usual)
            if (linger && app.manager->clients() == 0 && (app.manager->hadClients() || cluster::awake_s() - started > 60)) {
                if (!app.manager->background()) {
                    cluster::debug("core", app.manager->hadClients() ? "stops: its last interface closed" : "stops: no interface came within a minute");
                    break;
                }
                if (app.manager->busy()) idleSince = 0;
                else if (idleSince == 0) idleSince = cluster::awake_s();
                else if (cluster::awake_s() - idleSince >= 5) {
                    cluster::debug("core", "stops: every session kept in background is idle");
                    (void)app.manager->notifyDesktop("xcluster", "the sessions kept in background finished: the core stopped");
                    break;
                }
            }
        }
        if (cluster::quit_requested()) cluster::debug("core", "stops: a quit signal (Ctrl+C, kill, Stop all / Restart)");
        app.stop();
        if (cluster::demo_enabled()) std::atexit([]() {cluster::demo_cleanup(true);}); // the demo: its folder gone with its core
        return 0;
    }
    try {
        #ifdef CLUSTER_GUI
            code = frontend == "gui" ? cluster::run_gui(app) : cluster::run_tty(app);
        #else
            code = cluster::run_tty(app);
        #endif
    } catch (...) {
        app.stop();
        throw;
    }
    if (!app.manager->replica() && !cluster::quit_requested() && !cluster::upgrade_requested()) app.manager->markQuitByUser(); // its quit key: the next start asks
    if (app.manager->background() && !app.manager->replica() && !cluster::quit_requested()) {
        // the core of this process kept: without interface, until every session is idle (the terminal stays busy; closed: they go on)
        std::cerr << cluster::display_named("xcluster: the sessions keep running in background (this terminal stays busy until they finish; closing it is "
            "fine); Ctrl+C stops them") << std::endl;
        cluster::ignore_hangup();
        std::int64_t idleSince = 0;
        while (!cluster::quit_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (app.manager->busy()) idleSince = 0;
            else if (idleSince == 0) idleSince = cluster::now();
            else if (cluster::now() - idleSince >= 5) {
                (void)app.manager->notifyDesktop("xcluster", "the sessions kept in background finished: the core stopped");
                break;
            }
        }
    }
    app.stop();
    // the demo: its core gone, its folder too (at the very end of the process: the last writes of the core done)
    if (cluster::demo_enabled() && (serve || !attached)) std::atexit([]() {cluster::demo_cleanup(true);});
    // another instance asked from this interface (the palette): this process becomes its interface
    if (const std::string to = cluster::requested_instance(); !to.empty() && !serve && !cluster::quit_requested()) {
        for (const char* name: {"XCLUSTER_SOCKET", "XCLUSTER_DATA_DIR", "XCLUSTER_INSTANCE", "XCLUSTER_UPGRADED_FROM"})
            (void)::unsetenv(name);
        const std::string binary = cluster::self_exe().string();
        const std::string face = frontend == "gui" ? "--gui" : "--tty";
        (void)::execl(binary.c_str(), binary.c_str(), face.c_str(), "--instance", to.c_str(), static_cast<char*>(nullptr));
        std::cerr << cluster::display_named("xcluster: not switched to ") << to << ": " << std::strerror(errno) << std::endl;
    }
    return code;
}

/* headless */
_cold int cluster::Core::headless_(void)
{
    const std::vector<std::string>& w = this->_words;
    const std::string cmd = w[0];
    const std::function<std::string(const std::size_t, const std::string&)> word = [&](const std::size_t i, const std::string& what) -> std::string {
        if (i >= w.size()) throw utils::exception::ErrorException(utils::exception::InternalCode::ArgumentsNumber, cmd + ": missing <" + what + ">");
        return w[i];
    };
    const std::function<std::string(const std::size_t)> rest = [&](const std::size_t from) {
        std::string text;
        for (std::size_t i = from; i < w.size(); ++i)
            text += (text.empty() ? "" : " ") + w[i];
        return text;
    };
    const std::map<std::string, std::string>& v = this->_options.values;
    const std::function<std::string(const std::string&)> value = [&](const std::string& key) {return v.contains(key) ? v.at(key) : std::string();};
    cluster::Json request = {{"cmd", cmd}};
    std::string shown = cmd;

    if (cmd == "list") {
        for (const char* key: {"category", "tag", "state"})
            if (v.contains(key)) request[key] = v.at(key);
    } else if (cmd == "trash" || cmd == "notices" || cmd == "providers") {
    } else if (cmd == "label") {
        request.update({{"cmd", "describe"}, {"session", word(1, "session")}});
        if (v.contains("category")) request["category"] = v.at("category");
        if (v.contains("tag")) request["tags"] = value("tag");
        if (!v.contains("category") && !v.contains("tag")) word(2, "--category / --tag");
    } else if (cmd == "taxonomy") {
        const std::string action = w.size() > 1 ? w[1] : "list";
        request["action"] = action;
        if (action != "list") request["node"] = word(2, "node");
        if (action == "set_parent") request["parent"] = w.size() > 3 ? w[3] : "";
        else if (action == "rename") request["to"] = word(3, "new name");
        else if (action == "merge") request["to"] = word(3, "into");
        else if (action == "delete") request["strip"] = w.size() > 3 && w[3] == "strip";
    } else if (cmd == "web") {
        request["action"] = w.size() > 1 ? w[1] : "";
        if (request["action"] == "approve") request.update({{"id", word(2, "id")}, {"answer", w.size() > 3 ? w[3] : "allow"}});
        if (request["action"] == "kick" || request["action"] == "untrust" || request["action"] == "ban" || request["action"] == "unban") request["ids"] = w.size() > 2 ? w[2] : "";
    } else if (cmd == "external") {
        request["agent"] = w.size() > 1 ? w[1] : "";
    } else if (cmd == "import") {
        request.update({{"agent", word(1, "agent")}, {"id", word(2, "id")}, {"name", value("name")}, {"fork", v.contains("fork")}});
    } else if (cmd == "fork") {
        request.update({{"session", word(1, "session")}, {"name", value("name")}});
    } else if (cmd == "status" || cmd == "read" || cmd == "close" || cmd == "interrupt") {
        request["session"] = word(1, "session");
    } else if (cmd == "kill-session") {
        request.update({{"cmd", "kill_session"}, {"session", word(1, "session")}});
    } else if (cmd == "spawn") {
        request.update({{"cwd", w.size() > 1 ? w[1] : "."}, {"name", value("name")}, {"backend", this->_options.backend}, {"mode", value("mode")},
            {"profile", value("profile")}, {"prompt", value("prompt")}});
        if (!request["cwd"].get<std::string>().starts_with("/") && !request["cwd"].get<std::string>().starts_with("~"))
            request["cwd"] = std::filesystem::absolute(request["cwd"].get<std::string>()).string();
    } else if (cmd == "send") {
        request.update({{"session", word(1, "session")}, {"text", rest(2)}, {"force", v.contains("force")}});
        if (request["text"].get<std::string>().empty()) word(2, "text");
    } else if (cmd == "restore" || cmd == "purge") {
        request["session"] = w.size() > 1 ? w[1] : "";
    } else if (cmd == "rename") {
        request.update({{"session", word(1, "session")}, {"name", rest(2)}});
    } else if (cmd == "describe") {
        request.update({{"session", word(1, "session")}, {"text", rest(2)}});
    } else if (cmd == "continue" || cmd == "retry") {
        request.update({{"cmd", "resume"}, {"session", word(1, "session")}});
    } else if (cmd == "mode") {
        request.update({{"session", word(1, "session")}, {"mode", word(2, "mode")}});
    } else if (cmd == "model") {
        request.update({{"session", word(1, "session")}, {"model", w.size() > 2 ? w[2] : ""}});
    } else if (cmd == "effort") {
        request.update({{"cmd", "model"}, {"session", word(1, "session")}, {"effort", word(2, "level")}});
    } else if (cmd == "usage") {
        request["vendor"] = w.size() > 1 ? w[1] : "";
    } else if (cmd == "tokens") {
        // the token statistics: printed (md, rtk with --rtk, json with --json) or written to a file (html, pdf; md / rtk / json too with a file)
        const std::string format = w.size() > 1 ? w[1] : this->_options.json ? "json" : this->_options.rtk ? "rtk" : "md";
        request.update({{"cmd", "token_stats"}, {"format", format}, {"sections", w.size() > 2 ? w[2] : ""}});
        if (format == "pdf" || format == "html" || w.size() > 3) request.update({{"export", format}, {"path", w.size() > 3 ? std::filesystem::absolute(cluster::expand_home(w[3])).string() : ""}});
    } else if (cmd == "allow") {
        request.update({{"session", word(1, "session")}, {"behavior", w.size() > 2 ? w[2] : "allow"}, {"request_id", w.size() > 3 ? w[3] : ""}});
    } else if (cmd == "cd") {
        request.update({{"session", word(1, "session")}, {"cwd", std::filesystem::absolute(cluster::expand_home(word(2, "folder"))).string()}});
    } else if (cmd == "search") {
        request["text"] = rest(1);
    } else if (cmd == "export") {
        request.update({{"session", word(1, "session")}, {"path", w.size() > 2 ? w[2] : ""}});
    } else if (cmd == "remote") {
        request["on"] = word(1, "on|off") == "on";
    } else if (cmd == "schedule") {
        const std::string sub = word(1, "add|list|cancel");
        shown = "schedule_" + sub;
        request["cmd"] = shown;
        if (sub == "add") {
            request.update({{"when", word(2, "when")}, {"text", rest(3)}, {"session", value("target")},
                {"action", this->_options.values.contains("notify") ? "notify" : "prompt"}, {"every", value("every").empty() ? 0 : std::stoi(value("every"))}});
            for (const auto &[flag, key]: std::map<std::string, std::string>{{"cron", "cron"}, {"days", "days"}, {"window", "window"}, {"quiet", "quiet"}, {"tz", "tz"}, {"until", "until"}, {"max-runs", "max_runs"}})
                if (!value(flag).empty()) request[key] = value(flag);
            if (this->_options.values.contains("dry-run")) request["dry_run"] = true;
        } else if (sub == "cancel") {
            request["id"] = word(2, "schedule id");
        } else if (sub == "pause" || sub == "resume" || sub == "run" || sub == "ack") {
            request.update({{"cmd", "schedule_act"}, {"id", word(2, "schedule id")}, {"action", sub == "run" ? "trigger" : sub}});
        } else if (sub != "list") {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "schedule " + sub + ": add | list | cancel | pause | resume | run | ack");
        }
    } else if (cmd == "task") {
        const std::string sub = word(1, "add|list|cancel");
        shown = "task_" + sub;
        request["cmd"] = shown;
        if (sub == "add") {
            request.update({{"prompt", rest(2)}, {"target", value("target")}, {"after", cluster::split(value("after"), ',')}});
            for (const char* key: {"priority", "retry", "timeout"})
                if (!value(key).empty()) request[std::string(key) == "timeout" ? "timeout_minutes" : key] = value(key);
        } else if (sub == "cancel") {
            request["id"] = word(2, "task id");
        } else if (sub == "retry" || sub == "force") {
            request.update({{"cmd", "task_act"}, {"id", word(2, "task id")}, {"action", sub}});
        } else if (sub != "list") {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "task " + sub + ": add | list | cancel | retry | force");
        }
    } else if (cmd == "tree") {
        const std::string sub = word(1, "promote|demote|reparent|split");
        shown = "tree " + sub;
        request.update({{"cmd", sub}, {"session", word(2, "session")}});
        if (sub == "demote") {
            request["children"] = w.size() > 3 ? w[3] : "reattach";
        } else if (sub == "reparent") {
            request.update({{"parent", w.size() > 3 ? w[3] : ""}, {"kind", w.size() > 4 ? w[4] : ""}});
        } else if (sub == "split") {
            request["parts"] = cluster::Json::array({{{"name", word(3, "name")}, {"prompt", rest(4)}}});
            if (rest(4).empty()) word(4, "prompt");
        } else if (sub != "promote") {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "tree " + sub + ": promote | demote | reparent | split");
        }
    } else {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown command '" + cmd + cluster::display_named("' (xcluster --help)"));
    }

    // typed by the global session in its own shell (Bash): the same as its tools session_send / session_spawn - its answer comes back to it, its limits
    const char* by = std::getenv("CLUSTER_RUN_SESSION");
    const bool global = (cmd == "send" || cmd == "spawn") && by != nullptr && std::string(by) == GLOBAL_ID && request.value("session", std::string()) != GLOBAL_ID;
    if (global) request.update({{"origin", "mcp"}, {"from", "global"}, {"reply", !v.contains("noreply")}});
    const cluster::Json response = cluster::Control::request(request);
    if (!response.value("ok", false)) {
        std::cerr << cluster::display_named("xcluster: ") << cmd << ": " << response.value("error", std::string("error")) << std::endl;
        return 1;
    }
    this->print_(shown, response.value("data", cluster::Json()));
    if (global && request["reply"].get<bool>() && !response["data"].value("local", false))
        std::cout << "its answer comes back to you as a message [reply from ...] when it is done (also the turns its background wakes up): end your turn, never poll it" << std::endl;
    return 0;
}

_cold static std::string join_tags_(const cluster::Json& session, const bool hash = false)
{
    // the tags of a session of the list: "a,b" (hash: "#a #b")
    std::string out;
    if (!session.contains("tags") || !session["tags"].is_array()) return out;
    for (const cluster::Json& tag: session["tags"])
        out += (out.empty() ? "" : hash ? " " : ",") + std::string(hash ? "#" : "") + tag.get<std::string>();
    return out;
}

_cold void cluster::Core::print_(const std::string& cmd, const cluster::Json& data) const
{
    if (this->_options.json) {
        std::cout << data.dump(2, ' ', false, cluster::JSON_LENIENT) << std::endl;
        return;
    }
    const bool rtk = this->_options.rtk;
    if (cmd == "external") {
        for (const cluster::Json& c: data)
            if (rtk) std::cout << c.value("agent", "") << "|" << c.value("id", "") << "|" << c.value("age", "") << "|" << cluster::short_path(c.value("cwd", ""))
                << "|" << c.value("title", "") << "\n";
            else std::cout << std::left << std::setw(9) << c.value("agent", "") << std::setw(10) << c.value("id", "").substr(0, 8) << std::setw(8) << c.value("age", "")
                << std::setw(34) << cluster::one_line(cluster::short_path(c.value("cwd", "")), 33) << cluster::one_line(c.value("title", ""), 70) << "\n";
        if (data.empty() && !rtk) std::cout << "no conversation of another agent" << "\n";
        else if (!rtk) std::cout << cluster::display_named("\nopen one here: xcluster import <agent> <id> [--name n] [--fork: a copy, the original untouched]") << "\n";
        return;
    }
    if (cmd == "web") {
        // open: its address, its code, the browser connected; closed: how to open it
        const std::string action = data.value("action", std::string());
        if (rtk) {
            std::cout << (data.value("on", false) ? "on|" + data.value("url", std::string()) + "|" + data.value("pin", std::string()) + "|"
                + data.value("client", std::string()) : "off|" + data.value("error", std::string())) << "\n";
            return;
        }
        const bool on = data.value("on", false);
        if (!on)
            std::cout << "web access closed" << (data.value("error", std::string()).empty() ? "" : " (" + data.value("error", std::string()) + ")")
                << (action == "off" ? "" : cluster::display_named("   open it: xcluster web on")) << "\n";
        if (action == "kick") std::cout << (data.value("kicked", false) ? "disconnected" : "nobody connected") << "\n";
        if (action == "pin") std::cout << "a new code" << "\n";
        if (action == "approve") std::cout << "answered" << "\n";
        if (action == "untrust") std::cout << "trusted no more" << "\n";
        if (action == "ban") std::cout << "banned (refused from now, their code too)" << "\n";
        if (action == "unban") std::cout << "unbanned (the code asked again)" << "\n";
        if (on) std::cout << "web access open   " << data.value("url", std::string()) << "   code " << data.value("pin", std::string()) << "\n";
        // the devices: waiting for you, connected, trusted
        const std::function<void(const cluster::Json&, const std::string&)> devices = [](const cluster::Json& list, const std::string& title) {
            if (list.empty()) return;
            std::cout << title << "\n";
            for (const cluster::Json& d: list)
                std::cout << "  " << d.value("id", std::string()) << "  " << d.value("state", std::string()) << (d.value("trusted", false) && d.value("state", std::string()) != "trusted"
                    ? " (trusted)" : "") << "  " << d.value("name", std::string()) << "  " << d.value("address", std::string())
                    << (d.value("ping", -1) >= 0 ? "  ping " + std::to_string(d.value("ping", -1)) + " ms" : "") << "\n";
        };
        devices(data.value("devices", cluster::Json::array()), "devices:");
        devices(data.value("trusted", cluster::Json::array()), "trusted devices (no code, no approval):");
        devices(data.value("banned", cluster::Json::array()), "banned devices (refused):");
        if (on && data.value("devices", cluster::Json::array()).empty()) std::cout << "nobody connected: the code, then your approval here" << "\n";
        std::cout << cluster::display_named("approve: xcluster web approve <id> allow|trust|deny · out: web kick [ids|all] · trust removed: web untrust "
            "[ids|all] · web ban <ids> / unban [ids|all]") << "\n";
        if (!data.value("remote", std::string()).empty()) std::cout << "from outside: " << data.value("remote", std::string()) << "\n";
        if (on && data.value("https", false))
            std::cout << "certificate SHA-256 " << data.value("fingerprint", std::string()) << " (the browser asks to accept it once: compare)" << "\n";
        else if (on)
            std::cout << cluster::display_named("plain http: no microphone in the page ([web] https = true, then xcluster web off / on)") << "\n";
        return;
    }
    if (cmd == "taxonomy") {
        // the forest under global: node|parent|sessions (rtk), else the indented tree
        const cluster::Json parents = data.value("parents", cluster::Json::object());
        const cluster::Json labels = data.value("labels", cluster::Json::object());
        std::set<std::string> nodes;
        for (cluster::Json::const_iterator item = parents.begin(); item != parents.end(); ++item)
            nodes.insert(item.key());
        for (cluster::Json::const_iterator item = labels.begin(); item != labels.end(); ++item)
            nodes.insert(item.key());
        const std::function<std::string(const std::string&)> parentOf = [&parents](const std::string& node) {
            return parents.contains(node) && parents[node].is_string() ? parents[node].get<std::string>() : std::string();
        };
        const std::function<int(const std::string&)> count = [&labels](const std::string& node) {return labels.value(node, 0);};
        if (rtk) {
            std::cout << "node|parent|sessions" << "\n";
            for (const std::string& node: nodes)
                std::cout << node << "|" << (parentOf(node).empty() ? std::string("global") : parentOf(node)) << "|" << count(node) << "\n";
            return;
        }
        const std::function<void(const std::string&, const std::string&)> show = [&](const std::string& parent, const std::string& indent) {
            for (const std::string& node: nodes)
                if (parentOf(node) == parent) {
                    std::cout << indent << node << " (" << count(node) << ")" << "\n";
                    show(node, indent + "  ");
                }
        };
        std::cout << "global" << "\n";
        show("", "  ");
        std::cout << cluster::display_named("set the parent: xcluster taxonomy set_parent <node> [parent] · rename / merge <node> <name> · delete <node> [strip]") << "\n";
        return;
    }
    if (cmd == "list") {
        if (rtk) std::cout << "id|name|state|backend|mode|tok_total|ctx%|cost|perm|cwd|summary|category|tags" << "\n";
        for (const cluster::Json& s: data) {
            // an archived session (the trash) has only its labels: no context, tokens or permissions
            const cluster::Json none = cluster::Json::object();
            const cluster::Json& context = s.contains("context") ? s.at("context") : none;
            const cluster::Json& tokens = s.contains("tokens") ? s.at("tokens") : none;
            const std::size_t permissions = s.contains("permissions") ? s.at("permissions").size() : 0;
            const std::int64_t window = context.value("window", std::int64_t{0}); // another agent: not told, never a % of 1 token
            const std::string ctx = window > 0 ? std::to_string(100 * context.value("used", std::int64_t{0}) / window) : std::string("-");
            const std::string cost = s.contains("cost_usd") && s.at("cost_usd").is_number() ? cluster::human_cost(s.at("cost_usd").get<double>()) : "local";
            const std::string tok = cluster::human_tokens(tokens.value("total", std::int64_t{0}));
            if (rtk) {
                std::cout << s.value("id", "") << "|" << s.value("name", "") << "|" << s.value("state", "") << "|" << s.value("backend", "") << "|"
                    << s.value("mode", "") << "|" << tok << "|" << ctx << "|" << cost << "|" << permissions << "|" << cluster::short_path(s.value("cwd", "")) << "|" << s.value("summary", std::string())
                    << "|" << s.value("category", std::string()) << "|" << join_tags_(s) << "\n";
            } else {
                std::cout << std::left << std::setw(4) << s.value("id", "") << std::setw(18) << cluster::one_line(s.value("name", ""), 17)
                    << std::setw(11) << s.value("state", "") << std::setw(22) << cluster::one_line(s.value("backend", ""), 21)
                    << std::setw(8) << tok << std::setw(6) << (window > 0 ? ctx + "%" : ctx) << std::setw(9) << cost
                    << (permissions == 0 ? "" : "[" + std::to_string(permissions) + " perm] ") << cluster::short_path(s.value("cwd", ""))
                    << (s.value("summary", std::string()).empty() ? "" : "  " + s.value("summary", std::string()))
                    << (s.value("category", std::string()).empty() ? "" : "  [" + s.value("category", std::string()) + "]")
                    << (s.contains("tags") ? "  " + join_tags_(s, true) : "") << "\n";
            }
        }
        if (data.empty() && !rtk) std::cout << "no session" << "\n";
    } else if (cmd == "schedule_list") {
        for (const cluster::Json& w: data)
            std::cout << w.value("id", "") << (rtk ? "|" : "  ") << w.value("status", "") << (rtk ? "|" : "  ") << w.value("at", "") << (rtk ? "|" : "  ") << w.value("action", "")
                << (rtk ? "|" : " ") << w.value("session", "") << (w.value("every_minutes", 0) > 0 ? (rtk ? "|every " : "  every ") + std::to_string(w.value("every_minutes", 0)) + " min" : "")
                << (rtk ? "|" : "  ") << w.value("text", "") << (w.value("rule", std::string()).empty() ? "" : (rtk ? "|" : "  (") + w.value("rule", std::string()) + (rtk ? "" : ")")) << "\n";
        if (data.empty() && !rtk) std::cout << "nothing scheduled" << "\n";
    } else if (cmd == "task_list") {
        for (const cluster::Json& t: data)
            std::cout << t.value("id", "") << (rtk ? "|" : "  ") << t.value("status", "") << (rtk ? "|" : "  ") << t.value("session", "-")
                << (rtk ? "|" : "  ") << t.value("prompt", "") << "\n";
    } else if (cmd == "search") {
        for (const cluster::Json& h: data)
            std::cout << h.value("session", "") << (rtk ? "|" : " ") << h.value("name", "") << (rtk ? "|" : " ") << cluster::human_age(h.value("time", std::int64_t{0}))
                << (rtk ? "|" : ": ") << h.value("text", "") << "\n";
    } else if (cmd == "trash") {
        for (const cluster::Json& s: data)
            std::cout << s.value("id", "") << (rtk ? "|" : "  ") << s.value("name", "") << (rtk ? "|" : "  ") << cluster::human_age(s.value("deleted", std::int64_t{0}))
                << (rtk ? "|" : "  ") << cluster::short_path(s.value("cwd", "")) << (s.value("summary", std::string()).empty() ? "" : (rtk ? "|" : "  ") + s.value("summary", std::string()))
                << "\n";
    } else if (cmd == "providers") {
        for (const cluster::Json& p: data)
            std::cout << (p.value("ready", false) ? "ok" : "--") << (rtk ? "|" : "  ") << std::left << std::setw(rtk ? 0 : 15) << p.value("name", "")
                << (rtk ? "|" : " ") << std::setw(rtk ? 0 : 9) << p.value("driver", "") << (rtk ? "|" : " ") << p.value("detail", "") << "\n";
    } else if (cmd == "export" && data.contains("markdown")) {
        std::cout << data["markdown"].get<std::string>();
    } else if (cmd == "status" || cmd == "read") {
        if (rtk) {
            std::cout << data.dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
            return;
        }
        std::cout << data.value("name", "") << " (" << data.value("id", "") << ") " << data.value("state", "") << " " << data.value("backend", "")
            << " " << cluster::short_path(data.value("cwd", "")) << "\n";
        for (const cluster::Json& m: data.value("messages", cluster::Json::array()))
            std::cout << "  [" << m.value("kind", "") << "] " << (m.value("tool", "").empty() ? "" : m.value("tool", "") + " ") << cluster::one_line(m.value("text", ""), 160) << "\n";
        for (const cluster::Json& p: data.value("permissions", cluster::Json::array()))
            std::cout << "  permission " << p.value("request_id", "") << ": " << p.value("tool", "") << " " << p.value("description", "") << "\n";
    } else if (cmd == "notices") {
        for (const cluster::Json& n: data)
            std::cout << cluster::clock_time(n.value("time", std::int64_t{0})) << " " << (n.value("error", false) ? "! " : "") << n.value("text", "") << "\n";
    } else if (data.is_string()) {
        std::cout << data.get<std::string>() << (data.get<std::string>().ends_with('\n') ? "" : "\n");
    } else if (data.is_object() && data.size() == 1 && data.contains("path")) {
        std::cout << data["path"].get<std::string>() << "\n";
    } else if (!data.is_null()) {
        std::cout << (data.is_object() && data.contains("id") ? data["id"].get<std::string>() : data.dump(-1, ' ', false, cluster::JSON_LENIENT)) << "\n";
    } else if (!rtk) {
        std::cout << "ok" << "\n";
    }
    std::cout << std::flush;
}
