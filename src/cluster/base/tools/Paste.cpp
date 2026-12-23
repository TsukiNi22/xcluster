/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Paste.cpp

File Description:
##  Common tools: the marks of the pasted texts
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

static const std::string& paste_open_(void)
{
    static const std::string open = cluster::slash_tag("paste{");
    return open;
}

bool cluster::pasted_first(const std::string& text) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::trim(text).starts_with(paste_open_());
}

static const std::string& paste_close_(void)
{
    static const std::string close = cluster::slash_tag("}paste");
    return close;
}

std::string cluster::paste_keep(const std::string& text)
{
    // the hidden ids of the /entries dropped, the marks of the pastes kept for the session (it gives them to the agent)
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t open = text.find(paste_open_(), at);
        const std::size_t close = text.find(paste_close_(), at);
        const std::size_t next = std::min(open, close);
        if (next == std::string::npos) {
            out += cluster::slash_untag(text.substr(at));
            break;
        }
        out += cluster::slash_untag(text.substr(at, next - at)) + (next == open ? paste_open_() : paste_close_());
        at = next + (next == open ? paste_open_().size() : paste_close_().size());
    }
    return out;
}

_cold static bool path_there_(const std::string& path)
{
    // a path named in a transcript exists (asked again after 5 s: the lines are drawn many times a second)
    static std::mutex lock;
    static std::map<std::string, std::pair<bool, std::int64_t>> known;
    const std::lock_guard<std::mutex> guard(lock);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const auto it = known.find(path);
    if (it != known.end() && now - it->second.second < 5) return it->second.first;
    if (known.size() > 4000) known.clear();
    std::error_code error;
    const bool there = std::filesystem::exists(cluster::expand_home(path), error);
    known[path] = {there, now};
    return there;
}

std::vector<std::pair<std::size_t, std::size_t>> cluster::text_paths(const std::string& line)
{
    // the paths of a text of the transcript that exist, [start, end) in bytes: [Image: <path with spaces>], /absolute and ~/ paths (up to a
    // space, a line end, a bracket, a quote or a comma; a final dot / colon left out)
    std::vector<std::pair<std::size_t, std::size_t>> found;
    for (std::size_t at = line.find("[Image: "); at != std::string::npos; at = line.find("[Image: ", at + 1)) {
        const std::size_t end = line.find(']', at);
        if (end != std::string::npos && path_there_(line.substr(at + 8, end - at - 8))) found.emplace_back(at + 8, end);
    }
    for (std::size_t at = 0; at < line.size(); ++at) {
        const bool start = line[at] == '/' || (line[at] == '~' && at + 1 < line.size() && line[at + 1] == '/');
        if (!start || (at > 0 && line[at - 1] != ' ' && line[at - 1] != '\n' && line[at - 1] != '(' && line[at - 1] != '"' && line[at - 1] != '\'' && line[at - 1] != '='
            && line[at - 1] != '[' && line[at - 1] != ':')) continue;
        if (std::any_of(found.begin(), found.end(), [at](const std::pair<std::size_t, std::size_t>& f) {return at >= f.first && at < f.second;})) continue;
        std::size_t end = line.find_first_of(" \t\n()[]\"',", at);
        end = end == std::string::npos ? line.size() : end;
        while (end > at + 1 && (line[end - 1] == '.' || line[end - 1] == ':' || line[end - 1] == ';'))
            --end;
        if (end > at + 1 && path_there_(line.substr(at, end - at))) found.emplace_back(at, end);
        at = end;
    }
    std::sort(found.begin(), found.end());
    return found;
}

std::string cluster::paste_strip(const std::string& kept, std::string* ranges)
{
    // the text of paste_keep() as shown, where each paste is: "paste:a-b,c-d" (bytes of the text returned; a mark alone: up to the end)
    std::string out;
    std::string found;
    std::size_t from = 0;
    int depth = 0;
    for (std::size_t at = 0; at < kept.size();) {
        const std::size_t open = kept.find(paste_open_(), at);
        const std::size_t close = kept.find(paste_close_(), at);
        const std::size_t next = std::min(open, close);
        out += kept.substr(at, next == std::string::npos ? std::string::npos : next - at);
        if (next == std::string::npos) break;
        if (next == open) {
            if (depth++ == 0) from = out.size();
            at = next + paste_open_().size();
        } else {
            if (depth > 0 && --depth == 0 && out.size() > from) found += (found.empty() ? "" : ",") + std::to_string(from) + "-" + std::to_string(out.size());
            at = next + paste_close_().size();
        }
    }
    if (depth > 0 && out.size() > from) found += (found.empty() ? "" : ",") + std::to_string(from) + "-" + std::to_string(out.size());
    if (ranges) *ranges = found.empty() ? std::string() : "paste:" + found;
    return out;
}

static int paste_depth_(const std::string& text, const std::size_t end)
{
    // the pastes open at `end` (a close of no paste: none, as paste_strip reads it)
    int depth = 0;
    for (std::size_t at = 0; at < end;) {
        const std::size_t open = text.find(paste_open_(), at);
        const std::size_t close = text.find(paste_close_(), at);
        const std::size_t next = std::min(open, close);
        if (next == std::string::npos || next >= end) break;
        if (next == open) ++depth;
        else if (depth > 0) --depth;
        at = next + (next == open ? paste_open_().size() : paste_close_().size());
    }
    return depth;
}

static bool mark_cut_(const std::string& text, const std::size_t at)
{
    // `at` falls inside a mark of a paste
    for (const std::string* mark: {&paste_open_(), &paste_close_()}) {
        const std::size_t from = at >= mark->size() ? at - mark->size() + 1 : 0;
        for (std::size_t q = from; q < at; ++q)
            if (text.compare(q, mark->size(), *mark) == 0) return true;
    }
    return false;
}

