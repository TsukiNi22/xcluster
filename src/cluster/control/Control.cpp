/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Control.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/config/Profiles.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/manager/Policy.hpp"
#include "cluster/ui/Editor.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/web/Web.hpp"
#include "cluster/ui/Simple.hpp"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <algorithm>
#include <sstream>
#include <cstdlib>
#include <limits>
#include <set>
#include <sys/un.h>
#include <unistd.h>
#include <iterator>
#include <fstream>
#include <cstring>
#include <chrono>
#include <thread>
#include <array>

/* tools */
_cold static sockaddr_un address_(const std::filesystem::path& path)
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.string().size() >= sizeof(addr.sun_path))
        throw utils::exception::ErrorException(utils::exception::InternalCode::SocketInit, "socket path too long: " + path.string());
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    return addr;
}

_cold static int connect_(const std::filesystem::path& path)
{
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0 || info.st_uid != ::getuid()) return -1; // a socket of another user is not a xcluster of this one (never told our prompts)
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); // xstyle: ignore LU-SOCKET (unix socket: libutils only has TCP)
    if (fd == -1) return -1;
    const sockaddr_un addr = address_(path);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == -1) {
        ::close(fd);
        return -1;
    }
    return fd;
}

_cold int cluster::Control::corePid(void)
{
    // the process at the other end of the socket (this user's: a socket of the runtime folder, 0700)
    const int fd = connect_(cluster::socket_path());
    if (fd == -1) return -1;
    ucred credentials{};
    socklen_t size = sizeof(credentials);
    const int pid = ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) == 0 ? credentials.pid : -1;
    ::close(fd);
    return pid;
}

_cold static bool send_line_(const int fd, const std::string& line)
{
    const std::string data = line + "\n";
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t size = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (size <= 0) return false;
        sent += static_cast<std::size_t>(size);
    }
    return true;
}

_cold static std::optional<std::string> read_line_(const int fd, std::string& buffer, const int timeout, bool& closed)
{
    utils::encapsulation::Poll poll;
    poll.link(fd, EPOLLIN);
    std::array<char, 8192> chunk{};
    closed = false;
    std::size_t nl = buffer.find('\n');
    while (nl == std::string::npos) {
        if (poll.wait(timeout).empty()) return std::nullopt;
        const ssize_t size = ::recv(fd, chunk.data(), chunk.size(), 0);
        if (size <= 0) {
            closed = true;
            return std::nullopt;
        }
        const std::size_t before = buffer.size();
        buffer.append(chunk.data(), static_cast<std::size_t>(size));
        nl = buffer.find('\n', before); // what came only (a prompt of megabytes: never its start read again for each piece)
    }
    std::string line = buffer.substr(0, nl);
    buffer.erase(0, nl + 1);
    return line;
}

_cold static std::string arg_(const cluster::Json& request, const char* key, const std::string& fallback = "")
{
    if (!request.contains(key) || request[key].is_null()) return fallback;
    return request[key].is_string() ? request[key].get<std::string>() : request[key].dump(-1, ' ', false, cluster::JSON_LENIENT);
}

_cold static cluster::Json narrow_(const cluster::Json& items, const cluster::Json& request, const char* kindKey, const bool model, const long count)
{
    // a list read by a model, never whole by default: the items asked (query: every word in its texts, any case; kinds: of these
    // kinds), a window of the matches (from: the first, negative: from the end; count), each text cut past max_chars (0: whole);
    // total / matched told, to ask the rest
    std::vector<std::string> words;
    std::stringstream query(cluster::lower(arg_(request, "query")));
    for (std::string word; query >> word;)
        words.push_back(word);
    std::set<std::string> kinds;
    std::stringstream list(arg_(request, "kinds"));
    for (std::string kind; std::getline(list, kind, ',');)
        if (!cluster::trim(kind).empty()) kinds.insert(cluster::trim(kind));
    cluster::Json matched = cluster::Json::array();
    for (const cluster::Json& item: items) {
        if (!kinds.empty() && !kinds.contains(item.value(kindKey, std::string()))) continue;
        if (!words.empty()) {
            std::string hay;
            for (const auto &[key, value]: item.items())
                if (value.is_string()) hay += cluster::lower(value.get<std::string>()) + "\n";
                else if (value.is_array()) hay += cluster::lower(value.dump()) + "\n";
            if (!std::all_of(words.begin(), words.end(), [&hay](const std::string& word) {return hay.find(word) != std::string::npos;})) continue;
        }
        matched.push_back(item);
    }
    const long total = static_cast<long>(matched.size());
    const long from = request.contains("from") && request["from"].is_number_integer() ? request["from"].get<long>() : -count;
    const long start = std::clamp(from < 0 ? total + from : from, 0L, total);
    const long wanted = std::clamp(request.contains("count") && request["count"].is_number_integer() ? request["count"].get<long>() : count, 1L, model ? 500L : std::numeric_limits<long>::max());
    const long end = start + std::min(wanted, total - start);
    const std::size_t cut = request.contains("max_chars") && request["max_chars"].is_number_integer() ? request["max_chars"].get<std::size_t>() : model ? 2000 : 0;
    cluster::Json shown = cluster::Json::array();
    for (long i = start; i < end; ++i) {
        cluster::Json item = matched[static_cast<std::size_t>(i)];
        const std::string text = item.value("text", std::string());
        if (cut > 0 && text.size() > cut)
            item["text"] = cluster::head_utf8(text, cut) + " (+" + std::to_string(text.size() - cut) + " characters: max_chars 0 for the whole)";
        shown.push_back(item);
    }
    return {{"total", items.size()}, {"matched", total}, {"from", start}, {"items", shown}};
}

_cold static cluster::Json brief_(const cluster::Json& full, const bool hints)
{
    // a session for a model listing them: what tells them apart and what needs it (detail: true, or session_status, for the rest)
    cluster::Json brief = cluster::Json::object();
    for (const char* key: {"id", "name", "cwd", "backend", "model_label", "state", "mode", "category", "lead", "role", "tags", "queued", "permissions", "error", "warning", "pinned", "cost_usd", "todo"})
        if (full.contains(key)) brief[key] = full[key];
    brief["summary"] = cluster::one_line(full.value("summary", std::string()), 160);
    const cluster::Json context = full.value("context", cluster::Json::object());
    if (context.value("window", std::int64_t{0}) > 0)
        brief["context"] = cluster::human_tokens(context.value("used", std::int64_t{0})) + " / " + cluster::human_tokens(context.value("window", std::int64_t{0}));
    if (full.contains("tokens") && full["tokens"].is_object()) {
        brief["tokens"] = full["tokens"].value("total", std::int64_t{0});
        // a subscription: "144k (52k / 3%)" (weighted / share of a 5 h window), shown as it is to the user (A.k)
        if (const std::string label = full["tokens"].value("label", std::string()); label.find('%') != std::string::npos) brief["tokens_label"] = label;
    }
    if (full.contains("agents") && full["agents"].value("running", 0) > 0) brief["agents_running"] = full["agents"]["running"];
    if (hints && full.value("category", std::string()).empty() && full.value("tags", cluster::Json::array()).empty() && full.value("kind", std::string()) != "global")
        brief["labels"] = "none: give it a category and tags (session_describe)";
    else if (hints && full.value("labels_auto", false))
        brief["labels"] = "guessed from its prompt: check them (session_describe)";
    return brief;
}

#define WEB_READ_ONLY "read only from the web page: the computer allows it in its settings (Web > Settings from the page)"

_cold static bool carries_command_(const cluster::Json& json)
{
    // a local command somewhere in a task or a schedule (action command, command, if.command, on_event {type: command}): a shell of this computer. As the
    // core reads them: action and type lower-cased; a command of any type (what is no text is given as its JSON, and /bin/sh runs that JSON: {"a": "$(x)"})
    if (json.is_array()) return std::any_of(json.begin(), json.end(), [](const cluster::Json& item) {return carries_command_(item);});
    if (!json.is_object()) return false;
    for (const auto &[key, value]: json.items()) {
        if (key == "command" && !value.is_null() && value != "") return true;
        if ((key == "action" || key == "type") && value.is_string() && cluster::lower(value.get<std::string>()) == "command") return true;
        if (carries_command_(value)) return true;
    }
    return false;
}

_cold static bool command_shaped_(const cluster::Json& json)
{
    // a command given as anything but a text, somewhere in a task or a schedule: never run, whoever asks
    if (json.is_array()) return std::any_of(json.begin(), json.end(), [](const cluster::Json& item) {return command_shaped_(item);});
    if (!json.is_object()) return false;
    for (const auto &[key, value]: json.items()) {
        if (key == "command" && !value.is_null() && !value.is_string()) return true;
        if (command_shaped_(value)) return true;
    }
    return false;
}

_cold static bool spawns_(const cluster::Json& options)
{
    // a task that starts its own session, as the core reads it: a spawn without a folder is none (the task then goes to any idle session)
    return options.is_object() && options.contains("spawn") && options["spawn"].is_object() && !arg_(options["spawn"], "cwd").empty();
}

_cold static std::string web_action_refused_(const cluster::Config& config, const std::string& id, const std::string& input)
{
    // a key of the terminal page (the palette, a click): what the API of the page lets a device do (Web.cpp), under the same gates, and the moves of its interface.
    // Never the web access itself, the voice, the keys of the providers, the desktop of this computer, an update, the trash emptied. Why, "" allowed
    static const std::set<std::string> open = {"new_session", "new", "profile", "send", "close_session", "delete_ask", "delete_session", "restore", "rename", "describe", "category", "tags", "cd", "fork",
        "resume", "send_next", "interrupt", "allow", "always", "deny", "mode", "model", "effort", "context_size", "apply", "model_go", "share", "export", "keep_warm", "keep_warm_force", "compact_go", "vision", "helper", "improve",
        "task_add", "task_act", "task_menu", "sched_new", "sched_pick", "sched_when", "sched_text", "sched_make", "sched_act", "sched_edit", "sched_menu", "job_act",
        "display_tick", "display_click", "display_form", "display_play", "pin_display", "pin_entry", "pin_last", "unpin", "import", "importer", "importer_agent",
        "focus", "tasks_view", "cancel", "trash_view", "trash_item", "panel", "stats", "jobs", "shells", "info", "group", "vim"};
    const std::size_t colon = id.find(':');
    const std::string base = id.substr(0, colon);
    if (!open.contains(base)) return "the palette is the user's (its keys, its web access): on the computer only";
    if (base == "send" || base == "export") return cluster::prompt_refused(config, base == "send" ? input : "/export " + input, true, false);
    const bool warm = (base == "keep_warm" || base == "keep_warm_force") && config.keepWarm == "off";
    const bool newOnes = base == "apply" && colon != std::string::npos && id.substr(colon + 1) == "new";
    return (warm && !cluster::web_may(config, "sessions")) || (newOnes && !cluster::web_may(config, "agent")) || (base == "job_act" && !cluster::web_may(config, "orchestrator")) ? WEB_READ_ONLY : "";
}

_cold static bool web_action_listed_(const cluster::Config& config, const std::string& id)
{
    // the palette a device sees: what it may run, and what its terminal does by itself; never the rest (the title of web_show holds the code)
    static const std::set<std::string> own = {"settings", "settings_search", "setting", "plugins", "graph", "agents", "restore_menu", "new_project", "layout", "style", "transcript_top", "transcript_bottom", "quit"};
    return own.contains(id.substr(0, id.find(':'))) || web_action_refused_(config, id, "").empty();
}

_cold static std::string hidden_in_(const cluster::Json& json)
{
    // a hidden file named somewhere in a display (path, paths, files [{path}]): the one found, "" none
    if (json.is_array()) {
        for (const cluster::Json& item: json)
            if (std::string found = hidden_in_(item); !found.empty()) return found;
        return "";
    }
    if (!json.is_object()) return "";
    for (const auto &[key, value]: json.items()) {
        if (key == "path" && value.is_string() && cluster::hidden_path(value.get_ref<const std::string&>())) return value.get<std::string>();
        if (key == "paths" && value.is_array())
            for (const cluster::Json& path: value)
                if (path.is_string() && cluster::hidden_path(path.get_ref<const std::string&>())) return path.get<std::string>();
        if (std::string found = hidden_in_(value); !found.empty()) return found;
    }
    return "";
}

/* the heavy jobs (Orchestrator.hpp): the commands, and the wrapper xcluster-run whose connection is its job's until it ends */
_cold static bool job_command_(const std::string& cmd)
{
    return cmd.starts_with("job_") || cmd == "heavy_run" || cmd == "hardware_scan" || cmd.starts_with("orch_");
}

_cold static bool job_serve_(cluster::Manager& manager, const int fd, const std::string& line)
{
    cluster::Json request;
    try {
        request = cluster::json_parse(line);
    } catch (const cluster::Json::exception&) {
        return false;
    }
    if (request.value("cmd", std::string()) != "job_run") return false;
    if (manager.orchestrator() == nullptr) {
        (void)send_line_(fd, cluster::Json{{"ok", false}, {"error", "the orchestrator is not running here"}}.dump(-1, ' ', false, cluster::JSON_LENIENT));
        return true;
    }
    manager.orchestrator()->serve(fd, request);
    return true;
}

/* constructor */
_cold cluster::Control::Control(cluster::Manager& manager)
    : _manager(manager), _path(cluster::socket_path())
{
}

_cold cluster::Control::~Control()
{
    this->stop();
}

/* server */
_cold bool cluster::Control::alive(void)
{
    const int fd = connect_(cluster::socket_path());
    if (fd == -1) return false;
    ::close(fd);
    return true;
}

_cold void cluster::Control::start(void)
{
    std::error_code error;
    std::filesystem::create_directories(this->_path.parent_path(), error);
    // its folder: this user's (/tmp/xcluster-<uid>, without a runtime folder: made before by someone else, a socket there would be theirs to
    // read); the runtime folder of xcluster never a link (one left in /tmp would choose where the socket and the settings go)
    const std::filesystem::path dir = this->_path.parent_path();
    struct stat folder{};
    const int found = dir == cluster::runtime_dir() ? ::lstat(dir.c_str(), &folder) : ::stat(dir.c_str(), &folder);
    if (found != 0 || !S_ISDIR(folder.st_mode) || folder.st_uid != ::getuid())
        throw utils::exception::ErrorException(utils::exception::InternalCode::SocketInit, "the folder of the socket is not yours: " + dir.string());
    ::chmod(dir.c_str(), S_IRWXU);
    if (cluster::Control::alive())
        throw utils::exception::ErrorException(utils::exception::InternalCode::AlreadyRunning,
            "xcluster is already running (" + this->_path.string() + "): use the headless commands (xcluster list...)");
    std::filesystem::remove(this->_path, error); // left by a crash

    this->_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); // xstyle: ignore LU-SOCKET (unix socket: libutils only has TCP)
    if (this->_fd == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::Socket, std::strerror(errno));
    const sockaddr_un addr = address_(this->_path);
    if (::bind(this->_fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == -1 || ::listen(this->_fd, 16) == -1) {
        const std::string reason = std::strerror(errno);
        ::close(this->_fd);
        this->_fd = -1;
        throw utils::exception::ErrorException(utils::exception::InternalCode::SocketInit, this->_path.string() + ": " + reason);
    }
    ::chmod(this->_path.c_str(), S_IRUSR | S_IWUSR);
    this->_running = true;
    this->_thread = cluster::guarded(&cluster::Control::serve_, this);
}

_cold void cluster::Control::stop(void)
{
    if (!this->_running) return;
    this->_running = false;
    if (this->_thread.joinable()) this->_thread.join();
    if (this->_fd != -1) ::close(this->_fd);
    this->_fd = -1;
    std::error_code error;
    std::filesystem::remove(this->_path, error);
}

_cold void cluster::Control::serve_(void)
{
    utils::encapsulation::Poll poll;
    poll.link(this->_fd, EPOLLIN);
    while (this->_running) {
        if (poll.wait(300).empty()) continue;
        const int client = ::accept4(this->_fd, nullptr, nullptr, SOCK_CLOEXEC);
        if (client == -1) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50)); // no descriptor left: never a loop at full speed
            continue;
        }
        try {
            cluster::guarded(&cluster::Control::client_, this, client).detach();
        } catch (const std::system_error&) { // no thread left: this connection refused, never the end of the core
            ::close(client);
        }
    }
}

_cold void cluster::Control::client_(const int fd)
{
    // One connection = any number of requests (the MCP server keeps it open)
    std::string buffer;
    bool closed = false;
    while (this->_running && !closed) {
        try {
            const std::optional<std::string> line = read_line_(fd, buffer, 500, closed);
            if (!line) continue;
            if (!this->_running) break;
            if (job_serve_(this->_manager, fd, *line)) break; // a xcluster-run: this connection is its job until it ends
            cluster::Json response;
            try {
                response = cluster::Control::handle(this->_manager, cluster::json_parse(*line));
            } catch (const std::exception& e) { // not JSON, or anything a request may throw: told, the core goes on
                response = {{"ok", false}, {"error", std::string("bad request: ") + e.what()}};
            }
            if (!send_line_(fd, response.dump(-1, ' ', false, cluster::JSON_LENIENT))) break;
        } catch (const std::exception&) { // a job that failed, a poll refused: this connection ended, never the core
            break;
        }
    }
    ::close(fd);
}

/* client */
_cold cluster::Json cluster::Control::request(const cluster::Json& request, std::atomic<int>* current)
{
    // run by the tools of a session (its shell: CLUSTER_RUN_SESSION, Manager::jobEnv_): the core knows who asks (its session policy), an MCP server tells its own origin
    if (const char* caller = std::getenv("CLUSTER_RUN_SESSION"); caller != nullptr && *caller != '\0' && request.is_object() && !request.contains("origin")) {
        cluster::Json told = request;
        told["origin"] = "cli";
        told["caller"] = caller;
        return cluster::Control::requestAt(cluster::socket_path(), told, current);
    }
    return cluster::Control::requestAt(cluster::socket_path(), request, current);
}

