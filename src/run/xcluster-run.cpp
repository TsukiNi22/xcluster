/**************************************************************\
Edition:
##  @date 21/10/2026 by @author Tsukini

File Name:
##  @file xcluster-run.cpp

File Description:
##  xcluster-run [--class c] [--prio n] [--name x] [--cwd d] -- cmd...
##  The wrapper of a heavy command: asks the resource orchestrator
##  of xcluster for a slot over its control socket, waits
##  for it (a "queued" line on stderr), then runs the command in
##  the low profile with its output and exit code passed through.
##  Called by another name (a shim of <runtime>/heavy: cmake, make,
##  cargo...): that real command, queued only in its heavy forms
\**************************************************************/

#include "cluster/orchestrator/RunProfile.hpp"
#include <nlohmann/json.hpp>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <poll.h>
#include <cstdio>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <string>
#include <vector>
#include <ctime>
#include <regex>

extern char** environ;

using Json = nlohmann::json;

/* tools */
namespace {

volatile sig_atomic_t g_signal = 0;     // the last signal received (forwarded to the command)
constexpr std::size_t LOG_MAX = 64ul << 20; // the log of a command: its first 64 MB
constexpr int AGAIN = -1000;                // run_: the command ended to run again at its turn (the short lane)
bool g_quiet = false;

void on_signal_(const int signal)
{
    g_signal = signal;
}

void say_(const std::string& text)
{
    if (g_quiet) return;
    const std::string line = "xcluster-run: " + text + "\n";
    (void)!::write(STDERR_FILENO, line.c_str(), line.size());
}

void warn_(const std::string& text)
{
    const std::string line = "xcluster-run: " + text + "\n";
    (void)!::write(STDERR_FILENO, line.c_str(), line.size());
}

std::string socket_path_(void)
{
    for (const char* name: {"CLUSTER_RUN_SOCKET", "XCLUSTER_SOCKET"}) {
        const char* env = std::getenv(name);
        if (env != nullptr && *env != '\0') return env;
    }
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg != nullptr && *xdg != '\0') return std::string(xdg) + "/xcluster/control.sock";
    return "/tmp/xcluster-" + std::to_string(::getuid()) + "/control.sock";
}

int connect_(const std::string& path)
{
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0 || info.st_uid != ::getuid()) return -1; // a socket of another user is not a xcluster of this one (never told our commands)
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); // xstyle: ignore LU-SOCKET (standalone binary, libutils not linked)
    if (fd == -1) return -1;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        ::close(fd);
        return -1;
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == -1) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool send_(const int fd, const Json& message)
{
    const std::string line = message.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n";
    std::size_t sent = 0;
    while (sent < line.size()) {
        const ssize_t size = ::send(fd, line.data() + sent, line.size() - sent, MSG_NOSIGNAL);
        if (size <= 0) return false;
        sent += static_cast<std::size_t>(size);
    }
    return true;
}

// one line of the core: 1 read, 0 timeout, -1 closed
int read_line_(const int fd, std::string& buffer, Json& message, const int timeout)
{
    for (;;) {
        const std::size_t nl = buffer.find('\n');
        if (nl != std::string::npos) {
            try {
                message = Json::parse(buffer.substr(0, nl));
            } catch (const Json::exception&) {
                message = Json::object();
            }
            buffer.erase(0, nl + 1);
            return 1;
        }
        pollfd poller{fd, POLLIN, 0};
        const int ready = ::poll(&poller, 1, timeout);
        if (ready <= 0) return 0; // a timeout, or a signal (the caller looks at g_signal)
        char chunk[4096];
        const ssize_t size = ::recv(fd, chunk, sizeof(chunk), 0);
        if (size <= 0) return -1;
        buffer.append(chunk, static_cast<std::size_t>(size));
    }
}

std::string join_(const std::vector<std::string>& words)
{
    std::string out;
    for (const std::string& word: words)
        out += (out.empty() ? "" : " ") + word;
    return out;
}

