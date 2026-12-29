/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 15/12/2026 by @author Tsukini

File Name:
##  @file ToolManager.cpp

File Description:
##  The tool / skill manager: the catalog, the states, the counts of the
##  period, the tags, the auto mode and what the agents are refused
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>

/* project */
#include "cluster/tools/ToolManager.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/base/Tools.hpp"

/* type */
#include <filesystem>
#include <functional>
#include <algorithm>
#include <fstream>
#include <mutex>

/* state */
static std::mutex lock_;           // the files of the manager and the view cached
static long generation_ = 0;       // a state / the catalog changed: the view made again

_cold static std::filesystem::path states_file_(void)   {return cluster::config_dir() / "tools.json";}
_cold static std::filesystem::path catalog_file_(void)  {return cluster::data_dir() / "tools-catalog.json";}
_cold static std::filesystem::path rotation_file_(void) {return cluster::data_dir() / "tools-rotation.json";} // auto: when each was hidden, its trial

_cold static std::string server_of_(const std::string& tool)
{
    // mcp__<server>__<tool>: the server (its name may hold single _)
    const std::size_t cut = tool.find("__", 5);
    return tool.starts_with("mcp__") && cut != std::string::npos ? tool.substr(5, cut - 5) : "";
}

_cold static bool word_char_(const char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == ':';
}

_cold static bool has_word_(const std::string& text, const std::string& word, const bool anyCase = false)
{
    // word in text, not inside a longer name (a dot or a / around it is fine)
    if (word.empty()) return false;
    const std::string hay = anyCase ? cluster::lower(text) : text;
    const std::string needle = anyCase ? cluster::lower(word) : word;
    for (std::size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) {
        const bool before = at == 0 || !word_char_(hay[at - 1]);
        const bool after = at + needle.size() >= hay.size() || !word_char_(hay[at + needle.size()]);
        if (before && after) return true;
    }
    return false;
}

_cold static std::string tag_(const cluster::Config& config, const long calls, const long named, const std::int64_t first, const std::int64_t now)
{
    if (calls == 0 && named == 0 && now - first < static_cast<std::int64_t>(config.toolsPeriod) * 86400) return "new";
    if (calls == 0) return "useless";
    if (calls < config.toolsRareBelow) return "rare";
    return calls >= config.toolsOftenFrom ? "often" : "normal";
}

