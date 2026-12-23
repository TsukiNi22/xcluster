/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Models.cpp

File Description:
##  Common tools: the models of the backends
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

static bool claude_driver_(const std::string& provider)
{
    return provider == "claude" || provider.starts_with("anthropic");
}

static cluster::Json claude_settings_(void)
{
    static std::mutex lock;
    const std::lock_guard<std::mutex> guard(lock);
    static cluster::Json cached;
    static std::int64_t at = 0;
    if (cluster::now() - at > 20) {
        at = cluster::now();
        cached = cluster::read_json(cluster::expand_home("~/.claude/settings.json")).value_or(cluster::Json::object());
    }
    return cached;
}

_cold static std::string claude_default_model_read_(void)
{
    // the "model" of ~/.claude/settings.json; an alias (sonnet, opus...) resolved to the id of the last turn run on it (the usage ledger), else the alias
    const cluster::Json settings = claude_settings_();
    // a file of another tool: anything else than a text is no model (a value() of the wrong type would fail every list of the sessions)
    const std::string model = settings.is_object() && settings.contains("model") && settings["model"].is_string() ? settings["model"].get<std::string>() : std::string();
    if (model.empty() || std::any_of(model.begin(), model.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})) return model;
    std::ifstream ledger(cluster::data_dir() / "usage.jsonl");
    std::string line;
    std::string found;
    while (std::getline(ledger, line)) {
        const std::size_t at = line.find("\"model\":\"");
        if (at == std::string::npos) continue;
        const std::string id = line.substr(at + 9, line.find('"', at + 9) - at - 9);
        if (id.find(model) != std::string::npos) found = id;
    }
    if (found.empty() && settings.contains("modelSettings") && settings["modelSettings"].is_object()) // never run here: a model of its modelSettings that the alias names
        for (const auto &[name, value]: settings["modelSettings"].items())
            if (name.find(model) != std::string::npos && name > found) found = name;
    return found.empty() ? model : found;
}

_cold std::string cluster::claude_default_model(void)
{
    // drawn at every frame by every interface: read at most once a minute (the ledger is scanned), from any thread
    static std::mutex lock;
    static std::string cached;
    static std::int64_t at = 0;
    const std::lock_guard<std::mutex> guard(lock);
    if (at == 0 || cluster::now() - at > 60) {
        cached = claude_default_model_read_();
        at = cluster::now();
    }
    return cached;
}

_cold std::string cluster::claude_default_effort(const std::string& model)
{
    const cluster::Json settings = claude_settings_();
    if (model.empty() || !settings.is_object() || !settings.contains("modelSettings") || !settings["modelSettings"].is_object()) return "";
    std::string best;
    for (const auto &[name, value]: settings["modelSettings"].items())
        if (value.is_object() && value.contains("effortLevel") && value["effortLevel"].is_string() && (model.find(name) == 0 || name.find(model) != std::string::npos) && name.size() >= best.size()) best = value["effortLevel"].get<std::string>();
    return best;
}

_cold std::string cluster::model_label(const std::string& backend, const std::string& modelUsed)
{
    // "claude/opus-5-5" when a model is chosen (in the backend, claude/opus) or loaded; else the one Claude Code starts on, marked (default)
    const std::size_t slash = backend.find('/');
    const std::string provider = backend.substr(0, slash);
    const bool chosen = slash != std::string::npos;
    std::string model = chosen ? backend.substr(slash + 1) : modelUsed;
    if (model.empty() && claude_driver_(provider)) model = claude_default_model();
    if (model.empty()) return provider + " (default)";
    // asked but not the one answering yet (a change mid-turn, a new agent not started): both, until the first answer of the new one
    if (chosen && claude_driver_(provider) && !modelUsed.empty() && !cluster::tools_detail::served_(model, modelUsed)) return provider + "/" + modelUsed + " -> " + model;
    return provider + "/" + (modelUsed.empty() ? model : modelUsed) + (chosen ? "" : " (default)");
}

_cold std::string cluster::effort_label(const std::string& effort, const std::string& configured, const std::string& backend, const std::string& modelUsed)
{
    if (!effort.empty() && effort != "default") return "think " + effort;
    // not chosen: the level of [agent] effort, else the one of the model in the settings of Claude Code - always shown, even before a first message
    if (!configured.empty()) return "think " + configured + " (default)";
    const std::string provider = backend.substr(0, backend.find('/'));
    const std::string model = !modelUsed.empty() ? modelUsed : backend.find('/') != std::string::npos ? backend.substr(backend.find('/') + 1) : claude_driver_(provider) ? claude_default_model() : std::string();
    const std::string level = claude_driver_(provider) ? claude_default_effort(model) : std::string();
    return "think " + (level.empty() ? std::string("default") : level + " (default)");
}

std::string cluster::tail_utf8(const std::string& text, const std::size_t max)
{
    // the end of a text (the live speech: what is being said), cut on a character
    if (text.size() <= max) return text;
    std::size_t from = text.size() - max;
    while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) ++from;
    return "…" + text.substr(from);
}

std::string cluster::head_utf8(const std::string& text, const std::size_t max)
{
    // the start of a text, cut on a character (a cut inside one made an invalid string: a JSON dump threw)
    if (text.size() <= max) return text;
    std::size_t to = max;
    while (to > 0 && (static_cast<unsigned char>(text[to]) & 0xC0) == 0x80) --to;
    return text.substr(0, to) + "\n[...]";
}
