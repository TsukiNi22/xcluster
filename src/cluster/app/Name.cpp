/**************************************************************\
Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file Name.cpp

File Description:
##  The name of xcluster on this computer: the one shown and its
##  command (~/.local/bin/<name> -> xcluster), with the completions
##  of bash, zsh and fish; only what xcluster name made is removed
\**************************************************************/

/* define */
#define _Exception
#define _Attribute

/* include */
#include <utils/utils.hpp>
#include "cluster/desktop/Icons.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <toml++/toml.hpp>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <cctype>
#include <string>
#include <vector>
#include <mutex>

/* tools */
namespace {
constexpr const char* MARK = "written by xcluster name"; // the files of a name carry it: only those are removed

std::mutex lock_;
std::string shown_ = "xcluster";

_cold std::filesystem::path xdg_(const char* variable, const std::string& fallback)
{
    const char* const value = std::getenv(variable);
    return value != nullptr && *value != '\0' ? std::filesystem::path(value) : cluster::expand_home(fallback);
}

_cold std::filesystem::path link_(const std::string& name) // xstyle: ignore CPP-SINGLE-STATEMENT (helper of this file)
{
    return cluster::expand_home("~/.local/bin") / name;
}

_cold std::vector<std::filesystem::path> completions_(const std::string& name)
{
    // bash (bash-completion loads it for the command), zsh (a function of fpath), fish (loaded for the command)
    const std::filesystem::path share = xdg_("XDG_DATA_HOME", "~/.local/share");
    return {share / "bash-completion" / "completions" / name, share / "zsh" / "site-functions" / ("_" + name),
        xdg_("XDG_CONFIG_HOME", "~/.config") / "fish" / "completions" / (name + ".fish")};
}

_cold bool ours_(const std::filesystem::path& path)
{
    // a command made by xcluster name: a symbolic link to a binary named xcluster
    std::error_code error;
    if (!std::filesystem::is_symlink(path, error)) return false;
    return std::filesystem::read_symlink(path, error).filename() == "xcluster" && !error;
}

_cold bool written_(const std::filesystem::path& path)
{
    // a completion written by xcluster name: its mark in its first lines
    std::ifstream in(path);
    std::string line;
    for (int i = 0; i < 3 && std::getline(in, line); ++i)
        if (line.find(MARK) != std::string::npos) return true;
    return false;
}

_cold void write_(const std::filesystem::path& path, const std::string& text)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    cluster::write_text(path, text);
}

_cold void completions_write_(const std::string& name, std::vector<std::string>& lines)
{
    // the completion of xcluster (its own generator) for the command <name>; zsh and fish only when installed; a file of someone else kept
    const std::vector<std::filesystem::path> files = completions_(name);
    const std::string exe = cluster::self_exe().string();
    const std::string head = "# " + std::string(MARK) + ": the completion of " + name + " (xcluster)\n";
    std::vector<std::string> shells;
    const std::function<bool(const std::filesystem::path&)> free = [&lines](const std::filesystem::path& path) {
        std::error_code error;
        if (!std::filesystem::exists(std::filesystem::symlink_status(path, error)) || written_(path)) return true;
        lines.push_back(path.string() + " exists already (not made by xcluster): kept");
        return false;
    };
    if (const cluster::Captured bash = cluster::capture({exe, "--completion", "bash"}, "", 10); bash.code == 0 && free(files[0])) {
        write_(files[0], head + bash.out + "complete -F _xcluster " + name + "\n");
        shells.push_back("bash");
    }
    if (cluster::has_command("zsh") && free(files[1]))
        if (const cluster::Captured zsh = cluster::capture({exe, "--completion", "zsh"}, "", 10); zsh.code == 0) {
            const std::size_t first = zsh.out.find('\n');
            write_(files[1], "#compdef " + name + "\n" + head + (first == std::string::npos ? "" : zsh.out.substr(first + 1)));
            shells.push_back("zsh");
            std::ifstream rc(cluster::expand_home("~/.zshrc"));
            const std::string text((std::istreambuf_iterator<char>(rc)), std::istreambuf_iterator<char>());
            if (text.find("zsh/site-functions") == std::string::npos)
                lines.push_back("zsh: its completion is in " + files[1].parent_path().string() + ", add it to fpath before compinit in ~/.zshrc");
        }
    if (cluster::has_command("fish") && free(files[2])) {
        write_(files[2], head + "complete -c " + name + " --wraps xcluster\n");
        shells.push_back("fish");
    }
    std::string list;
    for (const std::string& shell: shells)
        list += (list.empty() ? "" : ", ") + shell;
    if (!list.empty()) lines.push_back("its completion: " + list);
}
} // namespace

/* functions */
_cold std::string cluster::display_name(void)
{
    const std::lock_guard<std::mutex> guard(lock_);
    return shown_;
}