/* view */
_cold cluster::ToolsView cluster::tools_view(const cluster::Config& config)
{
    static cluster::ToolsView cached;
    static std::string cachedKey;
    static std::int64_t cachedAt = 0;
    const std::int64_t now = cluster::now();
    std::unique_lock<std::mutex> guard(lock_);
    std::error_code error;
    const std::function<std::string(const std::filesystem::path&)> stamp = [&error](const std::filesystem::path& file) {return std::to_string(std::filesystem::last_write_time(file, error).time_since_epoch().count());};
    // a state set by an interface (its own process) seen here by the time of the file
    const std::string key = std::to_string(generation_) + "/" + stamp(states_file_()) + "/" + stamp(catalog_file_()) + "/" + config.toolsMode + "/" + std::to_string(config.toolsPeriod) + "/" + std::to_string(config.toolsHideBelow)
        + "/" + std::to_string(config.toolsRareBelow) + "/" + std::to_string(config.toolsOftenFrom) + "/" + std::to_string(config.toolsMinHistory)
        + "/" + std::to_string(config.toolsBackUnused) + "/" + std::to_string(config.toolsBackRare) + "/" + stamp(rotation_file_());
    if (key == cachedKey && now - cachedAt < 60) return cached;
    const std::optional<cluster::Json> catalog = cluster::read_json(catalog_file_());
    const std::optional<cluster::Json> stored = cluster::read_json(states_file_());
    cluster::Json rotation = cluster::read_json(rotation_file_()).value_or(cluster::Json::object());
    guard.unlock();
    std::map<std::string, std::string> keep_copies;
    if (stored && stored->contains("keep") && (*stored)["keep"].is_object())
        for (const auto &[name, value]: (*stored)["keep"].items())
            if (value.is_string()) keep_copies[name] = value.get<std::string>();
    if (!rotation.is_object() || !rotation.contains("items") || !rotation["items"].is_object()) rotation = {{"items", cluster::Json::object()}};
    bool rotated = false;
    std::map<std::string, std::string> states;
    if (stored && stored->contains("states") && (*stored)["states"].is_object())
        for (const auto &[name, value]: (*stored)["states"].items())
            if (value.is_string()) states[name] = value.get<std::string>();

    // ---- the calls of the period, the names in the prompts, the first day of the stats
    const std::int64_t since = now - static_cast<std::int64_t>(config.toolsPeriod) * 86400;
    std::map<std::string, long> calls;
    std::map<std::string, long> slashes;
    std::map<std::string, long> named;
    std::map<std::string, std::vector<std::int64_t>> times;    // the time of each call of the period (tool, Skill:<name> as <name>, slash:<name>)
    std::int64_t oldest = now;
    {
        std::ifstream file(cluster::data_dir() / "stats.jsonl");
        std::string line;
        bool first = true;
        while (std::getline(file, line)) {
            const bool tool = line.find("\"kind\":\"tool\"") != std::string::npos;
            const bool slash = line.find("\"kind\":\"slash\"") != std::string::npos;
            const bool name = line.find("\"kind\":\"named\"") != std::string::npos;
            if (!first && !tool && !slash && !name) continue;
            const cluster::Json json = cluster::json_parse(line, nullptr, false);
            if (!json.is_object()) continue;
            const std::int64_t t = json.value("t", std::int64_t{0});
            if (std::exchange(first, false) && t > 0) oldest = t;
            if (t < since) continue;
            if (tool) {
                const std::string called = json.value("tool", std::string());
                ++calls[called.starts_with("Skill:") ? called.substr(6) : called];
                times[called.starts_with("Skill:") ? called.substr(6) : called].push_back(t);
            } else if (slash) {
                ++slashes[json.value("name", std::string())];
                times["slash:" + json.value("name", std::string())].push_back(t);
            } else if (name) {
                ++named[json.value("item", std::string())];
            }
        }
    }
    cluster::ToolsView view;
    view.historyDays = (now - oldest) / 86400;
    view.autoActs = config.toolsMode == "auto" && view.historyDays >= config.toolsMinHistory;

    // ---- the skills told twice (the personal ones, the ones of the plugins), what turning their copies off does
    const cluster::SkillDisk disk = cluster::skills_on_disk(cluster::claude_home());
    view.duplicates = cluster::duplicates_plan(disk, keep_copies, states);
    view.dedup = stored && stored->contains("duplicates") && (*stored)["duplicates"] == "off";
    std::map<std::string, std::string> plugin_of; // a plugin skill -> its plugin
    for (const cluster::SkillPlugin& plugin: disk.plugins)
        for (const std::string& skill: plugin.skills)
            plugin_of[skill] = plugin.key;
    std::map<std::string, std::string> twice;     // a skill of a pair -> identical | different
    for (const cluster::SkillPair& pair: view.duplicates.pairs)
        for (const cluster::SkillCopy& copy: pair.copies)
            twice[copy.name] = pair.identical ? "identical" : "different";

    // ---- the names the system prompts of xcluster tell the agents to use: never hidden by the auto mode
    std::string prompts;
    for (const char* file: {"global.md", "sessions.md"}) {
        std::ifstream in(cluster::config_dir() / file);
        prompts += std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) + "\n";
    }
    const std::function<bool(const std::string&, const std::string&)> keep = [&prompts](const std::string& name, const std::string& shortName) {
        return name == "mcp__xcluster__ask" || has_word_(prompts, shortName);
    };
    const std::string period = std::to_string(config.toolsPeriod) + " d";
    // the calls of an item since a time (its trial)
    const std::function<long(const std::vector<std::string>&, const std::int64_t)> callsSince = [&times](const std::vector<std::string>& keys, const std::int64_t from) {
        long count = 0;
        for (const std::string& k: keys)
            if (times.contains(k)) count += std::count_if(times.at(k).begin(), times.at(k).end(), [from](const std::int64_t t) {return t >= from;});
        return count;
    };
    // auto, an item it would hide: per item, from when it was hidden, back on trial after back_unused_days (no call) / back_rare_days (a few);
    // a trial lasts the period, then it is judged on the calls of its trial only (used: kept, else hidden again, counted anew)
    const std::function<void(cluster::ToolItem&, const std::vector<std::string>&)> rotate = [&](cluster::ToolItem& item, const std::vector<std::string>& keys) {
        cluster::Json& items = rotation["items"];
        const cluster::Json entry = items.contains(item.name) && items[item.name].is_object() ? items[item.name] : cluster::Json::object();
        const std::int64_t trial = entry.value("trial", std::int64_t{0});
        const std::int64_t hidden = entry.value("hidden", std::int64_t{0});
        const std::int64_t day = 86400;
        if (trial > 0 && now - trial < static_cast<std::int64_t>(config.toolsPeriod) * day) {
            item.why = "auto: on trial for " + std::to_string((now - trial) / day) + " d of " + period + ", " + std::to_string(callsSince(keys, trial)) + " calls";
            return;
        }
        const long judged = trial > 0 ? callsSince(keys, trial) : item.calls;
        if (judged >= config.toolsHideBelow || item.named > 0) {
            if (!entry.empty()) {
                items.erase(item.name);
                rotated = true;
            }
            item.why = trial > 0 ? "auto: used during its trial, kept" : "auto: used";
            return;
        }
        std::string reason = entry.value("reason", std::string(judged == 0 ? "unused" : "rare"));
        std::int64_t at = hidden;
        if (hidden == 0 || trial > 0) { // hidden now (first time, or again after its trial)
            reason = judged == 0 ? "unused" : "rare";
            at = now;
            items[item.name] = {{"hidden", now}, {"reason", reason}};
            rotated = true;
        }
        const int back = reason == "unused" ? config.toolsBackUnused : config.toolsBackRare;
        if (back > 0 && now - at >= static_cast<std::int64_t>(back) * day) {
            items[item.name]["trial"] = now;
            rotated = true;
            item.why = "auto: back on trial (hidden " + std::to_string((now - at) / day) + " d, " + reason + ")";
            return;
        }
        item.effective = "manual";
        item.why = "auto: " + std::to_string(judged) + " calls in " + (trial > 0 ? std::string("its trial") : period)
            + (back > 0 ? ", back on trial in " + std::to_string((at + static_cast<std::int64_t>(back) * day - now + day - 1) / day) + " d" : "");
    };
    const std::function<void(cluster::ToolItem&, const std::string&, const bool, const std::vector<std::string>&)> decide = [&](cluster::ToolItem& item,
        const std::string& inherited, const bool kept, const std::vector<std::string>& keys) {
        if (item.state != "auto") {
            item.effective = item.state;
            item.why = "set by hand";
        } else if (inherited != "auto" && !inherited.empty()) {
            item.effective = inherited;
            item.why = "set for its server";
        } else if (config.toolsMode != "auto") {
            item.why = "manual mode: on unless set";
        } else if (!view.autoActs) {
            item.why = "auto: " + std::to_string(view.historyDays) + " d of stats, waits for " + std::to_string(config.toolsMinHistory);
        } else if (kept) {
            item.why = "auto: named in the system prompts, kept";
        } else if (item.tag == "new") {
            item.why = "auto: new, judged after " + period;
        } else {
            rotate(item, keys);
        }
    };

    // ---- the servers then their tools
    std::map<std::string, std::vector<std::pair<std::string, std::int64_t>>> servers;
    if (catalog && catalog->contains("mcp") && (*catalog)["mcp"].is_object())
        for (const auto &[name, seen]: (*catalog)["mcp"].items())
            if (const std::string server = server_of_(name); !server.empty())
                servers[server].push_back({name, seen.is_array() && !seen.empty() ? seen[0].get<std::int64_t>() : now});
    for (auto &[server, tools]: servers) {
        cluster::ToolItem head;
        head.name = "mcp__" + server;
        head.kind = "server";
        head.server = server;
        head.tools = static_cast<long>(tools.size());
        head.state = states.contains(head.name) ? states.at(head.name) : "auto";
        head.named = named.contains(head.name) ? named.at(head.name) : 0;
        std::int64_t first = now;
        std::vector<cluster::ToolItem> members;
        for (const auto &[name, seen]: tools) {
            cluster::ToolItem item;
            item.name = name;
            item.kind = "mcp";
            item.server = server;
            item.calls = calls.contains(name) ? calls.at(name) : 0;
            item.named = named.contains(name) ? named.at(name) : 0;
            item.state = states.contains(name) ? states.at(name) : "auto";
            item.tag = tag_(config, item.calls, item.named, seen, now);
            decide(item, head.state, keep(name, name.substr(head.name.size() + 2)), {name});
            item.listed = tools.size() <= TOOLS_BIG_SERVER || item.calls > 0 || item.named > 0 || item.state != "auto";
            head.calls += item.calls;
            head.named += item.named;
            first = std::min(first, seen);
            members.push_back(std::move(item));
        }
        head.tag = tag_(config, head.calls, head.named, first, now);
        const bool same = std::all_of(members.begin(), members.end(), [&members](const cluster::ToolItem& m) {return m.effective == members.front().effective;});
        head.effective = members.empty() || !same ? "mixed" : members.front().effective;
        head.why = head.state != "auto" ? "set by hand: its " + std::to_string(head.tools) + " tools" : "its tools each on their own";
        view.items.push_back(std::move(head));
        for (cluster::ToolItem& item: members)
            view.items.push_back(std::move(item));
    }

    // ---- the skills
    if (catalog && catalog->contains("skill") && (*catalog)["skill"].is_object())
        for (const auto &[name, seen]: (*catalog)["skill"].items()) {
            cluster::ToolItem item;
            item.name = name;
            item.kind = "skill";
            const std::size_t colon = name.find(':');
            const std::string base = colon == std::string::npos ? name : name.substr(colon + 1);
            item.calls = (calls.contains(name) ? calls.at(name) : 0) + (slashes.contains(name) ? slashes.at(name) : 0) + (base != name && slashes.contains(base) ? slashes.at(base) : 0);
            item.named = named.contains(name) ? named.at(name) : 0;
            item.state = states.contains(name) ? states.at(name) : "auto";
            item.tag = tag_(config, item.calls, item.named, seen.is_array() && !seen.empty() ? seen[0].get<std::int64_t>() : now, now);
            decide(item, "", keep(name, base), base != name ? std::vector<std::string>{name, "slash:" + name, "slash:" + base} : std::vector<std::string>{name, "slash:" + name});
            if (twice.contains(name)) item.duplicate = twice.at(name);
            const bool gone = view.dedup && plugin_of.contains(name) && view.duplicates.plugins.contains(plugin_of.at(name));
            if (gone) {
                item.effective = "off";
                item.why = "duplicate: its plugin " + plugin_of.at(name) + " switched off, every skill of it kept elsewhere";
            } else if (view.dedup && view.duplicates.off.contains(name)) {
                item.effective = "off";
                item.why = "duplicate: its other copy kept";
            } else if (view.dedup && view.duplicates.left.contains(name)) {
                item.note = "copy still listed: " + view.duplicates.left.at(name);
            }
            // said as it is: Claude Code leaves the plugin skills out of skillOverrides
            if (!gone && plugin_of.contains(name) && item.effective != "on" && item.note.empty())
                item.note = "still listed: Claude Code cannot hide one skill of a plugin (" + plugin_of.at(name) + "), /plugin does";
            view.items.push_back(std::move(item));
        }
    guard.lock();
    if (rotated) {
        try {
            cluster::write_json(rotation_file_(), rotation);
        } catch (const utils::exception::IException&) {} // written again at the next view
    }
    cached = view;
    cachedKey = key;
    cachedAt = now;
    return view;
}

