/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Regex.cpp

File Description:
##  Common tools: regexes and command matching bounded
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/base/Tools.hpp"
#include <ftxui/screen/string.hpp>
#include <sys/utsname.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <algorithm>
#include <string_view>
#include <sys/un.h>
#include <unistd.h>
#include <csignal>
#include <cerrno>
#include <fcntl.h>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <array>
#include <ctime>
#include <set>
#include <map>
#include <regex>
#include <functional>
#include "cluster/base/ToolsShared.hpp"

namespace {

    // the compiler of std::regex recurses on each parenthesis and each term (50 000 "(": the stack gone, a SIGSEGV of the core)
    constexpr std::size_t REGEX_SIZE = 512;

    constexpr int REGEX_DEPTH = 64;

    // what a back-reference needs (the backtracking executor): its frames grow with the text, without the bound of the other one
    constexpr std::size_t REGEX_BACKTRACK_TEXT = 16384;

    // A position in the text searched, each step counted (a character read, a comparison): std::regex has no limit of its own ("(a*)*b" over 40 letters never ends, "a*b" over
    // a megabyte takes hours: a thread at full speed for each request). Past its budget: stopped at the next character read (std::regex_error)
    class ReadCounted {
        private:
            const char* _at = nullptr;
            std::int64_t* _left = nullptr;

        public:
            using iterator_category = std::bidirectional_iterator_tag;
            using value_type = char;
            using difference_type = std::ptrdiff_t;
            using pointer = const char*;
            using reference = const char&;

            ReadCounted(void) = default;
            ReadCounted(const char* at, std::int64_t* left): _at(at), _left(left) {}

            reference operator*(void) const
            {
                if (--*this->_left < 0) throw std::regex_error(std::regex_constants::error_complexity);
                return *this->_at;
            }

            ReadCounted& operator++(void)
            {
                ++this->_at;
                return *this;
            }

            ReadCounted operator++(int)
            {
                const ReadCounted before = *this;
                ++this->_at;
                return before;
            }

            ReadCounted& operator--(void)
            {
                --this->_at;
                return *this;
            }

            ReadCounted operator--(int)
            {
                const ReadCounted before = *this;
                --this->_at;
                return before;
            }

            bool operator==(const ReadCounted& other) const
            {
                --*this->_left; // never thrown from here: libstdc++ compares in its noexcept functions
                return this->_at == other._at;
            }
    };

    // what a replacement writes, on the same budget (the text "$&$&$&..." or a new text of a megabyte for each letter: gigabytes for a small request)
    class WriteCounted {
        private:
            std::string* _out = nullptr;
            std::int64_t* _left = nullptr;

        public:
            using iterator_category = std::output_iterator_tag;
            using value_type = void;
            using difference_type = std::ptrdiff_t;
            using pointer = void;
            using reference = void;

            WriteCounted(std::string* out, std::int64_t* left): _out(out), _left(left) {}

            WriteCounted& operator=(const char c)
            {
                if (--*this->_left < 0) throw std::regex_error(std::regex_constants::error_complexity);
                this->_out->push_back(c);
                return *this;
            }

            WriteCounted& operator*(void)  {return *this;};
            WriteCounted& operator++(void) {return *this;};
            WriteCounted operator++(int)   {return *this;};
    };

} // namespace

_cold static void regex_bounds_(const std::string& pattern)
{
    if (pattern.size() > REGEX_SIZE) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a regex of " + std::to_string(REGEX_SIZE) + " characters at most, not " + std::to_string(pattern.size()));
    int depth = 0;
    bool inside = false; // between [ and ]: a parenthesis is a character there
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char c = pattern[i];
        if (c == '\\') ++i;
        else if (inside) inside = c != ']';
        else if (c == '[') inside = true;
        else if (c == ')') depth = std::max(0, depth - 1);
        else if (c == '(' && ++depth > REGEX_DEPTH) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a regex of " + std::to_string(REGEX_DEPTH) + " levels of parentheses at most");
    }
}

