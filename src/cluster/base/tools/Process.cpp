/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Process.cpp

File Description:
##  Common tools: programs run and captured
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/base/ToolsShared.hpp"
#include "cluster/base/Tools.hpp"
#include <ftxui/screen/string.hpp>
#include <sys/utsname.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <string_view>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <csignal>
#include <fcntl.h>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <array>
#include <ctime>
#include <regex>
#include <set>
#include <map>

_cold void cluster::open_pipe(utils::encapsulation::Pipe& pipe)
{
    std::array<int, 2> ends{-1, -1};
    if (::pipe2(ends.data(), O_CLOEXEC) != 0) throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, "no pipe for the program"); // xstyle: ignore LU-SYSCALL (close-on-exec from its making: Pipe::trigger has no flags)
    pipe.setRead(ends[0]);
    pipe.setWrite(ends[1]);
    // past the ones a child is given (0 to 3): a dup2 onto itself would leave it close-on-exec
    for (const int end: {0, 1}) {
        const int fd = pipe.getFds()[static_cast<std::size_t>(end)];
        if (fd > 3) continue;
        const int moved = ::fcntl(fd, F_DUPFD_CLOEXEC, 4);
        if (moved == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::Communication, "no pipe for the program");
        ::close(fd);
        if (end == 0) pipe.setRead(moved);
        else pipe.setWrite(moved);
    }
}

// the commands running (their pid): stopped at the quit, waited for (no process, pipe or poll left at the end)
static std::mutex captures_mutex_;

static std::set<pid_t> captures_;

static std::atomic<int> captures_running_{0};

_cold void cluster::end_captures(const int ms)
{
    {
        std::lock_guard<std::mutex> lock(captures_mutex_);
        for (const pid_t pid: captures_)
            cluster::stop_group(pid, false);
    }
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (captures_running_ > 0 && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

_cold void cluster::stop_group(const int pid, const bool force)
{
    // the session of a command (setsid): the group leader is the command, its children are in the group
    if (pid <= 0) return;
    (void)::kill(-pid, force ? SIGKILL : SIGTERM);
    (void)::kill(pid, force ? SIGKILL : SIGTERM);
}

_cold static bool process_read_(const std::filesystem::path& folder, cluster::ProcessInfo& process)
{
    // /proc/<pid>/stat: "pid (name) state ppid pgrp session ... starttime" - the name may hold spaces and parentheses: read after its last one
    const std::string line = cluster::read_small(folder / "stat");
    const std::size_t open = line.find('(');
    const std::size_t close = line.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open) return false;
    std::istringstream fields(line.substr(close + 1));
    std::string field;
    std::vector<std::string> values;
    while (values.size() < 20 && fields >> field)
        values.push_back(field);
    if (values.size() < 20 || values[0].empty()) return false;
    process.pid = static_cast<int>(std::strtol(line.c_str(), nullptr, 10));
    process.state = values[0][0];
    process.ppid = static_cast<int>(std::strtol(values[1].c_str(), nullptr, 10));
    process.sid = static_cast<int>(std::strtol(values[3].c_str(), nullptr, 10));
    process.start = std::strtoull(values[19].c_str(), nullptr, 10);
    process.command = line.substr(open + 1, close - open - 1);
    return true;
}

_cold std::vector<cluster::ProcessInfo> cluster::process_table(const std::filesystem::path& proc)
{
    std::vector<cluster::ProcessInfo> table;
    std::error_code error;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(proc, error)) {
        const std::string name = entry.path().filename().string();
        if (name.empty() || name.find_first_not_of("0123456789") != std::string::npos) continue;
        cluster::ProcessInfo process;
        if (!process_read_(entry.path(), process)) continue;
        std::string command = cluster::read_small(entry.path() / "cmdline");
        std::replace(command.begin(), command.end(), '\0', ' ');
        if (!cluster::trim(command).empty()) process.command = cluster::trim(command);
        table.push_back(std::move(process));
    }
    return table;
}