std::string base_(const std::string& path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// the real command of a shim: the first `name` of the PATH that is not this wrapper (the folder of the shims comes first)
std::string real_of_(const std::string& name)
{
    std::error_code error;
    const std::filesystem::path self = std::filesystem::canonical("/proc/self/exe", error);
    const char* path = std::getenv("PATH");
    const std::string dirs = path != nullptr ? path : "/usr/local/bin:/usr/bin:/bin";
    for (std::size_t start = 0; start <= dirs.size();) {
        const std::size_t colon = std::min(dirs.find(':', start), dirs.size());
        const std::string dir = dirs.substr(start, colon - start);
        start = colon + 1;
        if (dir.empty()) continue;
        const std::filesystem::path candidate = std::filesystem::path(dir) / name;
        if (::access(candidate.c_str(), X_OK) != 0 || std::filesystem::is_directory(candidate, error)) continue;
        if (std::filesystem::canonical(candidate, error) == self) continue;
        return candidate.string();
    }
    return "";
}

// the command in place of this process: a light form of a shim, a call inside a job (its default signals back first)
int exec_(std::vector<std::string> command)
{
    for (const int s: {SIGINT, SIGTERM, SIGHUP, SIGPIPE, SIGTTOU})
        std::signal(s, SIG_DFL);
    std::vector<char*> args;
    for (std::string& arg: command)
        args.push_back(arg.data());
    args.push_back(nullptr);
    (void)::execv(args[0], args.data());
    warn_(command[0] + ": " + std::strerror(errno));
    return errno == ENOENT ? 127 : 126;
}

// the folder of the full logs of the commands of the agents (<data>/run-logs), the 50 newest kept; empty: none
std::string log_dir_(void)
{
    std::filesystem::path dir;
    const char* own = std::getenv("XCLUSTER_DATA_DIR");
    const char* xdg = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    if (own != nullptr && *own != '\0') dir = own;
    else if (xdg != nullptr && *xdg != '\0') dir = std::filesystem::path(xdg) / "xcluster";
    else dir = std::filesystem::path(home != nullptr ? home : "/tmp") / ".local/share/xcluster";
    dir /= "run-logs";
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error) return "";
    std::vector<std::filesystem::path> logs;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(dir, error))
        if (entry.path().extension() == ".log") logs.push_back(entry.path());
    if (logs.size() > 50) {
        std::sort(logs.begin(), logs.end()); // named by date first
        for (std::size_t k = 0; k + 50 < logs.size(); ++k)
            std::filesystem::remove(logs[k], error);
    }
    return dir.string();
}

// a new log for a command: <date>-<name>-<pid>.log; -1: none
int log_open_(const std::string& name, const std::string& command, std::string& path)
{
    const std::string dir = log_dir_();
    if (dir.empty()) return -1;
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&now, &local);
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
    std::string clean;
    for (const char c: name)
        clean += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' ? c : '_';
    path = dir + "/" + stamp + "-" + clean.substr(0, 40) + "-" + std::to_string(::getpid()) + ".log";
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    const std::string head = "$ " + command + "\n";
    (void)!::write(fd, head.data(), head.size());
    return fd;
}

void usage_(void)
{
    warn_("usage: xcluster-run [--class build|tests|container|gpu|custom] [--prio N] [--name X] [--cwd DIR] [--session ID] [--timeout-minutes N] [--ram-mb N] [--short] [--quiet] [--explain [--threads N]] -- command [args...]");
}

struct Options {
    std::string cls;
    std::string name;
    std::string cwd;
    std::string session;
    int prio = 0;
    int timeoutMinutes = 0;
    int ramMb = 0;
    int threads = 1;                // --explain only
    bool explain = false;           // shows the command as it would run, runs nothing
    bool takesSeconds = false;      // the caller says so (--short): may take the short lane
    std::vector<std::string> command;
};

