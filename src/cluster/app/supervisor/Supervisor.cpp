/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/10/2026 by @author Tsukini

File Name:
##  @file Supervisor.cpp

File Description:
##  The supervisor of the instances: the instances scanned and acted on, their web access
\**************************************************************/

#define _Exception
#define _Attribute
#define _SManip
#include <utils/utils.hpp>
#include "cluster/app/supervisor/SupervisorShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/terminal.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <csignal>
#include <cstdlib>
#include <atomic>
#include <memory>
#include <thread>
#include <chrono>
#include <mutex>
#include <set>
#include <map>

namespace cluster::supervisor_detail { // namespace start

// the settings as config.toml has them (a Config made bare holds the defaults only)
cluster::Config loaded_(void)
{
    cluster::Config config;
    config.load();
    return config;
}

// the socket and the data of the main xcluster: the ones of this process when it is not an instance; the core of the web access
// of the supervisor (an instance of its own) is given them at its start
const std::filesystem::path& main_socket_(void)
{
    static const std::filesystem::path socket = []() {
        if (const char* given = std::getenv("XCLUSTER_MAIN_SOCKET")) return std::filesystem::path(given);
        if (std::getenv("XCLUSTER_INSTANCE") == nullptr) return cluster::socket_path();
        return cluster::runtime_dir() / "control.sock"; // the one a core without an instance takes
    }();
    return socket;
}

} // namespace end

namespace {

    const std::filesystem::path& main_data_(void)
    {
        static const std::filesystem::path data = []() {
            if (const char* given = std::getenv("XCLUSTER_MAIN_DATA")) return std::filesystem::path(given);
            return std::getenv("XCLUSTER_INSTANCE") == nullptr ? cluster::data_dir() : cluster::data_dir().parent_path().parent_path(); // <data>/instances/<name>
        }();
        return data;
    }

} // namespace

namespace cluster::supervisor_detail { // namespace start

    // a request to the core on that socket; never throws: {"ok": false} when it does not answer
    cluster::Json ask_(const std::filesystem::path& socket, const cluster::Json& request)
{
        if (socket.empty()) return {{"ok", false}};
        try {
            return cluster::Control::requestAt(socket, request);
        } catch (const std::exception& e) {
            return {{"ok", false}, {"error", e.what()}};
        }
    }

} // namespace end

namespace {

    // its last use: the conversation of its global session, else its saved state; the sessions it would restore
    std::int64_t last_used_(const std::filesystem::path& data)
    {
        for (const char* name: {"logs/g.jsonl", "state.json"}) {
            struct stat info{};
            if (::stat((data / name).c_str(), &info) == 0) return static_cast<std::int64_t>(info.st_mtim.tv_sec);
        }
        return 0;
    }

    std::size_t kept_(const std::filesystem::path& data)
    {
        const std::optional<cluster::Json> state = cluster::read_json(data / "state.json");
        std::size_t count = 0;
        if (state && state->is_object())
            for (const cluster::Json& spec: state->value("sessions", cluster::Json::array()))
                count += !spec.value("global", false) ? 1 : 0;
        return count;
    }

