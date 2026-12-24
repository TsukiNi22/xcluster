/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Files.cpp

File Description:
##  Common tools: files, terminal, clipboard, git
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

#define JSON_DEPTH 512 // far more than any message; far less than a stack

/* json files */
_cold std::optional<cluster::Json> cluster::read_json(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file) return std::nullopt;
    try {
        return cluster::json_parse(file);
    } catch (const cluster::Json::exception&) {
        return std::nullopt;
    }
}

_cold void cluster::private_dir(const std::filesystem::path& dir)
{
    // the conversations, the history, the config and the keys of the web: this user only (the home folder is often 0755)
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    ::chmod(dir.c_str(), S_IRWXU);
}

_cold std::filesystem::path cluster::private_temp(const std::string& name)
{
    // a temporary file of this user alone (/tmp: its name guessed, its content read by the others)
    const std::filesystem::path dir = cluster::runtime_dir() / "tmp";
    cluster::private_dir(cluster::runtime_dir());
    cluster::private_dir(dir);
    return dir / name;
}

_cold bool cluster::hidden_path(const std::string& path)
{
    // a component starting with a dot (the keys, the configs, the credentials of everything), the folders of xcluster; as it is
    // written and where it really is (a link to ~/.ssh is ~/.ssh)
    if (path.empty()) return false;
    if (path.find('\0') != std::string::npos) return true; // never a real path: the kernel stops at it, the normal form reads past it (~/.bashrc\0/../../x.md is /x.md)
    std::error_code error;
    const std::filesystem::path written = std::filesystem::absolute(cluster::expand_home(path), error);
    const std::filesystem::path full = written.lexically_normal();
    const std::filesystem::path real = std::filesystem::weakly_canonical(written, error); // as written: a .. after a link is the parent of its target, the normal form has dropped the link
    for (const std::filesystem::path& each: {full, real}) {
        // the secrets of the running processes, the devices: never a file to show (/proc/self/environ: the keys of this core)
        if (each.string().starts_with("/proc/") || each.string().starts_with("/sys/") || each.string().starts_with("/dev/")) return true;
        for (const std::filesystem::path& part: each)
            if (part.string().size() > 1 && part.string().starts_with(".")) return true;
        if (each.string().starts_with(cluster::config_dir().string()) || each.string().starts_with(cluster::data_dir().string())) return true;
    }
    return false;
}

_cold static void replace_file_(const std::filesystem::path& path, const std::string& text, const mode_t mode)
{
    // written whole next to it, then in its place at once: never half a file after a crash, never two writers in one temporary file
    // (a state.json of both, unreadable at the next start)
    static std::atomic<std::uint64_t> counter{0};
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::filesystem::path tmp = path.string() + ".tmp." + std::to_string(::getpid()) + "." + std::to_string(++counter);
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (fd < 0) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, tmp.string() + ": " + std::strerror(errno));
    bool written = true;
    for (std::size_t at = 0; written && at < text.size();) {
        const ssize_t size = ::write(fd, text.data() + at, text.size() - at);
        if (size < 0 && errno == EINTR) continue;
        written = size > 0;
        at += written ? static_cast<std::size_t>(size) : 0;
    }
    ::close(fd);
    if (written) std::filesystem::rename(tmp, path, error);
    if (!written || error) {
        const std::string why = written ? error.message() : std::string(std::strerror(errno));
        std::filesystem::remove(tmp, error);
        throw utils::exception::ErrorException(utils::exception::InternalCode::Write, path.string() + ": " + why);
    }
}

_cold void cluster::write_json(const std::filesystem::path& path, const cluster::Json& data) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    replace_file_(path, data.dump(2, ' ', false, cluster::JSON_LENIENT) + "\n", S_IRUSR | S_IWUSR); // what xcluster keeps: this user only
}

_cold void cluster::write_text(const std::filesystem::path& path, const std::string& text)
{
    struct stat info{};
    replace_file_(path, text, ::stat(path.c_str(), &info) == 0 ? static_cast<mode_t>(info.st_mode & 07777) : static_cast<mode_t>(S_IRUSR | S_IWUSR)); // a file of the user: its mode kept
}

_cold std::string cluster::host_name(void)
{
    std::array<char, 256> name{};
    if (::gethostname(name.data(), name.size() - 1) != 0) return "this computer";
    return name.data();
}

_cold std::string cluster::git_branch(const std::filesystem::path& folder)
{
    // .git/HEAD of the folder or of one above (a worktree: its gitdir file)
    std::error_code error;
    for (std::filesystem::path dir = std::filesystem::weakly_canonical(folder, error); !dir.empty(); dir = dir.parent_path()) {
        const std::filesystem::path git = dir / ".git";
        std::filesystem::path head = git / "HEAD";
        if (std::filesystem::is_regular_file(git, error)) { // a worktree: "gitdir: <path>"
            std::ifstream in(git);
            std::string line;
            std::getline(in, line);
            if (line.starts_with("gitdir: ")) head = std::filesystem::path(cluster::trim(line.substr(8))) / "HEAD";
        }
        if (std::filesystem::is_regular_file(head, error)) {
            std::ifstream in(head);
            std::string line;
            std::getline(in, line);
            if (line.starts_with("ref: refs/heads/")) return cluster::trim(line.substr(16));
            return line.size() >= 7 ? "detached " + line.substr(0, 7) : "";
        }
        if (dir == dir.root_path()) break;
    }
    return "";
}

_cold void cluster::open_folder(const std::filesystem::path& folder)
{
    cluster::detach({"xdg-open", folder.string()});
}