static bool continuation_(const std::string& text, const std::size_t at)
{
    return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80;
}

static std::string marks_balanced_(const std::string& text)
{
    // a close of no paste and an open never closed dropped (a part of a paste cut: the text alone)
    std::string out;
    std::vector<std::size_t> opened; // where each open still waiting for its close is in out
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t open = text.find(paste_open_(), at);
        const std::size_t close = text.find(paste_close_(), at);
        const std::size_t next = std::min(open, close);
        out += text.substr(at, next == std::string::npos ? std::string::npos : next - at);
        if (next == std::string::npos) break;
        if (next == open) {
            opened.push_back(out.size());
            out += paste_open_();
        } else if (!opened.empty()) {
            opened.pop_back();
            out += paste_close_();
        }
        at = next + (next == open ? paste_open_().size() : paste_close_().size());
    }
    for (std::vector<std::size_t>::const_reverse_iterator it = opened.rbegin(); it != opened.rend(); ++it)
        out.erase(*it, paste_open_().size());
    return out;
}

cluster::PasteSettled cluster::paste_settle(const std::string& before, const std::string& after, const std::size_t caret)
{
    // an edit of a prompt, before -> after (the caret in after, where an edit ends). A mark is glued to the letter before it (tag
    // characters), so the cursor at the start of a paste is already inside it: a text typed there goes before the paste, typed within
    // it cuts it around itself - what was typed is never told as pasted. A mark erased with its letter stays (the rest still pasted),
    // a paste erased whole goes with its two marks; a text bringing its own marks (a paste, a kill put back) keeps them, balanced
    const std::string& open = paste_open_();
    const std::string& close = paste_close_();
    cluster::PasteSettled out{after, std::min(caret, after.size())};
    // the part changed: from the first byte that differs up to the caret at most (what follows it is untouched), on whole characters
    std::size_t tail = 0;
    const std::size_t tailMax = std::min(before.size(), after.size() - out.caret);
    while (tail < tailMax && before[before.size() - 1 - tail] == after[after.size() - 1 - tail])
        ++tail;
    while (tail > 0 && (continuation_(before, before.size() - tail) || continuation_(after, after.size() - tail)))
        --tail;
    std::size_t head = 0;
    const std::size_t headMax = std::min(before.size(), after.size()) - tail;
    while (head < headMax && before[head] == after[head])
        ++head;
    while (head > 0 && (continuation_(before, head) || continuation_(after, head)))
        --head;
    if (mark_cut_(before, head) || mark_cut_(after, head) || mark_cut_(before, before.size() - tail) || mark_cut_(after, after.size() - tail)) return out;
    const std::size_t end = after.size() - tail; // the end of the part changed, in after
    const std::string removed = before.substr(head, before.size() - tail - head);
    std::string part = after.substr(head, end - head);
    // the marks erased: those of a paste erased whole go with it; a close (a paste ending here), an open (one going on) stay
    int closes = 0;
    int opens = 0;
    for (std::size_t at = 0;;) {
        const std::size_t o = removed.find(open, at);
        const std::size_t c = removed.find(close, at);
        const std::size_t next = std::min(o, c);
        if (next == std::string::npos) break;
        if (next == o) ++opens;
        else if (opens > 0) --opens;
        else ++closes;
        at = next + (next == o ? open.size() : close.size());
    }
    const int depth = paste_depth_(before, head);
    closes = std::min(closes, depth); // a close of no paste: dropped
    const bool own = part.find(open) != std::string::npos || part.find(close) != std::string::npos; // a paste: its own marks
    if (own) part = marks_balanced_(part);
    const int around = part.empty() || own ? 0 : depth - closes; // the pastes around a text typed: closed before it, open again after it
    if (closes == 0 && opens == 0 && around == 0 && !own) return out;
    std::string marked;
    for (int i = 0; i < closes + around; ++i)
        marked += close;
    marked += part;
    for (int i = 0; i < around + opens; ++i)
        marked += open;
    if (out.caret > head && out.caret < end) out.caret += static_cast<std::size_t>(closes + around) * close.size();
    part = std::move(marked);
    if (out.caret >= end) out.caret = out.caret - end + head + part.size();
    out.text = after.substr(0, head) + part + after.substr(end);
    // a paste left empty goes, two touching are one again (a text typed in one, then erased)
    const std::size_t from = head >= open.size() ? head - open.size() : 0;
    std::size_t to = head + part.size() + open.size();
    for (bool again = true; again;) {
        again = false;
        for (const std::string& pair: {open + close, close + open}) {
            const std::size_t found = out.text.find(pair, from);
            if (found == std::string::npos || found + pair.size() > to) continue;
            out.text.erase(found, pair.size());
            if (out.caret > found) out.caret -= std::min(out.caret - found, pair.size());
            to -= pair.size();
            again = true;
        }
    }
    return out;
}

std::string cluster::paste_reveal(const std::string& text)
{
    // each paste between <pasted> and </pasted> (a mark alone, a paste cut while editing: the tags kept balanced), the rest untagged
    std::string out;
    int depth = 0;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t open = text.find(paste_open_(), at);
        const std::size_t close = text.find(paste_close_(), at);
        const std::size_t next = std::min(open, close);
        out += cluster::slash_untag(text.substr(at, next == std::string::npos ? std::string::npos : next - at));
        if (next == std::string::npos) break;
        if (next == open) {
            if (depth++ == 0) out += "<pasted>";
            at = next + paste_open_().size();
        } else {
            if (depth > 0 && --depth == 0) out += "</pasted>";
            at = next + paste_close_().size();
        }
    }
    if (depth > 0) out += "</pasted>";
    return out;
}