    void read_(cluster::SupInstance& it)
    {
        it.last = last_used_(it.data);
        const cluster::Json hello = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "hello"}});
        it.alive = hello.value("ok", false);
        if (!it.alive) {
            it.kept = kept_(it.data);
            return;
        }
        const cluster::Json who = hello.value("data", cluster::Json::object());
        it.version = who.value("version", std::string());
        it.build = who.value("build", std::string());
        it.pid = who.value("pid", 0);
        it.offered = who.value("offered", std::string());
        it.upgrading = who.value("upgrading", false);
        for (const cluster::Json& s: cluster::supervisor_detail::ask_(it.socket, {{"cmd", "list"}}).value("data", cluster::Json::array())) {
            const std::string state = s.value("state", std::string());
            const bool background = s.value("background_busy", false);
            const std::size_t asking = s.value("permissions", cluster::Json::array()).size();
            it.working += state == "working" || state == "starting" ? 1 : 0;
            it.waiting += state == "permission" || asking > 0 ? 1 : 0;
            it.errors += state == "error" ? 1 : 0;
            it.background += background ? 1 : 0;
            it.idle += state == "idle" && !background && asking == 0 ? 1 : 0;
            it.queued += s.value("queued", 0);
            it.sessions.push_back({{"id", s.value("id", std::string())}, {"name", s.value("id", std::string()) == GLOBAL_ID ? std::string("global") : s.value("name", std::string())},
                {"state", state}, {"background", background}, {"queued", s.value("queued", 0)}, {"asking", asking},
                {"agents", s.value("agents", cluster::Json::object()).value("running", 0)}, {"shells", s.value("agents", cluster::Json::object()).value("shells", 0)},{"model", s.value("model_label", std::string())},
                {"keep_warm", s.value("keep_warm", false)}});
        }
        const cluster::Json web = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "web"}}).value("data", cluster::Json::object());
        it.web = web.value("on", false);
        it.url = web.value("url", std::string());
    }

    cluster::SupInstance find_(const std::string& name)
    {
        for (const cluster::SupInstance& it: cluster::supervisor_scan())
            if (it.name == name) return it;
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, cluster::display_named("no xcluster named ") + name);
    }

    // the environment of an instance for what is started now (its core), on its command line of env: never lent by this process (setenv with its threads
    // running: another one asking data_dir() meanwhile would write its state in that instance, and getenv under a setenv may read freed memory)
    std::vector<std::string> env_of_(const cluster::SupInstance& it)
    {
        if (it.main) return {"env", "-u", "XCLUSTER_SOCKET", "-u", "XCLUSTER_DATA_DIR", "-u", "XCLUSTER_INSTANCE"};
        return {"env", "XCLUSTER_SOCKET=" + it.socket.string(), "XCLUSTER_DATA_DIR=" + it.data.string(), "XCLUSTER_INSTANCE=" + it.name};
    }

    void start_(const cluster::SupInstance& it)
    {
        std::vector<std::string> command = env_of_(it);
        command.insert(command.end(), {cluster::self_exe().string(), "serve", "--restore"});
        cluster::detach(command);
    }

    // what a core answered it did: {data: {done: "..."}} (or a plain text), never thrown on an unexpected shape
    std::string told_(const cluster::Json& answer, const std::string& fallback)
    {
        const cluster::Json data = answer.value("data", cluster::Json());
        if (data.is_string()) return data.get<std::string>();
        if (data.is_object() && data.contains("done") && data["done"].is_string()) return data["done"].get<std::string>();
        return fallback;
    }

    std::string update_(const cluster::SupInstance& it)
    {
        // the smooth update of that one (its turns end first, its interfaces follow it); an ignored version offered again first
        if (!it.alive) return it.name + ": not running";
        cluster::Json answer = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "upgrade"}, {"action", "update"}});
        if (!answer.value("ok", false)) {
            (void)cluster::supervisor_detail::ask_(it.socket, {{"cmd", "service_act"}, {"service", "update"}, {"action", "offer"}});
            answer = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "upgrade"}, {"action", "update"}});
        }
        return it.name + ": " + (answer.value("ok", false) ? told_(answer, "updating") : answer.value("error", std::string("not updated")));
    }

    std::string force_(const cluster::SupInstance& it)
    {
        // nothing waited for: its turns and its background stopped (continued / asked to run again by the new core, handoff.json of its
        // data folder), the update asked to it; still busy after 15 s: its core stopped by hand and started again on the binary installed
        if (!it.alive) return it.name + ": not running";
        cluster::Json handoff = {{"web", it.web}, {"turns", cluster::Json::array()}, {"queued", cluster::Json::object()}, {"background", cluster::Json::object()},
            {"at", cluster::now()}};
        for (const cluster::Json& s: it.sessions) {
            const std::string id = s.value("id", std::string());
            if (s.value("state", std::string()) == "working" || s.value("state", std::string()) == "permission") handoff["turns"].push_back(id);
            cluster::Json taken = cluster::Json::array();
            for (int n = std::min(50, s.value("queued", 0)); n > 0; --n) {
                const cluster::Json q = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "unqueue"}, {"session", id}});
                if (!q.value("ok", false) || !q["data"].is_object()) break;
                taken.insert(taken.begin(), q["data"]);
            }
            if (!taken.empty()) handoff["queued"][id] = taken;
        }
        for (const cluster::Json& a: cluster::supervisor_detail::ask_(it.socket, {{"cmd", "agents"}}).value("data", cluster::Json::array())) {
            if (a.value("status", std::string()) != "running" || a.value("taskId", std::string()).empty()) continue;
            handoff["background"][a.value("session", std::string())].push_back({{"kind", a.value("kind", std::string("agent"))},
                {"description", a.value("description", std::string())}, {"prompt", a.value("prompt", std::string())}});
            (void)cluster::supervisor_detail::ask_(it.socket, {{"cmd", "agent_stop"}, {"session", a.value("session", std::string())}, {"task", a.value("taskId", std::string())}});
        }
        for (const cluster::Json& id: handoff["turns"])
            (void)cluster::supervisor_detail::ask_(it.socket, {{"cmd", "interrupt"}, {"session", id}});
        try {
            cluster::write_json(it.data / "handoff.json", handoff);
        } catch (const utils::exception::IException&) {}
        const bool asked = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "upgrade"}, {"action", "update"}}).value("ok", false);
        for (int i = 0; asked && i < 150; ++i) {
            const cluster::Json hello = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "hello"}});
            if (hello.value("ok", false) && hello["data"].value("build", std::string()) != it.build) return it.name + ": switched (nothing waited for)";
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (it.pid > 0) (void)::kill(it.pid, SIGTERM);
        for (int i = 0; i < 100 && cluster::supervisor_detail::ask_(it.socket, {{"cmd", "hello"}}).value("ok", false); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (it.pid > 0 && ::kill(it.pid, 0) == 0) (void)::kill(it.pid, SIGKILL);
        start_(it);
        return it.name + ": stopped by hand and started again on " + cluster::supervisor_installed() + " (its interfaces follow it)";
    }

} // namespace

