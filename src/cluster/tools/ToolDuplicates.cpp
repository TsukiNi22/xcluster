/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/12/2026 by @author Tsukini

File Name:
##  @file ToolDuplicates.cpp

File Description:
##  The skills the agents are told twice: the personal ones and the ones of
##  the plugins read on disk, paired by name, and what can turn a copy off
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>

/* project */
#include "cluster/tools/ToolManager.hpp"
#include "cluster/base/Tools.hpp"

/* type */
#include <filesystem>
#include <functional>
#include <algorithm>
#include <fstream>
#include <sstream>

constexpr std::size_t LISTED_DESCRIPTION = 1536;    // Claude Code cuts the description of its skills list there

_cold static std::string whole_(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

_cold static std::string unquoted_(const std::string& value)
{
    if (value.size() >= 2 && value.front() == value.back() && (value.front() == '"' || value.front() == '\''))
        return value.substr(1, value.size() - 2);
    return value;
}

_cold static std::map<std::string, std::string> front_matter_(const std::string& text)
{
    // the keys between the two --- of the head; a value folded over indented lines joined by spaces
    std::map<std::string, std::string> keys;
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || cluster::trim(line) != "---") return keys;
    std::string last;
    while (std::getline(in, line) && cluster::trim(line) != "---") {
        if (!line.empty() && (line[0] == ' ' || line[0] == '\t')) {
            if (!last.empty()) keys[last] += (keys[last].empty() ? "" : " ") + cluster::trim(line);
            continue;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        last = cluster::trim(line.substr(0, colon));
        const std::string value = cluster::trim(line.substr(colon + 1));
        keys[last] = value == ">" || value == "|" || value == ">-" || value == "|-" ? std::string() : unquoted_(value);
    }
    return keys;
}

_cold static cluster::SkillCopy copy_(const std::filesystem::path& folder, const std::string& plugin, const std::string& prefix)
{
    std::error_code error;
    const std::filesystem::path file = folder / "SKILL.md";
    const std::string text = whole_(file);
    std::map<std::string, std::string> head = front_matter_(text);
    cluster::SkillCopy copy;
    // a personal skill goes by its folder, a plugin one by the name of its head
    const std::string name = prefix.empty() || head["name"].empty() ? folder.filename().string() : head["name"];
    copy.name = prefix.empty() ? name : prefix + ":" + name;
    copy.plugin = plugin;
    copy.file = std::filesystem::weakly_canonical(file, error).string();
    copy.hash = static_cast<std::uint64_t>(std::hash<std::string>{}(text));
    if (head["disable-model-invocation"] != "true") // not told to the model: it costs nothing
        copy.tokens = static_cast<long>((copy.name.size() + std::min(head["description"].size(), LISTED_DESCRIPTION) + 4) / 4);
    return copy;
}

_cold static std::vector<std::filesystem::path> skill_folders_(const std::filesystem::path& root)
{
    // the folder itself when it is a skill, else its folders that are one, by name
    std::error_code error;
    std::vector<std::filesystem::path> out;
    if (std::filesystem::is_regular_file(root / "SKILL.md", error)) return {root};
    for (std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        std::error_code entry;
        if (std::filesystem::is_regular_file(it->path() / "SKILL.md", entry)) out.push_back(it->path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

_cold static void plugin_skills_(const std::filesystem::path& home, const std::string& key, const std::filesystem::path& install,
    cluster::SkillDisk& disk)
{
    std::error_code error;
    const std::size_t at = key.find('@');
    const std::string name = key.substr(0, at);
    const std::string market = at == std::string::npos ? std::string() : key.substr(at + 1);
    // what says its content: plugin.json and the entry of the marketplace (a repository of several plugins: the entry alone)
    std::vector<cluster::Json> manifests;
    if (const std::optional<cluster::Json> own = cluster::read_json(install / ".claude-plugin" / "plugin.json"); own && own->is_object()
        && (!own->contains("name") || (*own)["name"] == name))
        manifests.push_back(*own);
    for (const std::filesystem::path& file: {install / ".claude-plugin" / "marketplace.json",
        home / "plugins" / "marketplaces" / market / ".claude-plugin" / "marketplace.json"}) {
        const std::optional<cluster::Json> list = cluster::read_json(file);
        if (!list || !list->is_object() || !list->contains("plugins") || !(*list)["plugins"].is_array()) continue;
        bool found = false;
        for (const cluster::Json& entry: (*list)["plugins"])
            if (entry.is_object() && entry.contains("name") && entry["name"] == name) {
                manifests.push_back(entry);
                found = true;
            }
        if (found) break;
    }
    cluster::SkillPlugin plugin;
    plugin.key = key;
    std::vector<std::filesystem::path> roots = {install / "skills"};
    for (const cluster::Json& manifest: manifests) {
        for (const char* more: {"hooks", "agents", "commands", "mcpServers", "lspServers", "outputStyles"})
            plugin.other = plugin.other || manifest.contains(more);
        if (!manifest.contains("skills")) continue;
        const cluster::Json paths = manifest["skills"].is_array() ? manifest["skills"] : cluster::Json::array({manifest["skills"]});
        for (const cluster::Json& path: paths)
            if (path.is_string()) roots.push_back((install / path.get<std::string>()).lexically_normal());
    }
    for (const char* more: {"hooks", "agents", "commands", "output-styles", ".mcp.json", ".lsp.json"})
        plugin.other = plugin.other || std::filesystem::exists(install / more, error);
    std::set<std::string> seen;
    for (const std::filesystem::path& root: roots)
        for (const std::filesystem::path& folder: skill_folders_(root)) {
            const cluster::SkillCopy copy = copy_(folder, key, name);
            if (!seen.insert(copy.name).second) continue;
            plugin.skills.push_back(copy.name);
            disk.copies.push_back(copy);
        }
    if (!plugin.skills.empty()) disk.plugins.push_back(std::move(plugin));
}

_cold std::filesystem::path cluster::claude_home(void)
{
    const char* own = std::getenv("CLAUDE_CONFIG_DIR");
    return own && *own ? std::filesystem::path(own) : cluster::expand_home("~/.claude");
}

_cold cluster::SkillDisk cluster::skills_on_disk(const std::filesystem::path& home)
{
    cluster::SkillDisk disk;
    for (const std::filesystem::path& folder: skill_folders_(home / "skills"))
        disk.copies.push_back(copy_(folder, "", ""));
    const std::optional<cluster::Json> settings = cluster::read_json(home / "settings.json");
    const std::optional<cluster::Json> installed = cluster::read_json(home / "plugins" / "installed_plugins.json");
    if (!settings || !settings->is_object() || !settings->contains("enabledPlugins") || !(*settings)["enabledPlugins"].is_object()) return disk;
    if (!installed || !installed->is_object() || !installed->contains("plugins") || !(*installed)["plugins"].is_object()) return disk;
    for (const auto &[key, on]: (*settings)["enabledPlugins"].items()) {
        if (!on.is_boolean() || !on.get<bool>() || !(*installed)["plugins"].contains(key)) continue;
        const cluster::Json& entry = (*installed)["plugins"][key];
        const cluster::Json versions = entry.is_array() ? entry : cluster::Json::array({entry});
        std::string path;
        for (const cluster::Json& version: versions) {
            if (!version.is_object() || !version.contains("installPath") || !version["installPath"].is_string()) continue;
            const bool user = version.contains("scope") && version["scope"] == "user";
            if (path.empty() || user) path = version["installPath"].get<std::string>();
        }
        if (!path.empty()) plugin_skills_(home, key, path, disk);
    }
    return disk;
}

_cold cluster::Duplicates cluster::duplicates_plan(const cluster::SkillDisk& disk, const std::map<std::string, std::string>& keep,
    const std::map<std::string, std::string>& states)
{
    cluster::Duplicates plan;
    std::map<std::string, std::vector<cluster::SkillCopy>> bases;
    for (const cluster::SkillCopy& copy: disk.copies) {
        const std::size_t colon = copy.name.find(':');
        bases[colon == std::string::npos ? copy.name : copy.name.substr(colon + 1)].push_back(copy);
    }
    std::set<std::string> candidates; // the plugin copies a kept one replaces
    for (auto &[base, copies]: bases) {
        if (copies.size() < 2) continue;
        // the personal one first (the bare name the prompts use, always up to date), then by name
        std::sort(copies.begin(), copies.end(), [](const cluster::SkillCopy& a, const cluster::SkillCopy& b) {
            return a.plugin.empty() != b.plugin.empty() ? a.plugin.empty() : a.name < b.name;
        });
        cluster::SkillPair pair;
        pair.base = base;
        pair.identical = std::all_of(copies.begin(), copies.end(), [&copies](const cluster::SkillCopy& c) {return c.hash == copies.front().hash;});
        pair.keep = pair.identical ? copies.front().name : "both";
        if (const auto chosen = keep.find(base); chosen != keep.end() && (chosen->second == "both"
            || std::any_of(copies.begin(), copies.end(), [&chosen](const cluster::SkillCopy& c) {return c.name == chosen->second;})))
            pair.keep = chosen->second;
        for (std::size_t i = 1; i < copies.size(); ++i)
            plan.repeated += copies[i].tokens;
        pair.copies = copies;
        plan.pairs.push_back(pair);
        if (pair.keep == "both") continue;
        const bool gone = states.contains(pair.keep) && states.at(pair.keep) == "off";
        for (const cluster::SkillCopy& copy: pair.copies) {
            if (copy.name == pair.keep) continue;
            if (gone) {
                plan.left[copy.name] = "the copy to keep (" + pair.keep + ") is off by hand";
                continue;
            }
            const std::string by = states.contains(copy.name) ? states.at(copy.name) : std::string();
            if (by == "on") {
                plan.left[copy.name] = "set on by hand";
                continue;
            }
            if (!copy.plugin.empty()) { // a state by hand hides nothing of a plugin: still to be replaced
                candidates.insert(copy.name);
                continue;
            }
            if (!by.empty()) continue; // off or manual by hand already: that stays
            plan.off.insert(copy.name);
            plan.tokens += copy.tokens;
        }
    }
    // Claude Code cannot hide one skill of a plugin: the whole plugin, when nothing of it would be lost
    for (const cluster::SkillPlugin& plugin: disk.plugins) {
        std::string also;
        long count = 0;
        for (const std::string& skill: plugin.skills) {
            if (candidates.contains(skill)) ++count;
            else also += (also.empty() ? "" : ", ") + skill.substr(skill.find(':') + 1);
        }
        if (count == 0) continue;
        if (also.empty() && !plugin.other) {
            plan.plugins.insert(plugin.key);
            for (const cluster::SkillCopy& copy: disk.copies)
                if (copy.plugin == plugin.key) plan.tokens += copy.tokens;
            continue;
        }
        for (const std::string& skill: plugin.skills)
            if (candidates.contains(skill))
                plan.left[skill] = "Claude Code cannot hide one skill of a plugin, and " + plugin.key + (also.empty()
                    ? std::string(" holds more than skills") : " also has " + also);
    }
    return plan;
}