/* the command */
// runs it with the grant; returns its exit code (the one of the shell: 128 + signal). fd: the core (-1: none)
int run_(const Options& options, const cluster::Grant& grant, const bool limited, const int core)
{
    const std::vector<std::string> own = [&]() {
        std::vector<std::string> out;
        for (char** e = environ; e != nullptr && *e != nullptr; ++e)
            out.push_back(*e);
        return out;
    }();
    std::vector<std::string> argv = limited ? cluster::grant_argv(options.command, grant.threads) : options.command;
    const bool teeOut = !::isatty(STDOUT_FILENO);
    const bool teeErr = !::isatty(STDERR_FILENO);
    // the command runs in a group of its own: it reads the terminal (a password prompt) and gets Ctrl+C only as its foreground group, else SIGTTIN stops it for good
    const int tty = ::open("/dev/tty", O_RDWR | O_NOCTTY | O_CLOEXEC); // none: an agent's shell, nothing to read there
    const bool foreground = tty >= 0 && ::tcgetpgrp(tty) == ::getpgrp();
    int outPipe[2] = {-1, -1};
    int errPipe[2] = {-1, -1};
    // an agent's command (no terminal): its whole output kept in a log too, its path told when it fails (the agent's tool cuts a long output)
    std::string logPath;
    int logFd = teeOut || teeErr ? log_open_(options.name, join_(options.command), logPath) : -1;
    std::size_t logged = 0;
    if ((teeOut && ::pipe(outPipe) != 0) || (teeErr && ::pipe(errPipe) != 0)) { // xstyle: ignore LU-SYSCALL (standalone binary)
        warn_(std::string("no pipe: ") + std::strerror(errno));
        return 126;
    }
    const pid_t pid = ::fork(); // xstyle: ignore LU-SYSCALL (standalone binary)
    if (pid < 0) {
        warn_(std::string("fork: ") + std::strerror(errno));
        return 126;
    }
    if (pid == 0) {
        ::setpgid(0, 0);
        if (foreground) (void)::tcsetpgrp(tty, ::getpid()); // before its first read (here too: whichever runs first)
        if (teeOut) {
            (void)::dup2(outPipe[1], STDOUT_FILENO); // xstyle: ignore LU-SYSCALL (standalone binary)
            ::close(outPipe[0]);
            ::close(outPipe[1]);
        }
        if (teeErr) {
            (void)::dup2(errPipe[1], STDERR_FILENO); // xstyle: ignore LU-SYSCALL (standalone binary)
            ::close(errPipe[0]);
            ::close(errPipe[1]);
        }
        if (core >= 0) ::close(core);
        for (const int s: {SIGINT, SIGTERM, SIGHUP, SIGPIPE, SIGTTOU})
            std::signal(s, SIG_DFL);
        (void)::setenv("CLUSTER_RUN_JOB", "1", 1); // inside a job: the shims of its heavy commands run them at once (never queued behind their own job)
        if (!options.cwd.empty() && ::chdir(options.cwd.c_str()) != 0) {
            warn_("cannot enter " + options.cwd + ": " + std::strerror(errno));
            ::_exit(126);
        }
        if (limited) {
            cluster::grant_apply(grant);
            for (const auto &[key, value]: cluster::grant_env(grant.threads, own))
                (void)::setenv(key.c_str(), value.c_str(), 1);
        }
        std::vector<char*> args;
        for (std::string& arg: argv)
            args.push_back(arg.data());
        args.push_back(nullptr);
        (void)::execvp(args[0], args.data());
        warn_(argv[0] + ": " + std::strerror(errno));
        ::_exit(errno == ENOENT ? 127 : 126);
    }
    ::setpgid(pid, pid); // both sides: whichever runs first
    if (foreground) (void)::tcsetpgrp(tty, pid);
    if (teeOut) ::close(outPipe[1]);
    if (teeErr) ::close(errPipe[1]);
    int coreFd = core;
    std::string buffer;
    if (coreFd >= 0) (void)send_(coreFd, {{"event", "started"}, {"pid", pid}});
    std::string tail;
    std::string killedBy;
    std::string killedWhy;
    std::chrono::steady_clock::time_point againAt{}; // past the short lane: its command ended to run again at its turn
    bool again = false;
    bool coreWarned = false;
    int status = 0;
    bool exited = false;
    int forwarded = 0;
    int fds[3] = {teeOut ? outPipe[0] : -1, teeErr ? errPipe[0] : -1, coreFd};
    const std::function<void(const int)> pump = [&](const int k) { // what the command wrote, passed on and kept at the end
        char chunk[16384];
        const ssize_t size = ::read(fds[k], chunk, sizeof(chunk));
        if (size <= 0) {
            ::close(fds[k]);
            fds[k] = -1;
            return;
        }
        tail = cluster::tail_of(tail + std::string(chunk, static_cast<std::size_t>(size)), 8192);
        if (logFd >= 0 && logged < LOG_MAX) {
            logged += static_cast<std::size_t>(size);
            (void)!::write(logFd, chunk, static_cast<std::size_t>(size));
            if (logged >= LOG_MAX) (void)!::write(logFd, "\n[log cut at 64 MB]\n", 21);
        }
        for (ssize_t done = 0; done < size;) {
            const ssize_t written = ::write(k == 0 ? STDOUT_FILENO : STDERR_FILENO, chunk + done, static_cast<std::size_t>(size - done));
            if (written <= 0) break;
            done += written;
        }
    };
    const std::function<void(const int)> tell = [pid](const int signal) { // to the command; a stopped group would keep it pending for ever
        (void)::kill(-pid, signal);
        (void)::kill(-pid, SIGCONT);
    };
    const std::function<void(void)> suspend = [&]() {
        // Ctrl+Z, or the terminal read from the background: what the shell expects of its job, this wrapper stops too and gives the terminal back (never stopped when nothing could
        // continue it: an orphan group ignores SIGTSTP); continued (fg, bg): the command too, the terminal given again when it came back
        if (tty >= 0 && ::tcgetpgrp(tty) == pid) (void)::tcsetpgrp(tty, ::getpgrp());
        (void)::kill(0, SIGTSTP);
        if (tty >= 0 && ::tcgetpgrp(tty) == ::getpgrp()) (void)::tcsetpgrp(tty, pid);
        (void)::kill(-pid, SIGCONT);
    };
    while (!exited || fds[0] >= 0 || fds[1] >= 0) {
        if (g_signal != 0 && g_signal != forwarded) { // our own signal: to the command
            forwarded = g_signal;
            (void)tell(g_signal);
        }
        pollfd polls[3];
        int count = 0;
        int which[3];
        for (int i = 0; i < 3; ++i)
            if (fds[i] >= 0 && !(i == 2 && exited)) {
                polls[count] = {fds[i], POLLIN, 0};
                which[count++] = i;
            }
        const int ready = ::poll(polls, static_cast<nfds_t>(count), exited ? 50 : 200); // none to watch: it only waits
        if (ready > 0)
            for (int i = 0; i < count; ++i) {
                if (!(polls[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
                const int k = which[i];
                if (k < 2) {
                    pump(k);
                } else { // the core
                    Json message;
                    int got = 0;
                    while ((got = read_line_(fds[2], buffer, message, 0)) > 0)
                        if (message.value("event", std::string()) == "again") {
                            again = true;
                            againAt = std::chrono::steady_clock::now();
                            (void)tell(SIGTERM);
                        } else if (message.value("event", std::string()) == "killed") {
                            killedBy = message.value("by", std::string("xcluster"));
                            killedWhy = message.value("reason", std::string());
                            (void)tell(SIGTERM);
                        }
                    if (got < 0) {
                        if (!coreWarned) say_("xcluster is gone: the command goes on, no longer counted");
                        coreWarned = true;
                        fds[2] = -1;
                        coreFd = -1;
                    }
                }
            }
        if (again && !exited && std::chrono::steady_clock::now() - againAt > std::chrono::seconds(5)) (void)::kill(-pid, SIGKILL);
        if (!exited && ::waitpid(pid, &status, WNOHANG | WUNTRACED) == pid) {
            // stopped by the terminal: told to the shell; by SIGSTOP (the core, the pressure of the computer): the core continues it
            if (!WIFSTOPPED(status)) exited = true;
            else if (WSTOPSIG(status) != SIGSTOP) suspend();
        }
        // a pipe that stays open after the exit (a daemon of the command): read what is there, then stop waiting for it
        if (exited && ready == 0) {
            for (int k = 0; k < 2; ++k)
                if (fds[k] >= 0) {
                    ::close(fds[k]);
                    fds[k] = -1;
                }
        }
    }
    if (tty >= 0) {
        if (::tcgetpgrp(tty) == pid) (void)::tcsetpgrp(tty, ::getpgrp()); // the terminal back: for the shell, for what comes after it in a script
        ::close(tty);
    }
    if (coreFd >= 0 && killedBy.empty() && WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM) {
        // the core stopped the command itself and tells who right after: its event is waited for a moment (the command ended first)
        Json message;
        for (int tries = 0; tries < 5 && killedBy.empty(); ++tries) {
            if (read_line_(coreFd, buffer, message, 100) > 0 && message.value("event", std::string()) == "killed") {
                killedBy = message.value("by", std::string("xcluster"));
                killedWhy = message.value("reason", std::string());
            }
        }
    }
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    if (again && coreFd >= 0 && killedBy.empty() && code != 0 && g_signal == 0) { // the same connection: queued again
        if (logFd >= 0) {
            ::close(logFd);
            (void)::unlink(logPath.c_str());
        }
        (void)send_(coreFd, {{"event", "again"}});
        return AGAIN;
    }
    if (coreFd >= 0) {
        (void)send_(coreFd, {{"event", "exit"}, {"code", code}, {"signal", WIFSIGNALED(status) ? WTERMSIG(status) : 0}, {"tail", tail}});
        Json message;
        (void)read_line_(coreFd, buffer, message, 2000);
        ::close(coreFd);
    }
    if (!killedBy.empty()) warn_("killed by " + killedBy + (killedWhy.empty() ? "" : ": " + killedWhy));
    if (logFd >= 0) {
        ::close(logFd);
        if (code == 0 && killedBy.empty()) {
            (void)::unlink(logPath.c_str());
        } else { // the marker of a producer that kept everything: the output cap of code mode leaves it whole
            const std::string line = "[full output: " + logPath + "]\n";
            (void)!::write(STDERR_FILENO, line.data(), line.size());
        }
    }
    return killedBy.empty() ? code : 143;
}

/* the hooks of the sessions (their settings file: xcluster-run --hook <event>) */
// a bypass told to the core for the Features page of the stats; no core: nothing (never waited for long)
void note_(const std::string& name)
{
    const int fd = connect_(socket_path_());
    if (fd == -1) return;
    if (send_(fd, Json{{"cmd", "stats_note"}, {"kind", "bypass"}, {"name", name}})) {
        std::string buffer;
        Json answer;
        (void)read_line_(fd, buffer, answer, 300);
    }
    ::close(fd);
}

// a heavy tool run around the queue: by its full path (a shim of <runtime>/heavy skipped) or with CLUSTER_RUN_OFF=1; the shims catch the others
bool around_(const std::string& command)
{
    if (command.find("CLUSTER_RUN_OFF=1") != std::string::npos) return true;
    std::error_code error;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(std::filesystem::path(socket_path_()).parent_path() / "heavy", error)) {
        const std::string name = entry.path().filename().string();
        for (std::size_t at = command.find("/" + name); at != std::string::npos; at = command.find("/" + name, at + 1)) {
            const std::size_t end = at + 1 + name.size();
            std::size_t start = at;
            while (start > 0 && std::string(" \t;&|(").find(command[start - 1]) == std::string::npos)
                --start;
            if (command[start] == '/' && (end == command.size() || std::string(" \t;&|)").find(command[end]) != std::string::npos)) return true;
        }
    }
    return false;
}

// post: a Bash call of an agent that waits by polling (sleep N > 20 s, an until / while loop around a sleep) gets one line of advice, at most
// once in 10 minutes per session (a stamp in <runtime>/hooks); the call itself is left as it is. Each poll and each heavy tool run around the
// queue told to the core (the Features page of the stats)
int hook_(const std::string& event)
{
    if (event != "post") return 0;
    std::string input;
    char chunk[4096];
    for (ssize_t size = 0; (size = ::read(STDIN_FILENO, chunk, sizeof(chunk))) > 0;)
        input.append(chunk, static_cast<std::size_t>(size));
    Json call;
    try {
        call = Json::parse(input);
    } catch (const Json::exception&) {
        return 0;
    }
    if (call.value("tool_name", std::string()) != "Bash" || !call.contains("tool_input") || !call["tool_input"].is_object()) return 0;
    const std::string command = call["tool_input"].value("command", std::string());
    if (around_(command)) note_("heavy_outside");
    if (call["tool_input"].value("run_in_background", false)) return 0;
    static const std::regex sleeps(R"((^|[;&|(\s])sleep\s+([0-9]+)\s*([smh]?)(\s|;|&|\)|$))");
    static const std::regex loops(R"(\b(until|while)\b[\s\S]*\bdo\b[\s\S]*\bsleep\b)");
    bool polls = std::regex_search(command, loops);
    for (std::sregex_iterator it(command.begin(), command.end(), sleeps), end; !polls && it != end; ++it) {
        const long seconds = std::atol((*it)[2].str().c_str()) * ((*it)[3] == "h" ? 3600 : (*it)[3] == "m" ? 60 : 1);
        polls = seconds > 20;
    }
    if (!polls) return 0;
    note_("poll");
    const std::string session = std::getenv("CLUSTER_RUN_SESSION") != nullptr ? std::getenv("CLUSTER_RUN_SESSION") : call.value("session_id", std::string("any"));
    std::error_code error;
    const std::filesystem::path stamps = std::filesystem::path(socket_path_()).parent_path() / "hooks";
    std::filesystem::create_directories(stamps, error);
    const std::filesystem::path stamp = stamps / ("poll-" + base_(session));
    const std::filesystem::file_time_type last = std::filesystem::last_write_time(stamp, error);
    if (!error && std::filesystem::file_time_type::clock::now() - last < std::chrono::minutes(10)) return 0;
    std::FILE* touch = std::fopen(stamp.c_str(), "w");
    if (touch != nullptr) std::fclose(touch);
    const std::string hint = "xcluster: each wake-up of a poll re-reads the whole context. Wait for a long command with run_in_background (one notification at "
        "its end) or one Monitor on a summary file; a heavy job: xcluster-run, then job_wait.";
    std::printf("%s\n", Json{{"hookSpecificOutput", {{"hookEventName", "PostToolUse"}, {"additionalContext", hint}}}}.dump().c_str());
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc == 3 && std::string(argv[1]) == "--hook") return hook_(argv[2]); // xstyle: ignore LU-ARGS (standalone binary)
    Options options;
    options.session = std::getenv("CLUSTER_RUN_SESSION") != nullptr ? std::getenv("CLUSTER_RUN_SESSION") : "";
    g_quiet = std::getenv("CLUSTER_RUN_QUIET") != nullptr && std::string(std::getenv("CLUSTER_RUN_QUIET")) != "0";
    // a shim of <runtime>/heavy (cmake, make, cargo... -> xcluster-run, first in the PATH of the sessions): the real command of that name, its
    // arguments as they are; the core queues its heavy forms only, the others (and every call inside a job) run at once
    const std::string self = base_(argv[0]);
    const bool shim = !self.starts_with("xcluster-run");
    if (shim) {
        const std::string real = real_of_(self);
        if (real.empty()) {
            warn_(self + ": command not found");
            return 127;
        }
        options.command.push_back(real);
        options.name = self;
    }
    const char* inJob = std::getenv("CLUSTER_RUN_JOB");
    const char* off = std::getenv("CLUSTER_RUN_OFF");
    int i = 1;
    for (; !shim && i < argc; ++i) {
        const std::string arg = argv[i];
        const std::function<std::string(void)> value = [&]() {
            if (i + 1 >= argc) {
                usage_();
                std::exit(2);
            }
            return std::string(argv[++i]);
        };
        if (arg == "--") {
            ++i;
            break;
        }
        if (arg == "--class") options.cls = value();
        else if (arg == "--prio") options.prio = std::atoi(value().c_str());
        else if (arg == "--name") options.name = value();
        else if (arg == "--cwd") options.cwd = value();
        else if (arg == "--session") options.session = value();
        else if (arg == "--timeout-minutes") options.timeoutMinutes = std::atoi(value().c_str());
        else if (arg == "--ram-mb") options.ramMb = std::atoi(value().c_str());
        else if (arg == "--quiet") g_quiet = true;
        else if (arg == "--explain") options.explain = true;
        else if (arg == "--short") options.takesSeconds = true;
        else if (arg == "--threads") options.threads = std::max(1, std::atoi(value().c_str()));
        else if (arg == "-h" || arg == "--help") {
            usage_();
            return 0;
        } else if (arg.starts_with("-")) {
            warn_("unknown option " + arg);
            usage_();
            return 2;
        } else {
            break; // the command, no "--"
        }
    }
    for (; i < argc; ++i)
        options.command.push_back(argv[i]);
    if (shim && ((inJob != nullptr && std::string(inJob) == "1") || (off != nullptr && std::string(off) == "1"))) return exec_(options.command);
    if (options.command.empty()) {
        usage_();
        return 2;
    }
    if (options.name.empty()) options.name = options.command[0].substr(options.command[0].rfind('/') == std::string::npos ? 0 : options.command[0].rfind('/') + 1);
    if (options.explain) { // what the granted share does to the command, for the tests and for curious people
        std::string line;
        for (const std::string& word: cluster::grant_argv(options.command, options.threads))
            line += (line.empty() ? "" : " ") + word;
        std::string vars;
        for (const auto &[key, value]: cluster::grant_env(options.threads))
            vars += (vars.empty() ? "" : " ") + key + "=" + value;
        std::printf("command: %s\nenv: %s\n", line.c_str(), vars.c_str());
        return 0;
    }
    for (const int s: {SIGINT, SIGTERM, SIGHUP}) {
        struct sigaction action{};
        action.sa_handler = on_signal_;
        sigemptyset(&action.sa_mask);
        ::sigaction(s, &action, nullptr);
    }
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGTTOU, SIG_IGN); // the terminal taken back (tcsetpgrp) and its lines written from the background: never stopped for that
    // the low profile when the core can't say (not running, off): 1 thread, nice 19, ionice idle
    const cluster::Grant low{1, 19, 3, 0};
    if (off != nullptr && std::string(off) == "1") return run_(options, low, false, -1);
    const std::string socket = socket_path_();
    // the core gone: 30 s for it to come back, counted from the last time it answered (never from the start: a job waiting long in the queue would run at once, at any restart of the
    // core, with every other one waiting: what the queue exists to prevent)
    std::chrono::steady_clock::time_point lost = std::chrono::steady_clock::now();
    const std::function<bool(void)> too_long = [&]() {return std::chrono::steady_clock::now() - lost > std::chrono::seconds(30);};
    const std::function<int(void)> direct = [&]() {
        warn_("xcluster is not back: the command runs directly, in the low profile");
        return run_(options, low, true, -1);
    };
    std::string lastLine;
    bool first = true;
    bool told = false; // said once: the command stays queued past the time limit of the shell
    for (;;) {
        const int fd = connect_(socket);
        if (fd < 0) {
            if (first && shim) return exec_(options.command); // no xcluster: the command as it is, silently
            if (first) {
                warn_("xcluster is not running: the command runs directly, in the low profile");
                return run_(options, low, true, -1);
            }
            if (too_long()) return direct();
            ::sleep(1);
            continue;
        }
        first = false;
        Json request = {{"cmd", "job_run"}, {"session", options.session}, {"class", options.cls}, {"prio", options.prio}, {"name", options.name}, {"cwd", options.cwd},
            {"argv", options.command}, {"command", join_(options.command)}, {"timeout_minutes", options.timeoutMinutes}, {"ram_mb", options.ramMb}, {"wrapper_pid", ::getpid()},
            {"shim", shim}, {"short", options.takesSeconds}};
        struct stat input{};
        if (::fstat(STDIN_FILENO, &input) == 0 && S_ISFIFO(input.st_mode)) request["no_lane"] = true; // fed by a pipe: never ended to run again
        if (!options.session.empty()) { // the core runs the command itself if this shell ends while it waits: with the same environment
            Json env = Json::array();
            for (char** e = environ; e != nullptr && *e != nullptr; ++e)
                env.push_back(std::string(*e));
            request["env"] = std::move(env);
        }
        if (request["cwd"] == "") {
            char here[4096];
            request["cwd"] = ::getcwd(here, sizeof(here)) != nullptr ? std::string(here) : std::string();
        }
        if (!send_(fd, request)) {
            ::close(fd);
            if (too_long()) return direct();
            ::sleep(1);
            continue;
        }
        std::string buffer;
        bool answered = false;
        for (;;) {
            if (g_signal != 0) { // asked to stop while it waits: the job is dropped with the connection
                ::close(fd);
                return 128 + g_signal;
            }
            Json message;
            const int got = read_line_(fd, buffer, message, 500);
            if (got < 0) { // the core went: tried again for a while
                ::close(fd);
                warn_("lost xcluster while waiting: trying again");
                if (answered) lost = std::chrono::steady_clock::now(); // (a core that drops each connection at once: the same 30 s go on)
                break;
            }
            if (got == 0) continue;
            answered = true;
            const std::string event = message.value("event", std::string());
            if (!message.value("ok", false)) {
                warn_("refused: " + message.value("error", std::string("?")));
                ::close(fd);
                return shim ? exec_(options.command) : 125; // a shim never blocks the command it stands for
            }
            if (event == "queued") {
                const std::string line = "queued: position " + std::to_string(message.value("position", 0)) + " of " + std::to_string(message.value("total", 0))
                    + (message.value("waiting_for", std::string()).empty() ? std::string() : ", waiting for " + message.value("waiting_for", std::string()))
                    + (message.contains("eta_s") ? ", ETA about " + std::to_string((message.value("eta_s", 0) + 59) / 60) + " min" : std::string());
                if (line != lastLine) say_(line);
                lastLine = line;
                const std::string id = message.value("id", std::string());
                if (!told && !options.session.empty() && !id.empty()) {
                    told = true;
                    say_("job " + id + ": if this shell's time limit ends while it waits (past 1 min), it stays queued and wakes you: do not run it again (job_kill " + id + " cancels it)");
                }
            } else if (event == "killed") {
                warn_("killed by " + message.value("by", std::string("?")) + (message.value("reason", std::string()).empty() ? "" : ": " + message.value("reason", std::string())) + " (it never ran)");
                ::close(fd);
                return 143;
            } else if (event == "go") {
                if (message.value("unmanaged", false)) { // the orchestrator off, or a light form of a shim
                    ::close(fd);
                    return shim ? exec_(options.command) : run_(options, low, false, -1);
                }
                if (!lastLine.empty()) say_("started");
                cluster::Grant grant;
                grant.threads = std::max(1, message.value("threads", 1));
                grant.nice = message.value("nice", 19);
                grant.ioClass = message.value("io_class", 3);
                grant.ioLevel = message.value("io_level", 0);
                const int code = run_(options, grant, true, fd);
                if (code != AGAIN) return code;
                say_("longer than a short job: back in the queue, the command runs again at its turn");
                lastLine.clear();
                continue;
            }
        }
        if (too_long()) return direct();
        ::sleep(1);
    }
}