_cold static std::regex regex_built_(const std::string& pattern, const std::regex::flag_type flags, const std::size_t text)
{
    // the polynomial executor of libstdc++: its memory is the size of the pattern, whatever the text (the backtracking one stacks frames for each character); a back-reference
    // only exists in the other one, refused here by the compiler: there on a small text
    regex_bounds_(pattern);
    try {
        return std::regex(pattern, flags | std::regex_constants::__polynomial);
    } catch (const std::regex_error& e) {
        if (e.code() != std::regex_constants::error_complexity) throw;
    }
    if (text > REGEX_BACKTRACK_TEXT) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "a regex with a back-reference: on " + std::to_string(REGEX_BACKTRACK_TEXT) + " characters of text at most");
    return std::regex(pattern, flags);
}

_nodiscard static std::int64_t regex_budget_(const std::size_t text)
{
    // a few seconds at most, over any pattern (a search over a long text and its copies: about 8 steps a character, in what it gets for its size)
    return 10000000 + 16 * static_cast<std::int64_t>(text);
}

// xstyle: ignore-next CPP-SINGLE-STATEMENT (regex_built_ is only in this file, <regex> not in its header)
_cold void cluster::regex_check(const std::string& pattern)
{
    (void)regex_built_(pattern, std::regex::ECMAScript, 0);
}

_cold bool cluster::regex_found(const std::string& pattern, const std::string& text)
{
    const std::regex compiled = regex_built_(pattern, std::regex::ECMAScript, text.size());
    std::int64_t left = regex_budget_(text.size());
    return std::regex_search(ReadCounted(text.data(), &left), ReadCounted(text.data() + text.size(), &left), compiled);
}

_cold std::string cluster::regex_changed(const std::string& pattern, const std::string& text, const std::string& format, const bool icase, const bool all)
{
    const std::regex compiled = regex_built_(pattern, icase ? std::regex::ECMAScript | std::regex::icase : std::regex::ECMAScript, text.size());
    std::int64_t left = regex_budget_(text.size());
    std::string changed;
    (void)std::regex_replace(WriteCounted(&changed, &left), ReadCounted(text.data(), &left), ReadCounted(text.data() + text.size(), &left), compiled, format,
        all ? std::regex_constants::format_default : std::regex_constants::format_first_only);
    return changed;
}

/* command triggers */
_cold cluster::CommandMatch cluster::command_match(const cluster::Json& options)
{
    // the output wanted (stdout: exactly, contains, regex), the exit code wanted (code), how often (every: seconds, "constantly"),
    // when to give up (fail_after: failures in a row, 1 = the first)
    const std::function<void(const std::string&)> bad = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    };
    cluster::CommandMatch match;
    if (!options.is_object()) return match;
    const std::function<std::string(const char*)> text = [&](const char* key) {
        return options.contains(key) && options[key].is_string() ? options[key].get<std::string>() : options.contains(key) && options[key].is_number() ? options[key].dump() : std::string();
    };
    match.out = cluster::trim(!text("stdout").empty() ? text("stdout") : text("output"));
    match.contains = text("contains");
    match.regex = text("regex");
    if (!match.regex.empty()) {
        try {
            cluster::regex_check(match.regex);
        } catch (const std::regex_error& e) {
            bad("regex " + cluster::one_line(match.regex, 120) + ": " + e.what());
        }
    }
    if (options.contains("code")) {
        if (!options["code"].is_number_integer()) bad("code: an exit code (0-255)");
        match.code = options["code"].get<int>();
        match.codeAsked = true;
    }
    if (options.contains("every")) {
        const cluster::Json& every = options["every"];
        if (every.is_string() && cluster::lower(every.get<std::string>()) == "constantly") match.every = 2;
        else if (every.is_number()) match.every = std::max(2, every.get<int>());
        else bad("every: seconds between two checks, or \"constantly\"");
    }
    if (options.contains("fail_after")) {
        if (!options["fail_after"].is_number_integer() || options["fail_after"].get<int>() < 0) bad("fail_after: failures in a row before giving up (0: never, 1: the first)");
        match.failAfter = options["fail_after"].get<int>();
    }
    return match;
}