/* states */
_cold std::map<std::string, std::string> cluster::tools_states(void)
{
    std::lock_guard<std::mutex> guard(lock_);
    std::map<std::string, std::string> states;
    if (const std::optional<cluster::Json> stored = cluster::read_json(states_file_()); stored && stored->contains("states") && (*stored)["states"].is_object())
        for (const auto &[name, value]: (*stored)["states"].items())
            if (value.is_string()) states[name] = value.get<std::string>();
    return states;
}

_cold void cluster::tools_state_set(const std::string& name, const std::string& state)
{
    if (state != "auto" && state != "on" && state != "off" && state != "manual")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, name + ": auto, on, off or manual");
    std::lock_guard<std::mutex> guard(lock_);
    cluster::Json stored = cluster::read_json(states_file_()).value_or(cluster::Json::object());
    if (!stored.is_object()) stored = cluster::Json::object();
    if (state == "auto") {
        if (stored.contains("states")) stored["states"].erase(name);
    } else {
        stored["states"][name] = state;
    }
    std::error_code error;
    std::filesystem::create_directories(states_file_().parent_path(), error);
    cluster::write_json(states_file_(), stored);
    ++generation_;
}

_cold void cluster::tools_duplicate_set(const std::string& key, const std::string& value)
{
    const bool all = key == "duplicates";
    if (all ? value != "on" && value != "off" : !key.starts_with("keep:") || value.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, key + ": " + value + " is no choice");
    std::lock_guard<std::mutex> guard(lock_);
    cluster::Json stored = cluster::read_json(states_file_()).value_or(cluster::Json::object());
    if (!stored.is_object()) stored = cluster::Json::object();
    if (!all) stored["keep"][key.substr(5)] = value;
    else if (value == "off") stored["duplicates"] = value;
    else stored.erase("duplicates");
    std::error_code error;
    std::filesystem::create_directories(states_file_().parent_path(), error);
    cluster::write_json(states_file_(), stored);
    ++generation_;
}