_cold cluster::Json cluster::Control::requestAt(const std::filesystem::path& socket, const cluster::Json& request, std::atomic<int>* current)
{
    // the core on that socket (the supervisor: another xcluster than this one)
    const int fd = connect_(socket);
    if (fd == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning,
        "xcluster is not running (start it: xcluster)");
    if (current) *current = fd;
    std::string buffer;
    bool closed = false;
    const bool sent = send_line_(fd, request.dump(-1, ' ', false, cluster::JSON_LENIENT));
    const std::optional<std::string> line = sent ? read_line_(fd, buffer, 120000, closed) : std::nullopt;
    if (current) *current = -1;
    ::close(fd);
    if (!line) throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, "no answer from xcluster");
    return cluster::json_parse(*line);
}

/* editable files */
struct ConfigFile {
    std::string name;
    std::filesystem::path path;
    std::string what;
    std::string applied;            // when a change is taken
    bool editable = true;
    bool globalMay = true;          // the global session may write it (the settings of the prompts)
};

_cold static std::vector<ConfigFile> config_files_(cluster::Manager& manager)
{
    const cluster::Config& c = manager.config();
    return {
        {"global_prompt", cluster::expand_home(c.globalPrompt), "the system prompt of the global session (added to CLAUDE.md)",
            "the global session is started again on it (same conversation) after its turn", true, c.globalPromptWrite},
        {"sessions_prompt", cluster::expand_home(c.sessionsPrompt), "the system prompt of every sub-session (claude driver; empty: none)",
            "each sub-session takes it at its next start (/clear, /model...)", true, c.sessionsPromptWrite},
        {"vocabulary", cluster::vocabulary_path(c.voice.vocabulary), "proper names written back in what the voice hears: \"name = how it is heard, ...\"",
            "the next sentence heard", true},
        {"voice_words", cluster::voice_words_path(c.voice.words), "words said alone while a voice transcription waits: [cancel] / [send], one per line",
            "the next sentence heard", true},
        {"config", c.path(), "every option of xcluster (TOML)", "reloaded at once (the options marked at_next_start: at the next start)", true},
        {"machine_map", cluster::config_dir() / "machine.md", "the map of this computer (written by its scan: machine_sync)", "read only", false},
    };
}

_cold static ConfigFile config_file_(cluster::Manager& manager, const std::string& name)
{
    for (const ConfigFile& file: config_files_(manager))
        if (file.name == name) return file;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId,
        "no file '" + name + "' (global_prompt, sessions_prompt, vocabulary, voice_words, config, machine_map)");
}

_cold static void config_file_gate_(const ConfigFile& file)
{
    // the global session and a device: these paths come from settings (voice.words, global.prompt...), never a way to any file (~/.bashrc, ~/.ssh/id_rsa, config.toml under another
    // name): a .md / .txt of the folder of the config, or out of the hidden folders
    if (file.name == "config") return;
    std::error_code error;
    const std::string real = std::filesystem::weakly_canonical(file.path, error).string();
    std::error_code noFolder;
    const std::string folder = std::filesystem::weakly_canonical(cluster::config_dir(), noFolder).string();
    const bool own = !error && !noFolder && !folder.empty() && real.starts_with(folder + "/");
    if (!(real.ends_with(".md") || real.ends_with(".txt")) || (!own && cluster::hidden_path(file.path.string())))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + file.name + " is at " + file.path.string()
            + ": the global session and the page reach a .md / .txt of the folder of the config or out of the hidden folders only: the user edits it");
}

/* everything about this xcluster */
_cold static std::string resolve_command_(const std::string& name)
{
    // a command: its file in PATH (completed at the start: ~/.local/bin...), "" not found
    if (name.find('/') != std::string::npos) return std::filesystem::exists(cluster::expand_home(name)) ? cluster::expand_home(name).string() : "";
    const char* path = std::getenv("PATH");
    for (const std::string& dir: cluster::split(path ? path : "", ':'))
        if (::access((std::filesystem::path(dir) / name).c_str(), X_OK) == 0) return (std::filesystem::path(dir) / name).string();
    return "";
}

_cold static cluster::Json cluster_info_(cluster::Manager& manager)
{
    // what an assistant would otherwise look for in the files: where things are, how they are set, what is missing
    const cluster::Config& c = manager.config();
    const std::function<cluster::Json(const std::filesystem::path&)> file = [](const std::filesystem::path& path) {
        std::error_code error;
        return cluster::Json{{"path", path.string()}, {"exists", std::filesystem::exists(path, error)}};
    };
    cluster::Json info;
    info["version"] = CLUSTER_VERSION;
    info["binary"] = cluster::self_exe().string();
    #ifdef CLUSTER_GUI
        info["window_built"] = true;
    #else
        info["window_built"] = false;
    #endif
    info["paths"] = {{"config_dir", cluster::config_dir().string()}, {"config", file(c.path())}, {"data_dir", cluster::data_dir().string()},
        {"session_logs", (cluster::data_dir() / "logs").string()}, {"archived_transcripts", (cluster::data_dir() / "logs" / "archive").string()},
        {"history", file(cluster::data_dir() / "history.jsonl")}, {"usage_ledger", file(cluster::data_dir() / "usage.jsonl")},
        {"state", file(cluster::data_dir() / "state.json")}, {"socket", cluster::socket_path().string()},
        {"global_prompt", file(cluster::expand_home(c.globalPrompt))}, {"sessions_prompt", file(cluster::expand_home(c.sessionsPrompt))},
        {"vocabulary", file(cluster::vocabulary_path(c.voice.vocabulary))}, {"voice_words", file(cluster::voice_words_path(c.voice.words))},
        {"machine_map", file(cluster::config_dir() / "machine.md")}};
    info["machine_map_age"] = cluster::machine_age();
    info["config_error"] = c.error();
    info["global"] = {{"enabled", c.globalEnabled}, {"backend", c.globalBackend}, {"model", c.globalModel}, {"permission_mode", c.globalMode},
        {"effort", c.globalEffort}, {"cwd", c.globalCwd.empty() ? (cluster::data_dir() / "global").string() : c.globalCwd}, {"remote_control", manager.remote()}};
    cluster::Json commands = cluster::Json::object();
    for (const auto &[driver, command]: c.commands) {
        const std::string found = resolve_command_(command);
        commands[driver] = found.empty() ? command + " (not found)" : found;
    }
    info["agents"] = {{"default_backend", c.backend}, {"permission_mode", c.mode}, {"effort", c.effort}, {"commands", commands}};
    // the voice: its config, the model voice-listen uses, the models installed, what is missing
    const std::filesystem::path models = cluster::expand_home("~/.local/share/voice/models");
    std::string chosen = c.voice.listenModel;
    if (chosen.empty()) {
        std::ifstream in(cluster::expand_home("~/.config/voice/listen-model"));
        in >> chosen;
    }
    cluster::Json installed = cluster::Json::object();
    for (const auto &[name, folder]: std::vector<std::pair<std::string, std::string>>{{"parakeet", "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8"},
        {"whisper", "sherpa-onnx-whisper-small"}, {"kroko-fr", "sherpa-onnx-streaming-zipformer-fr-kroko-2025-08-06"}})
        installed[name] = std::filesystem::exists(models / folder);
    if (chosen.empty()) chosen = installed["parakeet"].get<bool>() ? "parakeet" : "kroko-fr";
    info["voice"] = {{"enabled", c.voice.enabled}, {"mode", c.voice.mode}, {"wake_word", c.voice.wakeWord}, {"confirm_seconds", c.voice.confirmSeconds},
        {"end_silence", c.voice.endSilence > 0.0 ? c.voice.endSilence : 1.0}, {"only_me", c.voice.onlyMe}, {"speech_model", chosen},
        {"models_installed", installed}, {"listen_command", resolve_command_(c.voice.listenCommand)}, {"say_command", resolve_command_(c.voice.sayCommand)},
        {"say_engine", c.voice.sayEngine}, {"say_voices", c.voice.sayVoices}, {"listen_language", c.voice.listenLanguage},
        {"missing", cluster::voice_missing(c)}};
    // the background service
    std::ifstream unit(cluster::service_unit());
    const std::string text((std::istreambuf_iterator<char>(unit)), std::istreambuf_iterator<char>());
    info["service"] = {{"unit", file(cluster::service_unit())}, {"active", cluster::trim(cluster::capture({"systemctl", "--user", "is-active", "xcluster.service"}, "", 5).out)},
        {"enabled", cluster::trim(cluster::capture({"systemctl", "--user", "is-enabled", "xcluster.service"}, "", 5).out)},
        {"debug", text.find("service run --debug") != std::string::npos}, {"opens", c.service.frontend}, {"voice_mode", c.service.voiceMode},
        {"logs", "xcluster service logs (journalctl --user -u xcluster.service)"}};
    info["interface"] = {{"frontend", c.frontend}, {"layout", manager.ui("layout", c.layout)}, {"style", manager.ui("style", c.style)}, {"keys", c.keys}};
    info["sessions"] = manager.list(false).size();
    info["trash"] = manager.trash().size();
    return info;
}

/* commands */
/* the MCP of a sub-session: its own tasks and schedules (the ones it made) */
_cold static bool task_mine_(const cluster::Task& t, const std::string& owner, const bool sub)
{
    return !sub || t.by == owner;
}

_cold static bool schedule_mine_(const cluster::Schedule& w, const std::string& owner, const bool sub)
{
    return !sub || w.by == owner;
}

_cold static void ensure_task_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub)
{
    if (!sub) return;
    for (const cluster::Task& t: manager.tasks())
        if (t.id == id && task_mine_(t, owner, sub)) return;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no task '" + id + "' of yours");
}

_cold static void ensure_schedule_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub)
{
    if (!sub) return;
    for (const cluster::Schedule& w: manager.schedules())
        if (w.id == id && schedule_mine_(w, owner, sub)) return;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no schedule '" + id + "' of yours");
}

// the tools a sub-session gets (the settings [agent] sub_*), and what they may do
// the skills of the sessions: read, checked, audited and created at once; a change, a removal or an install asks the user first (the diff, the
// files, the audit beside Allow), the answer comes back to the session that asked as a message
_cold static std::string skill_verdict_(const cluster::Json& check, const cluster::Json& audit)
{
    std::string text = "check: " + std::string(check.value("ok", false) ? "ok" : "errors");
    for (const cluster::Json& e: check.value("errors", cluster::Json::array()))
        text += "\n  - " + e.get<std::string>();
    for (const cluster::Json& w: check.value("warnings", cluster::Json::array()))
        text += "\n  ~ " + w.get<std::string>();
    text += "\naudit: " + audit.value("verdict", std::string("?"));
    std::size_t shown = 0;
    for (const cluster::Json& f: audit.value("findings", cluster::Json::array())) {
        if (f.value("level", "") == "info" || ++shown > 12) continue;
        text += "\n  " + f.value("level", std::string()) + " " + f.value("kind", std::string()) + " " + f.value("file", std::string())
            + (f.value("line", 0) > 0 ? ":" + std::to_string(f.value("line", 0)) : std::string()) + " - " + f.value("what", std::string())
            + (f.value("text", std::string()).empty() ? std::string() : ": " + f.value("text", std::string()));
    }
    return text;
}

_cold static void tell_back_(cluster::Manager& manager, const std::string& caller, const std::string& said)
{
    // the answer of the user told to the session that asked (gone: nobody to tell)
    if (!manager.snapshot(caller)) return;
    try {
        manager.send(caller, said, true, {}, "mcp");
    } catch (const utils::exception::IException&) {}
}

_cold static cluster::Json lead_start_(cluster::Manager& manager, const std::string& category, const std::string& cwd, const std::string& backend,
    const std::string& prompt, const bool reply)
{
    // a sub-global started (its limits checked again: the question may have waited)
    std::size_t alive = 0;
    for (const cluster::Snapshot& snap: manager.list(false)) {
        if (snap.spec.lead == category) return {{"id", snap.spec.id}, {"exists", true}, {"note", "the sub-global of " + category + " runs already: talk to it (session_send)"}};
        if (!snap.spec.lead.empty()) ++alive;
    }
    if (alive >= static_cast<std::size_t>(manager.config().maxLeads))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, std::to_string(alive) + " sub-globals run already ([global] max_leads): close one, or drive "
            + category + " yourself");
    cluster::SpawnRequest made;
    made.cwd = cwd;
    made.name = "lead-" + category;
    made.backend = backend;
    made.prompt = prompt.empty() ? "You now lead the category " + category + ": list its sessions (session_list), see where each one is, then report it to the global session "
        "(report_status) in a few lines." : prompt;
    made.reply = reply;
    made.origin = "mcp";
    made.lead = category;
    made.parent = GLOBAL_ID; // a sub-global of the primary global
    return {{"id", manager.spawn(made)}, {"name", made.name}, {"category", category}};
}

_cold static cluster::Json lead_spawn_(cluster::Manager& manager, const cluster::Json& request, const bool from_global)
{
    // a sub-global for a category: one at most per category; [global] leads: off (never), ask (the global session's asked to the user), auto (within max_leads)
    const cluster::Config& config = manager.config();
    const std::string category = cluster::clean_label(arg_(request, "category"));
    if (category.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "category: the one the sub-global leads");
    if (config.globalLeads == "off")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the sub-globals are off ([global] leads = off in the settings): drive the sessions of "
            + category + " yourself");
    std::string cwd = arg_(request, "cwd");
    std::size_t sessions = 0;
    for (const cluster::Snapshot& snap: manager.list(false)) {
        if (snap.spec.lead == category) return {{"id", snap.spec.id}, {"exists", true}, {"note", "the sub-global of " + category + " runs already: talk to it (session_send)"}};
        if (snap.spec.category != category || !snap.spec.lead.empty()) continue;
        ++sessions;
        if (cwd.empty()) cwd = snap.spec.cwd; // the folder of a session of its category, else the home
    }
    const std::string backend = arg_(request, "backend");
    const std::string prompt = arg_(request, "prompt");
    if (!from_global || config.globalLeads == "auto") return lead_start_(manager, category, cwd, backend, prompt, from_global);
    const std::string reason = cluster::trim(arg_(request, "reason"));
    const std::string question = "The global session proposes a sub-global for the category " + category + " (" + std::to_string(sessions) + " session"
        + (sessions == 1 ? "" : "s") + " now): a session that drives them and reports to it, at the cost of a session." + (reason.empty() ? "" : " Why: " + reason);
    manager.askUser(GLOBAL_ID, "Sub-global", question, {{"Allow", "start the sub-global of " + category}, {"Deny", "the global session keeps driving " + category}},
        [&manager, category, cwd, backend, prompt](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, GLOBAL_ID, "[reply] the user refused a sub-global for " + category + ": drive its sessions yourself; do not propose it again unless they ask");
                return;
            }
            try {
                const cluster::Json made = lead_start_(manager, category, cwd, backend, prompt, true);
                tell_back_(manager, GLOBAL_ID, "[reply] the user allowed the sub-global of " + category + ": " + made.value("name", std::string("it")) + " ("
                    + made.value("id", std::string()) + ") runs; talk to it instead of the sessions of " + category + " (session_send), it reports to you");
            } catch (const utils::exception::IException& e) {
                tell_back_(manager, GLOBAL_ID, "[reply] the user allowed the sub-global of " + category + " but it did not start: " + e.info());
            }
        }, {"category " + category + ", " + std::to_string(sessions) + " session(s), folder " + (cwd.empty() ? std::string("~") : cluster::short_path(cwd)), ""});
    return {{"asked", "the user decides in their interface; their answer comes back to you as a message"}, {"category", category}};
}

_cold static std::string tree_named_(cluster::Manager& manager, const std::string& id)
{
    const std::optional<cluster::Snapshot> snap = id.empty() ? std::nullopt : manager.snapshot(id);
    return (snap ? snap->spec.name : id) + " (" + id + ")";
}

_cold static cluster::Json tree_move_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker)
{
    // session_promote / demote / split / reparent: by its parent, the global of its tree or the user; [agent] orchestration ultra (or the user): done,
    // hybrid / compact: asked to the user first, their answer told to the session that asked
    const std::string cmd = arg_(request, "cmd");
    cluster::TreeChange change;
    change.id = manager.resolve(arg_(request, "session"));
    change.action = cmd;
    change.by = asker;
    change.kind = cluster::lower(cluster::trim(arg_(request, "kind")));
    if (!arg_(request, "parent").empty()) change.parent = manager.resolve(arg_(request, "parent"));
    if (!arg_(request, "children").empty()) change.children = cluster::lower(cluster::trim(arg_(request, "children")));
    cluster::Json parts = request.value("parts", cluster::Json::array());
    if (parts.is_string()) parts = cluster::Json::parse(parts.get<std::string>(), nullptr, false); // a model that sends the array as a text
    if (!parts.is_array()) parts = cluster::Json::array();
    for (const cluster::Json& part: parts)
        if (part.is_object()) change.parts.push_back({arg_(part, "name"), arg_(part, "prompt"), arg_(part, "cwd"), arg_(part, "backend")});
    if (!asker.empty()) {
        const cluster::Forest forest = manager.forest();
        const auto at = forest.find(change.id);
        const std::string root = cluster::tree_root(forest, change.id);
        if (at != forest.end() && at->second.kind == cluster::SessionKind::Annex)
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + change.id
                + " is an annex session, outside every tree (no parent, nothing under it): only the user moves it (Ctrl+K, the tree command)");
        if (at == forest.end() || (at->second.parent != asker && root != asker))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: session_" + cmd + " of " + change.id + " is for its parent"
                + (at == forest.end() || at->second.parent.empty() ? std::string() : " (" + at->second.parent + ")") + (root.empty() ? std::string() : " or the global of its tree (" + root + ")")
                + " only, or the user");
        if (!change.parent.empty() && change.parent != asker && !cluster::tree_under(forest, change.parent, asker))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + change.parent + " is not under you: you move a session under yourself or a session of yours");
    }
    if (const std::string why = manager.treeCheck(change); !why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
    if (asker.empty() || manager.config().orchestration == "ultra") return manager.treeChange(change);
    const std::string target = tree_named_(manager, change.id);
    std::string what = cmd == "promote" ? "make " + target + " a sub-global (sessions of its own under it)"
        : cmd == "demote" ? "make " + target + " a sub-session again, its children " + (change.children == "close" ? "closed" : "moved to its parent")
        : cmd == "split" ? "split the work of " + target + " in " + std::to_string(change.parts.size()) + " sub-session(s)"
        : "move " + target + (change.parent.empty() ? std::string(" out of its tree") : " under " + tree_named_(manager, change.parent))
            + (change.kind.empty() ? std::string() : " as a " + change.kind);
    std::string preview;
    for (const cluster::TreeSplitPart& part: change.parts)
        preview += "- **" + part.name + "**: " + cluster::head_utf8(cluster::trim(part.prompt), 300) + "\n";
    const std::string reason = cluster::trim(arg_(request, "reason"));
    manager.askUser(asker, "Session tree", tree_named_(manager, asker) + " asks to " + what + "." + (reason.empty() ? "" : " Why: " + reason),
        {{"Allow", "done at the end of its running turn"}, {"Deny", "nothing changes"}}, [&manager, change, what](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, change.by, "[reply] the user refused to " + what + ": do not ask it again unless they ask");
                return;
            }
            try {
                const cluster::Json done = manager.treeChange(change);
                tell_back_(manager, change.by, "[reply] the user allowed to " + what + ": " + done.dump());
            } catch (const utils::exception::IException& e) {
                tell_back_(manager, change.by, "[reply] the user allowed to " + what + " but it was not done: " + e.info());
            }
        }, {preview, ""});
    return {{"asked", "the user decides in their interface ([agent] orchestration " + manager.config().orchestration + "); their answer comes back to you as a message"},
        {"session", change.id}, {"action", cmd}};
}

