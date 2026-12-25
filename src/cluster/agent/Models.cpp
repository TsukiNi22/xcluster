/**************************************************************\
Edition:
##  @date 11/10/2026 by @author Tsukini

File Name:
##  @file Models.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/agent/Models.hpp"
#include "cluster/base/Shared.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Demo.hpp"
#include <filesystem>
#include <algorithm>
#include <optional>
#include <cstdlib>
#include <chrono>
#include <mutex>
#include <map>

/* tools */
using Choices = std::vector<std::pair<std::string, std::string>>;

static std::mutex cacheMutex;
static std::map<std::string, std::pair<std::chrono::steady_clock::time_point, Choices>> choicesCache;

_cold static std::filesystem::path claude_catalog_(void)
{
    return cluster::data_dir() / "models-claude.json";
}

_cold static cluster::Json told_(const cluster::Json& json, const std::string& key)
{
    // the array of a file of another program: empty when it is not there or of another shape
    return json.is_object() && json.contains(key) && json[key].is_array() ? json[key] : cluster::Json::array();
}

_cold static std::string text_(const cluster::Json& json, const std::string& key)
{
    return json.is_object() && json.contains(key) && json[key].is_string() ? json[key].get<std::string>() : std::string();
}

_cold static cluster::Json claude_models_(void)
{
    const std::optional<cluster::Json> saved = cluster::read_json(claude_catalog_());
    return saved ? told_(*saved, "models") : cluster::Json::array();
}

_cold static cluster::Json codex_models_(void)
{
    // the list Codex keeps of the models of its account (empty on some versions)
    const char* home = std::getenv("CODEX_HOME");
    const std::filesystem::path folder = home && *home ? std::filesystem::path(home) : cluster::expand_home("~/.codex");
    const std::optional<cluster::Json> saved = cluster::read_json(folder / "models_cache.json");
    return saved ? told_(*saved, "models") : cluster::Json::array();
}

// Claude Code on Anthropic itself (not another endpoint through it)
_cold static bool anthropic_(const cluster::Provider& provider)
{
    return provider.driver == "claude" && provider.baseUrl.empty();
}

_cold static Choices list_models_(const cluster::Config& config, const cluster::Provider& provider)
{
    Choices out;
    const std::function<void(const std::string&, const std::string&)> add = [&](const std::string& model, const std::string& description) {
        if (model.empty() || std::any_of(out.begin(), out.end(), [&](const std::pair<std::string, std::string>& c) {return c.first == model;})) return;
        out.emplace_back(model, description);
    };

    if (anthropic_(provider)) {
        // Anthropic: the aliases (the latest of each family) then the ids, as Claude Code last told them (else the known ones)
        // the name of a model with its version: told in front of its description ("Opus 5.6 · ..."), else its display name
        const cluster::Json told = claude_models_();
        for (const cluster::Json& model: told)
            if (const std::string alias = text_(model, "value"); !alias.empty() && alias != "default" && !alias.starts_with("claude-")) {
                const std::string said = text_(model, "description");
                const std::string name = said.find(" \u00b7 ") == std::string::npos ? text_(model, "displayName") : std::string();
                add(alias, "alias: " + name + (name.empty() || said.empty() ? "" : " \u00b7 ") + said);
            }
        for (const cluster::Json& model: told) {
            const std::string id = text_(model, "resolvedModel").empty() ? text_(model, "value") : text_(model, "resolvedModel");
            const std::string said = text_(model, "description");
            const std::size_t dot = said.find(" \u00b7 ");
            if (id.starts_with("claude-")) add(id, dot != std::string::npos ? said.substr(0, dot) : text_(model, "displayName"));
        }
        if (told.empty()) {
            add("opus", "alias: the latest Opus");
            add("sonnet", "alias: the latest Sonnet");
            add("haiku", "alias: the latest Haiku");
            add("fable", "alias: the latest Fable");
            add("claude-opus-5-6", "Opus 5.6");
            add("claude-sonnet-5-6", "Sonnet 5.6");
            add("claude-haiku-5-5", "Haiku 5.5");
            add("claude-fable-5-2", "Fable 5.2");
        }
    } else if (provider.driver == "codex") {
        for (const cluster::Json& model: codex_models_())
            if (text_(model, "visibility") != "hide") add(text_(model, "slug"), "Codex");
    } else if (provider.name.starts_with("ollama") && !cluster::demo_enabled() && cluster::has_command("ollama")) {
        const std::vector<std::string> lines = cluster::split(cluster::shared_run("ollama-list", {"ollama", "list"}, "", 60, 3).value("out", std::string()), '\n');
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = cluster::split(lines[i], ' ');
            if (!fields.empty()) add(fields[0], "local (Ollama)");
        }
    } else if (provider.driver == "opencode" && cluster::has_command(config.command("opencode"))) {
        const std::vector<std::string> lines = cluster::split(cluster::shared_run("opencode-models", {config.command("opencode"), "models"}, "", 600, 5).value("out", std::string()), '\n');
        for (std::size_t i = 0; i < lines.size() && out.size() < 80; ++i)
            if (lines[i].find('/') != std::string::npos && lines[i].find(' ') == std::string::npos) add(lines[i], "opencode");
    }
    add(provider.model, "default of the provider");
    auto it = config.models.find(provider.name);
    if (it != config.models.end())
        for (const std::string& model: it->second)
            add(model, "config [models]");
    return out;
}