_cold std::vector<cluster::ProcessInfo> cluster::process_tree(const std::vector<cluster::ProcessInfo>& table, const int root,
    const std::set<int>& keep, const std::set<int>& spared)
{
    std::vector<cluster::ProcessInfo> tree;
    if (root <= 1 || keep.contains(root)) return tree;
    std::map<int, const cluster::ProcessInfo*> byPid;
    for (const cluster::ProcessInfo& process: table)
        byPid[process.pid] = &process;
    for (const cluster::ProcessInfo& process: table) {
        if (process.pid <= 1 || spared.contains(process.pid)) continue;
        // up its parents: under the root (or in its session) and never through one that is kept
        bool under = process.sid == root;
        bool kept = false;
        const cluster::ProcessInfo* at = &process;
        for (std::size_t steps = 0; at != nullptr && at->pid > 1 && steps <= table.size(); ++steps) {
            if (keep.contains(at->pid)) {
                kept = true;
                break;
            }
            if (at->pid == root) {
                under = true;
                break;
            }
            const auto parent = byPid.find(at->ppid);
            at = parent == byPid.end() ? nullptr : parent->second;
        }
        if (under && !kept) tree.push_back(process);
    }
    return tree;
}

_cold std::set<int> cluster::process_ancestors(const std::vector<cluster::ProcessInfo>& table, const int pid)
{
    std::map<int, int> parents;
    for (const cluster::ProcessInfo& process: table)
        parents[process.pid] = process.ppid;
    std::set<int> above;
    for (int at = pid; at > 1 && above.insert(at).second; at = parents.contains(at) ? parents.at(at) : 0) {}
    return above;
}

_cold std::uint64_t cluster::process_start(const int pid)
{
    cluster::ProcessInfo now;
    return pid > 0 && process_read_("/proc/" + std::to_string(pid), now) ? now.start : 0;
}

_cold bool cluster::process_alive(const cluster::ProcessInfo& process)
{
    cluster::ProcessInfo now;
    return process_read_("/proc/" + std::to_string(process.pid), now) && now.start == process.start && now.state != 'Z' && now.state != 'X';
}

_cold bool cluster::process_signal(const cluster::ProcessInfo& process, const int sig)
{
    if (process.pid <= 1 || process.pid == ::getpid() || !cluster::process_alive(process)) return false;
    return ::kill(process.pid, sig) == 0;
}

_cold void cluster::process_end(std::vector<cluster::ProcessInfo>& tree, const std::set<int>& keep, const std::set<int>& spared, const int graceMs)
{
    for (const cluster::ProcessInfo& process: tree)
        (void)cluster::process_signal(process, SIGTERM);
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::milliseconds(graceMs);
    while (std::chrono::steady_clock::now() < end && std::any_of(tree.begin(), tree.end(), cluster::process_alive))
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    // what one of them started meanwhile (its parent still there, or its session): in the tree too
    const std::vector<cluster::ProcessInfo> table = cluster::process_table();
    std::set<int> known;
    for (const cluster::ProcessInfo& process: tree)
        known.insert(process.pid);
    for (const cluster::ProcessInfo& root: std::vector<cluster::ProcessInfo>(tree)) {
        if (!cluster::process_alive(root)) continue;
        for (const cluster::ProcessInfo& process: cluster::process_tree(table, root.pid, keep, spared))
            if (known.insert(process.pid).second) tree.push_back(process);
    }
    for (const cluster::ProcessInfo& process: tree)
        (void)cluster::process_signal(process, SIGKILL);
}

_cold std::vector<cluster::ProcessInfo> cluster::process_marked(const std::vector<cluster::ProcessInfo>& table, const std::string& variable)
{
    std::vector<cluster::ProcessInfo> marked;
    for (const cluster::ProcessInfo& process: table) {
        if (process.pid <= 1 || process.pid == ::getpid()) continue;
        std::ifstream file("/proc/" + std::to_string(process.pid) + "/environ", std::ios::binary); // another user's: not read
        for (std::string value; std::getline(file, value, '\0');)
            if (value == variable) {
                marked.push_back(process);
                break;
            }
    }
    return marked;
}

_cold void cluster::Abort::started(const int running)
{
    this->pid = running;
    if (running > 0 && this->stopped) cluster::stop_group(running, false);
}

_cold void cluster::Abort::stop(void)
{
    this->stopped = true;
    cluster::stop_group(this->pid, false);
}