_cold static cluster::Json request_split_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker)
{
    // a sub-session too big for itself: its parent told (a message: it decides, its answer comes back), its own turn goes on
    const cluster::Forest forest = manager.forest();
    const auto at = asker.empty() ? forest.end() : forest.find(asker);
    if (at == forest.end() || at->second.kind != cluster::SessionKind::SubSession || at->second.parent.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "session_request_split: a sub-session asks its parent");
    const std::string reason = cluster::trim(arg_(request, "reason"));
    if (reason.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "reason: what is too big for one session");
    const std::string parts = cluster::trim(arg_(request, "parts"));
    const std::string parent = at->second.parent;
    manager.wrote(asker, parent);
    tell_back_(manager, parent, "[split asked by " + tree_named_(manager, asker) + "]\n" + cluster::head_utf8(reason, 2000)
        + (parts.empty() ? std::string() : "\nthe parts it sees: " + cluster::head_utf8(parts, 2000))
        + "\nIf it is worth it: session_split it (a brief for each part); else tell it to go on (session_send).");
    return {{"asked", parent}, {"note", "your parent decides; its answer comes back to you as a message: go on with your work meanwhile"}};
}

_cold static cluster::Json lead_push_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner)
{
    // a push of a sub-global (git push is taken away from it): what goes out shown to the user, pushed on Allow in the background, the outcome told to it
    const std::optional<cluster::Snapshot> snap = manager.snapshot(owner);
    if (!snap || snap->spec.lead.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "lead_push: a sub-global only");
    const std::string remote = arg_(request, "remote");
    const std::string branch = arg_(request, "branch");
    if (remote.starts_with("-") || branch.starts_with("-")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "remote / branch: a name, not an option");
    const std::string cwd = cluster::expand_home(arg_(request, "cwd").empty() ? snap->spec.cwd : arg_(request, "cwd")).string();
    const cluster::Captured top = cluster::capture({"git", "-C", cwd, "rev-parse", "--show-toplevel"}, "", 10);
    if (top.code != 0) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, cwd + " is not in a git repository");
    const std::string repository = cluster::trim(top.out);
    cluster::Captured commits = cluster::capture({"git", "-C", repository, "log", "--oneline", "--decorate", "@{u}..HEAD"}, "", 10);
    if (commits.code != 0) commits = cluster::capture({"git", "-C", repository, "log", "--oneline", "--decorate", "-10"}, "", 10); // no upstream: its last commits
    const std::string preview = "```text\n" + cluster::capture({"git", "-C", repository, "status", "-sb"}, "", 10).out + "\ncommits going out:\n"
        + (cluster::trim(commits.out).empty() ? std::string("(none)") : commits.out.substr(0, 12000)) + "\n```";
    const std::string where = cluster::short_path(repository) + (remote.empty() ? std::string() : " to " + remote) + (branch.empty() ? std::string() : " " + branch);
    const std::string reason = cluster::trim(arg_(request, "reason"));
    std::vector<std::string> args = {"env", "GIT_TERMINAL_PROMPT=0", "git", "-C", repository, "push"};
    if (!remote.empty()) args.push_back(remote);
    if (!branch.empty()) args.push_back(branch);
    manager.askUser(owner, "Push", "The sub-global of " + snap->spec.lead + " asks to push " + where + (reason.empty() ? "" : ": " + reason),
        {{"Allow", "push it now"}, {"Deny", "nothing pushed"}},
        [&manager, owner, args, where](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, owner, "[reply] the user refused the push of " + where + ": nothing pushed; never push it another way");
                return;
            }
            cluster::guarded([&manager, owner, args, where]() {
                const cluster::Captured done = cluster::capture(args, "", 300);
                tell_back_(manager, owner, "[reply] the user allowed the push of " + where + (done.code == 0 ? ": pushed. " : ": it failed. ") + cluster::one_line(done.out, 600));
            }).detach();
        }, {preview, ""});
    return {{"asked", "the user decides in their interface; their answer comes back to you as a message"}, {"repository", repository}};
}

_cold static cluster::Json image_generate_(cluster::Manager& manager, const cluster::Json& request, const std::string& caller)
{
    // an image made by the provider of [images]: off by default, at most max_per_day a day, asked to the user first (ask, the default:
    // its path comes back as a message), else made now (its path in the answer, the image itself with view)
    const cluster::ImagesConf& conf = manager.config().images;
    if (!conf.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
        "image_generate is off ([images] enabled = false): the user turns it on in Settings > Images");
    if (conf.maxPerDay > 0 && manager.imagesToday() >= static_cast<std::size_t>(conf.maxPerDay))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the images of today are used up ([images] max_per_day = "
            + std::to_string(conf.maxPerDay) + ")");
    const std::string prompt = cluster::trim(arg_(request, "prompt"));
    if (prompt.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "prompt: what the image shows");
    const cluster::Json args = {{"prompt", prompt}, {"provider", arg_(request, "provider")}, {"model", arg_(request, "model")}, {"size", arg_(request, "size")},
        {"out", arg_(request, "out")}};
    if (!conf.ask) return manager.imageRun(args, caller);
    const std::string provider = arg_(request, "provider").empty() ? conf.provider : cluster::lower(arg_(request, "provider"));
    const std::string model = arg_(request, "model").empty() ? conf.model : arg_(request, "model");
    const std::optional<cluster::Snapshot> snap = manager.snapshot(caller);
    const std::string who = caller == GLOBAL_ID ? std::string("The global session") : "The session " + (snap ? snap->spec.name : caller);
    manager.askUser(caller, "Image", who + " asks an image of " + provider + (model.empty() ? std::string() : "/" + model) + ": " + cluster::one_line(prompt, 300),
        {{"Allow", "make it (it may cost on " + provider + ")"}, {"Deny", "no image"}},
        [&manager, caller, args](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, caller, "[reply] the user refused the image: none made; do not make it another way");
                return;
            }
            cluster::guarded([&manager, caller, args]() {
                try {
                    const cluster::Json made = manager.imageRun(args, caller);
                    const std::string note = made.value("note", std::string());
                    tell_back_(manager, caller, "[reply] the user allowed the image: made by " + made.value("provider", std::string()) + "/" + made.value("model", std::string())
                        + ", " + made.value("path", std::string()) + (note.empty() ? std::string() : " (" + cluster::one_line(note, 300) + ")") + "; read the file to see it");
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, std::string("[reply] the user allowed the image but it failed: ") + e.info());
                }
            }).detach();
        }, {"```text\n" + prompt + "\n```", ""});
    return {{"asked", "the user decides in their interface; the image (its path) comes back to you as a message"}, {"provider", provider}};
}

_cold static cluster::Json skill_cmd_(cluster::Manager& manager, const cluster::Json& request, const std::string& cmd, const std::string& caller, const bool from_web)
{
    const cluster::Config& config = manager.config();
    const std::optional<cluster::Snapshot> snap = manager.snapshot(caller);
    const std::string cwd = snap ? snap->spec.cwd : std::string();
    const std::string name = arg_(request, "name");
    const std::function<cluster::SkillInfo()> found = [&]() {
        const std::optional<cluster::SkillInfo> skill = cluster::skill_find(config, name, cwd);
        if (!skill) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no skill " + name + " (skill_list)");
        return *skill;
    };
    if (cmd == "skill_list") {
        cluster::Json out = cluster::Json::array();
        for (const cluster::SkillInfo& s: cluster::skills_list(config, cwd))
            out.push_back({{"name", s.name}, {"description", cluster::one_line(s.description, 300)}, {"where", s.where}, {"path", s.path.string()}, {"linked", s.linked},
                {"managed", s.managed}});
        return {{"skills", out}, {"home", cluster::skills_home(config).string()}, {"agents", [&config]() {
            cluster::Json agents = cluster::Json::object();
            for (const auto &[agent, folder]: cluster::skill_targets(config))
                agents[agent] = folder.string();
            return agents;
        }()}};
    }
    if (cmd == "skill_read") return cluster::skill_read(found(), arg_(request, "file"));
    if (cmd == "skill_check") return cluster::skill_check(found().path);
    if (cmd == "skill_audit") {
        const cluster::SkillInfo skill = found();
        return cluster::skill_audit(skill.path, skill.name);
    }
    if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the skills are written by the sessions (their tools skill_*)");
    if (cmd == "skill_create") {
        const std::filesystem::path dir = cluster::skill_create(config, name, arg_(request, "description"), arg_(request, "body"),
            request.contains("files") ? request["files"] : cluster::Json());
        const std::optional<cluster::SkillInfo> made = cluster::skill_find(config, name, cwd);
        const cluster::Json check = cluster::skill_check(dir);
        const cluster::Json audit = cluster::skill_audit(dir, name);
        return {{"path", dir.string()}, {"linked", made ? made->linked : std::vector<std::string>()}, {"check", check}, {"verdict", audit.value("verdict", std::string())},
            {"findings", audit.value("findings", cluster::Json::array())}, {"note", "created and linked: the agents see it in their next session (Claude Code: at once)"}};
    }
    if (cmd == "skill_write") {
        const cluster::SkillInfo skill = found();
        if (skill.where.starts_with("plugin"))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill of a plugin source: change it in its source, not here");
        const std::string file = arg_(request, "file", "SKILL.md");
        const std::string text = arg_(request, "text");
        const std::filesystem::path path = cluster::skill_file(skill, file);
        std::error_code error;
        const bool exists = std::filesystem::is_regular_file(path, error);
        std::string before;
        if (exists) {
            std::ifstream in(path, std::ios::binary);
            std::stringstream read;
            read << in.rdbuf();
            before = read.str();
        }
        if (exists && before == text) return {{"unchanged", true}, {"note", "the file is already this text"}};
        std::string diff = cluster::skill_diff(before, text, file);
        const long lines = std::count(diff.begin(), diff.end(), '\n');
        if (diff.size() > 24000) diff = diff.substr(0, 24000) + "\n... (the rest of the diff cut)";
        const std::string question = "A session asks to " + std::string(exists ? "change" : "add") + " " + file + " of the skill " + skill.name + " (" + skill.where + ", "
            + skill.path.string() + "): " + std::to_string(lines) + " lines of diff" + (request.contains("reason") ? "\nWhy: " + cluster::one_line(arg_(request, "reason"), 300) : "");
        manager.askUser(caller, "Skill", question, {{"Allow", "write " + file + " of " + skill.name}, {"Deny", "leave the skill as it is"}},
            [&manager, caller, skill, file, text](const std::string& answer) {
                if (answer != "Allow") {
                    tell_back_(manager, caller, "[reply] the user refused the change of " + file + " of the skill " + skill.name + ": nothing written; do not write it again unless they ask");
                    return;
                }
                try {
                    cluster::skill_write_apply(skill, file, text);
                    tell_back_(manager, caller, "[reply] the user allowed the change of " + file + " of the skill " + skill.name + ": written. "
                        + skill_verdict_(cluster::skill_check(skill.path), cluster::skill_audit(skill.path, skill.name)));
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, "[reply] the user allowed the change of " + file + " of the skill " + skill.name + " but it was not written: " + e.info());
                }
            }, {"```diff\n" + diff + "\n```", ""});
        return {{"asked", question}, {"note", "the user answers Allow / Deny beside the diff; the answer comes back to you as a message"}};
    }
    if (cmd == "skill_remove") {
        const cluster::SkillInfo skill = found();
        if (skill.where.starts_with("plugin"))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill of a plugin source: Settings > Plugins turns it off");
        std::string listing = "**" + skill.name + "** (" + skill.where + ")\n\n" + skill.description + "\n\n`" + skill.path.string() + "`\n";
        for (const cluster::Json& f: cluster::skill_read(skill, "").value("files", cluster::Json::array()))
            listing += "\n- " + f.value("file", std::string()) + " (" + std::to_string(f.value("bytes", 0)) + " B)";
        const std::string question = "A session asks to remove the skill " + skill.name + " (" + skill.where + "): moved to the trash of xcluster ("
            + (cluster::data_dir() / "skills-trash").string() + ")" + (skill.linked.empty() ? std::string() : ", unlinked for its agents")
            + (request.contains("reason") ? "\nWhy: " + cluster::one_line(arg_(request, "reason"), 300) : "");
        manager.askUser(caller, "Skill", question, {{"Allow", "remove " + skill.name}, {"Deny", "keep it"}},
            [&manager, caller, skill](const std::string& answer) {
                if (answer != "Allow") {
                    tell_back_(manager, caller, "[reply] the user refused to remove the skill " + skill.name + ": kept; do not ask again unless they do");
                    return;
                }
                try {
                    const std::filesystem::path trash = cluster::skill_remove_apply(manager.config(), skill);
                    tell_back_(manager, caller, "[reply] the user allowed it: the skill " + skill.name + " removed (" + trash.string() + ")");
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, "[reply] the user allowed the removal of the skill " + skill.name + " but it failed: " + e.info());
                }
            }, {listing, ""});
        return {{"asked", question}, {"note", "the user answers Allow / Deny; the answer comes back to you as a message"}};
    }
    if (cmd == "skill_install") {
        const cluster::SkillStaged staged = cluster::skill_stage(config, arg_(request, "source"), name);
        std::string head;
        {
            std::ifstream in(staged.dir / "SKILL.md");
            std::string line;
            for (int i = 0; i < 30 && std::getline(in, line); ++i)
                head += line + "\n";
        }
        const std::string verdict = skill_verdict_(staged.check, staged.audit);
        const std::string question = "A session asks to install the skill " + staged.name + " from " + staged.source + " (" + std::to_string(staged.audit.value("files", 0))
            + " files; audit: " + staged.audit.value("verdict", std::string()) + "): copied into " + cluster::skills_home(config).string() + ", linked for its agents. "
            "Its scripts run with your rights when an agent uses it.";
        manager.askUser(caller, "Skill", question, {{"Allow", "install " + staged.name}, {"Deny", "do not install it"}},
            [&manager, caller, staged](const std::string& answer) {
                if (answer != "Allow") {
                    cluster::skill_unstage(staged);
                    tell_back_(manager, caller, "[reply] the user refused to install the skill " + staged.name + ": nothing installed; do not ask again unless they do");
                    return;
                }
                try {
                    const std::filesystem::path dir = cluster::skill_install_apply(manager.config(), staged);
                    tell_back_(manager, caller, "[reply] the user allowed it: the skill " + staged.name + " installed (" + dir.string() + ") and linked");
                } catch (const utils::exception::IException& e) {
                    cluster::skill_unstage(staged);
                    tell_back_(manager, caller, "[reply] the user allowed the install of the skill " + staged.name + " but it failed: " + e.info());
                }
            }, {"```\n" + verdict + "\n```\n\n" + head, ""});
        return {{"asked", question}, {"name", staged.name}, {"check", staged.check}, {"verdict", staged.audit.value("verdict", std::string())},
            {"findings", staged.audit.value("findings", cluster::Json::array())}, {"note", "the user answers Allow / Deny beside the audit; the answer comes back to you as a message"}};
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown command " + cmd);
}

_cold static std::string lead_of_(cluster::Manager& manager, const std::string& id)
{
    // the category a session leads (a sub-global), empty: none
    const std::optional<cluster::Snapshot> snap = id.empty() ? std::nullopt : manager.snapshot(id);
    return snap ? snap->spec.lead : std::string();
}

_cold static bool drives_(cluster::Manager& manager, const std::string& id)
{
    // a session with sessions under it: a sub-global (a lead of a category, or made one: session_promote)
    if (!lead_of_(manager, id).empty()) return true;
    const cluster::Forest forest = manager.forest();
    const auto at = forest.find(id);
    return at != forest.end() && at->second.kind == cluster::SessionKind::SubGlobal;
}

_cold static bool peers_(const cluster::Config& config)
{
    // the session policy lets a session reach others than its children: siblings, all levels, across the trees
    const cluster::SessionPolicy policy = cluster::policy_parse(config.sessionPolicy).value_or(cluster::SessionPolicy::ParentChild);
    return policy != cluster::SessionPolicy::ParentChild && policy != cluster::SessionPolicy::ParentChildStrict;
}

_cold static bool of_category_(cluster::Manager& manager, const std::string& session, const std::string& category)
{
    // a session (not the global one) of this category
    const std::string id = manager.resolve(session);
    const std::optional<cluster::Snapshot> snap = id.empty() || id == GLOBAL_ID ? std::nullopt : manager.snapshot(id);
    return snap && snap->spec.category == category;
}

