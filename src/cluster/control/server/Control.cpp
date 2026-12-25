/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Control.cpp

File Description:
##  The control socket: opened, served, requests sent
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/control/server/ControlShared.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/session/External.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/config/Profiles.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/manager/Policy.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Editor.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/ui/Simple.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <iterator>
#include <sstream>
#include <cstdlib>
#include <fstream>
#include <cstring>
#include <limits>
#include <chrono>
#include <thread>
#include <array>
#include <set>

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

namespace cluster::control_detail { // namespace start

_cold bool send_line_(const int fd, const std::string& line)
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

} // namespace end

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

    this->_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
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
            if (cluster::control_detail::job_serve_(this->_manager, fd, *line)) break; // a xcluster-run: this connection is its job until it ends
            cluster::Json response;
            try {
                response = cluster::Control::handle(this->_manager, cluster::json_parse(*line));
            } catch (const std::exception& e) { // not JSON, or anything a request may throw: told, the core goes on
                response = {{"ok", false}, {"error", std::string("bad request: ") + e.what()}};
            }
            if (!cluster::control_detail::send_line_(fd, response.dump(-1, ' ', false, cluster::JSON_LENIENT))) break;
        } catch (const std::exception&) { // a job that failed, a poll refused: this connection ended, never the core
            break;
        }
    }
    ::close(fd);
}

/* client */
_cold static cluster::Json signed_(const cluster::Json& request)
{
    // run by the tools of a session (its shell: CLUSTER_RUN_SESSION, Manager::jobEnv_): the core knows who asks (its session policy), an MCP server tells its own origin
    cluster::Json told = request;
    if (const char* caller = std::getenv("CLUSTER_RUN_SESSION"); caller != nullptr && *caller != '\0' && told.is_object() && !told.contains("origin")) {
        told["origin"] = "cli";
        told["caller"] = caller;
    }
    return told;
}

_cold cluster::Json cluster::Control::request(const cluster::Json& request, std::atomic<int>* current) // xstyle: ignore CPP-SINGLE-STATEMENT
{
    return cluster::Control::requestAt(cluster::socket_path(), signed_(request), current);
}

/* link */
_cold cluster::Json cluster::ControlLink::request(const cluster::Json& request, std::atomic<int>* current)
{
    const std::string line = signed_(request).dump(-1, ' ', false, cluster::JSON_LENIENT);
    while (true) {
        const bool kept = this->_fd != -1;
        if (!kept) this->_fd = connect_(cluster::socket_path());
        if (this->_fd == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "xcluster is not running (start it: xcluster)");
        if (current) *current = this->_fd;
        bool closed = false;
        const bool sent = cluster::control_detail::send_line_(this->_fd, line);
        const std::optional<std::string> answer = sent ? read_line_(this->_fd, this->_buffer, 120000, closed) : std::nullopt;
        if (current) *current = -1;
        if (answer) return cluster::json_parse(*answer);
        this->close();
        if (sent || !kept) break; // a connection kept that the core closed (started again): once more on a new one
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, "no answer from xcluster");
}

_cold void cluster::ControlLink::close(void)
{
    if (this->_fd != -1) (void)::close(this->_fd);
    this->_fd = -1;
    this->_buffer.clear();
}

_cold cluster::ControlLink::~ControlLink()
{
    this->close();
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
    const bool sent = cluster::control_detail::send_line_(fd, request.dump(-1, ' ', false, cluster::JSON_LENIENT));
    const std::optional<std::string> line = sent ? read_line_(fd, buffer, 120000, closed) : std::nullopt;
    if (current) *current = -1;
    ::close(fd);
    if (!line) throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, "no answer from xcluster");
    return cluster::json_parse(*line);
}
