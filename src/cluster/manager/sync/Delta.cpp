/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Delta.cpp

File Description:
##  The sync of the front-ends: only what changed is sent
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/sync/Delta.hpp"
#include "cluster/base/Wire.hpp"
#include <string_view>
#include <functional>
#include <algorithm>
#include <iterator>
#include <utility>
#include <array>

#define DELTA_STARTS 8      // places of the entries held tried to line them up with the new ones

// the fields worth leaving out when unchanged (the others: a few bytes each)
static constexpr std::array<const char*, 14> STATE_FIELDS = {"notices", "trash", "previous", "tasks", "schedules", "taxonomy", "jobs", "failures",
    "accounts", "overview", "autonome", "burn", "helper", "improve"};
static constexpr std::array<const char*, 7> SNAPSHOT_FIELDS = {"commandHelp", "slashCommands", "skillsAvailable", "skillsLoaded", "mcpServers", "files", "agents"};

/* entries */
_hot static std::uint64_t mix_(const std::uint64_t seed, const std::uint64_t value)
{
    return seed ^ (value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
}

_hot std::uint64_t cluster::entry_hash(const cluster::Entry& entry)
{
    const std::hash<std::string_view> hash;
    std::uint64_t value = mix_(static_cast<std::uint64_t>(entry.kind) + 1, hash(entry.text));
    value = mix_(value, hash(entry.tool));
    value = mix_(value, hash(entry.origin));
    return mix_(value, static_cast<std::uint64_t>(entry.time));
}

_hot cluster::Delta cluster::entries_delta(const std::vector<std::uint64_t>& held, const std::vector<std::uint64_t>& now)
{
    // the longest run of the held entries that starts the new ones (none: the new ones older, or another conversation)
    cluster::Delta best;
    if (now.empty()) return best;
    int tried = 0;
    for (std::size_t from = 0; from < held.size() && tried < DELTA_STARTS; ++from) {
        if (held[from] != now.front()) continue;
        ++tried;
        std::size_t keep = 0;
        while (from + keep < held.size() && keep < now.size() && held[from + keep] == now[keep]) ++keep;
        if (keep > best.keep) best = {from, keep};
        if (from + keep == held.size() || keep == now.size()) break; // nothing longer further on
    }
    return best;
}

_hot bool cluster::entries_apply(std::vector<cluster::Entry>& held, std::vector<cluster::Entry>&& sent, const cluster::Delta& delta)
{
    if (delta.from + delta.keep > held.size()) return false;
    held.erase(held.begin(), held.begin() + static_cast<std::ptrdiff_t>(delta.from));
    held.resize(delta.keep);
    held.insert(held.end(), std::make_move_iterator(sent.begin()), std::make_move_iterator(sent.end()));
    return true;
}

/* fields */
_cold void cluster::fields_omit(cluster::Json& json, const std::span<const char* const> names, std::map<std::string, std::size_t>& told)
{
    cluster::Json kept = cluster::Json::array();
    for (const char* name: names) {
        const auto field = json.find(name);
        if (field == json.end()) continue;
        const std::size_t hash = std::hash<cluster::Json>{}(*field);
        const std::map<std::string, std::size_t>::iterator before = told.find(name);
        if (before != told.end() && before->second == hash) {
            json.erase(name);
            kept.push_back(name);
        } else {
            told[name] = hash;
        }
    }
    if (!kept.empty()) json["kept"] = std::move(kept);
}

_cold void cluster::state_omit(cluster::Json& state, std::map<std::string, std::size_t>& told) // xstyle: ignore CPP-SINGLE-STATEMENT
{
    cluster::fields_omit(state, STATE_FIELDS, told);
}

_cold void cluster::snapshot_omit(cluster::Json& snapshot, std::map<std::string, std::size_t>& told) // xstyle: ignore CPP-SINGLE-STATEMENT
{
    cluster::fields_omit(snapshot, SNAPSHOT_FIELDS, told);
}

_cold void cluster::state_keep(cluster::Json& state, cluster::Json& held)
{
    const cluster::Json kept = state.value("kept", cluster::Json::array());
    for (const cluster::Json& item: kept) {
        const std::string name = item.get<std::string>();
        if (held.is_object() && held.contains(name)) state[name] = std::move(held[name]);
    }
    state.erase("kept");
}

_cold void cluster::snapshot_keep(cluster::Snapshot& sent, cluster::Snapshot& held, const cluster::Json& kept)
{
    for (const cluster::Json& item: kept) {
        const std::string name = item.get<std::string>();
        if (name == "commandHelp")          sent.commandHelp = std::move(held.commandHelp);
        else if (name == "slashCommands")   sent.slashCommands = std::move(held.slashCommands);
        else if (name == "skillsAvailable") sent.skillsAvailable = std::move(held.skillsAvailable);
        else if (name == "skillsLoaded")    sent.skillsLoaded = std::move(held.skillsLoaded);
        else if (name == "mcpServers")      sent.mcpServers = std::move(held.mcpServers);
        else if (name == "files")           sent.files = std::move(held.files);
        else if (name == "agents")          sent.agents = std::move(held.agents);
    }
}