_cold static cluster::Json sub_tools_(const cluster::Config& config, const bool lead)
{
    cluster::Json tools = cluster::Json::array({"report_status", "summarize"}); // summarize: a file / a text read by a small model, its gist only in its context
    if (lead) { // a sub-global: the sessions under it (and of its category), their tasks and schedules, their places, a push asked to the user
        for (const char* tool: {"session_list", "session_status", "session_read", "session_send", "session_wait", "session_interrupt", "session_close", "session_describe",
            "lead_push", "task_list", "task_add", "task_cancel", "task_act", "schedule_list", "schedule_add", "schedule_edit", "schedule_cancel", "schedule_act",
            "session_promote", "session_demote", "session_split", "session_reparent"})
            tools.push_back(tool);
    } else {
        tools.push_back("session_request_split"); // a sub-session: its work too big, its parent asked to split it
        if (peers_(config)) // the sessions its session policy lets it reach (siblings...), to see and to write to
            for (const char* tool: {"session_list", "session_status", "session_read", "session_send"})
                tools.push_back(tool);
    }
    for (const char* tool: {"code_profile_list", "code_profile_read", "code_profile_write"}) // its own profiles of the code mode (how a server is used well)
        tools.push_back(tool);
    for (const char* tool: {"skill_list", "skill_read", "skill_check", "skill_audit", "skill_create", "skill_write", "skill_install", "skill_remove"}) // the skills:
        tools.push_back(tool);                                                                                              // a change asks the user
    if (config.questions == "xcluster") tools.push_back("ask"); // its questions to the user (AskUserQuestion taken away from it)
    if (config.policy.crossReview != "off") tools.push_back("review_request"); // a second opinion of another provider on its changes
    if (config.images.enabled) tools.push_back("image_generate"); // an image by the provider of [images] (the user asked first by default)
    if (config.subRead && !lead) {
        tools.push_back("task_list");
        tools.push_back("schedule_list");
    }
    if (config.subTasks && !lead) {
        for (const char* tool: {"task_add", "task_cancel", "task_act"})
            tools.push_back(tool);
    } else if (config.subRead && !lead) {
        tools.push_back("task_cancel");
    }
    if (config.subPin) {
        for (const char* tool: {"session_pin", "session_unpin", "session_pin_get"})
            tools.push_back(tool);
    }
    if (config.subSchedules && !lead) {
        for (const char* tool: {"schedule_add", "schedule_edit", "schedule_cancel", "schedule_act"})
            tools.push_back(tool);
    } else if (config.subRead && !lead) {
        tools.push_back("schedule_cancel");
    }
    for (const std::string& tool: cluster::orchestrator_sub_tools(config.orch)) // heavy_run, jobs_list, job_status, job_wait, job_kill...
        tools.push_back(tool);
    return {{"tools", tools}, {"spawn", config.subSpawn}, {"schedules", config.subSchedules}};
}

// what a schedule of a sub-session wakes: itself, whatever it left out (no session: the global session; a task without a target: any idle session), a session of
// its own for a task that starts one. On an edit: what it runs after this edit
_cold static cluster::Json sub_schedule_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner)
{
    cluster::Json options = request;
    options["session"] = owner;
    std::string action = cluster::lower(arg_(request, "action"));
    cluster::Json given = request.contains("options") && request["options"].is_object() ? request["options"] : cluster::Json();
    if (arg_(request, "cmd") == "schedule_edit")
        for (const cluster::Schedule& w: manager.schedules())
            if (w.id == arg_(request, "id")) {
                if (action.empty()) action = w.action;
                if (given.is_null()) given = w.options;
            }
    if (action == "task" && !spawns_(given)) options["target"] = owner;
    return options;
}

// a sub-session asks: allowed only what the settings open, never a local command, never a prompt into another session (gated on what will run: its options too, any case)
_cold static void subGate_(cluster::Manager& manager, const std::string& owner, const cluster::Json& request)
{
    const std::function<void(const std::string&)> refuse = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
    };
    const std::string tool = request.value("tool", std::string());
    const std::string cmd = arg_(request, "cmd");
    if (owner.empty() || owner == GLOBAL_ID || !manager.snapshot(owner)) refuse("not allowed: a sub-session only");
    if (cmd == "sub_tools") return;
    const std::string lead = lead_of_(manager, owner);
    const bool drives = drives_(manager, owner);
    const cluster::Json allowed = sub_tools_(manager.config(), drives).at("tools");
    if (tool.empty() || std::find(allowed.begin(), allowed.end(), tool) == allowed.end())
        refuse("the tool " + tool + " is off for the sub-sessions ("
            + std::string(tool == "heavy_run" || tool == "jobs_add" ? "[orchestrator] sub_add: its permissions are not asked on this path; in a shell, xcluster-run works as usual" : "[agent] sub_read / sub_tasks / sub_schedules")
            + " in the settings): ask the user");
    const bool spawn = manager.config().subSpawn;
    const cluster::Json options = request.contains("options") && request["options"].is_object() ? request["options"] : cluster::Json::object();
    // a sub-global: the sessions under it and of its category only (the category of one stays its own), what reaches others refused; the session
    // policy checked after (treeGate_)
    const cluster::Forest forest = manager.forest();
    const std::function<bool(const std::string&)> mine = [&manager, &owner, &lead, &forest](const std::string& session) {
        const std::string id = manager.resolve(session);
        return id == owner || (!lead.empty() && of_category_(manager, session, lead)) || cluster::tree_under(forest, id, owner);
    };
    if (drives && tool.starts_with("session_") && tool != "session_list") {
        if (!mine(arg_(request, "session")))
            refuse("not allowed: a sub-global drives the sessions under it" + (lead.empty() ? std::string() : " and of its category (" + lead + ")") + " only");
        if (tool == "session_describe" && request.contains("category") && cluster::clean_label(request.value("category", std::string())) != lead)
            refuse("not allowed: the category of a session of " + lead + " stays " + lead + " (the global session or the user moves it)");
    }
    if (tool == "task_add") {
        if (spawns_(request) && !spawn) refuse("not allowed: a task that starts a session is off for the sub-sessions ([agent] sub_spawn)");
        if (carries_command_(request)) refuse("not allowed: a sub-session waits for session_idle / git_push / file events; a local command is the user's");
        const std::string target = arg_(request, "target");
        if (!target.empty() && !mine(target)) refuse(lead.empty() ? "not allowed: a sub-session queues tasks for itself (or for a session of its own, spawn)"
            : "not allowed: a sub-global queues tasks for the sessions of " + lead + " only");
    } else if (tool == "schedule_add" || tool == "schedule_edit") {
        if (!arg_(request, "session").empty() && !mine(arg_(request, "session"))) refuse(lead.empty() ? "not allowed: a schedule of a sub-session wakes that sub-session only"
            : "not allowed: a schedule of a sub-global wakes the sessions of " + lead + " only");
        if (carries_command_(request)) refuse("not allowed: a schedule that runs a local command is the user's");
        if (cluster::lower(arg_(request, "action")) == "autonome") refuse("not allowed: the autonomous mode is the user's");
        if ((cluster::lower(arg_(request, "action")) == "spawn" || spawns_(request) || spawns_(options)) && !spawn) refuse("not allowed: a schedule that starts sessions is off for the sub-sessions ([agent] sub_spawn)");
        for (const cluster::Json* where: {&request, &options})
            if (!arg_(*where, "target").empty() && !mine(arg_(*where, "target"))) refuse("not allowed: a sub-session queues tasks for itself");
    } else if (tool == "review_request" && !arg_(request, "session").empty() && !mine(arg_(request, "session"))) {
        refuse(lead.empty() ? "not allowed: a sub-session asks a review of its own changes" : "not allowed: a sub-global asks reviews for the sessions of " + lead + " only");
    } else if (tool == "task_act" && arg_(request, "action") == "force") {
        refuse("not allowed: the limit of parallel sessions is not for a sub-session to lift");
    }
}

_cold static void treeGate_(cluster::Manager& manager, const std::string& asker, const std::string& cmd, const cluster::Json& request)
{
    // the session policy ([sessions] session_policy, annex_to_global): what a session may do to the other ones (you: everything); its reports and the
    // answers relayed by the core never pass here
    static const std::set<std::string> acting = {"send", "slash", "read", "status", "close", "interrupt", "wait", "model", "mode", "connectors", "allow", "rename", "describe", "pin",
        "unpin", "pin_get", "fork", "restore", "purge", "delete", "rewind", "keep_warm", "unqueue", "send_next", "agent_stop", "transcript", "messages", "older",
        "export", "context", "set_context", "todos", "spawn", "task_add", "fanout", "schedule_add", "schedule_edit", "review_request", "lead_push", "cd", "resume", "wipe",
        "background", "edit", "compact_ask", "compact_go"};
    if (asker.empty() || !acting.contains(cmd)) return;
    if (cmd == "allow" && asker == GLOBAL_ID && request.contains("answers") && manager.asking().givenToGlobal(arg_(request, "request_id")))
        return; // questions the user gave the global session: its answers fill the popup (never sent), whatever the tree
    std::vector<std::string> targets;
    const std::function<void(const cluster::Json&, const char*)> take = [&targets](const cluster::Json& from, const char* key) {
        if (from.is_object() && from.contains(key) && from[key].is_string() && !from[key].get<std::string>().empty()) targets.push_back(from[key].get<std::string>());
    };
    take(request, "session");
    take(request, "target");
    if (cmd == "spawn") take(request, "parent");
    if (request.contains("options")) take(request["options"], "target");
    for (const cluster::Json& task: request.value("tasks", cluster::Json::array()))
        take(task, "session");
    if (targets.empty()) return;
    const cluster::Config& config = manager.config();
    const cluster::SessionPolicy policy = cluster::policy_parse(config.sessionPolicy).value_or(cluster::SessionPolicy::ParentChild);
    const cluster::AnnexReach reach = cluster::annex_reach_parse(config.annexToGlobal).value_or(cluster::AnnexReach::None);
    const cluster::Forest forest = manager.forest();
    if (asker == GLOBAL_ID && !forest.contains(asker)) return; // the global session off (--no-global): its tools as the user's, nothing to keep apart
    for (const std::string& named: targets) {
        std::string target;
        try {
            target = manager.resolve(named);
        } catch (const std::exception&) {
            continue; // no such session (a project folder for task_add): the command tells
        }
        if (target == asker || !forest.contains(target)) continue;
        const auto self = forest.find(asker);
        cluster::TreeCall call = cluster::TreeCall::Act;
        if ((cmd == "send" || cmd == "slash") && self != forest.end() && self->second.parent == target) // to its parent: an answer, else a message of its own
            call = manager.answers(asker, target) ? cluster::TreeCall::Answer : cluster::TreeCall::Message;
        const cluster::TreeVerdict verdict = cluster::tree_allows(forest, policy, reach, asker, target, call);
        if (!verdict.ok) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, verdict.why);
        if (cmd == "send" || cmd == "slash") manager.wrote(asker, target);
    }
}