_cold static cluster::Captured capture_(const std::vector<std::string>& args, const std::string& cwd, const int timeout, std::atomic<int>* pidOut, const std::size_t limit = 0,
    const std::function<void(std::size_t)>* told = nullptr, cluster::Abort* abort = nullptr)
{
    cluster::Captured result;
    ++captures_running_;
    struct Running {
        pid_t pid = 0;
        cluster::Abort* abort = nullptr;
        ~Running()
        {
            if (this->abort != nullptr) this->abort->pid = 0; // over: its number never signaled again
            if (this->pid > 0) {
                std::lock_guard<std::mutex> lock(captures_mutex_);
                captures_.erase(this->pid);
            }
            --captures_running_;
        }
    } running;
    running.abort = abort;
    utils::encapsulation::Pipe out;
    utils::encapsulation::Process process;

    // stdout + stderr of the child into the pipe, stdin from /dev/null; env -C for the folder (only dup2 + exec in the child)
    cluster::open_pipe(out);
    const int null = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
    process.dup(out.getWrite(), STDOUT_FILENO);
    process.dup(out.getWrite(), STDERR_FILENO);
    if (null != -1) process.dup(null, STDIN_FILENO);
    std::vector<std::string> envArgs;
    if (!cwd.empty()) envArgs = {"-C", cwd};
    envArgs.insert(envArgs.end(), args.begin(), args.end());
    // setsid: no controlling terminal for the child (an interactive shell asked for its aliases would take the terminal
    // of the interface - tcsetpgrp - and its keyboard would be lost); the output is a pipe anyway
    static const bool setsid = cluster::has_command("setsid");
    if (setsid) {
        envArgs.insert(envArgs.begin(), "env");
        envArgs.insert(envArgs.begin(), "-w"); // waited for: its exit code kept whatever setsid does (a fork when it leads a group)
        running.pid = process.spawn("setsid", envArgs);
    } else {
        running.pid = process.spawn("env", envArgs);
    }
    {
        std::lock_guard<std::mutex> lock(captures_mutex_);
        captures_.insert(running.pid);
    }
    if (pidOut != nullptr) *pidOut = running.pid;
    if (abort != nullptr) abort->started(running.pid);
    out.closeWrite();
    if (null != -1) ::close(null);

    // Read until the end of the output or the timeout (the child is then killed)
    utils::encapsulation::Poll poll;
    poll.link(out.getRead(), EPOLLIN);
    const std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout);
    std::array<char, 65536> buffer{};
    std::chrono::steady_clock::time_point toldAt = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() < deadline) {
        const int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count());
        if (poll.wait(std::max(left, 1)).empty()) break;
        const ssize_t size = ::read(out.getRead(), buffer.data(), buffer.size());
        if (size <= 0) break;
        result.out.append(buffer.data(), static_cast<std::size_t>(size));
        if (limit > 0 && result.out.size() > limit) { // more than what it is read for (a clipboard of gigabytes)
            cluster::stop_group(running.pid, true);
            process.kill();
            result.code = -2;
            return result;
        }
        // its end only past 64 MB (a !yes running for hours: never the memory of the computer, the core killed by it)
        if (limit == 0 && result.out.size() > 64 * 1024 * 1024) result.out.erase(0, result.out.size() - 32 * 1024 * 1024);
        if (told != nullptr && std::chrono::steady_clock::now() - toldAt >= std::chrono::milliseconds(100)) {
            toldAt = std::chrono::steady_clock::now();
            (*told)(result.out.size());
        }
    }
    // its outputs closed: its end waited for within its time too (a program closing them and going on: never a thread stuck here)
    while (process.is() && std::chrono::steady_clock::now() < deadline) {
        siginfo_t ended{};
        if (::waitid(P_PID, static_cast<id_t>(running.pid), &ended, WEXITED | WNOHANG | WNOWAIT) != 0 || ended.si_pid != 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (process.is() && std::chrono::steady_clock::now() >= deadline) {
        cluster::stop_group(running.pid, true); // the command and what it started: nothing left spinning
        process.kill();
        result.code = -1;
        return result;
    }
    const utils::encapsulation::Status status = process.wait();
    result.code = status.exited ? status.code : -1;
    return result;
}

_cold static cluster::Captured guarded_capture_(const std::vector<std::string>& args, const std::string& cwd, const int timeout, std::atomic<int>* pidOut, cluster::Abort* abort)
{
    // run from detached threads everywhere: a fork refused, a child reaped elsewhere (wait) or gone (kill) is a failed command,
    // never an exception out of the thread (the core ended by it)
    if (args.empty() || (abort != nullptr && abort->stopped)) return {};
    try {
        return capture_(args, cwd, timeout, pidOut, 0, nullptr, abort);
    } catch (const std::exception& e) {
        cluster::debug("platform", "capture of " + args[0] + " failed: " + e.what());
        return {}; // code -1
    }
}

_cold cluster::Captured cluster::capture(const std::vector<std::string>& args, const std::string& cwd, const int timeout, std::atomic<int>* pidOut) // xstyle: ignore CPP-SINGLE-STATEMENT (calls a helper of this file)
{
    return guarded_capture_(args, cwd, timeout, pidOut, nullptr);
}

_cold cluster::Captured cluster::capture_big(const std::vector<std::string>& args, const int timeout, const std::size_t limit, const std::function<void(std::size_t)>& told)
{
    if (args.empty()) return {};
    try {
        return capture_(args, "", timeout, nullptr, limit, &told);
    } catch (const std::exception& e) {
        cluster::debug("platform", "capture of " + args[0] + " failed: " + e.what());
        return {}; // code -1
    }
}

_cold cluster::Captured cluster::capture_env(const std::vector<std::string>& args, const std::vector<std::pair<std::string, std::string>>& env, const std::string& cwd, const int timeout,
    cluster::Abort* abort)
{
    // its variables (an API key) in a file of this user alone, read and removed by the shell before the command runs: never on a command line
    // (/proc/<pid>/cmdline is readable by every user of the computer)
    static std::atomic<std::uint64_t> counter{0};
    std::string variables;
    for (const auto &[name, value]: env)
        if (name.find('\n') == std::string::npos && value.find('\n') == std::string::npos) variables += name + "=" + value + "\n";
    if (variables.empty()) return guarded_capture_(args, cwd, timeout, nullptr, abort);
    const std::filesystem::path file = cluster::private_temp("env-" + std::to_string(::getpid()) + "-" + std::to_string(++counter));
    try {
        cluster::write_text(file, variables);
    } catch (const utils::exception::IException& e) {
        cluster::debug("platform", std::string("the variables of a command not written: ") + e.info());
        return {}; // code -1
    }
    std::vector<std::string> command = {"sh", "-c", "while IFS= read -r v; do export \"$v\"; done < \"$0\"; rm -f \"$0\"; exec \"$@\"", file.string()};
    command.insert(command.end(), args.begin(), args.end());
    const cluster::Captured result = guarded_capture_(command, cwd, timeout, nullptr, abort);
    std::error_code error;
    std::filesystem::remove(file, error);
    return result;
}

_cold void cluster::keep_awake(const bool want)
{
    // an inhibitor of 120 s renewed every 100 s while wanted: nothing to stop (it ends alone, even when this process dies)
    static std::mutex lock;
    static std::int64_t last = 0;
    const std::lock_guard<std::mutex> guard(lock);
    if (!want || cluster::now() - last < 100) return;
    last = cluster::now();
    cluster::guarded([]() {
        (void)std::system("systemd-inhibit --what=idle --who=xcluster --why='sessions working' --mode=block sleep 120 >/dev/null 2>&1");
    }).detach();
}

_cold void cluster::stay_awake(const bool want)
{
    // run while asleep: an inhibitor of the idle suspend, the sleep menu and the lid of 120 s renewed every 100 s while wanted (it ends alone)
    static std::mutex lock;
    static std::int64_t last = 0;
    const std::lock_guard<std::mutex> guard(lock);
    if (!want || cluster::now() - last < 100) return;
    last = cluster::now();
    cluster::guarded([]() {
        (void)std::system("systemd-inhibit --what=idle:sleep:handle-lid-switch --who=xcluster --why='run while asleep: sessions working' --mode=block sleep 120 >/dev/null 2>&1");
    }).detach();
}

_cold std::string cluster::battery_low(const int below)
{
    // a battery discharging under below %: the computer let sleep (said once by the caller)
    std::error_code error;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator("/sys/class/power_supply", error)) {
        const std::function<std::string(const char*)> read = [&entry](const char* name) {
            std::ifstream in(entry.path() / name);
            std::string value;
            std::getline(in, value);
            return cluster::trim(value);
        };
        if (read("type") != "Battery" || read("status") != "Discharging") continue;
        const int capacity = std::atoi(read("capacity").c_str());
        if (capacity < below) return "on battery, " + std::to_string(capacity) + " %";
    }
    return "";
}