//----------------------------------------------------------------//
/* FUNCTION */

_cold std::vector<cluster::SupInstance> cluster::supervisor_scan(void)
{
    std::vector<cluster::SupInstance> all;
    cluster::SupInstance main;
    main.name = "main";
    main.main = true;
    main.data = main_data_();
    main.socket = cluster::supervisor_detail::main_socket_();
    read_(main);
    all.push_back(main);
    std::error_code error;
    std::vector<std::string> names;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(main_data_() / "instances", error))
        if (entry.is_directory(error) && !entry.path().filename().string().starts_with(".")) names.push_back(entry.path().filename().string());
    std::sort(names.begin(), names.end());
    for (const std::string& name: names) {
        cluster::SupInstance it;
        it.name = name;
        it.data = main_data_() / "instances" / name;
        it.socket = it.data / "sock";
        read_(it);
        if (it.alive || it.kept > 0) all.push_back(it);
    }
    return all;
}

_cold std::vector<std::pair<std::string, std::filesystem::path>> cluster::instance_folders(void)
{
    std::vector<std::pair<std::string, std::filesystem::path>> all = {{"main", main_data_()}};
    std::error_code error;
    std::vector<std::string> names;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(main_data_() / "instances", error))
        if (entry.is_directory(error) && !entry.path().filename().string().starts_with(".")) names.push_back(entry.path().filename().string());
    std::sort(names.begin(), names.end());
    for (const std::string& name: names)
        all.emplace_back(name, main_data_() / "instances" / name);
    return all;
}

_cold std::string cluster::supervisor_installed(void)
{
    const std::string version = cluster::binary_version(cluster::self_exe());
    return version.empty() ? std::string(CLUSTER_VERSION) : version;
}