_cold std::string cluster::display_named(const std::string& text)
{
    // the word xcluster alone (a space, a parenthesis, a quote around it): its name; inside a word, a path, a file or a command (xcluster-run,
    // ~/.config/xcluster, xcluster.apk, com.xcluster, mcp__xcluster) it stays
    static const std::string word = "xcluster";
    const std::string name = cluster::display_name();
    if (name == word) return text;
    const std::function<bool(std::size_t)> part = [&text](const std::size_t at) {
        return at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_' || text[at] == '-' || text[at] == '/');
    };
    std::string out;
    std::size_t from = 0;
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) {
        const std::size_t end = at + word.size();
        const bool before = at > 0 && (part(at - 1) || text[at - 1] == '.' || text[at - 1] == '@' || text[at - 1] == '~');
        const bool after = part(end) || (end < text.size() && text[end] == '.' && part(end + 1));
        if (before || after) continue;
        out += text.substr(from, at - from) + name;
        from = end;
    }
    return out + text.substr(from);
}

_cold std::string cluster::display_version(const std::string& version)
{
    const std::string name = cluster::display_name();
    return name + " " + version + (name == "xcluster" ? "" : " (xcluster)");
}

_cold void cluster::set_display_name(const std::string& name)
{
    // an invalid name (written by hand in config.toml) is not shown: xcluster
    const std::string shown = cluster::name_valid(name) && !name.empty() && name != "default" ? name : "xcluster";
    const std::lock_guard<std::mutex> guard(lock_);
    shown_ = shown;
}

_cold void cluster::name_load(void)
{
    // nothing written (the full load makes the first files): a missing or broken config.toml leaves the default name
    try {
        const toml::table table = toml::parse_file((cluster::config_dir() / "config.toml").string());
        cluster::set_display_name(table["ui"]["name"].value_or(std::string()));
    } catch (const std::exception&) {
        cluster::set_display_name("");
    }
}

_cold bool cluster::name_valid(const std::string& name)
{
    if (name.empty()) return true;
    if (name.size() > 32 || !std::isalnum(static_cast<unsigned char>(name[0]))) return false;
    return std::all_of(name.begin(), name.end(), [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.';});
}

_cold std::string cluster::name_check(const std::string& name)
{
    if (name.empty() || name == "xcluster") return "";
    if (!cluster::name_valid(name)) return "letters, digits, - _ . only, a letter or a digit first, 32 at most";
    if (name == "default") return "the word of the default name (xcluster name default), not a name";
    const std::filesystem::path link = link_(name);
    std::error_code error;
    if (ours_(link)) return "";
    if (std::filesystem::exists(std::filesystem::symlink_status(link, error))) return link.string() + " exists already (not made by xcluster)";
    if (cluster::has_command(name)) return "the command " + name + " exists already";
    return "";
}

_cold std::string cluster::name_installed(void)
{
    std::ifstream in(cluster::data_dir() / "name");
    std::string name;
    std::getline(in, name);
    return cluster::name_valid(name) ? name : "";
}

_cold cluster::NameApplied cluster::name_apply(const std::string& name)
{
    // the command <name>: a link to this binary in ~/.local/bin, its completions; the ones of the previous name removed (only what
    // xcluster name made); the desktop entry named again. "" or "xcluster": no command of its own
    cluster::NameApplied out;
    const std::string wanted = name == "xcluster" ? "" : name;
    if (const std::string why = cluster::name_check(wanted); !why.empty()) {
        out.ok = false;
        out.lines.push_back(wanted + ": " + why);
        return out;
    }
    const std::string before = cluster::name_installed();
    std::error_code error;
    if (!before.empty() && before != wanted) {
        if (ours_(link_(before))) std::filesystem::remove(link_(before), error);
        for (const std::filesystem::path& file: completions_(before))
            if (written_(file)) std::filesystem::remove(file, error);
        out.lines.push_back("removed: the command " + before + " and its completion");
    }
    if (wanted.empty()) {
        std::filesystem::remove(cluster::data_dir() / "name", error);
        cluster::set_display_name(wanted); // the desktop entry written with it (this process loaded the previous one)
        cluster::install_icon();
        return out;
    }
    const std::filesystem::path link = link_(wanted);
    const std::filesystem::path exe = cluster::self_exe();
    if (!ours_(link) || std::filesystem::read_symlink(link, error) != exe) {
        std::filesystem::create_directories(link.parent_path(), error);
        std::filesystem::remove(link, error); // ours only: name_check refused any other file
        error.clear();
        std::filesystem::create_symlink(exe, link, error);
        if (error) {
            out.ok = false;
            out.lines.push_back("the command " + wanted + " not made (" + link.string() + "): " + error.message());
            return out;
        }
    }
    out.lines.push_back("the command " + wanted + ": " + link.string() + " -> " + exe.string());
    completions_write_(wanted, out.lines);
    write_(cluster::data_dir() / "name", wanted + "\n");
    const char* const path = std::getenv("PATH");
    const std::string dirs = ":" + std::string(path != nullptr ? path : "") + ":";
    if (dirs.find(":" + link.parent_path().string() + ":") == std::string::npos && dirs.find(":" + link.parent_path().string() + "/:") == std::string::npos)
        out.lines.push_back(link.parent_path().string() + " is not in PATH: add it to call " + wanted);
    cluster::set_display_name(wanted); // the desktop entry written with it (this process loaded the previous one)
    cluster::install_icon();
    return out;
}