/* models */
_cold std::vector<std::pair<std::string, std::string>> cluster::model_choices(const cluster::Config& config, const cluster::Provider& provider)
{
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = choicesCache.find(provider.name);
        if (it != choicesCache.end() && now - it->second.first < std::chrono::seconds(60)) return it->second.second;
    }
    Choices list = list_models_(config, provider);
    std::lock_guard<std::mutex> lock(cacheMutex);
    choicesCache[provider.name] = {now, list};
    return list;
}

_cold void cluster::models_learn(const cluster::Json& models)
{
    if (!models.is_array() || models.empty()) return;
    cluster::Json kept = cluster::Json::array();
    for (const cluster::Json& model: models)
        if (!text_(model, "value").empty()) kept.push_back({{"value", text_(model, "value")}, {"resolvedModel", text_(model, "resolvedModel")},
            {"displayName", text_(model, "displayName")}, {"description", text_(model, "description")},
            {"supportsEffort", model.contains("supportsEffort") && model["supportsEffort"].is_boolean() && model["supportsEffort"].get<bool>()},
            {"supportedEffortLevels", told_(model, "supportedEffortLevels")}});
    if (kept.empty() || kept == claude_models_()) return;
    cluster::write_json(claude_catalog_(), {{"models", kept}});
    std::lock_guard<std::mutex> lock(cacheMutex);
    choicesCache.clear();
}

_cold std::vector<std::string> cluster::effort_levels_of(const cluster::Provider& provider, const std::string& model)
{
    const std::string name = model.substr(0, model.find('[')); // opus[1m]: opus
    if (provider.driver == "codex") {
        for (const cluster::Json& told: codex_models_())
            if (text_(told, "slug") == name) {
                std::vector<std::string> levels;
                for (const cluster::Json& level: told_(told, "supported_reasoning_levels"))
                    if (!text_(level, "effort").empty()) levels.push_back(text_(level, "effort"));
                return levels;
            }
    }
    if (anthropic_(provider)) {
        for (const cluster::Json& told: claude_models_()) {
            const std::string value = text_(told, "value");
            const std::string id = text_(told, "resolvedModel");
            if (value != (name.empty() ? std::string("default") : name) && (name.empty() || id.substr(0, id.find('[')) != name)) continue;
            std::vector<std::string> levels;
            if (told.value("supportsEffort", false))
                for (const cluster::Json& level: told_(told, "supportedEffortLevels"))
                    if (level.is_string()) levels.push_back(level.get<std::string>());
            return levels;
        }
    } else if (provider.driver == "claude" && name.find("claude") == std::string::npos) {
        return {}; // another model behind Claude Code (ollama, DeepSeek...): no thinking level of its own
    }
    return cluster::effort_levels(provider.driver);
}

/* effort */
_cold const std::vector<std::string>& cluster::effort_levels(const std::string& driver)
{
    static const std::vector<std::string> claude = {"low", "medium", "high", "xhigh", "max"};
    static const std::vector<std::string> codex = {"minimal", "low", "medium", "high", "xhigh"};
    static const std::vector<std::string> opencode = {"minimal", "low", "medium", "high", "max"};
    static const std::vector<std::string> none;
    if (driver == "claude") return claude;
    if (driver == "codex") return codex;
    if (driver == "opencode") return opencode;
    return none; // qwen: no effort
}

_cold std::vector<std::string> cluster::effort_args(const std::string& driver, const std::string& effort)
{
    // claude --effort, codex -c model_reasoning_effort=, opencode --variant (provider-specific)
    if (effort.empty() || effort == "default") return {};
    const std::vector<std::string>& levels = cluster::effort_levels(driver);
    if (std::find(levels.begin(), levels.end(), effort) == levels.end()) return {};
    if (driver == "claude") return {"--effort", effort};
    if (driver == "codex") return {"-c", "model_reasoning_effort=\"" + effort + "\""};
    if (driver == "opencode") return {"--variant", effort};
    return {};
}
