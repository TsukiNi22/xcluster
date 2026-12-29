/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file History.cpp

File Description:
##  A live session: its transcript read back, its memory bounded
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/session/Embedded.hpp"
#include "cluster/session/Session.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/epoll.h>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cctype>
#include <random>
#include <deque>
#include <regex>
#include <tuple>
#include <array>
#include <cmath>
#include <set>
#include <map>

// a transcript in memory keeps at least its last entries (a screen of them and more) past its budget, while they stay under a size: a few
// heavy ones (the pictures of file cards) never leave the screen almost empty
static constexpr std::size_t MEMORY_FLOOR_ENTRIES = 60;

static constexpr std::uintmax_t MEMORY_FLOOR_BYTES = 8 * 1024 * 1024;

_cold static std::uintmax_t entry_bytes_(const cluster::Entry& entry)
{
    return entry.text.size() + entry.tool.size() + entry.origin.size() + sizeof(cluster::Entry);
}

_cold static void read_log_(const std::filesystem::path& path, const std::function<void(cluster::Entry&&)>& each)
{
    // every entry of a transcript log (logs/<id>.jsonl) one at a time, never all of them held; a line not read skipped
    std::ifstream file(path);
    std::string line;
    std::uint64_t at = 0;

    while (std::getline(file, line)) {
        try {
            const cluster::Json json = cluster::json_parse(line);
            cluster::Entry entry{static_cast<cluster::EntryKind>(json.value("kind", 0)), json.value("text", std::string()), json.value("tool", std::string()), json.value("time", std::int64_t{0}), json.value("origin", std::string())};
            if (entry.kind == cluster::EntryKind::Display) cluster::embedded_slim(entry.text, path, at);
            each(std::move(entry));
        } catch (const cluster::Json::exception&) {}
        at += line.size() + 1;
    }
}

_cold void cluster::Session::loadHistory(void)
{
    std::uintmax_t floor = MEMORY_FLOOR_BYTES;
    std::size_t most = 0;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        floor = std::max({this->_memBytes, this->_keptBytes, MEMORY_FLOOR_BYTES});
        most = this->_memEntries;
    }
    // the newest ones only: an entry with more than the floor (or the count) after it is never kept by trim_
    std::deque<cluster::Entry> tail;
    std::uintmax_t bytes = 0;
    std::size_t total = 0;
    std::int64_t usedAt = 0; // its last real prompt, its last answer: a state saved before they were kept (kept_warm_hours, the cache) knows them from here
    std::int64_t cachedAt = 0;
    read_log_(this->_launch.log, [&](cluster::Entry&& entry) {
        if (entry.kind == cluster::EntryKind::User && entry.text != KEEP_WARM_PROMPT) usedAt = entry.time;
        if (entry.kind == cluster::EntryKind::Assistant) cachedAt = entry.time;
        bytes += entry_bytes_(entry);
        tail.push_back(std::move(entry));
        ++total;
        while (tail.size() > 1 && (bytes - entry_bytes_(tail.front()) > floor || (most > 0 && tail.size() > most))) {
            bytes -= entry_bytes_(tail.front());
            tail.pop_front();
        }
    });
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data.entries.assign(std::make_move_iterator(tail.begin()), std::make_move_iterator(tail.end()));
    this->_data.older = total - this->_data.entries.size();
    this->_data.spec.usedAt = std::max(this->_data.spec.usedAt, usedAt);
    this->_data.spec.cachedAt = std::max(this->_data.spec.cachedAt, cachedAt);
    this->trim_(); // its newest ones within the budget, the others counted in older
    this->touch_();
}

_cold std::size_t cluster::Session::loadOlder(const std::size_t count)
{
    // the log read outside the lock (it may be big), then its entries before the ones in memory put back in front of them; the
    // memory is the end of the log: what lies before is the log minus the entries here. Only the end of the log that can be asked
    // is held while it is read (with a margin for what a turn writes meanwhile)
    std::size_t window = count + 64;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_data.older == 0 && !this->_data.entries.empty()) return 0; // all here already: the log not read again
        window += this->_data.entries.size();
    }
    std::deque<cluster::Entry> tail;
    std::size_t total = 0;
    read_log_(this->_launch.log, [&](cluster::Entry&& entry) {
        tail.push_back(std::move(entry));
        ++total;
        if (tail.size() > window) tail.pop_front();
    });
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::size_t base = total - tail.size(); // the place in the log of the first one held
    const std::size_t before = total > this->_data.entries.size() ? total - this->_data.entries.size() : 0;
    const std::size_t from = std::max(before > count ? before - count : 0, std::min(base, before));
    if (before > from)
        this->_data.entries.insert(this->_data.entries.begin(), std::make_move_iterator(tail.begin() + static_cast<std::ptrdiff_t>(from - base)),
            std::make_move_iterator(tail.begin() + static_cast<std::ptrdiff_t>(before - base)));
    this->_data.older = from;
    std::uintmax_t used = 0;
    for (const cluster::Entry& entry: this->_data.entries)
        used += entry_bytes_(entry);
    this->_keptBytes = used; // kept while they are read: 15 min, the global budget only past it
    this->_keepUntil = cluster::now() + 900;
    this->touch_();
    return before - from;
}

_cold void cluster::Session::limitMemory(const std::uintmax_t bytes, const std::size_t entries)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_memBytes = std::max<std::uintmax_t>(bytes, 64 * 1024);
    this->_memEntries = entries;
    this->trim_();
}

_cold std::uintmax_t cluster::Session::memoryUsed(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::uintmax_t used = 0;
    for (const cluster::Entry& entry: this->_data.entries)
        used += entry_bytes_(entry);
    return used;
}

_cold void cluster::Session::trimTo(const std::uintmax_t bytes)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_keepUntil = 0; // past the global budget: what was loaded on demand goes too
    const std::uintmax_t own = this->_memBytes;
    this->_memBytes = std::min(own, std::max<std::uintmax_t>(bytes, 64 * 1024));
    this->trim_();
    this->_memBytes = own;
}

_cold void cluster::Session::trim_(void)
{
    // the newest entries within the budget (the last one always kept, the last MEMORY_FLOOR_ENTRIES while under MEMORY_FLOOR_BYTES, a count
    // of memory_entries kept to); the ones dropped stay in the log, counted in older
    std::vector<cluster::Entry>& entries = this->_data.entries;
    const std::uintmax_t budget = this->_keepUntil > cluster::now() ? std::max(this->_memBytes, this->_keptBytes) : this->_memBytes;
    const std::uintmax_t floor = std::max(budget, MEMORY_FLOOR_BYTES);
    std::uintmax_t used = 0;
    std::size_t keep = 0;
    for (auto it = entries.rbegin(); it != entries.rend(); ++it, ++keep) {
        used += entry_bytes_(*it);
        if (keep > 0 && this->_memEntries > 0 && keep >= this->_memEntries) break;
        if (keep > 0 && used > budget && (keep >= MEMORY_FLOOR_ENTRIES || used > floor)) break;
    }
    if (keep >= entries.size()) return;
    const std::size_t drop = entries.size() - keep;
    entries.erase(entries.begin(), entries.begin() + static_cast<std::ptrdiff_t>(drop));
    this->_data.older += drop;
    this->touch_();
}
