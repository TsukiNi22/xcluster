/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file aliases.cpp

File Description:
##  The alias registry: the listing of a shell read, the category
##  and default of each alias, the decisions and what a session may
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/tools/Aliases.hpp"
#include <filesystem>
#include <iostream>
#include <unistd.h>
#include <fstream>
#include <cstdlib>
#include <string>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL tools/aliases.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static bool refused_(const std::string& name, const std::string& decision, const std::string& by, const std::string& rights = "undecided")
{
    try {
        (void)cluster::alias_decide(name, decision, by, "", rights);
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

static std::string decision_of_(const std::string& name, std::string* by = nullptr)
{
    for (const cluster::Alias& alias: cluster::alias_list()) {
        if (alias.name != name) continue;
        if (by) *by = alias.by;
        return alias.decision;
    }
    return "none";
}

static void parse_(void)
{
    const std::map<std::string, std::string> names = cluster::alias_parse("-='cd -'\n..='cd ..'\nbv='\\vi'\nsay='echo '\\''a'\\'''\nalias ll='ls -l'\n"
        "OS: Linux = x\nv=nvim\n");
    CHECK(names.size() == 6 && names.at("-") == "cd -" && names.at("..") == "cd .." && names.at("bv") == "\\vi" && names.at("say") == "echo 'a'");
    CHECK(names.at("ll") == "ls -l" && names.at("v") == "nvim");
}

static void defaults_(void)
{
    const std::map<std::string, std::string> shell = {{"ls", "sl"}, {"git", "lock"}, {"vim", "lock"}, {"x", "git pull"}, {"bv", "\\vim"},
        {"xyz_shortcut", "echo a"}, {"xyz_end", "cd /tmp && shutdown now"}};
    CHECK(cluster::alias_category("git", shell) == "dangerous" && cluster::alias_category("x", shell) == "dangerous");
    CHECK(cluster::alias_category("ls", shell) == "replaces" && cluster::alias_category("xyz_shortcut", shell) == "shortcut");
    CHECK(cluster::alias_category("bv", shell) == "shortcut" && cluster::alias_category("xyz_end", shell) == "dangerous");
    CHECK(cluster::alias_standard("vim", "dangerous") == "refuse" && cluster::alias_standard("git", "dangerous") == "bypass");
    CHECK(cluster::alias_standard("ls", "replaces") == "bypass" && cluster::alias_standard("cm", "shortcut") == "keep");
}

static void rights_(const std::filesystem::path& folder)
{
    CHECK(decision_of_("git") == "undecided");
    CHECK(refused_("git", "keep", "session:a"));                  // dangerous: the user only
    CHECK(refused_("git", "bypass", "session:a", "off"));
    (void)cluster::alias_decide("git", "bypass", "session:a", "", "ask");
    std::string by;
    CHECK(decision_of_("git", &by) == "undecided" && by == "session:a");  // proposed only
    (void)cluster::alias_decide("git", "bypass", "session:a");
    CHECK(decision_of_("git") == "bypass" && cluster::alias_decision("git") == "bypass");
    CHECK(refused_("git", "refuse", "session:b"));                // decided
    (void)cluster::alias_decide("git", "keep", "user");
    CHECK(decision_of_("git", &by) == "keep" && by == "user");
    CHECK(refused_("git", "bypass", "session:a") && refused_("nothing-such", "keep", "user") && refused_("git", "maybe", "user"));
    (void)cluster::alias_decide("git", "undecided", "user");
    CHECK(decision_of_("git", &by) == "undecided" && by.empty());
    (void)cluster::alias_decide("ll", "keep", "user");
    std::ofstream(folder / "shell") << "git=lock\nll='rm -r'\n";   // the value changed: to decide again
    std::filesystem::last_write_time(folder / "shell", std::filesystem::file_time_type::clock::now() + std::chrono::seconds(2));
    CHECK(decision_of_("ll") == "undecided" && cluster::alias_decision("ll") == "undecided");
    CHECK(refused_("ll", "bypass", "session:a"));                 // still an entry of the user
    std::ofstream(cluster::aliases_path()) << "{not json";
    CHECK(refused_("git", "bypass", "user"));                     // never written over
}

int aliases_checks(void)
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("xcluster-aliases-" + std::to_string(::getpid()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "shell") << "git=lock\nll='ls -l'\n";
    const char* before = std::getenv("XCLUSTER_CONFIG_DIR");
    const std::string config = before ? before : "";
    (void)::setenv("XCLUSTER_CONFIG_DIR", (folder / "config").c_str(), 1);
    (void)::setenv("XCLUSTER_SHELL_ALIASES", (folder / "shell").c_str(), 1);
    parse_();
    defaults_();
    rights_(folder);
    if (before) (void)::setenv("XCLUSTER_CONFIG_DIR", config.c_str(), 1);
    else (void)::unsetenv("XCLUSTER_CONFIG_DIR");
    (void)::unsetenv("XCLUSTER_SHELL_ALIASES");
    std::filesystem::remove_all(folder);
    return failures;
}