_cold std::string cluster::open_terminal(const std::filesystem::path& folder)
{
    // the first terminal installed, opened in this folder
    const std::string dir = folder.string();
    const std::vector<std::pair<std::string, std::vector<std::string>>> terminals = {
        {"ptyxis", {"ptyxis", "--new-window", "--working-directory=" + dir}}, {"gnome-terminal", {"gnome-terminal", "--working-directory=" + dir}},
        {"kgx", {"kgx", "--working-directory=" + dir}}, {"kitty", {"kitty", "--directory", dir}}, {"konsole", {"konsole", "--workdir", dir}},
        {"alacritty", {"alacritty", "--working-directory", dir}}, {"wezterm", {"wezterm", "start", "--cwd", dir}}, {"foot", {"foot", "--working-directory=" + dir}},
        {"xterm", {"xterm", "-e", "sh", "-c", "cd \"$0\" && exec \"${SHELL:-sh}\"", dir}}};
    for (const auto &[name, command]: terminals)
        if (cluster::has_command(name)) {
            cluster::detach(command);
            return name;
        }
    return "";
}

_cold bool cluster::copy_text(const std::string& text)
{
    // the clipboard of the desktop: Wayland (wl-copy), else X11 (xclip, xsel: the text given on their input)
    if (std::getenv("WAYLAND_DISPLAY") != nullptr && cluster::has_command("wl-copy")) return cluster::tools_detail::detach_fed_({"wl-copy"}, text);
    for (const char* tool: {"xclip -selection clipboard", "xsel --clipboard --input"})
        if (std::getenv("DISPLAY") != nullptr && cluster::has_command(cluster::split(tool, ' ')[0])) return cluster::tools_detail::detach_fed_(cluster::split(tool, ' '), text);
    return false;
}

_cold std::string cluster::build_id(void)
{
    // read once, at the start: the binary installed again meanwhile is another build (its date changed)
    static const std::string id = []() {
        struct stat info{};
        const std::int64_t seconds = ::stat(cluster::self_exe().c_str(), &info) == 0 ? static_cast<std::int64_t>(info.st_mtime) : 0; // unix time
        return std::string(CLUSTER_VERSION) + "+" + std::to_string(seconds);
    }();
    return id;
}

_cold std::string cluster::open_terminal_command(const std::filesystem::path& folder, const std::string& command)
{
    // a terminal emulator running the command in the folder, kept open at its end (Enter closes it)
    const std::string dir = folder.string();
    const std::string run = command + "; printf '\\n[done: Enter closes this terminal] '; read answer";
    const std::vector<std::pair<std::string, std::vector<std::string>>> terminals = {
        {"ptyxis", {"ptyxis", "--new-window", "--working-directory=" + dir, "--", "sh", "-c", run}}, {"gnome-terminal", {"gnome-terminal", "--working-directory=" + dir, "--", "sh", "-c", run}},
        {"kgx", {"kgx", "--working-directory=" + dir, "-e", "sh -c '" + run + "'"}}, {"kitty", {"kitty", "--directory", dir, "sh", "-c", run}},
        {"konsole", {"konsole", "--workdir", dir, "-e", "sh", "-c", run}}, {"alacritty", {"alacritty", "--working-directory", dir, "-e", "sh", "-c", run}},
        {"wezterm", {"wezterm", "start", "--cwd", dir, "--", "sh", "-c", run}}, {"foot", {"foot", "--working-directory=" + dir, "sh", "-c", run}},
        {"xterm", {"xterm", "-e", "sh", "-c", "cd \"$0\" && " + run, dir}}};
    for (const auto &[name, argv]: terminals)
        if (cluster::has_command(name)) {
            cluster::detach(argv);
            return name;
        }
    return "";
}

cluster::Json cluster::json_parse(const std::string& text, const std::nullptr_t callback, const bool exceptions)
{
    std::size_t depth = 0;
    bool inside = false; // a string
    for (std::size_t at = 0; at < text.size(); ++at) {
        const char c = text[at];
        if (inside) {
            if (c == '\\') ++at;
            else if (c == '"') inside = false;
        } else if (c == '"') {
            inside = true;
        } else if (c == '[' || c == '{') {
            if (++depth <= JSON_DEPTH) continue;
            if (!exceptions) return cluster::Json(cluster::Json::value_t::discarded);
            throw cluster::Json::parse_error::create(101, at, "JSON nested too deep", nullptr);
        } else if ((c == ']' || c == '}') && depth > 0) {
            --depth;
        }
    }
    return cluster::Json::parse(text, callback, exceptions);
}

cluster::Json cluster::json_parse(std::istream& in, const std::nullptr_t callback, const bool exceptions) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::json_parse(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()), callback, exceptions);
}

_cold std::string cluster::read_small(const std::string& path)
{
    try {
        std::ifstream in(path);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    } catch (const std::exception&) {
        return std::string(); // ESRCH: the process ended between the open and the read
    }
}

_cold std::string cluster::read_end(const std::string& path, const std::size_t size)
{
    // the output of a shell can be gigabytes, and is read at each frame: never whole. Its path comes from the agent: a fifo must not block the open, a device must not be read
    const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd == -1) return std::string();
    struct stat info{};
    std::string text;
    if (::fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0) {
        const std::uint64_t length = static_cast<std::uint64_t>(info.st_size);
        const std::uint64_t from = length > size ? length - size : 0;
        text.resize(static_cast<std::size_t>(length - from));
        std::size_t done = 0;
        while (done < text.size()) {
            const ssize_t got = ::pread(fd, text.data() + done, text.size() - done, static_cast<off_t>(from + done));
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) break;
            done += static_cast<std::size_t>(got);
        }
        text.resize(done);
    }
    (void)::close(fd);
    return text;
}