/* catalog */
_cold void cluster::tools_catalog_note(const std::vector<std::string>& tools, const std::vector<std::string>& skills)
{
    // first and last day each was seen; written when something is new or a day went by (a denied tool is no longer told: kept)
    const std::int64_t now = cluster::now();
    std::lock_guard<std::mutex> guard(lock_);
    cluster::Json catalog = cluster::read_json(catalog_file_()).value_or(cluster::Json::object());
    if (!catalog.is_object()) catalog = cluster::Json::object();
    bool changed = false;
    const std::function<void(const char*, const std::string&)> note = [&](const char* kind, const std::string& name) {
        cluster::Json& seen = catalog[kind][name];
        if (!seen.is_array() || seen.size() != 2) {
            // a short entry (an older or hand-written file) keeps its first day
            const std::int64_t first = seen.is_array() && !seen.empty() && seen[0].is_number_integer() ? seen[0].get<std::int64_t>() : now;
            seen = {first, now};
            changed = true;
        } else if (seen[1].get<std::int64_t>() / 86400 != now / 86400) {
            seen[1] = now;
            changed = true;
        }
    };
    for (const std::string& tool: tools)
        if (!server_of_(tool).empty()) note("mcp", tool);
    for (const std::string& skill: skills)
        if (!skill.empty()) note("skill", skill);
    if (!changed) return;
    try {
        cluster::write_json(catalog_file_(), catalog);
        ++generation_;
    } catch (const utils::exception::IException&) {} // not written: told again at the next start
}

