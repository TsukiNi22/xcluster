/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Format.cpp

File Description:
##  Common tools: sizes, costs, times, rows fitted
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

std::string cluster::context_color(const std::string& part)
{
    // near the colours of /context in Claude Code, the same in every interface
    static const std::map<std::string, std::string> colors = {{"system_prompt", "#9696a0"}, {"system_tools", "#6e78aa"}, {"mcp_tools", "#4aba6a"},
        {"mcp_instructions", "#2e8c50"}, {"custom_agents", "#577df7"}, {"memory_files", "#d77757"}, {"skills", "#e6b428"}, {"messages", "#b18cff"}};
    const std::map<std::string, std::string>::const_iterator found = colors.find(part);
    return found == colors.end() ? std::string() : found->second;
}

/* format */
std::string cluster::human_tokens(const std::int64_t tokens)
{
    std::ostringstream out;
    if (tokens < 1000) return std::to_string(tokens);
    if (tokens < 1000000) out << std::fixed << std::setprecision(tokens < 10000 ? 1 : 0) << tokens / 1000.0 << "k";
    else out << std::fixed << std::setprecision(1) << tokens / 1000000.0 << "M";
    return out.str();
}

std::string cluster::human_cost(const double usd)
{
    std::ostringstream out;
    out << "$" << std::fixed << std::setprecision(usd < 1.0 ? 3 : 2) << usd;
    return out.str();
}

std::string cluster::human_age(const std::int64_t time)
{
    const std::int64_t age = std::max<std::int64_t>(0, cluster::now() - time);
    if (age < 60) return std::to_string(age) + "s";
    if (age < 3600) return std::to_string(age / 60) + "m";
    if (age < 86400) return std::to_string(age / 3600) + "h";
    return std::to_string(age / 86400) + "d";
}

std::string cluster::left_time(const std::int64_t at)
{
    const std::int64_t left = at - cluster::now();
    if (at <= 0 || left <= 0) return "";
    if (left >= 86400) return std::to_string(left / 86400) + "d" + std::to_string(left % 86400 / 3600) + "h";
    if (left >= 3600) return std::to_string(left / 3600) + "h" + std::to_string(left % 3600 / 60) + "m";
    if (left >= 60) return std::to_string(left / 60) + "m" + std::to_string(left % 60) + "s";
    return std::to_string(left) + "s";
}

std::string cluster::clock_time(const std::int64_t time)
{
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm tm{};
    ::localtime_r(&t, &tm);
    std::ostringstream out;
    out << std::put_time(&tm, "%H:%M");
    return out.str();
}

_cold std::vector<std::pair<std::string, std::string>> cluster::fit_rows(const std::string& key, const std::string& value, const std::size_t width)
{
    // cells counted as UTF-8 characters
    const std::function<std::size_t(const std::string&)> cells = [](const std::string& text) {
        return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](const char c) {return (static_cast<unsigned char>(c) & 0xC0) != 0x80;}));
    };
    const std::function<std::string(const std::string&)> cut = [&cells, width](const std::string& text) {
        if (cells(text) <= width) return text;
        std::size_t end = 0;
        for (std::size_t seen = 0; end < text.size(); ++end)
            if ((static_cast<unsigned char>(text[end]) & 0xC0) != 0x80 && ++seen == width) break;
        return text.substr(0, end) + "…";
    };
    if (value.empty()) return {{cut(key), ""}};
    if (cells(key) + 1 + cells(value) <= width) return {{key, value}};
    std::vector<std::pair<std::string, std::string>> rows = {{cut(key), ""}};
    std::istringstream words(value);
    std::string row;
    for (std::string word; words >> word;) {
        if (!row.empty() && cells(row) + 1 + cells(word) > width) rows.emplace_back("", cut(std::exchange(row, "")));
        row += (row.empty() ? "" : " ") + word;
    }
    if (!row.empty()) rows.emplace_back("", cut(row));
    return rows;
}

_cold static bool in_fence_(const std::string& text, const std::size_t at)
{
    std::size_t fences = 0;
    for (std::size_t f = text.find("```"); f != std::string::npos && f < at; f = text.find("```", f + 3))
        ++fences;
    return fences % 2 == 1;
}

_cold bool cluster::in_code(const std::string& text, const std::size_t at)
{
    const std::size_t end = std::min(at, text.size());
    const std::size_t line = end == 0 ? std::string::npos : text.rfind('\n', end - 1);
    const std::size_t from = line == std::string::npos ? 0 : line + 1;
    return in_fence_(text, end) || std::count(text.begin() + static_cast<std::ptrdiff_t>(from), text.begin() + static_cast<std::ptrdiff_t>(end), '`') % 2 == 1;
}