_cold cluster::Json cluster::supervisor_json(const std::vector<cluster::SupInstance>& all)
{
    cluster::Json list = cluster::Json::array();
    for (const cluster::SupInstance& it: all)
        list.push_back({{"name", it.name}, {"main", it.main}, {"alive", it.alive}, {"version", it.version}, {"pid", it.pid}, {"sessions", it.sessions},
            {"working", it.working}, {"idle", it.idle}, {"waiting", it.waiting}, {"background", it.background}, {"errors", it.errors}, {"queued", it.queued},
            {"web", it.web}, {"url", it.url}, {"upgrading", it.upgrading}, {"offered", it.offered}, {"kept", it.kept}, {"last", it.last}});
    cluster::Json outside = cluster::Json::array();
    for (const cluster::SupAgent& a: cluster::supervisor_agents())
        outside.push_back({{"pid", a.pid}, {"agent", a.agent}, {"cwd", a.cwd}, {"title", a.title}, {"id", a.id}, {"state", a.state}, {"tty", a.tty}, {"cpu", a.cpu},
            {"updated", a.updated}});
    return {{"supervisor", CLUSTER_VERSION}, {"installed", cluster::supervisor_installed()}, {"instances", list}, {"web", cluster::supervisor_web()}, {"agents", outside}};
}

_cold std::string cluster::supervisor_act(const std::string& name, const std::string& action)
{
    if (name == "*") { // every running one older than the binary installed
        const std::string installed = cluster::supervisor_installed();
        std::string done;
        for (const cluster::SupInstance& it: cluster::supervisor_scan())
            if (it.alive && cluster::version_compare(it.version, installed) < 0) {
                std::string one; // each one asked even when another failed
                try {
                    one = action == "force" ? force_(it) : update_(it);
                } catch (const std::exception& e) {
                    one = it.name + ": " + e.what();
                }
                done += (done.empty() ? "" : "\n") + one;
            }
        return done.empty() ? cluster::display_named("every xcluster runs ") + installed + " already" : done;
    }
    const cluster::SupInstance it = find_(name);
    if (action == "update") return update_(it);
    if (action == "force") return force_(it);
    if (action == "stop") {
        if (!it.alive) return it.name + ": not running";
        const cluster::Json answer = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "service_act"}, {"service", "core"}, {"action", "stop"}});
        return it.name + ": " + (answer.value("ok", false) ? std::string("stopped (its terminals / windows closed, its sessions kept)") : answer.value("error", std::string("not stopped")));
    }
    if (action == "start") {
        if (it.alive) return it.name + ": runs already";
        start_(it);
        return it.name + ": started (" + std::to_string(it.kept) + " session(s) restored)";
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "supervisor: open | update | force | stop | start, not " + action);
}

_cold void cluster::supervisor_env(const std::string& name)
{
    (void)::unsetenv("XCLUSTER_SUPERVISOR");
    if (name == "main") return;
    cluster::start_instance(name);
}

_cold bool cluster::supervisor_web(void)
{
    return cluster::supervisor_detail::ask_(main_data_() / "instances" / SUPERVISOR_INSTANCE / "sock", {{"cmd", "hello"}}).value("ok", false);
}