/* a prompt, the refusals */
_cold std::set<std::string> cluster::tools_named(const cluster::ToolsView& view, const std::string& text)
{
    std::set<std::string> found;
    std::set<std::string> servers;
    for (const cluster::ToolItem& item: view.items) {
        if (item.kind == "server") {
            // a connector by its name (Gmail, Claude Docs...); the other servers (xcluster: named in most prompts) by mcp__<server> only
            std::string brand = item.server.starts_with("claude_ai_") ? item.server.substr(10) : "";
            std::string spaced = brand;
            std::replace(spaced.begin(), spaced.end(), '_', ' ');
            if (has_word_(text, item.name) || (brand.size() >= 4 && (has_word_(text, brand, true) || has_word_(text, spaced, true)))) {
                servers.insert(item.server);
                found.insert(item.name);
            }
            continue;
        }
        if (item.effective != "manual") continue;
        if (item.kind == "mcp") {
            const std::string rest = item.name.substr(5);
            const std::string bare = rest.substr(item.server.size() + 2);
            if (servers.contains(item.server) || has_word_(text, item.name) || has_word_(text, rest)
                || (bare.find('_') != std::string::npos && bare.size() >= 5 && has_word_(text, bare)))
                found.insert(item.name);
        } else {
            const std::size_t colon = item.name.find(':');
            const std::string base = colon == std::string::npos ? item.name : item.name.substr(colon + 1);
            const bool long_name = item.name.find_first_of("-:") != std::string::npos;
            if (text.find("/" + item.name) != std::string::npos || text.find("/" + base) != std::string::npos || (long_name && has_word_(text, item.name))
                || (base.find('-') != std::string::npos && has_word_(text, base)))
                found.insert(item.name);
        }
    }
    return found;
}