_cold std::size_t cluster::category_word(const std::string& text, const std::size_t at)
{
    // at the start of a word, followed by a letter; not a path or an expression of a shell after it, not a variable (capitals only)
    const std::function<bool(const unsigned char)> part = [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80;};
    if (at + 1 >= text.size() || text[at] != '$' || (at > 0 && text[at - 1] != ' ' && text[at - 1] != '\n')) return 0;
    if (const unsigned char first = static_cast<unsigned char>(text[at + 1]); !std::isalpha(first) && first < 0x80) return 0;
    std::size_t end = at + 1;
    while (end < text.size() && part(static_cast<unsigned char>(text[end])))
        ++end;
    if (end < text.size() && std::string_view("/{(=[").find(text[end]) != std::string_view::npos) return 0;
    while (end > at + 1 && text[end - 1] == '.') // the end of a sentence
        --end;
    const bool variable = std::none_of(text.begin() + static_cast<std::ptrdiff_t>(at + 1), text.begin() + static_cast<std::ptrdiff_t>(end), [](const char c) {
        return std::islower(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80;});
    return variable || in_fence_(text, at) ? 0 : end;
}

std::string cluster::cell_cut(const std::string& text, const std::size_t width)
{
    // cells, not bytes: an accent is 1 cell, an ideogram 2, never cut in the middle
    if (static_cast<std::size_t>(std::max(0, ftxui::string_width(text))) <= width) return text;
    std::string out;
    std::size_t used = 0;
    for (const std::string& glyph: ftxui::Utf8ToGlyphs(text)) {
        const std::size_t cells = static_cast<std::size_t>(std::max(0, ftxui::string_width(glyph)));
        if (used + cells + 1 > width) break;
        out += glyph;
        used += cells;
    }
    return out + "…";
}

cluster::RowFit cluster::row_fit(const std::size_t width, const std::size_t lead, const std::string& name, const std::string& tasks,
    const std::string& tokens, const std::size_t badge)
{
    const std::function<std::size_t(const std::string&)> cells = [](const std::string& text) {return static_cast<std::size_t>(std::max(0, ftxui::string_width(text)));};
    // the label narrower: "73.0M (2.8% 7d)" -> "73.0M 2.8% 7d" -> "73.0M 2.8%" -> "73.0M"
    std::vector<std::string> labels = {tokens};
    std::string bare = tokens;
    if (const std::size_t open = tokens.rfind(" ("); open != std::string::npos && tokens.ends_with(')')) {
        const std::string inside = tokens.substr(open + 2, tokens.size() - open - 3);
        const std::size_t slash = inside.rfind("/ ");
        const std::string detail = slash == std::string::npos ? inside : inside.substr(slash + 2); // "14k / 1.0%": the share alone
        bare = tokens.substr(0, open);
        labels.push_back(bare + " " + detail);
        if (const std::size_t window = detail.find(' '); window != std::string::npos) labels.push_back(bare + " " + detail.substr(0, window));
    }
    const std::size_t rest = lead + (badge > 0 ? badge + 2 : 0);
    const std::function<bool(const std::string&, const std::string&, const bool)> fits = [&](const std::string& shown, const std::string& label, const bool up) {
        return rest + cells(shown) + (up && !tasks.empty() ? cells(tasks) + 2 : 0) + 2 + cells(label) <= width;
    };
    for (const std::string& label: labels)
        if (fits(name, label, true)) return {name, label, false};
    for (const std::string& label: labels)
        if (fits(name, label, false)) return {name, label, !tasks.empty()};
    // the name cut: with the widest label leaving it 14 cells, else at least 3 of its cells and the ellipsis
    for (const std::string& label: labels) {
        const std::size_t taken = rest + 2 + cells(label);
        if (width >= taken + std::min<std::size_t>(cells(name), 14)) return {cluster::cell_cut(name, width - taken), label, !tasks.empty()};
    }
    for (const std::string& label: {labels.back(), bare}) {
        const std::size_t taken = rest + 2 + cells(label);
        if (width >= taken + std::min<std::size_t>(cells(name), 4)) return {cluster::cell_cut(name, width - taken), label, !tasks.empty()};
    }
    return {cluster::cell_cut(name, 4), bare, !tasks.empty()};
}

cluster::ListFit cluster::list_fit(const std::vector<cluster::ListRow>& rows, const std::size_t shown, const std::size_t first, const int height,
    const bool follow)
{
    cluster::ListFit fit;
    const std::size_t count = rows.size();
    // everything in the room: the whole rows if they can, else the idle ones then all but the shown on one line
    for (fit.level = 0; fit.level <= 2; ++fit.level) {
        int total = 0;
        for (std::size_t i = 0; i < count; ++i)
            total += (i == 0 ? rows[i].top : rows[i].lead) + fit.lines(rows[i], i == shown);
        if (total <= height) {
            fit.last = count;
            return fit;
        }
    }
    // tiny: the shown one too on one line when whole it pushes a "more" line out
    fit.level = shown < count && (shown > 0 ? 1 : 0) + rows[shown].full + (shown + 1 < count ? 1 : 0) > height ? 3 : 2;
    // a first row whose heads would push it, or a "more" line, out of a tiny room
    const std::function<bool(const std::size_t)> bare = [&](const std::size_t from) {
        return (from > 0 ? 1 : 0) + rows[from].top + fit.lines(rows[from], from == shown) + (from + 1 < count ? 1 : 0) > height;
    };
    // one past the last row drawn from a first one (at least that one)
    const std::function<std::size_t(const std::size_t)> end = [&](const std::size_t from) {
        int used = (from > 0 ? 1 : 0) + (bare(from) ? 0 : rows[from].top) + fit.lines(rows[from], from == shown);
        std::size_t i = from + 1;
        for (; i < count; ++i) {
            used += rows[i].lead + fit.lines(rows[i], i == shown);
            if (used + (i + 1 < count ? 1 : 0) > height) break;
        }
        return i;
    };
    std::size_t most = count - 1; // the furthest first: the one from which the last row is reached
    while (most > 0 && end(most - 1) == count)
        --most;
    fit.first = std::min(first, most);
    if (follow && shown < count) {
        if (shown < fit.first) fit.first = shown;
        while (fit.first < shown && end(fit.first) <= shown)
            ++fit.first;
    }
    fit.last = end(fit.first);
    fit.bare = bare(fit.first);
    return fit;
}

_cold std::int64_t cluster::next_clock(const std::string& hhmm)
{
    int hour = 0;
    int minute = 0;
    char colon = 0;
    std::istringstream in(hhmm);
    if (!(in >> hour >> colon >> minute) || colon != ':' || hour < 0 || hour > 23 || minute < 0 || minute > 59) return 0;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    local.tm_hour = hour;
    local.tm_min = minute;
    local.tm_sec = 0;
    local.tm_isdst = -1;
    std::time_t at = std::mktime(&local);
    if (at <= now) {
        ++local.tm_mday;
        local.tm_isdst = -1;
        at = std::mktime(&local);
    }
    return static_cast<std::int64_t>(at);
}

/* processes */
_cold bool cluster::has_command(const std::string& name)
{
    if (name.find('/') != std::string::npos) return ::access(cluster::expand_home(name).c_str(), X_OK) == 0;
    const char* path = std::getenv("PATH");
    if (!path) return false;
    for (const std::string& dir: cluster::split(path, ':'))
        if (::access((std::filesystem::path(dir) / name).c_str(), X_OK) == 0) return true;
    return false;
}

_cold std::string cluster::size_text(const std::uint64_t bytes)
{
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
    const std::uint64_t tenths = bytes * 10 / (1024 * 1024);
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " MB";
}

_cold std::string cluster::clean_utf8(const std::string& text)
{
    // a paste of binary data (an image pasted as text), a byte cut out of its character: never invalid UTF-8 (a JSON dump of it throws)
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const std::size_t size = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        bool whole = size > 0 && i + size <= text.size();
        for (std::size_t k = 1; whole && k < size; ++k)
            whole = (static_cast<unsigned char>(text[i + k]) & 0xC0) == 0x80;
        if (!whole) {
            out += "\xEF\xBF\xBD";
            ++i;
            continue;
        }
        const bool c1 = size == 2 && c == 0xC2 && static_cast<unsigned char>(text[i + 1]) < 0xA0; // U+0080..U+009F: terminal controls (U+009B = CSI)
        if ((size == 1 && (c < 0x20 || c == 0x7F) && c != '\n' && c != '\t') || c1) {
            i += size;
            continue;
        }
        out.append(text, i, size);
        i += size;
    }
    return out;
}