namespace cluster::tools_detail { // namespace start

// the model asked serves the one that runs: "sonnet" claude-sonnet-5-6, opus[1m] claude-opus-5-6 (another shape of name: never told apart)
_cold bool served_(const std::string& asked, const std::string& used)
{
    const std::string wanted = cluster::lower(asked.substr(0, asked.find('[')));
    const std::string ran = cluster::lower(used);
    return wanted.empty() || wanted == "default" || wanted == "opusplan" || !ran.starts_with("claude-") || ran.find(wanted) != std::string::npos;
}

_cold void detach_(const std::vector<std::string>& args, const int input)
{
    // started and left alone (a viewer, a file manager, a notification): its own session (never killed with a group of ours, never
    // waited for), /dev/null for its input (or the one given) and outputs, none of our descriptors (a socket of the core never held by a
    // viewer); the middle child ends at once and is reaped here, the program itself is a child of init
    if (args.empty() || !cluster::has_command(args[0])) return;
    std::vector<char*> argv;
    for (const std::string& arg: args)
        argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    const pid_t middle = ::fork(); // only async-signal-safe calls in the children (fork of a threaded process) - xstyle: ignore LU-SYSCALL (between fork and exec: async-signal-safe calls only)
    if (middle < 0) return;
    if (middle == 0) {
        (void)::setsid();
        if (::fork() != 0) ::_exit(0); // xstyle: ignore LU-SYSCALL (between fork and exec: async-signal-safe calls only)
        const int null = ::open("/dev/null", O_RDWR);
        if (null >= 0) {
            (void)::dup2(input >= 0 ? input : null, STDIN_FILENO); // xstyle: ignore LU-SYSCALL (between fork and exec: async-signal-safe calls only)
            (void)::dup2(null, STDOUT_FILENO); // xstyle: ignore LU-SYSCALL (between fork and exec: async-signal-safe calls only)
            (void)::dup2(null, STDERR_FILENO); // xstyle: ignore LU-SYSCALL (between fork and exec: async-signal-safe calls only)
        }
        (void)::close_range(3, ~0U, 0);
        (void)::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    int status = 0;
    while (::waitpid(middle, &status, 0) < 0 && errno == EINTR) {}
}

} // namespace end

_cold void cluster::detach(const std::vector<std::string>& args) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    cluster::tools_detail::detach_(args, -1);
}