_cold std::string cluster::supervisor_web_toggle(void)
{
    // the web access of the supervisor: a core of its own (no session), its page shows the supervisor; its port [web] supervisor_port
    cluster::SupInstance it;
    it.name = SUPERVISOR_INSTANCE;
    it.data = main_data_() / "instances" / SUPERVISOR_INSTANCE;
    it.socket = it.data / "sock";
    if (cluster::supervisor_web()) {
        (void)cluster::supervisor_detail::ask_(it.socket, {{"cmd", "service_act"}, {"service", "core"}, {"action", "stop"}});
        return "the web access of the supervisor closed";
    }
    std::error_code error;
    std::filesystem::create_directories(it.data, error);
    std::ofstream(it.data / "owner") << ::getpid();
    std::vector<std::string> command = env_of_(it);
    command.insert(command.end(), {"XCLUSTER_MAIN_SOCKET=" + cluster::supervisor_detail::main_socket_().string(), // what it reads: the main one and its instances
        "XCLUSTER_SUPERVISOR_PID=" + std::to_string(::getpid()), // its core stops when this supervisor is gone (a crash too)
        "XCLUSTER_MAIN_DATA=" + main_data_().string(), "XCLUSTER_SUPERVISOR=1", cluster::self_exe().string(), "serve", "--no-global", "--web"});
    cluster::detach(command);
    // its address once it listens (10 s at most), with its code; its error when it could not open (the port taken...)
    cluster::Json web = cluster::Json::object();
    for (int i = 0; i < 100 && web.value("url", std::string()).empty() && web.value("error", std::string()).empty(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        web = cluster::supervisor_detail::ask_(it.socket, {{"cmd", "web"}}).value("data", cluster::Json::object());
    }
    if (!web.value("error", std::string()).empty()) return "the web access of the supervisor did not open: " + web.value("error", std::string());
    if (web.value("url", std::string()).empty()) return "the web access of the supervisor is starting (port " + std::to_string(cluster::supervisor_detail::loaded_().web.supervisorPort) + ")";
    return "the web access of the supervisor: " + web.value("url", std::string()) + (web.value("pin", std::string()).empty() ? std::string() : "  code " + web.value("pin", std::string()));
}

_cold cluster::Json cluster::supervisor_web_state(void)
{
    // the web access of the supervisor as its core tells it (closed: on false)
    const cluster::Json web = cluster::supervisor_detail::ask_(main_data_() / "instances" / SUPERVISOR_INSTANCE / "sock", {{"cmd", "web"}});
    return web.value("ok", false) && web["data"].is_object() ? web["data"] : cluster::Json{{"on", false}};
}

_cold std::string cluster::supervisor_web_device(const std::string& what, const std::string& id, const std::string& answer)
{
    // a device of the supervisor's web access: approve <id> allow | trust | deny, kick, untrust, ban, unban
    cluster::Json request = {{"cmd", "web"}, {"action", what}};
    if (what == "approve") {
        request["id"] = id;
        request["answer"] = answer;
    } else {
        request["ids"] = id;
    }
    const cluster::Json done = cluster::supervisor_detail::ask_(main_data_() / "instances" / SUPERVISOR_INSTANCE / "sock", request);
    if (!done.value("ok", false)) return done.value("error", std::string("the web access of the supervisor is closed"));
    return what == "approve" ? (answer == "deny" ? "denied" : answer == "trust" ? "allowed and trusted" : "allowed") : what + ": done";
}

_cold std::string cluster::supervisor_web_service(const std::string& action)
{
    // beyond the LAN of its web access: reopen (the router / tailscale asked again), tailscale_up, tailscale_operator
    const cluster::Json done = cluster::supervisor_detail::ask_(main_data_() / "instances" / SUPERVISOR_INSTANCE / "sock", {{"cmd", "service_act"}, {"service", action == "reopen" ? "web" : "outside"},
        {"action", action}});
    if (!done.value("ok", false)) return done.value("error", std::string("the web access of the supervisor is closed (w opens it)"));
    return cluster::one_line(done.value("data", cluster::Json::object()).value("message", std::string("done")), 200);
}

_cold bool cluster::supervisor_web_close_mine(void)
{
    // the web access this supervisor opened, closed with it (another supervisor's left alone)
    const std::filesystem::path owner = main_data_() / "instances" / SUPERVISOR_INSTANCE / "owner";
    std::ifstream in(owner);
    int pid = 0;
    in >> pid;
    if (pid != ::getpid() || !cluster::supervisor_web()) return false;
    (void)cluster::supervisor_detail::ask_(main_data_() / "instances" / SUPERVISOR_INSTANCE / "sock", {{"cmd", "service_act"}, {"service", "core"}, {"action", "stop"}});
    std::error_code error;
    std::filesystem::remove(owner, error);
    return true;
}
