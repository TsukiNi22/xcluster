/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Upgrade.cpp

File Description:
##  Common tools: the hot upgrade and the restart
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

/* the hot upgrade */
static std::vector<std::string> program_args_;     // NOLINT: this run, as started

static std::atomic<bool> upgrade_wanted_{false};    // NOLINT

static std::atomic<bool> upgrade_restore_{false};   // NOLINT

// xstyle: ignore-next CPP-SINGLE-STATEMENT (its state is private to Tools.cpp)
_cold void cluster::set_program_args(const int argc, char** argv)
{
    program_args_.assign(argv, argv + argc);
}

_cold void cluster::upgrade_request(const bool restore)
{
    upgrade_restore_ = restore;
    upgrade_wanted_ = true;
}

// xstyle: ignore-next CPP-SINGLE-STATEMENT (its state is private to Tools.cpp)
_cold bool cluster::upgrade_requested(void)
{
    return upgrade_wanted_;
}

_cold static void keep_handed_(void)
{
    // the pipes of the agents handed over (handover.json, written by this process): left open through the exec
    const std::optional<cluster::Json> kept = cluster::read_json(cluster::data_dir() / "handover.json");
    if (!kept || kept->value("pid", 0) != ::getpid()) return;
    for (const cluster::Json& one: kept->value("sessions", cluster::Json::object()))
        for (const char* end: {"in", "out", "err"})
            if (const int fd = one.value(end, -1), flags = fd < 0 ? -1 : ::fcntl(fd, F_GETFD); flags != -1) (void)::fcntl(fd, F_SETFD, flags & ~FD_CLOEXEC);
}

_cold void cluster::upgrade_exec(void)
{
    // the binary on disk (the new one) in place of this process: the same arguments; a core: its sessions restored at once
    if (program_args_.empty()) return;
    std::vector<std::string> args = program_args_;
    args[0] = cluster::self_exe().string();
    if (upgrade_restore_ && std::find(args.begin(), args.end(), "--restore") == args.end()) args.push_back("--restore");
    (void)::setenv("XCLUSTER_UPGRADED_FROM", CLUSTER_VERSION, 1);
    std::vector<char*> argv;
    for (std::string& arg: args)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    keep_handed_();
    if (std::getenv("XCLUSTER_TEST") != nullptr && std::getenv("XCLUSTER_TEST_EXEC_FAILS") != nullptr) args[0] += ".missing"; // the tests: a binary that can't start
    argv[0] = args[0].data();
    (void)::execv(args[0].c_str(), argv.data());
    std::cerr << "xcluster: the update failed (" << std::strerror(errno) << "): this version goes on" << std::endl;
    // nothing lost: this version again in this process (its file replaced on disk, /proc/self/exe is still it), the agents taken back
    (void)::unsetenv("XCLUSTER_UPGRADED_FROM");
    (void)::execv("/proc/self/exe", argv.data());
    std::cerr << "xcluster: not started again either (" << std::strerror(errno) << "): start it again" << std::endl;
}

_cold void cluster::restart_exec(const std::string& crashes)
{
    // the watcher after a crash of its core: itself again from the binary on disk (an update installed meanwhile, its core crashed while
    // stopping for it: the new version, never the old one in memory), the same arguments, the sessions restored, its crashes passed on
    // (5 in 10 minutes: no more restarts); back here only when it failed
    if (program_args_.empty()) return;
    std::vector<std::string> args = program_args_;
    args[0] = cluster::self_exe().string();
    if (std::find(args.begin(), args.end(), "--restore") == args.end()) args.push_back("--restore");
    (void)::setenv("XCLUSTER_CRASHES", crashes.c_str(), 1);
    const std::string version = cluster::binary_version(args[0]);
    if (!version.empty() && version != CLUSTER_VERSION) ::setenv("XCLUSTER_UPGRADED_FROM", CLUSTER_VERSION, 1);
    std::vector<char*> argv;
    for (std::string& arg: args)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    (void)::execv(args[0].c_str(), argv.data());
    (void)::unsetenv("XCLUSTER_UPGRADED_FROM");
}