_cold cluster::CommandVerdict cluster::command_check(const std::string& command, cluster::CommandMatch& match)
{
    // met: the code wanted and the output wanted; a failure: it could not run, or (no code asked) it exited with another code than 0;
    // anything else: not yet (it ran fine, its value is not the one wanted)
    const cluster::Captured run = cluster::capture({"/bin/sh", "-c", command}, "", 30);
    const std::string out = cluster::trim(run.out);
    bool output = (match.out.empty() || out == match.out) && (match.contains.empty() || out.find(match.contains) != std::string::npos);
    std::string refused; // a pattern saved before these limits, too much work on this output: not met, told
    if (output && !match.regex.empty()) {
        try {
            output = cluster::regex_found(match.regex, out);
        } catch (const utils::exception::IException& e) {
            output = false;
            refused = e.info();
        } catch (const std::exception& e) {
            output = false;
            refused = e.what();
        }
    }
    if (run.code == match.code && output) {
        match.failures = 0;
        match.last = "met: " + cluster::one_line(out, 120);
        return cluster::CommandVerdict::Met;
    }
    const bool failed = run.code < 0 || (!match.codeAsked && run.code != 0);
    if (!failed) {
        match.failures = 0;
        match.last = "exited " + std::to_string(run.code) + ": " + cluster::one_line(out, 120) + (refused.empty() ? "" : " (its regex: " + refused + ")");
        return cluster::CommandVerdict::NotYet;
    }
    ++match.failures;
    match.last = (run.code < 0 ? std::string("could not run / timed out") : "failed (exit " + std::to_string(run.code) + ")") + ": " + cluster::one_line(out, 120);
    return match.failAfter > 0 && match.failures >= match.failAfter ? cluster::CommandVerdict::GaveUp : cluster::CommandVerdict::Failed;
}

_cold std::string cluster::command_label(const std::string& text)
{
    // what a background command / agent does, judged from its command or its task: stopped and run again by an update only when safe
    // (a build, tests, a search, a server: run again from the start, nothing lost); dangerous: it changes things outside or cannot be
    // run twice (a push, a deploy, a removal, root, a migration, a publish, a payment, a message sent...)
    static const std::regex danger(R"((^|[^\w-])(git\s+(push|reset\s+--hard|clean|rebase|commit|tag)|rm\s+-[a-z]*[rf]|sudo|pkexec|dd\s+if=|mkfs|shred|truncate|kill(all)?|pkill|systemctl|reboot|shutdown|deploy|publish|release|upload|[\w-]*migrat[\w-]*|alembic\s+upgrade|drop\s+table|delete\s+from|terraform\s+apply|kubectl\s+(apply|delete)|helm\s+(install|upgrade)|docker\s+(push|rm|system\s+prune)|npm\s+publish|cargo\s+publish|twine|scp|rsync|ssh|curl[^|]*\|\s*(ba)?sh|wget[^|]*\|\s*(ba)?sh|mail|send|pay|transfer|format|wipe|overwrite|install)($|[^\w]))",
        std::regex::icase | std::regex::ECMAScript);
    return std::regex_search(text, danger) ? "dangerous" : "safe";
}

_cold cluster::Json cluster::command_match_json(const cluster::CommandMatch& match)
{
    cluster::Json out = {{"every", match.every}};
    if (!match.out.empty()) out["stdout"] = match.out;
    if (!match.contains.empty()) out["contains"] = match.contains;
    if (!match.regex.empty()) out["regex"] = match.regex;
    if (match.codeAsked) out["code"] = match.code;
    if (match.failAfter > 0) out["fail_after"] = match.failAfter;
    if (match.failures > 0) out["failures"] = match.failures;
    if (!match.last.empty()) out["last"] = match.last;
    return out;
}