_cold cluster::Json cluster::Control::handle(cluster::Manager& manager, const cluster::Json& request)
{
    const std::string cmd = arg_(request, "cmd");
    cluster::failure_popups() = request.value("ui", false); // its failures: told by its answer (an interface: its popup too)
    const std::function<std::string()> session = [&]() {return manager.resolve(arg_(request, "session"));};
    const bool from_global = request.value("origin", std::string()) == "mcp"; // a tool of the global session (its limits)
    const bool from_web = request.value("origin", std::string()) == "web";    // a device of the web page (set by the web access itself)
    const bool from_sub = request.value("origin", std::string()) == "sub";    // the MCP of a sub-session: itself only (its id in "owner")
    const std::string owner = from_sub ? arg_(request, "owner") : std::string();
    // the session asking (its session policy), empty: the user (an interface, the CLI out of any session); a global other than g tells its id
    const std::string asker = from_sub ? owner : from_global ? (arg_(request, "caller").empty() ? std::string(GLOBAL_ID) : arg_(request, "caller"))
        : request.value("origin", std::string()) == "cli" && manager.forest().contains(arg_(request, "caller")) ? arg_(request, "caller") : std::string(); // a caller of another instance: you
    cluster::Json data;

    try {
        if (from_global && request.contains("tool") && !manager.config().mcpTool(request.value("tool", std::string())))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool " + request.value("tool", std::string())
                + " is off in the settings of xcluster (MCP page): tell the user, they turn it on there if they want");
        if (from_sub) subGate_(manager, owner, request);
        if (request.value("origin", std::string()) == "helper" && !cluster::helper_may(cmd, request)) // the helper chat: it reads, nothing else
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the helper only reads: " + cmd + " refused");
        treeGate_(manager, asker, cmd, request); // a session asking: its session policy
        // through a prompt (both ways of sending one): what the page or the global session may not run
        if ((cmd == "send" || cmd == "slash") && (from_web || from_global || from_sub)) // a sub-global's prompts: as the global session's
            if (const std::string why = cluster::prompt_refused(manager.config(), arg_(request, "text", arg_(request, "prompt")), from_web, !from_web); !why.empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
        // a task or a schedule that runs a local command, from the page: a shell of this computer too
        if (from_web && !manager.config().web.shell && (cmd == "task_add" || cmd == "schedule_add" || cmd == "schedule_edit" || (cmd == "task_act" && arg_(request, "action") == "set")) && carries_command_(request))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the shell from the page is off (settings of the computer: Web > Shell from the page)");
        if ((cmd == "task_add" || cmd == "schedule_add" || cmd == "schedule_edit") && command_shaped_(request))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "command: the text of the command, nothing else");
        // an interface of another process: seen alive (the core stops when none is left)
        // (its detach never: an interface closing is not one coming back, which would end the background of the core)
        if (cmd != "detach" && request.contains("client") && request["client"].is_string()) manager.clientSeen(request["client"].get<std::string>());
        if (cmd == "hello") {
            // who this core is: an interface of another build asks before attaching
            const cluster::UpgradeOffer offer = manager.upgradeOffer(); // the supervisor shows it too: a newer version offered, an update running
            return {{"ok", true}, {"data", {{"version", CLUSTER_VERSION}, {"build", cluster::build_id()}, {"pid", ::getpid()}, {"binary", cluster::self_exe().string()},
                {"offered", offer.version}, {"upgrading", offer.started || offer.upgrading}, {"waiting", offer.waiting}}}};
        }
        if (job_command_(cmd)) { // the heavy jobs: the user, the global session, a sub-session (its own jobs); a web device reads unless the settings let it act
            if (manager.orchestrator() == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "the orchestrator is not running here");
            if (from_web && cmd != "job_list" && cmd != "job_status" && cmd != "orch_state" && !cluster::web_may(manager.config(), "orchestrator"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            cluster::Orchestrator::Caller caller;
            caller.kind = request.value("origin", std::string()) == "sub" ? "sub" : from_global ? "global" : "user";
            caller.session = arg_(request, "owner");
            return {{"ok", true}, {"data", manager.orchestrator()->handle(cmd, request, caller)}};
        }
        if (cmd == "sync" && request.value("build", std::string()) != cluster::build_id()) // an interface of another build: not mixed
            return {{"ok", false}, {"error", "another version of xcluster runs the core (" + cluster::build_id() + "): close this one and open it again"}};
        if (cmd == "sync") {
            // its state, waited for up to 10 s until something changes
            const std::uint64_t seen = request.value("v", std::uint64_t{0});
            const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            const std::function<std::uint64_t()> now = [&manager]() {return manager.syncVersion();};
            while (seen != 0 && now() == seen && std::chrono::steady_clock::now() < end) {
                (void)manager.asking().check();
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            data = manager.syncState(request);
        } else if (cmd == "detach") {
            manager.clientGone(arg_(request, "client"), request.value("quit", false));
        } else if (cmd == "client_focus") {
            manager.clientFocus(arg_(request, "client"), request.value("focused", false));
        } else if (cmd == "active") {
            manager.noteActive(arg_(request, "session"));
        } else if (cmd == "simple_words") { // the words of the simple mode, once per language (the page)
            const std::string lang = arg_(request, "lang");
            data = cluster::simple_words(lang.empty() ? cluster::simple_lang(manager) : lang);
        } else if (cmd == "ui_set") {
            manager.setUi(arg_(request, "key"), request.value("value", std::string()));
        } else if (cmd == "unqueue") {
            const std::optional<cluster::Queued> queued = manager.unqueue(session());
            if (queued) data = *queued;
        } else if (cmd == "rewind") {
            data = manager.rewind(session(), request.value("back", 1));
        } else if (cmd == "restore_answer") {
            manager.answerRestore(request.value("restore", false));
        } else if (cmd == "restart_global") {
            manager.restartGlobal();
        } else if (cmd == "machine_scan") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the computer is mapped from the computer only");
            manager.scanMachine();
        } else if (cmd == "voice") {
            // the voice keys of an interface of another process (F5, send, drop, correct, mute): the voice of this core
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the page has its own voice");
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the voice is driven by the user only");
            cluster::Voice* voice = manager.voice();
            if (voice == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no core here");
            const std::string action = arg_(request, "action");
            const std::string text = request.value("text", std::string());
            if (action == "toggle") {
                if (!manager.config().voice.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "voice disabled: [voice] enabled = true in the config");
                voice->toggle();
            } else if (action == "confirm") {
                voice->confirm();
            } else if (action == "cancel") {
                voice->cancel();
            } else if (action == "cancel_last") {
                voice->cancelLast();
            } else if (action == "edit") {
                voice->edit(text);
            } else if (action == "mute") {
                voice->mute();
            } else if (action == "speak") {
                voice->speak(text);
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "voice: toggle | confirm | cancel | cancel_last | edit | mute | speak");
            }
            data = {{"listening", voice->listening()}};
        } else if (cmd == "action") {
            // the palette of an interface of another process, run here (its voice, its web access, its sessions); the terminal of the page: what its device may do
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the palette is the user's (its keys, its web access)");
            if (const std::string why = from_web ? web_action_refused_(manager.config(), arg_(request, "id"), request.value("input", std::string())) : std::string(); !why.empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            if (manager.voice() == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no core here");
            const cluster::ActionResult result = cluster::run_action(manager, *manager.voice(), arg_(request, "id"), arg_(request, "session", GLOBAL_ID),
                request.value("input", std::string()));
            data = {{"message", result.message}, {"error", result.error}, {"focus", result.focus}, {"ui", result.ui}};
            if (!result.data.is_null()) data["data"] = result.data; // the vision view drawn (the web page)
        } else if (cmd == "actions") {
            data = cluster::Json::array();
            const std::vector<cluster::Action> all = cluster::actions(manager, arg_(request, "session", GLOBAL_ID));
            const std::string filter = request.value("filter", std::string()); // a list made for it too (pick:<kind>:<id>: its popup's options)
            const std::string wanted = filter.starts_with("pick:") ? filter.substr(5) : filter;
            const std::vector<cluster::Action> shown = filter.empty() ? all : cluster::filter_actions(all, wanted, &manager);
            for (const cluster::Action& action: shown)
                if (!from_web || web_action_listed_(manager.config(), action.id)) {
                    data.push_back({{"id", action.id}, {"title", action.title}, {"input", action.input}, {"fill", action.fill}, {"ui", action.ui}});
                    if (!action.input.empty()) data.back()["popup"] = cluster::popup_json(cluster::action_popup(manager, action)); // the words of its popup
                }
        } else if (cmd == "popup") {
            // the words of the popup of one action (the web page draws it): the same as in the terminal and the window
            data = cluster::popup_json(cluster::action_popup(manager, {arg_(request, "id"), request.value("title", std::string()), request.value("input", std::string()), "", false}));
        } else if (cmd == "slash") {
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, arg_(request, "session", GLOBAL_ID), arg_(request, "text"));
            data = local ? cluster::Json{{"local", true}, {"message", local->message}, {"error", local->error}, {"focus", local->focus}, {"ui", local->ui},
                {"fill", local->fill}} : cluster::Json{{"local", false}};
        } else if (cmd == "complete") {
            const std::string id = arg_(request, "session", GLOBAL_ID);
            data = cluster::Json::array();
            for (const cluster::Candidate& c: cluster::completion_provider(manager, [id]() {return id;})(static_cast<cluster::CompletionKind>(request.value("kind", 0)),
                    request.value("query", std::string())))
                data.push_back({{"value", c.value}, {"label", c.label}, {"description", c.description}, {"directory", c.directory}, {"source", c.source}, {"cost", c.cost}});
        } else if (cmd == "face") {
            // the face of the app now (the web page, xcluster icon, a status bar)
            const cluster::AppFace face = manager.appFace(false);
            data = {{"name", cluster::face_name(face.face)}, {"text", cluster::face_text(face.face)}, {"badge", face.badge}, {"urgent", face.urgent},
                {"svg", cluster::face_svg(face.face, face.badge, face.urgent)}};
        } else if (cmd == "mcp_off") {
            data = cluster::Json::array();
            for (const auto &[tool, on]: manager.config().mcpTools)
                if (!on) data.push_back(tool);
            if (manager.config().questions != "xcluster") data.push_back("ask"); // AskUserQuestion of the agent instead
        } else if (cmd == "helper") { // the helper chat (a prompt starting with ?): the interfaces and the page, never an agent
            if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the helper chat is the user's");
            const std::string action = arg_(request, "action", "state");
            if (action == "say") data = {{"done", manager.helper().say(arg_(request, "text"), arg_(request, "session"))}};
            else if (action == "state") data = manager.helper().json();
            else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "helper: action say | state");
        } else if (cmd == "improve") { // the prompt being written rewritten by a small model, never sent: the interfaces and the page only
            if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "improving a prompt is the user's");
            const std::string action = arg_(request, "action", "state");
            if (action == "start") data = {{"id", manager.improver().start(arg_(request, "text"), arg_(request, "session"), request.value("translate", false))}};
            else if (action == "state") data = manager.improver().json(arg_(request, "id"));
            else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "improve: action start | state");
        } else if (cmd == "autonome") {
            // the autonomous mode: its state; on (an interface, the global session once the user said yes); quit: an interface only, the
            // user's second confirmation in it
            const std::string action = request.value("action", std::string("state"));
            if (from_sub && action != "state") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the autonomous mode is the user's");
            if (action == "ask") { // its activation popup: the options chosen, confirmed by the user
                data = {{"message", manager.autonomeAsk(arg_(request, "session"))}};
            } else if (action == "aside") { // mixed: a question the global session leaves to the user, listed at the return
                data = {{"done", manager.autonomeAside(arg_(request, "session"), arg_(request, "request_id"), arg_(request, "why"))}};
            } else if (action == "start") {
                data = manager.autonomeStart(request.value("options", cluster::Json::object()), from_global ? "the global session" : request.value("by", std::string("user")));
            } else if (action == "stop") {
                if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "only the user quits the autonomous mode "
                    "(its dashboard, two confirmations)");
                data = manager.autonomeStop(request.value("confirm", std::string()) == "quit");
            } else {
                data = manager.autonome();
            }
        } else if (cmd == "code_mode") {
            // the code mode of the MCP of the global session: what its server lists (asked every few seconds), the profile with report
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the code mode is the global session's");
            if (request.value("beat", false)) manager.mcpBeat(cluster::now_ms()); // the MCP server of the global session alive
            data = manager.codeMode().state(manager.config().mcpCodeMode, manager.globalBypass());
            data["brief"] = manager.codeMode().brief(manager.config().mcpCodeMode);
            if (request.value("report", false) == true) data["profile"] = manager.codeMode().report();
        } else if (cmd == "code_mode_record") { // a call of the global session (its MCP server tells it); close: its turn over
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the code mode is the global session's");
            manager.codeMode().record(request);
            if (request.value("close", false) == true) manager.codeMode().close();
        } else if (cmd == "code_profile_list") {
            // the profiles of the code mode: their header, the custom servers each one applies to (by its name), the route it gives
            data = cluster::Json::array();
            const cluster::Json servers = cluster::mcp_servers(manager.config().mcpServers);
            for (const cluster::CodeProfile& p: cluster::code_profiles()) {
                cluster::Json applies = cluster::Json::array();
                for (const auto &[name, spec]: servers.items())
                    if (cluster::code_profile_applies(p, name, {})) applies.push_back(name);
                data.push_back({{"name", p.name}, {"server", p.server}, {"tools", p.tools}, {"mode", p.mode}, {"shipped", p.shipped}, {"path", p.path.string()}, {"applies_to", applies}});
            }
        } else if (cmd == "code_profile_read") {
            const std::string name = arg_(request, "name");
            const std::vector<cluster::CodeProfile> profiles = cluster::code_profiles();
            const auto it = std::find_if(profiles.begin(), profiles.end(), [&name](const cluster::CodeProfile& p) {return p.name == name;});
            if (it == profiles.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no profile " + name + " (code_profile_list)");
            data = {{"name", it->name}, {"path", it->path.string()}, {"shipped", it->shipped}, {"text", it->text}};
        } else if (cmd == "code_profile_write") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the profiles are written by the sessions or in their folder");
            const std::filesystem::path path = cluster::code_profile_write(arg_(request, "name"), arg_(request, "text"));
            data = {{"path", path.string()}, {"routes", cluster::code_routes_text(manager.config())},
                {"note", "written; its notes show the first time its server comes up, a mode: is taken at the next start of the global session"}};
        } else if (cmd == "review_request") {
            // a cross review: of any session (the user, the global session), of its category (a sub-global), of itself (a sub-session)
            std::string target = arg_(request, "session");
            if (from_sub && target.empty()) target = owner;
            if (target.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "session: the one whose changes are reviewed");
            data = {{"task", manager.reviewRequest(manager.resolve(target), arg_(request, "focus"), arg_(request, "backend"))},
                {"told", "its answer goes to the session reviewed as [review by ...]; the session checks and fixes"}};
        } else if (cmd == "image_generate") {
            data = image_generate_(manager, request, from_sub ? owner : GLOBAL_ID);
        } else if (cmd == "lead_spawn") {
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a sub-global is started by the global session or the user");
            data = lead_spawn_(manager, request, from_global);
        } else if (cmd == "promote" || cmd == "demote" || cmd == "split" || cmd == "reparent") {
            data = tree_move_(manager, request, asker);
        } else if (cmd == "request_split") {
            data = request_split_(manager, request, asker);
        } else if (cmd == "lead_push") {
            if (!from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "lead_push: a sub-global only (the user pushes in their shell)");
            data = lead_push_(manager, request, owner);
        } else if (cmd.starts_with("skill_")) {
            data = skill_cmd_(manager, request, cmd, from_sub ? owner : arg_(request, "session", GLOBAL_ID), from_web);
        } else if (cmd == "code_mode_reset") { // the profile forgotten: the user's
            if (from_sub || from_web || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the profile of the code mode is reset by the user (Settings > MCP)");
            manager.codeMode().reset();
        } else if (cmd == "question_sizes") { // the sizes of the popup the user allows (told in the description of the tool ask)
            data = {{"questions", manager.config().questionCount}, {"options", manager.config().questionOptions}, {"categories", manager.config().questionCategories}};
        } else if ((cmd == "question_ask" || cmd == "question_wait" || cmd == "question_cancel") && !from_sub && !from_global) {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool ask is for the agents of the sessions (their MCP) only");
        } else if (cmd == "question_ask") {
            // a question of an agent through the tool ask (the session of its MCP: a sub-session, else the global one)
            if (manager.config().questions != "xcluster")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool ask is off ([agent] questions = claude): use AskUserQuestion");
            data = {{"id", manager.askTool(from_sub ? owner : std::string(GLOBAL_ID), request.value("questions", cluster::Json()), request.value("update", std::string()),
                request.value("reply", std::string()), request.value("categories", cluster::Json()))}};
        } else if (cmd == "question_wait") {
            data = manager.askToolWait(arg_(request, "id"), static_cast<int>(request.value("seconds", 50)), from_sub ? owner : std::string(GLOBAL_ID));
        } else if (cmd == "question_cancel") {
            manager.askToolCancel(arg_(request, "id"), from_sub ? owner : std::string(GLOBAL_ID));
        } else if (cmd == "list") {
            // filters: category, tag (several: all of them), state (open: the live sessions, default | archived / trash | all | a state: working, idle...)
            const std::string lead = from_sub ? lead_of_(manager, owner) : std::string(); // a sub-global: its category only
            const std::string category = lead.empty() ? cluster::clean_label(request.value("category", std::string())) : lead;
            std::vector<std::string> wantedTags = cluster::split_tags(request.value("tag", std::string()));
            for (const std::string& tag: request.value("tags", std::vector<std::string>()))
                wantedTags.push_back(cluster::clean_label(tag));
            const std::string state = cluster::lower(request.value("state", std::string("open")));
            // the taxonomy: a category / tag also matches the sessions under the labels below it (descendants: false, only itself);
            // under: every session below a node of the taxonomy
            const cluster::Taxonomy taxonomy = manager.taxonomy();
            const bool below = request.value("descendants", true);
            const std::string under = cluster::clean_label(request.value("under", std::string()));
            const std::function<bool(const cluster::SessionSpec&)> matches = [&](const cluster::SessionSpec& spec) {
                if (!under.empty() && !taxonomy.under(spec, under, below)) return false;
                if (!category.empty() && !taxonomy.scope(category, below).contains(spec.category)) return false;
                return std::all_of(wantedTags.begin(), wantedTags.end(), [&](const std::string& tag) {
                    const std::set<std::string> accepted = taxonomy.scope(tag, below);
                    return std::any_of(spec.tags.begin(), spec.tags.end(), [&accepted](const std::string& own) {return accepted.contains(own);});
                });
            };
            data = cluster::Json::array();
            if (state != "archived" && state != "trash")
                for (const cluster::Snapshot& snap: manager.list(request.value("global", true)))
                    if (matches(snap.spec) && (state == "open" || state == "all" || state == cluster::state_name(snap.state)))
                        data.push_back((from_global || from_sub) && !request.value("detail", false) ? brief_(manager.toJson(snap, false), from_global && manager.config().labelHints) : manager.toJson(snap, false));
            if (state == "archived" || state == "trash" || state == "all")
                for (const cluster::SessionSpec& spec: manager.trash())
                    if (matches(spec)) data.push_back({{"id", spec.id}, {"name", spec.name}, {"cwd", spec.cwd}, {"state", "archived"}, {"summary", spec.summary}, {"category", spec.category}, {"tags", spec.tags}});
        } else if (cmd == "translate") { // the translated view: the ones known, the others queued (an interface draws them next time)
            data = manager.translator().lookup(request.value("texts", cluster::Json::array()), arg_(request, "part", "answers"));
            if (request.value("state", false)) data = {{"known", data}, {"state", manager.translator().state()}};
            if (request.contains("report") && request.value("origin", std::string()) != "web") // a report (.md): the path of its translation once whole ("" meanwhile)
                data = {{"report", manager.translator().report(arg_(request, "report")).value_or("")}};
        } else if (cmd == "status" || cmd == "read") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session());
            if (snap) data = manager.toJson(*snap, true);
        } else if (cmd == "spawn") {
            std::string backend = arg_(request, "backend");
            if (manager.config().policy.team && backend.empty() && !arg_(request, "role").empty()) // a team by roles: the backend of its role
                backend = cluster::policy_role(manager.config(), arg_(request, "role"));
            std::string effort = arg_(request, "effort");
            std::string wanted;         // the costly model / effort asked (applied once the user allows it)
            std::string wantedEffort;
            if (from_global) {
                // the policy: its default when nothing is asked, refused / asked when what is asked is not allowed / costly
                const cluster::PolicyConf& policy = manager.config().policy;
                const std::size_t slash = backend.find('/');
                std::string model = slash == std::string::npos ? std::string() : backend.substr(slash + 1);
                const std::string provider = slash == std::string::npos ? backend : backend.substr(0, slash);
                if (model.empty() && !policy.defaultModel.empty() && policy.modelMode != "free" && backend != "claude/" && provider.find('/') == std::string::npos) {
                    const std::string base = provider.empty() ? manager.config().backend.substr(0, manager.config().backend.find('/')) : provider;
                    if (base == "claude" || base == "anthropic" || base == "anthropic-api") model = policy.defaultModel;
                    if (!model.empty()) backend = base + "/" + model;
                }
                if (effort.empty() && !policy.defaultEffort.empty() && policy.effortMode != "free") effort = policy.defaultEffort;
                const cluster::PolicyVerdict verdict = cluster::policy_check(manager.config(), model, effort, "", "");
                if (verdict.kind == "refuse") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "refused by the policy: " + verdict.reason);
                if (verdict.kind == "ask") { // the session starts as the policy says, the costly part asked after
                    wanted = model;
                    wantedEffort = effort;
                    if (cluster::policy_costly_model(manager.config(), model)) {
                        backend = backend.substr(0, backend.find('/')); // not on the costly model yet: on the default of the policy, else the one of its agent
                        if (!policy.defaultModel.empty() && policy.modelMode != "free" && !cluster::policy_costly_model(manager.config(), policy.defaultModel))
                            backend += "/" + policy.defaultModel;
                    }
                    if (cluster::policy_costly_effort(manager.config(), effort)) effort.clear();
                    if (!cluster::policy_costly_model(manager.config(), model)) wanted.clear();
                    if (!cluster::policy_costly_effort(manager.config(), wantedEffort)) wantedEffort.clear();
                }
            }
            cluster::SpawnRequest made{arg_(request, "cwd"), arg_(request, "name"), backend, arg_(request, "mode"), arg_(request, "profile"), arg_(request, "prompt"), effort, false, "", false, {}, "", from_global && request.value("reply", true), from_global && request.value("one_shot", false) && manager.config().archiveOneShot};
            made.origin = "mcp";
            made.context = arg_(request, "context");
            made.oneTask = request.value("one_shot", false);
            made.role = arg_(request, "role");
            made.kind = arg_(request, "kind");
            if (request.contains("connectors") && request["connectors"].is_array()) // the claude.ai connectors it may use (a sub-session: none else)
                for (const cluster::Json& name: request["connectors"])
                    if (name.is_string() && !name.get<std::string>().empty()) made.connectors.push_back(name.get<std::string>());
            made.parent = arg_(request, "parent").empty() ? asker : manager.resolve(arg_(request, "parent")); // the child of the one asking, unless told
            if (!from_global && !from_sub) cluster::new_session_folder(manager, made); // you, no folder: a scratch annex, a global in the home...
            data = {{"id", manager.spawn(made)}};
            if (from_global && manager.config().labelHints)
                if (const std::optional<cluster::Snapshot> spawned = manager.snapshot(data["id"].get<std::string>())) {
                    if (spawned->spec.category.empty() && spawned->spec.tags.empty()) data["labels"] = "none: give it a category and tags (session_describe)";
                    else if (spawned->spec.labelsAuto) data["labels"] = "guessed: category " + (spawned->spec.category.empty() ? std::string("none") : spawned->spec.category)
                        + ", tags " + cluster::join_labels(spawned->spec.tags) + " (session_describe to change)";
                }
            if (from_global && manager.methodSpawned()) data["work_method_due"] = "the user enabled the detection of their work method: call work_method (action sample), then propose if their habits differ from the current one";
            if (!wanted.empty() || !wantedEffort.empty()) {
                const std::string asked = manager.modelChange(data["id"].get<std::string>(), wanted, wantedEffort, true);
                if (!asked.empty()) data["asked"] = asked + " (the session runs meanwhile on the policy default; the user answers in their interface)";
            }
        } else if (cmd == "send" && arg_(request, "session") == TASKS_ID) {
            // the Tasks session (the web page): a /command, else a new task / reminder
            const std::string text = cluster::trim(arg_(request, "text"));
            std::optional<cluster::ActionResult> local = cluster::run_slash(manager, TASKS_ID, text);
            if (!local) local = cluster::tasks_prompt(manager, text);
            if (local->error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, local->message);
            data = {{"id", TASKS_ID}, {"local", true}, {"message", local->message}, {"ui", local->ui}, {"focus", local->focus}, {"fill", local->fill}};
        } else if (cmd == "compact_ask") {
            data = {{"cost", manager.compactAsk(session(), request.value("only_cost", false) ? std::string() : arg_(request, "text", "/compact"))}};
        } else if (cmd == "compact_go") {
            manager.compactGo(session());
        } else if (cmd == "send") {
            // a local /command (/clear, /model, /mode...) runs here like typed in the prompt, the others go to the agent
            const std::string id = session();
            const std::string text = arg_(request, "text", arg_(request, "prompt")); // "prompt": the name used by session_spawn
            if (cluster::trim(text).empty() && request.value("images", std::vector<std::string>()).empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "empty prompt: give the text to send in 'text'");
            if (request.value("raw", false) && !from_global && !from_sub) { // an interface of another process (the terminal of the page too, origin web: the page itself cannot ask it): its /commands already run, its images
                manager.noteSender(id, arg_(request, "client"));
                if (!from_global) manager.userTouched(id);
                if (manager.config().languagePrompts && !cluster::trim(text).starts_with("/") && cluster::language_of(text) != "en") {
                    // [language] prompts: in English before the model (off by default); its own thread, the original sent when it fails
                    const bool force = request.value("force", false);
                    const std::vector<std::string> images = request.value("images", std::vector<std::string>());
                    const std::string origin = request.value("prompt_origin", std::string());
                    cluster::guarded([&manager, id, text, force, images, origin]() {
                        const std::string english = manager.translator().toEnglish(text);
                        manager.send(id, cluster::trim(english).empty() ? text : english, force, images, origin);
                    }).detach();
                    return {{"ok", true}, {"data", {{"id", id}, {"queued", true}, {"translating", true}}}};
                }
                manager.send(id, text, request.value("force", false), request.value("images", std::vector<std::string>()), request.value("prompt_origin", std::string()));
                return {{"ok", true}, {"data", {{"id", id}, {"queued", true}}}};
            }
            if (from_global) {
                // /model and /effort typed by the global session go through the same policy as session_set_model
                const std::string typed = cluster::trim(text);
                for (const char* command: {"/model", "/effort"}) {
                    const std::string head = std::string(command) + " ";
                    if (!typed.starts_with(head) || cluster::trim(typed.substr(head.size())).empty()) continue;
                    const std::string value = cluster::trim(typed.substr(head.size()));
                    const std::string asked = manager.modelChange(id, std::string(command) == "/model" ? value : "", std::string(command) == "/effort" ? value : "", true);
                    return {{"ok", true}, {"data", {{"id", id}, {"local", true}, {"message", asked.empty() ? std::string("done") : asked + " (asked to the user)"}}}};
                }
            }
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, id, cluster::trim(text));
            if (local) {
                if (local->error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, local->message);
                std::string message = local->message.empty() && local->ui != "helper" ? "done" : local->message;
                if (!local->ui.empty() && local->ui != "fill" && local->ui != "helper" && local->ui != "pick:share:" && !local->ui.starts_with("pick:delete:")) message += " (" + local->ui + ": only in the interface, not run)";
                return {{"ok", true}, {"data", {{"id", id}, {"local", true}, {"message", message}, {"ui", local->ui}, {"fill", local->fill}}}};
            }
            if (!from_global) manager.userTouched(id);
            const bool reply = request.value("reply", false) && id != GLOBAL_ID;
            if (reply) manager.replyTo(id); // before: a short turn could end before it is known
            // from the global session (MCP): marked, the sub-session answers it compact (sessions.md), not for a human
            const bool global = request.value("from", std::string()) == "global" && id != GLOBAL_ID;
            // the images of the prompt: the attachments of this session only (never a path given by a page); the files the global session attaches
            std::string sent = text;
            std::vector<std::string> images;
            for (const std::string& path: request.value("images", std::vector<std::string>()))
                if (const std::string mine = cluster::attach_resolve(manager.config(), id, path); !mine.empty()) images.push_back(mine);
            if (from_global && request.contains("attachments") && request["attachments"].is_array() && !request["attachments"].empty()) {
                const cluster::AttachConf& limits = manager.config().attach;
                if (!limits.globalAttach) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session may not attach files (settings: Attachments > The global session may attach)");
                if (static_cast<int>(request["attachments"].size()) > limits.globalMax)
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "at most " + std::to_string(limits.globalMax) + " attachments per prompt (settings)");
                const std::optional<cluster::Snapshot> target = manager.snapshot(id);
                std::vector<cluster::Attachment> linked;
                for (const cluster::Json& path: request["attachments"])
                    if (path.is_string()) linked.push_back(cluster::attach_link(manager.config(), manager.resolve(id), path.get<std::string>(), cluster::AttachScope::Global, target ? target->spec.cwd : ""));
                sent = cluster::attach_prompt(text, linked, images);
            }
            manager.send(id, global ? "[from the global session] " + sent : sent, request.value("force", false) && !from_global, images, from_global ? "mcp" : asker.empty() ? "" : "session");   // typed by the user (CLI, page): no origin; the limits of the user never lifted by the global session
            data = {{"id", id}, {"queued", true}, {"reply", reply ? "its answer comes back to you as a message [reply from ...] when done: no need to poll it" : "no"}};
        } else if (cmd == "wait") {
            // until the session is done (idle, nothing queued) or the time is over: its last answer only, not its context
            const std::string id = session();
            const int seconds = std::clamp(request.value("timeout", 100), 1, 110);
            const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            std::optional<cluster::Snapshot> snap = manager.snapshot(id);
            const std::function<bool(void)> busy = [&snap]() {
                return snap && (snap->state == cluster::State::Working || snap->state == cluster::State::Waiting || snap->state == cluster::State::Starting || snap->queued > 0);
            };
            while (busy() && std::chrono::steady_clock::now() < end) {
                std::this_thread::sleep_for(std::chrono::milliseconds(400));
                snap = manager.snapshot(id);
            }
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + id);
            std::string answer;
            for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && answer.empty(); ++it)
                if (it->kind == cluster::EntryKind::Assistant && it->origin != "warm") answer = it->text; // never the "ok" of a keep-warm wake-up
            // how its last turn ended: finished, cancelled (interrupted before its answer), error, closed - only finished is done for good
            const std::string outcome = busy() ? std::string("running") : snap->state == cluster::State::Stopped ? std::string("closed")
                : snap->state == cluster::State::Error || !snap->lastError.empty() ? std::string("error") : snap->stopped ? std::string("cancelled") : std::string("finished");
            data = {{"id", id}, {"state", cluster::state_name(snap->state)}, {"done", !busy()}, {"outcome", outcome}, {"finished", outcome == "finished"},
                {"answer", cluster::head_utf8(answer, 6000)}};
            if (outcome == "cancelled") data["note"] = "its last turn was interrupted before it finished: not done (send it again or ask what is left)";
            else if (outcome == "error") data["note"] = "its last turn ended with an error: not done (" + cluster::one_line(snap->lastError, 200) + ")";
            if (busy()) data["note"] = "still working: wait again, or send with reply and go on (its answer will come back)";
            if (!snap->permissions.empty()) data["permission"] = snap->permissions.front().tool + ": " + cluster::one_line(snap->permissions.front().description, 200);
        } else if (cmd == "close") {
            manager.close(session());
        } else if (cmd == "restore") {
            data = {{"id", manager.restore(arg_(request, "session"))}};
        } else if (cmd == "projects") {
            // the projects of the map of this computer matching a text (its name first): a new session on one
            data = cluster::Json::array();
            for (const cluster::Project& p: cluster::projects(arg_(request, "query"))) {
                data.push_back({{"path", p.path}, {"name", p.name}, {"kind", p.kind}, {"branch", p.branch}, {"origin", p.origin}, {"by_name", p.byName}});
                if (data.size() >= 40) break;
            }
        } else if (cmd == "delete") {
            // a session deleted for good (closed, out of the trash): only confirmed
            if (!(request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true")))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "confirm: delete it for good (its conversation gone)");
            const std::string id = manager.resolve(session());
            manager.close(id);
            manager.purge(id);
        } else if (cmd == "purge") {
            manager.purge(arg_(request, "session"));
        } else if (cmd == "wipe") {
            // the sensitive wipe: the user only (never an agent, a sub-session nor the global session)
            if (from_sub || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the wipe is the user's only");
            data = manager.wipe();
        } else if (cmd == "rename") {
            manager.rename(session(), arg_(request, "name"));
        } else if (cmd == "apply") {
            // a model / mode / effort where asked (here, global, subs, all, new, a session); a model on contexts still loaded: asked
            // first (confirm: what it reads again, the page answers with confirmed)
            if (from_web && arg_(request, "scope") == "new" && !cluster::web_may(manager.config(), "agent")) // the default of the next sessions: a setting of this computer
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const bool confirmed = request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true");
            const std::pair<std::int64_t, int> reload = arg_(request, "kind") == "model" && !confirmed
                ? cluster::model_reload(manager, arg_(request, "value"), arg_(request, "scope"), arg_(request, "session", GLOBAL_ID)) : std::pair<std::int64_t, int>{0, 0};
            if (reload.first > 0)
                data = {{"confirm", "Change to " + arg_(request, "value") + "? Its next turn reads the whole context again: " + cluster::human_tokens(reload.first) + " tokens used by "
                    + (reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session")) + ", written to the cache of the new model at full price "
                    + "(the old model keeps it cached)."}, {"tokens", reload.first}, {"sessions", reload.second}};
            else data = {{"done", manager.applyTo(arg_(request, "kind"), arg_(request, "value"), arg_(request, "scope"), arg_(request, "session", GLOBAL_ID))}};
        } else if (cmd == "shell_share") {
            data = {{"done", manager.shareShell(session(), arg_(request, "choice"))}};
        } else if (cmd == "shell") {
            if (from_web && !manager.config().web.shell) // the page (its terminal too): only when the computer allows it
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the shell from the page is off (settings of the computer: Web > Shell from the page)");
            data = manager.shell(session(), arg_(request, "command"));
        } else if (cmd == "agents") {
            // the sub-agents of a session (with their activity), or of every session (without it)
            const std::string id = arg_(request, "session");
            data = cluster::Json::array();
            for (const cluster::Snapshot& s: manager.list(true)) {
                if (!id.empty() && s.spec.id != manager.resolve(id)) continue;
                for (const cluster::SubAgent& a: s.agents) {
                    cluster::Json item = a;
                    item["session"] = s.spec.id;
                    item["session_name"] = s.spec.global ? std::string("global") : s.spec.name;
                    if (id.empty()) item.erase("entries");
                    if (!id.empty() && !a.outputFile.empty()) { // a shell: the end of its output
                        item["output"] = cluster::clean_utf8(cluster::read_end(a.outputFile, 6000));
                    }
                    data.push_back(item);
                }
            }
        } else if (cmd == "agent_stop") {
            manager.stopAgent(arg_(request, "session"), arg_(request, "task"));
            data = {{"stopping", true}};
        } else if (cmd == "send_next") {
            manager.sendNext(session(), request.value("at", 0));
        } else if (cmd == "resume") {
            data = {{"done", manager.resume(arg_(request, "session"))}};
        } else if (cmd == "describe") {
            // the description (text; none given with labels: kept) and / or the category and tags (given by the global session or the user)
            const bool labels = request.contains("category") || request.contains("tags") || request.contains("add_tags") || request.contains("remove_tags");
            if (request.contains("text") || !labels) manager.describe(arg_(request, "session"), request.value("text", std::string())); // the trash too
            if (labels) {
                const std::function<std::vector<std::string>(const char*)> words = [&request](const char* key) {
                    if (!request.contains(key)) return std::vector<std::string>();
                    if (request[key].is_array()) return request[key].get<std::vector<std::string>>();
                    return cluster::split_tags(request[key].is_string() ? request[key].get<std::string>() : std::string());
                };
                manager.label(arg_(request, "session"), request.contains("category") ? std::optional<std::string>(request.value("category", std::string())) : std::nullopt,
                    request.contains("tags") ? std::optional<std::vector<std::string>>(words("tags")) : std::nullopt, words("add_tags"), words("remove_tags"));
            }
        } else if (cmd == "taxonomy") {
            // the forest of the categories / tags: list (default) | set_parent (node, parent: none = under global) | rename (node, to) | delete (node, strip)
            // | merge (node, into); the global session only when the setting allows it
            const std::string action = arg_(request, "action", "list");
            if (action != "list") {
                if (from_global && !manager.config().taxonomyEdit)
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session may not edit the taxonomy (setting "
                        "\"Global session can edit the taxonomy\" is off): tell the user, they set the parent by hand (graph, palette, xcluster taxonomy)");
                std::string other = arg_(request, "to");
                if (other.empty()) other = arg_(request, "parent");
                if (other.empty()) other = arg_(request, "into");
                manager.taxonomyEdit(action, arg_(request, "node"), other, request.value("strip", false));
            }
            data = manager.taxonomyJson();
            cluster::Json labels = cluster::Json::object(); // every label used by a live session, with its number of sessions
            for (const cluster::Snapshot& snap: manager.list(false)) {
                std::set<std::string> own(snap.spec.tags.begin(), snap.spec.tags.end());
                if (!snap.spec.category.empty()) own.insert(snap.spec.category);
                for (const std::string& label: own)
                    labels[label] = labels.value(label, 0) + 1;
            }
            data["labels"] = labels;
        } else if (cmd == "work_method") {
            // read (default), sample (the habits of the user, for the detection) or propose (the user answers Allow / Deny); never written here
            const std::string action = arg_(request, "action", "read");
            if (action == "read") {
                data = manager.methodJson();
            } else if (action == "sample") {
                data = manager.methodSample(static_cast<std::size_t>(request.value("max", 10)));
            } else if (action == "propose") {
                data = {{"asked", manager.methodPropose(arg_(request, "preset"), arg_(request, "text"), arg_(request, "reason"))},
                    {"note", "the user answers in their interface; the answer comes back to you as a message"}};
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "work_method: action read | sample | propose");
            }
        } else if (cmd == "mode") {
            manager.setMode(session(), arg_(request, "mode"));
        } else if (cmd == "connectors") {
            std::vector<std::string> names;
            if (request.contains("connectors") && request["connectors"].is_array())
                for (const cluster::Json& name: request["connectors"])
                    if (name.is_string() && !name.get<std::string>().empty()) names.push_back(name.get<std::string>());
            data = {{"message", manager.connectors(session(), names)}};
        } else if (cmd == "model") {
            // the model and / or the effort of a session (the same conversation started again); none: the current ones and the choices
            const std::string id = session();
            // from the global session: the policy of the user (refused, allowed, or asked first when costly)
            const std::string asked = manager.modelChange(id, arg_(request, "model"), arg_(request, "effort"), from_global);
            const cluster::ModelInfo info = cluster::model_info(manager, id);
            data = {{"id", id}, {"driver", info.driver}, {"model", info.model}, {"effort", info.effort.empty() ? "default" : info.effort},
                {"models", cluster::Json::array()}, {"efforts", info.efforts}};
            if (!asked.empty()) data["asked"] = asked + " (the user answers in their interface; the answer comes back to you as a message)";
            for (const auto &[model, description]: info.models)
                data["models"].push_back({{"model", model}, {"description", description}});
        } else if (cmd == "usage") {
            manager.usageRefresh(); // what grew since, the account (in the background: the next read has it)
            data = manager.usageJson(arg_(request, "vendor"));
            // by scope: a session (asked, or the one that asks), this run, the windows of the account
            const std::string scoped = arg_(request, "session").empty() ? owner : arg_(request, "session");
            for (cluster::Json& item: data)
                if (item.is_object()) item["scopes"] = manager.usageScopes(item.value("vendor", std::string()), scoped);
        } else if (cmd == "cluster_info") {
            data = cluster_info_(manager);
        } else if (cmd == "config_files") {
            data = cluster::Json::array();
            for (const ConfigFile& file: config_files_(manager)) {
                std::error_code error;
                data.push_back({{"name", file.name}, {"path", file.path.string()}, {"what", file.what}, {"applied", file.applied},
                    {"editable", file.editable && (!from_global || file.globalMay)}, {"exists", std::filesystem::exists(file.path, error)}});
            }
        } else if (cmd == "config_read") {
            if (from_web && !cluster::web_may(manager.config(), "config")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const ConfigFile file = config_file_(manager, arg_(request, "name"));
            if (from_global || from_web) config_file_gate_(file);
            std::ifstream in(file.path);
            std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (content.size() > 200000) content = cluster::head_utf8(content, 200000);
            data = {{"name", file.name}, {"path", file.path.string()}, {"content", content}};
        } else if (cmd == "config_write") {
            // the whole file replaced (read it first); config.toml checked before; the global prompt: started again after the turn
            if (from_web && !cluster::web_may(manager.config(), "config")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const ConfigFile file = config_file_(manager, arg_(request, "name"));
            if (from_global || from_web) config_file_gate_(file);
            if (!file.editable) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, file.name + " is read only (" + file.what + ")");
            if (from_global && !file.globalMay)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the user did not let the global session rewrite "
                    + std::string(file.name == "global_prompt" ? "its own system prompt (settings page > Sessions > Global session can rewrite its own system prompt)"
                    : "the system prompt of the sub-sessions (settings page > Sessions > Global session can rewrite the system prompt of the sub-sessions)")
                    + ": give them the text, they edit it (Ctrl+K, edit the system prompt)");
            const std::string content = arg_(request, "content");
            if (file.name == "config") {
                const std::string error = cluster::Config::check(content);
                if (!error.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "config.toml not written, invalid TOML: " + error);
                if (from_global) { // the protected settings: the user alone
                    std::ifstream old(file.path);
                    const std::string before((std::istreambuf_iterator<char>(old)), std::istreambuf_iterator<char>());
                    const std::vector<std::string> changed = cluster::protected_changes(before, content);
                    if (!changed.empty()) {
                        std::string list;
                        for (const std::string& key: changed)
                            list += (list.empty() ? "" : ", ") + key;
                        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "config.toml not written: " + list
                            + " changed by the user only, in the settings page of xcluster: ask them (settings_set for the other options)");
                    }
                }
            }
            if (from_global) manager.changedBy(GLOBAL_ID); // its own change: never told to it
            cluster::write_text(file.path, content); // whole or not at all (a config read half written: its defaults)
            if (file.name == "global_prompt") manager.restartGlobalAfterTurn();
            manager.notice(GLOBAL_ID, cluster::short_path(file.path.string()) + " written by the global session");
            data = {{"name", file.name}, {"path", file.path.string()}, {"applied", file.applied}};
        } else if (cmd == "restart_behind") { // Settings > Overview > Restart: the sessions behind a change taken at the start
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the user restarts the sessions (Settings > Overview)");
            data = manager.restartBehind(request.value("apply", true));
        } else if (cmd == "machine_sync") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the computer is mapped from the computer only");
            manager.requestMachineSync();
            data = {{"asked", "the question is shown in the interface: the user answers it (the scan then runs, its progress shown)"}};
        } else if (cmd == "allow") {
            if (from_global || from_sub) { // the core's own questions are the user's; so are the global session's own ones
                std::string rid = arg_(request, "request_id");
                if (rid.empty() && request.contains("answers")) // none given: the one answerQuestions would take
                    if (const std::optional<cluster::Snapshot> snap = manager.snapshot(session()))
                        for (const cluster::Permission& p: snap->permissions)
                            if (p.tool == "AskUserQuestion") {
                                rid = p.requestId;
                                break;
                            }
                if (rid.starts_with("core-q") || (rid.starts_with("core-ask-") && manager.resolve(session()) == GLOBAL_ID))
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: this question is the user's (no session answers it)");
            }
            const std::string filled = from_global && request.contains("answers") ? manager.asking().filledBy(arg_(request, "request_id"), request["answers"],
                request.value("notes", cluster::Json::object())) : std::string(); // the user gave them to it from the popup: filled there, they submit
            if (!filled.empty()) data = {{"filled", filled}, {"sent", false}, {"note", "filled in the user's popup on its review: the user checks and submits (nothing sent yet)"}};
            else if (request.contains("answers") && request["answers"].is_object()) manager.answerQuestions(session(), arg_(request, "request_id"), request["answers"]);
            else manager.answer(session(), arg_(request, "request_id"), arg_(request, "behavior", "allow"));
        } else if (cmd == "interrupt") {
            manager.interrupt(session());
        } else if (cmd == "cd") {
            manager.cd(session(), arg_(request, "cwd"));
        } else if (cmd == "trash") {
            data = cluster::Json::array();
            for (const cluster::SessionSpec& spec: manager.trash())
                data.push_back({{"id", spec.id}, {"name", spec.name}, {"cwd", spec.cwd}, {"backend", spec.backend}, {"deleted", spec.deleted}, {"summary", spec.summary}, {"category", spec.category}, {"tags", spec.tags}});
        } else if (cmd == "task_add") {
            const std::string by = from_sub ? owner : request.value("origin", std::string()) == "mcp" ? std::string(GLOBAL_ID) : arg_(request, "by"); // a sub-session, the global session (MCP), else you
            cluster::Json options = request;
            if (from_sub && arg_(request, "target").empty() && !spawns_(request)) options["target"] = owner; // for itself: after its turn
            data = {{"id", manager.addTaskJson(options, by)}};
        } else if (cmd == "fanout") {
            data = manager.fanout(request);
        } else if (cmd == "group_status") {
            data = manager.groupStatus(request.value("group", std::string()));
        } else if (cmd == "group_cancel") {
            manager.groupCancel(arg_(request, "group"), request.value("interrupt", false));
        } else if (cmd == "task_list") {
            data = cluster::Json::array();
            const bool all = request.value("archived", false); // the finished ones leave the list after a while (like the interfaces)
            const std::string wanted = arg_(request, "status");
            for (const cluster::Task& t: manager.tasks()) {
                if ((t.archived && !all) || !task_mine_(t, owner, from_sub) || (!wanted.empty() && t.status != wanted) || (!arg_(request, "id").empty() && t.id != arg_(request, "id"))) continue;
                data.push_back(manager.taskJson(t));
            }
        } else if (cmd == "background") {
            if (from_web || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the core is kept in background by its interfaces only");
            manager.setBackground(true);
            data = {{"busy", manager.busy()}};
        } else if (cmd == "notify") {
            const bool sent = manager.notifyDesktop(arg_(request, "title", "xcluster"), arg_(request, "text"), request.value("urgent", false));
            data = {{"sent", sent}};
            if (!sent) data["note"] = "desktop notifications are off ([ui] notify)";
        } else if (cmd == "schedule_add") {
            const std::string by = from_sub ? owner : request.value("origin", std::string()) == "mcp" ? std::string(GLOBAL_ID) : arg_(request, "by");
            data = manager.addScheduleJson(from_sub ? sub_schedule_(manager, request, owner) : request, by, request.value("dry_run", false));
        } else if (cmd == "schedule_list") {
            data = cluster::Json::array();
            const bool all = request.value("archived", false);
            for (const cluster::Schedule& w: manager.schedules())
                if ((all || !w.archived) && schedule_mine_(w, owner, from_sub) && (arg_(request, "id").empty() || w.id == arg_(request, "id"))) data.push_back(manager.scheduleJson(w));
        } else if (cmd == "schedule_edit") {
            ensure_schedule_(manager, arg_(request, "id"), owner, from_sub);
            data = manager.scheduleEdit(arg_(request, "id"), from_sub ? sub_schedule_(manager, request, owner) : request);
        } else if (cmd == "schedule_cancel") {
            ensure_schedule_(manager, arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.scheduleAct(arg_(request, "id"), "cancel", arg_(request, "reason"), asker)}};
        } else if (cmd == "task_cancel") {
            ensure_task_(manager, arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.taskAct(arg_(request, "id"), "cancel", arg_(request, "reason"), asker)}};
        } else if (cmd == "task_act") {
            ensure_task_(manager, arg_(request, "id"), owner, from_sub);
            data = {{"done", arg_(request, "action") == "set" ? manager.taskSet(arg_(request, "id"), request) : manager.taskAct(arg_(request, "id"), arg_(request, "action"), arg_(request, "reason"), asker)}};
        } else if (cmd == "schedule_act") {
            ensure_schedule_(manager, arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.scheduleAct(arg_(request, "id"), arg_(request, "action"), arg_(request, "action") == "snooze" && request.contains("minutes") ? arg_(request, "minutes") : arg_(request, "reason"), asker)}};
        } else if (cmd == "sub_tools") {
            data = sub_tools_(manager.config(), drives_(manager, owner));
            data["lead"] = lead_of_(manager, owner);
        } else if (cmd == "todos") {
            // the todo list of each session (its TodoWrite now)
            data = cluster::Json::array();
            for (const cluster::Snapshot& s: manager.list(true))
                if (!s.todos.empty()) data.push_back({{"session", s.spec.id}, {"name", s.spec.global ? std::string("global") : s.spec.name}, {"todos", s.todos}});
        } else if (cmd == "search") {
            data = cluster::Json::array();
            const std::string only = arg_(request, "session").empty() ? std::string() : manager.resolve(arg_(request, "session"));
            for (const cluster::Hit& hit: manager.search(arg_(request, "text")))
                if (only.empty() || hit.session == only) data.push_back({{"session", hit.session}, {"name", hit.name}, {"time", hit.time}, {"text", hit.text}});
            if (from_global || from_sub || request.contains("limit")) { // a model: the first hits, each cut (limit, max_chars)
                cluster::Json narrowed = request;
                narrowed["from"] = 0;
                narrowed["count"] = request.value("limit", 20);
                if (!request.contains("max_chars")) narrowed["max_chars"] = 400;
                const cluster::Json part = narrow_(data, narrowed, "kind", true, 20);
                data = {{"hits", part["items"]}, {"total", part["total"]}};
            }
        } else if (cmd == "export") {
            const std::string markdown = manager.exportMarkdown(arg_(request, "session"));
            const std::string path = arg_(request, "path");
            // the global session: a .md / .txt file out of the hidden folders only (never ~/.bashrc, ~/.ssh/authorized_keys...)
            if ((from_global || from_web) && !path.empty() && (cluster::hidden_path(path) || !(path.ends_with(".md") || path.ends_with(".txt"))))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the global session and the page write .md / .txt files out of the "
                    "hidden folders only (" + path + "): give the markdown to the user, or another path");
            if (path.empty()) {
                data = {{"markdown", markdown}};
            } else {
                std::ofstream(cluster::expand_home(path)) << markdown;
                data = {{"path", cluster::expand_home(path).string()}};
            }
        } else if (cmd == "remote") {
            manager.setRemote(request.value("on", true));
            data = {{"remote", manager.remote()}};
        } else if (cmd == "ui_state") {
            const cluster::Config& config = manager.config();
            data = {{"shown", manager.active()}, {"layout", manager.ui("layout", config.layout)}, {"style", manager.ui("style", config.style)},
                {"remote", manager.remote()}, {"vim", manager.ui("vim", config.vim ? "true" : "false") == "true"},
                {"layouts", {"list", "grid", "tabs", "hub"}}, {"panels", {"skills", "tokens", "context", "cost", "usage", "git", "diff", "tools", "files"}}};
            data["styles"] = cluster::Json::array();
            for (const auto &[name, style]: config.styles)
                data["styles"].push_back(name);
        } else if (cmd == "ui_focus") {
            manager.requestFocus(arg_(request, "session", "g"));
        } else if (cmd == "ui_layout") {
            const std::string layout = arg_(request, "layout");
            if (layout != "list" && layout != "grid" && layout != "tabs" && layout != "hub")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "layout: list | grid | tabs");
            manager.setUi("layout", layout);
        } else if (cmd == "ui_style") {
            const std::string style = arg_(request, "style");
            if (!manager.config().styles.contains(style)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown style " + style);
            manager.setUi("style", style);
        } else if (cmd == "ui_panel") {
            manager.togglePanel(session(), arg_(request, "panel"));
        } else if (cmd == "ui_pin_fold") { // the pinned item folded or not: for every session of its kind
            manager.pinFold(session(), request.value("folded", true));
        } else if (cmd == "settings_search") {
            // the settings matching a text: by their name far before their description, where it matched
            const std::vector<cluster::SettingsPage> pages = cluster::settings_pages(manager.config());
            data = cluster::Json::array();
            for (const cluster::SettingHit& hit: cluster::settings_search(pages, arg_(request, "query"))) {
                const cluster::Setting& s = pages[hit.page].settings[hit.item];
                data.push_back({{"section", s.section}, {"key", s.key}, {"label", s.label}, {"page", pages[hit.page].title}, {"help", s.description},
                    {"matched", hit.name ? "name" : "description"}});
            }
        } else if (cmd == "token_stats") {
            // where the tokens go: a report (json, or text for a model / a page), or a file (md, rtk, json, html, pdf)
            const cluster::Json report = cluster::token_stats(manager, arg_(request, "session"));
            const std::string format = arg_(request, "format").empty() ? "rtk" : arg_(request, "format");
            if (!arg_(request, "export").empty()) data = {{"path", cluster::token_stats_export(report, arg_(request, "export"), arg_(request, "path"))}};
            else if (format == "json") data = report;
            else if (format == "rtk" || format == "md" || format == "html") data = cluster::token_stats_text(report, format, arg_(request, "sections"));
            else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "format: rtk, md, html or json");
        } else if (cmd == "stats") {
            // the Stats session: built / refreshed, shown on request
            data = {{"id", cluster::stats_open(manager, request.value("focus", false))}};
        } else if (cmd == "stats_note") {
            // a use counted for the Features page of the stats: a palette action, a /command (the interfaces), a bypass (the hooks of xcluster-run)
            const std::string kind = arg_(request, "kind");
            if (kind != "palette" && kind != "slash" && kind != "bypass")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kind: palette, slash or bypass");
            manager.statsRecord(kind, {{"name", cluster::one_line(arg_(request, "name"), 80)}});
            data = {{"done", true}};
        } else if (cmd == "report_status") {
            // a sub-session tells whoever follows it now (its gate: subGate_, its own name only)
            if (!from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "report_status: a sub-session only");
            data = {{"done", manager.reportStatus(owner, arg_(request, "text"))}};
        } else if (cmd == "play_sound") {
            // the soundboard of the Debug page: a sound of the notifications, on this computer
            data = {{"message", manager.playSound(arg_(request, "sound", "all"))}};
        } else if (cmd == "showcase") {
            // the Debug page: everything xcluster can show, on the interface asking (its platform)
            data = {{"message", cluster::showcase(manager, arg_(request, "what", "all"), arg_(request, "platform"))}};
        } else if (cmd == "services") {
            // its state, and the card of each one made here (the web page draws them as they are)
            data = cluster::services(manager);
            if (from_web && data.contains("web")) data["web"]["pin"] = ""; // the code of the web access: on the computer (a device that reads it lets a second one in)
            std::vector<std::string> names = {"service", "web", "core", "voice", "mcp", "outside", "processes", "profiles"};
            for (const cluster::Json& p: data["profiles"].value("profiles", cluster::Json::array()))
                names.push_back("profile:" + p.value("name", std::string()));
            for (const std::string& name: names) {
                cluster::Json lines = cluster::Json::array();
                for (const cluster::ServiceLine& l: cluster::service_lines(name, data))
                    lines.push_back({{"text", l.text}, {"kind", l.kind}});
                cluster::Json buttons = cluster::Json::array();
                for (const auto &[label, action]: cluster::service_buttons(name, data))
                    buttons.push_back({{"label", label}, {"action", action}, {"risky", cluster::service_risky(name, action)}});
                data["cards"][name] = {{"summary", cluster::service_summary(name, data)}, {"lines", lines}, {"buttons", buttons}};
            }
        } else if (cmd == "service_act") {
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_web && arg_(request, "service") == "core" && (arg_(request, "action") == "log" || arg_(request, "action") == "debug_log"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the logs are opened on the computer only");
            data = {{"message", cluster::service_act(manager, arg_(request, "service"), arg_(request, "action"))}};
        } else if (cmd == "failure") {
            // a failure answered: OK (gone), retry (run again)
            const std::string answer = request.value("answer", std::string("ok"));
            manager.failureAnswer(arg_(request, "id"), answer == "retry" || answer == "other" ? answer : std::string("ok"));
            data = {{"done", true}};
        } else if (cmd == "failures") {
            data = manager.failures();
        } else if (cmd == "install_package") {
            // what a setting needs: installed here (the password window of the desktop)
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const std::string error = cluster::install_package(arg_(request, "package"), &manager);
            if (!error.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, error);
            data = {{"done", arg_(request, "package") + " installed"}};
        } else if (cmd == "settings_get") {
            // every option of the settings page: its section, key, value, choices and help
            const std::string section = arg_(request, "section");
            data = cluster::Json::array();
            cluster::accounts_status_set(manager.accountsJson()); // the Accounts page: the providers and the spending as they are now
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (section.empty() || section == setting.section)
                        data.push_back({{"section", setting.section}, {"key", setting.key}, {"label", setting.label}, {"value", setting.value(manager.config())},
                            {"problem", cluster::setting_requirement(manager, setting, setting.value(manager.config())).problem},
                            {"package", cluster::setting_requirement(manager, setting, setting.value(manager.config())).package},
                            {"web_editable", cluster::web_may(manager.config(), setting.section) && !(setting.section == "web" && setting.key == "settings")},
                            {"danger", [&setting]() {
                                cluster::Json d = cluster::Json::object(); // the dangerous values of a choice / a switch: their warning
                                std::vector<std::string> values = setting.choices;
                                if (setting.kind == cluster::SettingKind::Bool) values = {"true", "false"};
                                for (const std::string& v: values)
                                    if (const std::string w = cluster::setting_danger(setting, v); !w.empty()) d[v] = w;
                                return d;
                            }()},
                            {"choices", setting.choices}, {"help", setting.description}, {"at_next_start", setting.restart}, {"page", page.title},
                            {"greyed", setting.greyed ? setting.greyed(manager.config()) : std::string()}, // no effect now: why
                            {"kind", setting.kind == cluster::SettingKind::Bool ? "bool" : setting.kind == cluster::SettingKind::Int ? "int"
                                : setting.kind == cluster::SettingKind::Float ? "float" : setting.kind == cluster::SettingKind::Choice ? "choice"
                                : setting.kind == cluster::SettingKind::List ? "list" : setting.kind == cluster::SettingKind::Action ? "action" : "text"}});
        } else if (cmd == "settings_suggest") {
            // the values a text setting takes for what is typed (the page shows them as a list); the folders and programs of the computer only for its own interfaces
            data = cluster::Json::array();
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (setting.section == arg_(request, "section") && setting.key == arg_(request, "key"))
                        for (const std::string& value: cluster::setting_suggestions(manager.config(), setting, arg_(request, "typed"), !from_web))
                            data.push_back(value);
        } else if (cmd == "settings_set") {
            // one option written in config.toml (its comments kept), loaded again; the live ones of the interface follow
            const std::string section = arg_(request, "section");
            const std::string key = arg_(request, "key");
            const std::string value = arg_(request, "value");
            const bool confirmed = request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true");
            if (from_web && (!cluster::web_may(manager.config(), section) || (section == "web" && key == "settings")))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_global && cluster::setting_protected(section, key)) // the user alone (the tools of the global session never ask them)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + section + "." + key
                    + " is changed by the user only, in the settings page of xcluster (F9, Ctrl+K settings): ask them");
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (setting.section == section && setting.key == key && value != setting.value(manager.config()) && !confirmed)
                        if (const std::string warning = cluster::setting_danger(setting, value); !warning.empty())
                            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "confirm: " + warning);
            if (from_global) manager.changedBy(GLOBAL_ID); // its own change: never told to it
            const bool restart = cluster::settings_set(manager.config(), section, key, value);
            if (section == "ui" && (key == "layout" || key == "style" || key == "vim" || key == "group_by_category")) manager.setUi(key, value);
            (void)manager.config().reload();
            data = {{"value", value}, {"at_next_start", restart}};
        } else if (cmd == "notices") {
            data = cluster::Json::array();
            for (const cluster::Notice& n: manager.notices(30))
                data.push_back({{"time", n.time}, {"session", n.session}, {"text", n.text}, {"error", n.error}});
        } else if (cmd == "display") {
            // a rich display put in the transcript of a session (no prompt): {type, ...} or a text (markdown)
            cluster::Json display = request.contains("display") && request["display"].is_object() ? request["display"]
                : cluster::Json{{"type", "markdown"}, {"text", arg_(request, "text")}};
            if (request.contains("title") && !display.contains("title")) display["title"] = arg_(request, "title");
            if (from_global || from_web) // never a hidden file read or offered to the page (files to download, a picture read here, a folder listed...)
                if (const std::string hidden = hidden_in_(display); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            data = {{"id", manager.display(session(), display)}};
        } else if (cmd == "display_update") {
            // a display replaced (the steps of a long work, a progress, a checklist...), its id kept
            if (!request.contains("display") || !request["display"].is_object())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "display_update: session, id, display {type, ...}");
            if (from_global || from_web)
                if (const std::string hidden = hidden_in_(request["display"]); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            manager.displayUpdate(session(), arg_(request, "id"), request["display"]);
            data = {{"id", arg_(request, "id")}};
        } else if (cmd == "upgrade") {
            // a newer xcluster installed: update / ignore / quit (the user, in an interface of this computer)
            if (from_web || from_global)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the update is chosen by the user, in a terminal or a window of xcluster");
            data = {{"done", manager.upgradeAct(arg_(request, "action"))}};
        } else if (cmd == "shells") {
            data = manager.shells();
        } else if (cmd == "shell_kill") {
            data = {{"done", manager.shellKill(arg_(request, "id", "all"))}};
        } else if (cmd == "models_policy") {
            data = manager.modelsPolicyJson();
        } else if (cmd == "plugins_refresh") { // a source (empty: every one) pulled now
            if (from_web && !cluster::web_may(manager.config(), "plugins"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            manager.pluginsRefresh(arg_(request, "source"));
        } else if (cmd == "plugins") {
            data = manager.pluginsJson();
        } else if (cmd == "plugins_set") { // several ticks / sources at once (code of these sources runs as you: a web device only with [web] settings plugins)
            if (from_web && !cluster::web_may(manager.config(), "plugins"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            manager.pluginsSet(request.value("changes", cluster::Json::object()));
        } else if (cmd == "display_act") {
            data = {{"done", manager.displayAct(session(), arg_(request, "id"), request)}};
        } else if (cmd == "display_get") {
            const std::optional<cluster::Json> d = manager.displayOf(session(), arg_(request, "id"));
            if (!d) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no display " + arg_(request, "id"));
            data = *d;
        } else if (cmd == "ask_preview") {
            // the picture of the preview of an option (a path, ![](path) or {"type": "image", "path"}): read here, the browser cannot reach the file; only a file
            // the question being asked names itself
            const std::optional<cluster::Ask> current = manager.asking().current();
            if (!current || request.value("question", -1) < 0 || request.value("question", -1) >= static_cast<int>(current->questions.size()))
                throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no question");
            const cluster::Json options = current->questions[static_cast<std::size_t>(request.value("question", 0))].value("options", cluster::Json::array());
            const int at = request.value("option", -1);
            if (at < 0 || at >= static_cast<int>(options.size())) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no such option");
            std::string source = cluster::trim(options[static_cast<std::size_t>(at)].value("preview", std::string()));
            const cluster::Json block = source.starts_with("{") ? cluster::json_parse(source, nullptr, false) : cluster::Json();
            if (block.is_object() && block.contains("path")) source = block.value("path", std::string());
            else if (source.starts_with("![") && source.find("](") != std::string::npos) source = source.substr(source.find("](") + 2, source.rfind(')') - source.find("](") - 2);
            if ((from_web || from_global) && cluster::hidden_path(cluster::trim(source)))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown");
            const cluster::Json prepared = cluster::display_prepare({{"type", "image"}, {"path", cluster::trim(source)}});
            data = {{"mime", prepared.value("mime", std::string())}, {"data", prepared.value("data", std::string())}};
        } else if (cmd == "ask") {
            // the question of an agent being answered (shared by the interfaces and the voice): choose, toggle, other, next, back, decline
            cluster::Asking& asking = manager.asking();
            (void)asking.check();
            if (from_global)
                if (const std::optional<cluster::Ask> current = asking.current(); current && current->requestId.starts_with("core-"))
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: this question is the user's (the global session never answers it)");
            const std::string action = arg_(request, "action");
            if (action == "choose") asking.choose(request.value("option", 0));
            else if (action == "move") asking.move(request.value("delta", 1));
            else if (action == "type") asking.type(arg_(request, "text"));
            else if (action == "erase") asking.erase();
            else if (action == "toggle") asking.toggle();
            else if (action == "other") asking.setOther(arg_(request, "text"));
            else if (action == "back") asking.back();
            else if (action == "forward") data = {{"moved", asking.forward()}};
            else if (action == "decline") asking.decline();
            else if (action == "category") asking.enter(request.value("option", -1)); // categories: one shown from the menu (-1: Next)
            else if (action == "menu") asking.toMenu();
            else if (action == "submit") { // categories: Submit from the menu (now: sent at once, else its confirmation)
                const std::string why = asking.submit(request.value("now", false));
                if (!why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            } else if (action == "global") data = {{"done", asking.toGlobal()}};
            else if (action == "chat") data = {{"done", asking.chat(arg_(request, "text"))}}; // "Chat about this": its answer in the question
            else if (action == "session") { // a whole session about the questions
                std::string id;
                const std::string done = asking.sessionAbout(id);
                data = {{"done", done}, {"session", id}};
            } else if (action == "note") { // a note on an option, sent with its answer
                asking.note(request.value("question", -1), request.value("option", -1), request.value("text", std::string()));
            } else if (action == "tell") data = {{"done", asking.tell(arg_(request, "text"))}}; // Alt+R: told to the session asking (its own conversation)
            else if (action == "fill") data = {{"done", asking.fill(request.value("allow", false))}}; // what the chat would fill: allowed or ignored
            else if (action == "say") data = {{"done", asking.spoken(arg_(request, "text"))}}; // as said to the voice
            else if (action == "next") {
                const std::string why = asking.next();
                if (!why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            } else if (!action.empty()) {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument,
                    "ask: choose | toggle | other | next | back | decline | category | menu | submit | global | chat | session | fill | tell | note");
            }
            if (action != "say" && action != "global" && action != "chat" && action != "session" && action != "fill" && action != "tell" && action != "forward") data = asking.json();
        } else if (cmd == "external") {
            // the conversations of the agents opened outside xcluster, not the ones opened here
            data = cluster::Json::array();
            for (const cluster::Conversation& c: cluster::external_conversations(arg_(request, "agent"), std::clamp(request.value("limit", 30), 1, 200),
                manager.conversationIds()))
                data.push_back(cluster::external_json(c));
        } else if (cmd == "import") {
            data = {{"id", manager.importConversation(arg_(request, "agent"), arg_(request, "id"), arg_(request, "name"), request.value("fork", false))}};
        } else if (cmd == "fork") {
            if (from_global && !manager.config().globalFork)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
                    "not allowed: the user did not let the global session fork (settings page > Sessions > Global session can fork)");
            data = {{"id", manager.forkSession(session(), arg_(request, "name"))}};
        } else if (cmd == "profiles") { // the settings profiles
            data = cluster::profiles_json();
        } else if (cmd == "profile") { // one of them: save | apply | undo | rename | note | archive | unarchive | delete | restore | purge
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the settings profiles are changed by the user only");
            data = {{"message", cluster::profile_act(arg_(request, "action"), arg_(request, "name"), arg_(request, "arg"))}};
            (void)manager.config().reload();
        } else if (cmd == "supervisor") { // every xcluster of this computer (the supervisor)
            data = cluster::supervisor_json(cluster::supervisor_scan());
        } else if (cmd == "supervisor_act") { // one of them (or "*"): update | force | stop | start
            if (std::getenv("XCLUSTER_SUPERVISOR") == nullptr && from_web)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the actions of the supervisor: from its own web access only");
            data = {{"message", cluster::supervisor_act(arg_(request, "name"), arg_(request, "action"))}};
        } else if (cmd == "keep_warm") { // a session kept warm or not: on | off | toggle
            const std::string value = request.value("value", std::string("toggle"));
            // marked while the mode is off: the mode is written in [sessions] of this computer (and tiny turns billed); the mark alone stays open to a device once the mode is on
            if (from_web && value != "off" && manager.config().keepWarm == "off" && !cluster::web_may(manager.config(), "sessions"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            data = {{"message", manager.setKeepWarm(session(), value)}};
        } else if (cmd == "older") {
            // scrolled to the top of a transcript: its older entries read again from its log
            data = manager.loadOlder(session(), static_cast<std::size_t>(std::clamp(request.value("count", 300), 1, 5000)));
        } else if (cmd == "transcript") {
            // the whole transcript narrowed: a window of the entries asked, each cut for a model (query, kinds, from, count, max_chars)
            const cluster::Json whole = manager.transcript(session(), 0, 1000000);
            const cluster::Json part = narrow_(whole.value("entries", cluster::Json::array()), request, "kind", from_global || from_sub, 50);
            data = {{"session", whole.value("session", std::string())}, {"total", part["total"]}, {"matched", part["matched"]}, {"from", part["from"]}, {"entries", part["items"]}};
        } else if (cmd == "set_context") { // a session's context at most (200k; default: the settings), applied without a new conversation
            data = {{"message", manager.setContext(session(), arg_(request, request.contains("context") ? "context" : "value"))}};
        } else if (cmd == "context") {
            // the global session: never a hidden file (keys, credentials, configs) given to a session (and to its API)
            // (what loadContext reads as a file: everything but a session and a conversation of an agent)
            if (const std::string source = arg_(request, "source"); (from_global || from_web) && !source.starts_with("session:") && !source.starts_with("claude:") && !source.starts_with("codex:")
                && !source.starts_with("qwen:") && !source.starts_with("opencode:") && cluster::hidden_path(source))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never given as a context (" + source + ")");
            manager.loadContext(session(), arg_(request, "source"), request.value("summarize", false), arg_(request, "focus"));
            data = {{"sent", true}};
        } else if (cmd == "summarize") {
            // the gist of a source (a session, a conversation of an agent, a file) or of a text, by a small model: the asker reads it, not the whole
            std::string label = arg_(request, "source");
            if ((from_global || from_web) && !label.empty() && !label.starts_with("session:") && !label.starts_with("claude:") && !label.starts_with("codex:")
                && !label.starts_with("qwen:") && !label.starts_with("opencode:") && cluster::hidden_path(label))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never summarized (" + label + ")");
            if (from_sub && label.find(':') != std::string::npos && !label.starts_with("/") && !label.starts_with("~"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a sub-session summarizes a file or a text, not another conversation");
            const std::string text = label.empty() ? arg_(request, "text") : manager.contextText(label, label, 400000);
            const std::string summary = manager.summarize(from_sub ? owner : std::string(GLOBAL_ID), text, arg_(request, "focus"), request.value("words", 200));
            data = {{"summary", summary}, {"of", "~" + cluster::human_tokens(static_cast<std::int64_t>(text.size() / 4)) + " tokens"}};
        } else if (cmd == "messages") {
            // the real conversation narrowed like the transcript (by default its last 40 messages; their index kept for session_edit)
            data = manager.conversationMessages(session());
            const cluster::Json part = narrow_(data.value("messages", cluster::Json::array()), request, "role", from_global || from_sub,
                from_global || from_sub ? 40 : std::numeric_limits<long>::max() / 2); // an interface: every one
            data["total"] = part["total"];
            data["matched"] = part["matched"];
            data["messages"] = part["items"];
        } else if (cmd == "edit") {
            if (from_global && !manager.config().globalEdit)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
                    "not allowed: the user did not let the global session edit (settings page > Sessions > Global session can edit)");
            data = {{"result", manager.editConversation(session(), request)}};
        } else if (cmd == "web") {
            // the web access of this instance: on / off for this run, kick (the browser out, a new code), pin (a new code)
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access in this instance");
            // devices: approve <id> allow | trust | deny, kick [ids], untrust [ids] (ids: separated by commas, none: all)
            static const std::set<std::string> actions = {"", "on", "off", "kick", "pin", "devices", "approve", "untrust", "ban", "unban"};
            const std::string action = arg_(request, "action");
            // a device (the terminal of the page): its list read, the code blanked below; who else comes in, its trust and its bans are decided on the computer
            if (from_web && !action.empty() && action != "devices")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the web access is managed on the computer only (its code, its devices, their trust)");
            // the global session: what its tool offers (web_access); the approval of a device is the user's, never of a model
            if (from_global && (action == "approve" || action == "untrust" || action == "ban" || action == "unban"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the devices of the web access are the user's, in an interface of this computer");
            if (!actions.contains(action))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown action '" + action
                    + "' (web [on|off|pin|devices|kick [ids]|approve <id> allow|trust|deny|untrust [ids]|ban <ids>|unban [ids]])");
            if ((action == "kick" || action == "pin" || action == "approve") && !web->status().on)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the web access is closed: xcluster web on");
            std::vector<std::string> ids;
            for (const std::string& id: cluster::split(arg_(request, "ids"), ','))
                if (!cluster::trim(id).empty() && cluster::trim(id) != "all") ids.push_back(cluster::trim(id));
            const bool kicked = action == "kick" && !web->status().client.empty();
            if (action == "on" || action == "off") web->setOn(action == "on");
            else if (action == "kick") web->kick(ids);
            else if (action == "pin") web->renewPin();
            else if (action == "approve") web->approve(arg_(request, "id"), arg_(request, "answer", "allow"));
            else if (action == "untrust") web->untrust(ids);
            else if (action == "ban") web->ban(ids);
            else if (action == "unban") web->unban(ids);
            if (action == "on" || action == "off") web->tick(); // applied now, not at the next second
            const cluster::WebStatus status = web->status();
            const std::function<cluster::Json(const std::vector<cluster::WebDevice>&)> list = [](const std::vector<cluster::WebDevice>& devices) {
                cluster::Json out = cluster::Json::array();
                for (const cluster::WebDevice& d: devices)
                    out.push_back({{"id", d.id}, {"name", d.name}, {"address", d.address}, {"agent", d.agent}, {"state", d.state}, {"trusted", d.trusted},
                        {"since", d.since / 1000}, {"seen", d.seen / 1000}, {"ping", d.ping}});
                return out;
            };
            data = {{"on", status.on}, {"url", status.url}, {"pin", from_web ? std::string() : status.pin}, {"client", status.client}, {"error", status.error},
                {"https", status.https}, {"tty_port", status.ttyPort}, {"fingerprint", status.fingerprint}, {"certificate", status.certificate}, {"certificate_why", status.certificateWhy}, {"remote_url", status.remoteUrl}, {"remote", status.remoteState}, {"remote_ok", status.remoteOk},
                {"action", action}, {"kicked", kicked}, {"devices", list(status.devices)},
                {"trusted", list(status.trusted)}, {"banned", list(status.banned)}, {"ping", status.ping}};
        } else if (cmd == "docs") {
            // the documentation online: searched (the index of the site), the page of a screen of the app, or opened in the browser of the desktop (a web device opens its own panel)
            const std::string action = arg_(request, "action").empty() ? "search" : arg_(request, "action");
            const std::string lang = arg_(request, "lang") == "fr" ? "fr" : "en";
            const std::string target = arg_(request, "page").empty() ? arg_(request, "screen") : arg_(request, "page");
            if (action == "search") {
                data = cluster::docs_search(arg_(request, "query"), lang, static_cast<std::size_t>(std::clamp(request.value("limit", 8), 1, 20)));
            } else if (action == "page") {
                data = {{"page", cluster::docs_page(target)}, {"url", cluster::docs_url(cluster::docs_page(target))}};
            } else if (action == "open") {
                if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the page opens the documentation in its own panel (/docs/)");
                const cluster::DocOpened opened = cluster::docs_open(target);
                data = {{"url", opened.url}, {"opened", opened.opened}};
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "docs: action search | page | open");
            }
        } else if (cmd == "voice_engines") {
            // the engines of the voice: what each one handles, its limits, its free use, its links, ready, used
            data = cluster::voice_engines_json(manager.config());
        } else if (cmd == "providers") {
            data = cluster::Json::array();
            for (const cluster::Provider& p: manager.auth().providers()) {
                const auto [ready, detail] = manager.auth().status(p);
                data.push_back({{"name", p.name}, {"driver", p.driver}, {"ready", ready}, {"detail", detail}, {"local", p.local}, {"description", p.description}});
            }
        } else if (cmd == "pin" || cmd == "unpin" || cmd == "pin_get") {
            // the pinned item of a session's view: the user (any), the global session, a sub-session (its own view only), per the settings
            const bool bySub = request.value("origin", std::string()) == "sub";   // the MCP of a sub-session: its own view only
            const std::string target = bySub ? manager.resolve(arg_(request, "owner")) : session();
            const std::string by = from_global ? "global" : bySub ? "sub" : "user";
            // a display block given with the pin: read and shown like any display, the same gate (audio: the file itself, in base64)
            if (cmd == "pin" && (from_global || from_web) && request.contains("display"))
                if (const std::string hidden = hidden_in_(request["display"]); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            if (cmd == "pin") data = manager.pin(target, request, by);
            else if (cmd == "unpin") manager.unpin(target, by);
            else data = manager.pinOf(target);
        } else {
            return {{"ok", false}, {"error", "unknown command '" + cmd + "'"}};
        }
    } catch (const utils::exception::IException& e) {
        return {{"ok", false}, {"error", std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info())}};
    } catch (const std::exception& e) {
        // a number out of range, a wrong type...: told, the core goes on (a request never stops every session)
        return {{"ok", false}, {"error", std::string("bad request: ") + e.what()}};
    }
    if (from_global || from_sub) { // the context of the session that asks: its MCP keeps its answers in what is left of it
        const std::string caller = from_sub ? owner : std::string(GLOBAL_ID);
        for (const cluster::Snapshot& s: manager.listLight(true))
            if (s.spec.id == caller) {
                const std::int64_t limit = s.context.threshold > 0 ? s.context.threshold : s.metrics.contextWindow;
                return {{"ok", true}, {"data", data}, {"caller", {{"context", std::max(s.context.total, s.metrics.contextUsed)}, {"limit", limit}}}};
            }
    }
    return {{"ok", true}, {"data", data}};
}