_cold int cluster::version_compare(const std::string& a, const std::string& b)
{
    const std::vector<std::string> x = cluster::split(a, '.');
    const std::vector<std::string> y = cluster::split(b, '.');
    for (std::size_t i = 0; i < std::max(x.size(), y.size()); ++i) {
        const long u = i < x.size() ? std::strtol(x[i].c_str(), nullptr, 10) : 0;
        const long v = i < y.size() ? std::strtol(y[i].c_str(), nullptr, 10) : 0;
        if (u != v) return u < v ? -1 : 1;
    }
    return 0;
}

_cold std::string cluster::upgrade_selftest(const std::filesystem::path& binary)
{
    // the new binary run as a core of its own (own config, data and socket, no global session) and asked its status: an update to a binary
    // that does not start must never replace the running one
    std::error_code error;
    const std::filesystem::path dir = cluster::data_dir() / ("upgrade-test-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir / "cfg", error);
    std::filesystem::create_directories(dir / "data", error);
    std::ofstream(dir / "cfg" / "config.toml") << "[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = \"t\"\nemail = \"t@t.t\"\n[usage]\naccount = false\n";
    const std::string socket = (dir / "sock").string();
    std::string problem;
    const pid_t child = ::fork(); // xstyle: ignore LU-SYSCALL (the new binary tried alone: a process of its own)
    if (child < 0) return "fork failed (" + std::string(std::strerror(errno)) + ")";
    if (child == 0) {
        ::setsid();
        const int null = ::open("/dev/null", O_RDWR);
        if (null >= 0) {
            (void)::dup2(null, 0); // xstyle: ignore LU-SYSCALL (the new binary tried alone: a process of its own)
            (void)::dup2(null, 1); // xstyle: ignore LU-SYSCALL (the new binary tried alone: a process of its own)
            (void)::dup2(null, 2); // xstyle: ignore LU-SYSCALL (the new binary tried alone: a process of its own)
        }
        (void)::setenv("XCLUSTER_CONFIG_DIR", (dir / "cfg").c_str(), 1);
        (void)::setenv("XCLUSTER_DATA_DIR", (dir / "data").c_str(), 1);
        (void)::setenv("XCLUSTER_SOCKET", socket.c_str(), 1);
        (void)::unsetenv("XCLUSTER_UPGRADED_FROM");
        (void)::execl(binary.c_str(), binary.c_str(), "serve", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    bool answered = false;
    for (int i = 0; i < 100 && !answered; ++i) { // 10 s
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        int status = 0;
        if (::waitpid(child, &status, WNOHANG) == child) {
            problem = WIFSIGNALED(status) ? "it crashed at the start (signal " + std::to_string(WTERMSIG(status)) + ")" : "it stopped at the start (exit " + std::to_string(WEXITSTATUS(status)) + ")";
            std::filesystem::remove_all(dir, error);
            return problem;
        }
        const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0); // xstyle: ignore LU-SOCKET (the new binary tried alone: a process of its own)
        if (fd < 0) continue;
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, socket.c_str(), sizeof(address.sun_path) - 1);
        answered = ::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;
        ::close(fd);
    }
    if (!answered) problem = "it did not answer within 10 s";
    (void)::kill(-child, SIGTERM);
    for (int i = 0; i < 30; ++i) { // 3 s to stop, then killed
        int status = 0;
        if (::waitpid(child, &status, WNOHANG) == child) {
            std::filesystem::remove_all(dir, error);
            return problem;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    (void)::kill(-child, SIGKILL);
    (void)::waitpid(child, nullptr, 0);
    std::filesystem::remove_all(dir, error);
    return problem;
}

_cold std::string cluster::binary_version(const std::filesystem::path& binary)
{
    const cluster::Captured got = cluster::capture({binary.string(), "--version"}, "", 10);
    static const std::string head = "xcluster "; // its --version: "xcluster 2.0.0" (whatever its name on this computer)
    const std::size_t at = got.out.find(head);
    if (got.code != 0 || at == std::string::npos) return "";
    const std::size_t from = at + head.size();
    const std::size_t line = got.out.find('\n', from);
    const std::string version = cluster::trim(got.out.substr(from, line == std::string::npos ? std::string::npos : line - from));
    return version.find_first_not_of("0123456789.") == std::string::npos && !version.empty() ? version : "";
}

_cold void cluster::catch_quit_signals(void)
{
    // only a flag here (async signal safe): the interface sees it and quits the normal way (terminal restored, saved)
    for (const int signal: {SIGINT, SIGTERM, SIGHUP, SIGQUIT})
        (void)std::signal(signal, [](int) {cluster::quit_signal = true;});
}
