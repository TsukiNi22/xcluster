/**************************************************************\
Edition:
##  @date 29/12/2026 by @author Tsukini

File Name:
##  @file McpHelp.cpp

File Description:
##  A tool call which cannot work as made: the names meant (near
##  names, synonyms) and the arguments of the tool. No model
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/control/Mcp.hpp"
#include <functional>
#include <algorithm>
#include <utility>
#include <numeric>
#include <cctype>
#include <string>
#include <vector>
#include <set>
#include <map>

// the words of a name, each in its family: cron_create, CronCreate and schedule_add share theirs
_cold static std::set<std::string> words_(const std::string& name)
{
    static const std::map<std::string, std::string> family = {
        {"create", "add"}, {"new", "add"}, {"make", "add"}, {"insert", "add"}, {"spawn", "add"}, {"start", "add"}, {"launch", "add"},
        {"delete", "cancel"}, {"remove", "cancel"}, {"rm", "cancel"}, {"drop", "cancel"}, {"kill", "cancel"}, {"stop", "cancel"}, {"close", "cancel"},
        {"ls", "list"}, {"all", "list"}, {"get", "read"}, {"show", "read"}, {"view", "read"}, {"fetch", "read"}, {"info", "status"}, {"state", "status"},
        {"update", "edit"}, {"set", "edit"}, {"modify", "edit"}, {"change", "edit"}, {"message", "send"}, {"msg", "send"}, {"prompt", "send"},
        {"tell", "send"}, {"reply", "send"}, {"cron", "schedule"}, {"timer", "schedule"}, {"wake", "schedule"}, {"wakeup", "schedule"},
        {"remind", "schedule"}, {"reminder", "schedule"}, {"alarm", "schedule"}, {"tasks", "task"}, {"todo", "task"}, {"jobs", "job"},
        {"sessions", "session"}, {"agent", "session"}, {"worker", "session"}, {"child", "session"}, {"subsession", "session"},
        {"exec", "run"}, {"execute", "run"}, {"command", "run"}, {"shell", "run"}, {"bash", "run"}, {"find", "search"}, {"grep", "search"},
        {"question", "ask"}, {"popup", "ask"}, {"notification", "notify"}, {"alert", "notify"}, {"picture", "image"}, {"skills", "skill"},
        {"at", "when"}, {"time", "when"}, {"delay", "when"}, {"interval", "every"}, {"text", "send"}, {"body", "send"}, {"content", "send"},
        {"dir", "cwd"}, {"directory", "cwd"},
    };
    std::set<std::string> out;
    std::string word;
    const std::function<void(void)> end = [&out, &word]() {
        if (word.empty()) return;
        const std::map<std::string, std::string>::const_iterator at = family.find(word);
        out.insert(at == family.end() ? word : at->second);
        word.clear();
    };

    for (const char ch: name) {
        if (!std::isalnum(static_cast<unsigned char>(ch))) {
            end();
            continue;
        }
        if (std::isupper(static_cast<unsigned char>(ch))) end(); // camelCase
        word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    end();
    return out;
}

// the letters to change to make one name the other
_cold static std::size_t distance_(const std::string& a, const std::string& b)
{
    std::vector<std::size_t> row(b.size() + 1);

    std::iota(row.begin(), row.end(), std::size_t{0});
    for (std::size_t i = 1; i <= a.size(); ++i) {
        std::size_t corner = std::exchange(row[0], i);
        for (std::size_t j = 1; j <= b.size(); ++j)
            corner = std::exchange(row[j], std::min({row[j] + 1, row[j - 1] + 1, corner + (a[i - 1] == b[j - 1] ? 0 : 1)}));
    }
    return row[b.size()];
}

// 0 to 1: how likely one name was written for the other
_cold static double near_(const std::string& asked, const std::string& known)
{
    const std::set<std::string> a = words_(asked);
    const std::set<std::string> b = words_(known);
    const std::size_t longest = std::max(asked.size(), known.size());
    const std::size_t apart = distance_(asked, known);

    if (longest == 0) return 0.0;
    if (apart <= 2 && apart * 3 <= longest) return 1.0; // a slip of the keys, never two short names alike by their size
    const std::ptrdiff_t common = std::count_if(a.begin(), a.end(), [&b](const std::string& word) {return b.contains(word);});
    const double shared = a.empty() || b.empty() ? 0.0 : 2.0 * static_cast<double>(common) / static_cast<double>(a.size() + b.size());
    return 0.7 * shared + 0.3 * (1.0 - static_cast<double>(apart) / static_cast<double>(longest));
}

// "name(required*, other)" of a tool of tools/list
_cold static std::string signature_(const cluster::Json& tool)
{
    const cluster::Json schema = tool.value("inputSchema", cluster::Json::object());
    const cluster::Json required = schema.value("required", cluster::Json::array());
    const cluster::Json properties = schema.value("properties", cluster::Json::object());
    std::string out;

    for (const auto &[key, value]: properties.items())
        out += (out.empty() ? "" : ", ") + key + (std::find(required.begin(), required.end(), key) != required.end() ? "*" : "");
    return tool.value("name", std::string()) + "(" + out + ")";
}

// the names of known near enough, the closest first
_cold static std::vector<std::string> closest_(const std::string& asked, const std::vector<std::string>& known, const std::size_t count, const double least)
{
    std::vector<std::pair<double, std::string>> scored;
    std::vector<std::string> out;

    for (const std::string& name: known)
        if (const double score = near_(asked, name); score >= least) scored.emplace_back(score, name);
    std::stable_sort(scored.begin(), scored.end(), [](const std::pair<double, std::string>& a, const std::pair<double, std::string>& b) {return a.first > b.first;});
    for (std::size_t i = 0; i < scored.size() && i < count; ++i)
        out.push_back(scored[i].second);
    return out;
}

_cold std::string cluster::mcp_unknown_help(const std::string& asked, const cluster::Json& tools)
{
    std::vector<std::string> known;
    std::string out;

    for (const cluster::Json& tool: tools)
        known.push_back(tool.value("name", std::string()));
    for (const std::string& name: closest_(asked, known, 3, 0.4))
        for (const cluster::Json& tool: tools)
            if (tool.value("name", std::string()) == name) out += (out.empty() ? "" : " | ") + signature_(tool);
    return "unknown tool " + asked + " of xcluster: nothing was done. "
        + (out.empty() ? std::string("No near name: read your tool list of xcluster.") : "Perhaps meant (arguments, * required): " + out);
}

_cold std::string cluster::mcp_arguments_help(const cluster::Json& tool, const cluster::Json& arguments, const bool failed)
{
    const cluster::Json schema = tool.value("inputSchema", cluster::Json::object());
    const cluster::Json properties = schema.value("properties", cluster::Json::object());
    std::vector<std::string> known;
    std::string strange;

    for (const auto &[key, value]: properties.items())
        known.push_back(key);
    if (arguments.is_object())
        for (const auto &[key, value]: arguments.items()) {
            if (properties.contains(key)) continue;
            const std::vector<std::string> meant = closest_(key, known, 1, 0.5);
            if (meant.empty() && !failed) continue; // an alias the core takes: not told
            strange += (strange.empty() ? "" : ", ") + key + (meant.empty() ? std::string() : " (did you mean " + meant.front() + "?)");
        }
    if (!failed) return strange.empty() ? std::string() : "note: not an argument of this tool, ignored: " + strange;
    return "arguments of " + signature_(tool) + " (* required)" + (strange.empty() ? std::string() : "; not one of them: " + strange);
}