namespace cluster::tools_detail { // namespace start

_cold bool detach_fed_(const std::vector<std::string>& args, const std::string& text)
{
    // the same, the text on its input: never on its command line (read by anyone in ps, and past 128 KB refused by exec without a word)
    const int fd = ::memfd_create("xcluster-copy", MFD_CLOEXEC);
    if (fd < 0) return false;
    bool written = true;
    for (std::size_t at = 0; written && at < text.size();) {
        const ssize_t size = ::write(fd, text.data() + at, text.size() - at);
        written = size > 0;
        at += written ? static_cast<std::size_t>(size) : 0;
    }
    if (written && ::lseek(fd, 0, SEEK_SET) == 0) detach_(args, fd);
    ::close(fd);
    return written;
}

} // namespace end

/* limits of the files that grow */
_cold bool cluster::keep_newest(const std::filesystem::path& path, const std::size_t maxLines, const std::uintmax_t maxBytes)
{
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || (maxBytes > 0 && size <= maxBytes && maxLines == 0)) return false;
    std::ifstream in(path, std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line))
        if (!line.empty()) lines.push_back(line);
    in.close();
    std::size_t first = maxLines > 0 && lines.size() > maxLines ? lines.size() - maxLines : 0;
    if (maxBytes > 0) {
        std::uintmax_t kept = 0;
        for (std::size_t i = lines.size(); i-- > first;) {
            kept += lines[i].size() + 1;
            if (kept > maxBytes) {
                first = i + 1;
                break;
            }
        }
    }
    if (first == 0) return false;
    const std::filesystem::path temporary = path.string() + ".cut";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        for (std::size_t i = first; i < lines.size(); ++i)
            out << lines[i] << "\n";
    }
    std::filesystem::rename(temporary, path, error);
    return !error;
}