_cold cluster::Json cluster::tools_flags(const cluster::ToolsView& view, const std::set<std::string>& lifted)
{
    cluster::Json deny = cluster::Json::array();
    cluster::Json skills = cluster::Json::object();
    for (std::size_t i = 0; i < view.items.size(); ++i) {
        const cluster::ToolItem& head = view.items[i];
        if (head.kind == "skill") {
            if (head.effective == "off") skills[head.name] = "off";
            else if (head.effective == "manual" && !lifted.contains(head.name)) skills[head.name] = "user-invocable-only";
            continue;
        }
        if (head.kind != "server") continue;
        std::vector<std::string> refused;
        long members = 0;
        for (std::size_t j = i + 1; j < view.items.size() && view.items[j].kind == "mcp" && view.items[j].server == head.server; ++j, ++members) {
            const cluster::ToolItem& tool = view.items[j];
            if (tool.effective == "off" || (tool.effective == "manual" && !lifted.contains(tool.name))) refused.push_back(tool.name);
        }
        // the whole server set by hand and nothing of it given: one rule (its tools added later refused too)
        if ((head.state == "off" || head.state == "manual") && members > 0 && static_cast<long>(refused.size()) == members) {
            deny.push_back(head.name);
            continue;
        }
        for (const std::string& name: refused)
            deny.push_back(name);
    }
    cluster::Json plugins = cluster::Json::object();
    if (view.dedup) { // a copy not seen in a session yet: turned off the same
        for (const std::string& name: view.duplicates.off)
            if (!skills.contains(name)) skills[name] = "off";
        for (const std::string& key: view.duplicates.plugins)
            plugins[key] = false;
    }
    return {{"deny", deny}, {"skills", skills}, {"plugins", plugins}};
}

_cold std::string cluster::tools_hidden_note(const cluster::ToolsView& view)
{
    std::map<std::string, std::pair<std::vector<std::string>, long>> servers; // server -> its hidden tools, its tools

    for (const cluster::ToolItem& item: view.items) {
        if (item.kind != "mcp") continue;
        std::pair<std::vector<std::string>, long>& server = servers[item.server];
        ++server.second;
        if (item.effective != "on") server.first.push_back(item.name.substr(item.name.rfind("__") + 2));
    }
    std::string out;
    for (const auto &[name, server]: servers) {
        const std::vector<std::string>& hidden = server.first;
        if (hidden.empty()) continue;
        std::string which = static_cast<long>(hidden.size()) == server.second ? "all" : std::to_string(hidden.size());
        if (static_cast<long>(hidden.size()) != server.second && hidden.size() <= 6) {
            which.clear();
            for (const std::string& tool: hidden)
                which += (which.empty() ? "" : ", ") + tool;
        }
        out += (out.empty() ? "" : "; ") + name + " (" + which + ")";
    }
    if (out.empty()) return {};
    return "## Tools hidden here\nThe tool manager of xcluster hides these MCP tools (unused lately, or turned off): " + out
        + ". A call of one answers \"no such tool\": it is not broken - tell the user, Settings > Tools turns it back on.";
}

_cold std::string cluster::tools_stat_name(const std::string& tool, const cluster::Json& input)
{
    if (tool == "Skill" && input.is_object() && input.contains("skill") && input["skill"].is_string()) return "Skill:" + input["skill"].get<std::string>();
    return tool;
}

_cold std::map<std::string, std::string> cluster::tools_user_skills(const std::string& cwd)
{
    std::map<std::string, std::string> out;
    const std::filesystem::path home = cluster::claude_home();
    for (const std::filesystem::path& file: {home / "settings.json", std::filesystem::path(cwd) / ".claude" / "settings.json", std::filesystem::path(cwd) / ".claude" / "settings.local.json"}) {
        const std::optional<cluster::Json> settings = cluster::read_json(file);
        if (!settings || !settings->contains("skillOverrides") || !(*settings)["skillOverrides"].is_object()) continue;
        for (const auto &[name, value]: (*settings)["skillOverrides"].items())
            if (value.is_string()) out[name] = value.get<std::string>();
    }
    return out;
}

