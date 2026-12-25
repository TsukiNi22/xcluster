/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Paths.cpp

File Description:
##  Common tools: the folders of xcluster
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

/* paths */
_cold std::filesystem::path cluster::expand_home(const std::string& path)
{
    const char* home = std::getenv("HOME");
    if (home && (path == "~" || path.starts_with("~/"))) return std::filesystem::path(home) / path.substr(path.size() > 1 ? 2 : 1);
    return path;
}

_cold std::filesystem::path cluster::config_dir(void)
{
    const char* own = std::getenv("XCLUSTER_CONFIG_DIR");
    if (own && *own) return own;
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    return (xdg && *xdg ? std::filesystem::path(xdg) : cluster::expand_home("~/.config")) / "xcluster";
}

_cold std::filesystem::path cluster::data_dir(void)
{
    const char* own = std::getenv("XCLUSTER_DATA_DIR");
    if (own && *own) return own;
    const char* xdg = std::getenv("XDG_DATA_HOME");
    return (xdg && *xdg ? std::filesystem::path(xdg) : cluster::expand_home("~/.local/share")) / "xcluster";
}

_cold std::filesystem::path cluster::runtime_dir(void)
{
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg && *xdg) return std::filesystem::path(xdg) / "xcluster";
    return std::filesystem::temp_directory_path() / ("xcluster-" + std::to_string(::getuid()));
}

_cold std::filesystem::path cluster::socket_path(void)
{
    const char* env = std::getenv("XCLUSTER_SOCKET");
    if (env && *env) return env;
    return cluster::runtime_dir() / "control.sock";
}

_cold std::filesystem::path cluster::self_exe(void)
{
    std::error_code error;
    std::string exe = std::filesystem::read_symlink("/proc/self/exe", error).string();
    // replaced while running (reinstalled): "<path> (deleted)", the new binary is at <path>
    if (exe.ends_with(" (deleted)")) exe.erase(exe.size() - 10);
    return error ? std::filesystem::path("xcluster") : std::filesystem::path(exe);
}

_cold std::filesystem::path cluster::mcp_exe(void)
{
    const std::filesystem::path small = cluster::self_exe().parent_path() / "xcluster-mcp";
    return ::access(small.c_str(), X_OK) == 0 ? small : cluster::self_exe(); // a build or an install without the helper
}

_cold std::string cluster::short_path(const std::string& path)
{
    const char* home = std::getenv("HOME");
    if (home && *home && path.starts_with(home)) return "~" + path.substr(std::string(home).size());
    return path;
}

_cold void cluster::complete_path(void)
{
    // started by systemd (the service), a desktop file...: PATH without the folders where claude, qwen, opencode live
    const char* current = std::getenv("PATH");
    std::string path = current ? current : "/usr/local/bin:/usr/bin:/bin";
    for (const char* folder: {"~/.local/bin", "~/.npm-global/bin", "~/.opencode/bin", "~/.bun/bin", "~/.cargo/bin", "~/go/bin", "~/.deno/bin", "/usr/local/bin"}) {
        const std::string dir = cluster::expand_home(folder).string();
        const std::vector<std::string> parts = cluster::split(path, ':');
        std::error_code error;
        if (std::find(parts.begin(), parts.end(), dir) == parts.end() && std::filesystem::is_directory(dir, error)) path += ":" + dir;
    }
    (void)::setenv("PATH", path.c_str(), 1);
}