_cold std::string cluster::interactive_program(const std::string& command)
{
    // the first program of each part of a shell command (; && || |) that needs a terminal: an editor, a pager, a monitor, a client
    // that talks to you, a REPL without a script; empty: nothing that could not run without one
    static const std::set<std::string> always = {"vim", "vi", "nvim", "view", "vimdiff", "ex", "nano", "pico", "emacs", "micro", "hx", "helix", "kak", "joe", "mcedit",
        "less", "more", "most", "man", "info", "top", "htop", "btop", "atop", "nmon", "glances", "iotop", "iftop", "nethogs", "watch", "tmux", "screen", "byobu", "zellij",
        "mc", "ranger", "nnn", "lf", "vifm", "fzf", "lazygit", "tig", "gitui", "k9s", "lazydocker", "ncdu", "cmatrix", "telnet", "ftp", "sftp", "mysql", "psql", "sqlite3",
        "redis-cli", "mongosh", "mongo", "gdb", "lldb", "irb", "pry", "ipython", "bpython", "cfdisk", "alsamixer", "pulsemixer", "newsboat", "mutt", "neomutt", "weechat", "irssi"};
    static const std::set<std::string> repl = {"python", "python3", "node", "ruby", "php", "lua", "luajit", "julia", "R", "ghci", "bash", "zsh", "sh", "fish", "dash", "ksh", "nu"};
    static const std::set<std::string> skip = {"sudo", "doas", "exec", "env", "time", "nice", "command", "nohup", "stdbuf", "xargs"};
    std::string part;
    std::vector<std::string> parts;
    for (std::size_t i = 0; i < command.size(); ++i) {
        const char c = command[i];
        if (c == ';' || c == '|' || c == '&' || c == '\n') {
            parts.push_back(part);
            part.clear();
            if ((c == '|' || c == '&') && i + 1 < command.size() && command[i + 1] == c) ++i;
        } else {
            part += c;
        }
    }
    parts.push_back(part);
    for (const std::string& each: parts) {
        std::vector<std::string> words;
        for (const std::string& w: cluster::split(cluster::trim(each), ' '))
            if (!w.empty()) words.push_back(w);
        std::size_t k = 0;
        while (k < words.size() && (skip.contains(std::filesystem::path(words[k]).filename().string()) || words[k].find('=') != std::string::npos || (k > 0 && words[k].starts_with("-"))))
            ++k;
        if (k >= words.size()) continue;
        const std::string program = std::filesystem::path(words[k]).filename().string();
        std::size_t arguments = 0; // the words after it that are not options
        for (std::size_t j = k + 1; j < words.size(); ++j)
            if (!words[j].starts_with("-")) ++arguments;
        if (always.contains(program)) return program;
        if (repl.contains(program) && arguments == 0 && std::none_of(words.begin() + static_cast<long>(k) + 1, words.end(), [](const std::string& w) {return w == "-c" || w == "-e" || w == "--version" || w == "-V" || w == "-h" || w == "--help";}))
            return program; // a REPL (a script, -c, -e, a version: not)
        if (program == "ssh" && arguments == 1) return program; // a login (a command after the host: not)
        if (program == "docker" || program == "podman" || program == "kubectl")
            for (const std::string& w: words)
                if (w == "-it" || w == "-ti" || w == "-i" || w == "-t") return program; // an interactive container
    }
    return "";
}

_cold void cluster::thread_failed(const char* why)
{
    std::cerr << "xcluster: a thread ended on: " << why << std::endl; // the log of the core (core.log), debug or not
    cluster::debug("thread", std::string("ended on: ") + why);
}