/* the settings page */
_cold static void duplicates_settings_(cluster::SettingsPage& page, const cluster::ToolsView& view, const std::string& period)
{
    // the grouped choice (its preview in the text: what goes, what it saves, what stays) then a line per pair (the copy to keep)
    using cluster::SettingKind;
    const cluster::Duplicates& plan = view.duplicates;
    if (plan.pairs.empty()) return;
    std::map<std::string, long> calls;
    for (const cluster::ToolItem& item: view.items)
        if (item.kind == "skill") calls[item.name] = item.calls;
    long identical = 0;
    for (const cluster::SkillPair& pair: plan.pairs)
        identical += pair.identical ? 1 : 0;
    std::string gone;
    for (const std::string& name: plan.off)
        gone += (gone.empty() ? "" : ", ") + name;
    for (const std::string& key: plan.plugins)
        gone += (gone.empty() ? "" : ", ") + std::string("the plugin ") + key;
    std::string stays;
    for (const auto &[name, why]: plan.left)
        stays += (stays.empty() ? "" : "; ") + name + ": " + why;
    const std::string preview = (gone.empty() ? std::string("nothing to turn off") : "turns off " + gone + " (~" + cluster::human_tokens(plan.tokens)
        + " tokens saved in each session)") + (stays.empty() ? "" : " · stays: " + stays);
    const std::string about = std::to_string(plan.pairs.size()) + " skills listed twice (" + std::to_string(identical) + " identical, "
        + std::to_string(static_cast<long>(plan.pairs.size()) - identical) + " different), ~" + cluster::human_tokens(plan.repeated)
        + " tokens of the list repeated · off " + preview + ". Nothing is deleted, on puts them back; a personal copy at once, a plugin at the "
        "next start of an agent (Overview > Restart)";
    const std::string now = view.dedup ? "off" : "on";
    page.settings.push_back({"tooldup", "duplicates", "Duplicate copies", SettingKind::Choice, {"on", "off"}, about, false,
        [now](const cluster::Config&) {return now;}, [preview](const std::string& v) {
            return v == "off" ? "off: " + preview : std::string("on: every copy listed (default)");
        }});
    for (const cluster::SkillPair& pair: plan.pairs) {
        std::vector<std::string> options;
        std::string text = pair.identical ? "identical" : "different (kept both until you choose)";
        for (const cluster::SkillCopy& copy: pair.copies) {
            options.push_back(copy.name);
            text += " · " + copy.name + " (" + (copy.plugin.empty() ? std::string("personal") : "plugin " + copy.plugin) + ", "
                + std::to_string(calls.contains(copy.name) ? calls.at(copy.name) : 0) + " uses / " + period + ", ~" + std::to_string(copy.tokens) + " tokens)";
        }
        options.push_back("both");
        text += " · recommended: " + pair.copies.front().name;
        const std::string keep = pair.keep;
        page.settings.push_back({"tooldup", "keep:" + pair.base, "Duplicate · " + pair.base, SettingKind::Choice, options, text, false,
            [keep](const cluster::Config&) {return keep;}, [](const std::string& v) {
                return v == "both" ? std::string("both: every copy listed")
                    : "keeps " + v + ": the other copies turned off with Duplicate copies off";
            }});
    }
}

_cold cluster::SettingsPage cluster::tools_settings_page(const cluster::Config& config)
{
    using cluster::SettingKind;
    const cluster::ToolsView view = cluster::tools_view(config);
    const std::string period = std::to_string(config.toolsPeriod) + " d";
    cluster::SettingsPage page{"tools", "Tools", {}};
    page.settings.push_back({"tools", "mode", "Mode", SettingKind::Choice, {"manual", "auto"}, "how the states below are decided; every change applies to the "
        "running sessions at once (no restart)", false, [](const cluster::Config& cf) {return cf.toolsMode;},
        [](const std::string& v) {
            return v == "auto" ? std::string("auto: the states left on auto follow the stats - what the period shows unused goes manual only, back on once a "
                "prompt names it; never the tools named in the system prompts of xcluster") : std::string("manual: only the states you set (auto means on)");
        }});
    page.settings.push_back({"tools", "period_days", "Period (days)", SettingKind::Int, {}, "the window of the calls counted: the tags, the auto mode", false,
        [](const cluster::Config& cf) {return std::to_string(cf.toolsPeriod);}});
    page.settings.push_back({"tools", "hide_below", "Auto · hide below", SettingKind::Int, {}, "auto: fewer calls than this over the period, never named in a "
        "prompt -> manual only", false, [](const cluster::Config& cf) {return std::to_string(cf.toolsHideBelow);}});
    page.settings.push_back({"tools", "rare_below", "Tag · rare below", SettingKind::Int, {}, "tagged rare under this count of calls", false,
        [](const cluster::Config& cf) {return std::to_string(cf.toolsRareBelow);}});
    page.settings.push_back({"tools", "often_from", "Tag · often from", SettingKind::Int, {}, "tagged often from this count of calls", false,
        [](const cluster::Config& cf) {return std::to_string(cf.toolsOftenFrom);}});
    page.settings.push_back({"tools", "min_history_days", "Auto · stats needed (days)", SettingKind::Int, {}, "auto acts once the stats hold that many days "
        "(before: everything on)", false, [](const cluster::Config& cf) {return std::to_string(cf.toolsMinHistory);}});
    page.settings.push_back({"tools", "back_unused_days", "Auto · unused back after (days)", SettingKind::Int, {}, "a tool hidden with no call comes back on trial "
        "after that many days since it was hidden (0: never); the trial lasts the period, then it is judged on its calls of the trial only", false,
        [](const cluster::Config& cf) {return std::to_string(cf.toolsBackUnused);}});
    page.settings.push_back({"tools", "back_rare_days", "Auto · rare back after (days)", SettingKind::Int, {}, "a tool hidden with a few calls comes back on "
        "trial after that many days since it was hidden (0: never)", false, [](const cluster::Config& cf) {return std::to_string(cf.toolsBackRare);}});
    long tools = 0;
    long skills = 0;
    long hidden = 0;
    long off = 0;
    for (const cluster::ToolItem& item: view.items) {
        if (item.kind == "server") continue;
        ++(item.kind == "skill" ? skills : tools);
        if (item.effective == "manual") ++hidden;
        if (item.effective == "off") ++off;
    }
    const std::string summary = std::to_string(tools) + " MCP tools, " + std::to_string(skills) + " skills · stats: " + std::to_string(view.historyDays)
        + " d · manual only: " + std::to_string(hidden) + " · off: " + std::to_string(off);
    page.settings.push_back({"tools", "tools_summary", "Summary", SettingKind::Action, {}, "every MCP tool and skill the claude sessions were given "
        "(seen at their start), its calls over the period and its state. on: given; off: refused to every session; manual: hidden from the model, given "
        "for one turn when the prompt names it (a tool by its name, a connector by its name, a skill by /name); auto: decided by the mode",
        false, [summary](const cluster::Config&) {return summary;}});
    duplicates_settings_(page, view, period);
    const std::vector<std::string> states = {"auto", "on", "off", "manual"};
    const std::function<std::string(const std::string&)> help = [](const std::string& v) {
        if (v == "on") return std::string("on: always given");
        if (v == "off") return std::string("off: refused to every session (hidden, a call refused)");
        if (v == "manual") return std::string("manual: hidden from the model, given for a turn when the prompt names it (a skill: /name)");
        return std::string("auto: the mode decides (manual mode: on)");
    };
    for (const cluster::ToolItem& item: view.items) {
        if (!item.listed) continue;
        std::string label;
        std::string about = std::to_string(item.calls) + " calls / " + period + " · " + item.tag + " · now " + item.effective + " (" + item.why + ")";
        if (item.kind == "server") {
            label = "Server · " + item.server + " (" + std::to_string(item.tools) + " tools)";
            if (static_cast<std::size_t>(item.tools) > TOOLS_BIG_SERVER) about += " · its tools never used nor set follow it (not listed)";
        } else if (item.kind == "mcp") {
            label = "  " + item.server + " · " + item.name.substr(item.server.size() + 7);
        } else {
            label = "Skill · " + item.name;
        }
        if (item.named > 0) about += " · named " + std::to_string(item.named) + "x";
        if (!item.duplicate.empty()) about += " · duplicate (" + item.duplicate + ")";
        if (!item.note.empty()) about += " · " + item.note;
        const std::string state = item.state;
        page.settings.push_back({"toolstate", item.name, label, SettingKind::Choice, states, about, false, [state](const cluster::Config&) {return state;}, help});
    }
    return page;
}
