/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Context.cpp

File Description:
##  The context of a session at most and the rule that gives it
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* type */
#define _Attribute
#include <utils/utils.hpp>                 // _cold, _nodiscard
#include "cluster/session/Context.hpp"
#include "cluster/session/Tree.hpp"        // cluster::kind_of, cluster::kind_name
#include "cluster/base/Tools.hpp"          // cluster::data_dir, trim, lower, now, human_tokens, json_parse, expand_home
#include <initializer_list>                // std::initializer_list
#include <filesystem>                      // std::filesystem
#include <algorithm>                       // std::find, std::any_of
#include <fstream>                         // std::ifstream
#include <mutex>                           // std::mutex
#include <map>                             // std::map

//----------------------------------------------------------------//
/* TOOLS */

_cold static std::string setting_of_(const cluster::Config& config, const std::string& type)
{
    if (type == "root") return config.globalContext;
    if (type == "global") return config.compactGlobal;
    if (type == "sub-global") return config.compactSubGlobal;
    if (type == "sub-session") return config.sessionsContext;
    if (type == "one-shot") return config.compactOneShot;
    if (type == "annex") return config.compactAnnex;
    return "auto";
}

// the first entry of an override list matching
template <typename Match>
_cold static std::optional<cluster::ContextCap> override_(const std::vector<std::string>& list, const std::string& what, const Match& match)
{
    for (const std::string& entry: list)
        if (const std::optional<std::pair<std::string, std::string>> rule = cluster::context_override(entry); rule && match(rule->first))
            return cluster::ContextCap{rule->second, what + " " + rule->first};
    return std::nullopt;
}

_cold static bool project_matches_(const std::string& name, const std::string& cwd)
{
    // a path (/..., ~...): that folder and the ones under it; else the name of the folder
    if (cwd.empty()) return false;
    if (!name.starts_with("/") && !name.starts_with("~")) return cluster::lower(std::filesystem::path(cwd).filename().string()) == cluster::lower(name);
    std::string folder = cluster::expand_home(name).string();
    while (folder.size() > 1 && folder.ends_with('/'))
        folder.pop_back();
    return cwd == folder || cwd.starts_with(folder.ends_with('/') ? folder : folder + "/");
}

_cold static bool model_matches_(const std::string& name, const cluster::SessionSpec& spec)
{
    // "<provider>/<model>", a provider, a model, or a part of a model between dashes (opus, sonnet, haiku)
    const std::size_t slash = spec.backend.find('/');
    const std::string provider = cluster::lower(spec.backend.substr(0, slash));
    const std::string model = cluster::lower(!spec.model.empty() ? spec.model : slash == std::string::npos ? std::string() : spec.backend.substr(slash + 1));
    const std::string seen = cluster::lower(spec.modelSeen.substr(0, spec.modelSeen.find('['))); // the model it runs (none chosen, an alias chosen)
    const std::string wanted = cluster::lower(name);
    if (wanted == provider || wanted == cluster::lower(spec.backend)) return true;
    const std::initializer_list<std::string> names = {model, seen};
    return std::any_of(names.begin(), names.end(), [&wanted, &provider](const std::string& m) {
        return !m.empty() && (wanted == m || wanted == provider + "/" + m || ("-" + m + "-").find("-" + wanted + "-") != std::string::npos);
    });
}

//----------------------------------------------------------------//
/* FUNCTION */

_cold const std::vector<std::string>& cluster::context_types(void)
{
    static const std::vector<std::string> types = {"root", "global", "sub-global", "sub-session", "one-shot", "annex"};
    return types;
}

_cold std::string cluster::context_type(const cluster::SessionSpec& spec)
{
    if (spec.id == "g") return "root";
    if (spec.oneShot) return "one-shot";
    return cluster::kind_name(cluster::kind_of(spec)); // global | sub-global | sub-session | annex
}

_cold std::vector<std::string> cluster::context_sizes(void)
{
    return {"auto", "100k", "120k", "150k", "175k", "200k", "250k", "300k", "400k", "500k", "750k", "1M"};
}

_cold std::optional<std::string> cluster::context_session_choice(const std::string& value)
{
    const std::string text = cluster::lower(cluster::trim(value));
    if (text.empty() || text == "default" || text == "auto") return "";
    return cluster::Config::contextWindow(text);
}

_cold std::optional<std::string> cluster::context_choice(const std::string& value)
{
    const std::string text = cluster::lower(cluster::trim(value));
    if (text.starts_with("same as ")) {
        const std::string type = cluster::trim(text.substr(8));
        const std::vector<std::string>& types = cluster::context_types();
        if (std::find(types.begin(), types.end(), type) == types.end()) return std::nullopt;
        return "same as " + type;
    }
    return cluster::Config::contextWindow(value);
}

_cold std::optional<std::pair<std::string, std::string>> cluster::context_override(const std::string& entry)
{
    const std::size_t equal = entry.rfind('=');
    if (equal == std::string::npos) return std::nullopt;
    const std::string name = cluster::trim(entry.substr(0, equal));
    const std::optional<std::string> size = cluster::Config::contextWindow(entry.substr(equal + 1));
    if (name.empty() || !size || cluster::trim(entry.substr(equal + 1)).empty()) return std::nullopt;
    return std::make_pair(name, *size);
}

_cold cluster::ContextCap cluster::context_type_cap(const cluster::Config& config, const std::string& type)
{
    std::string at = type;
    for (std::size_t step = 0; step < cluster::context_types().size(); ++step) {
        const std::string value = setting_of_(config, at);
        if (!value.starts_with("same as ")) return {value, at};
        at = value.substr(8);
    }
    return {"auto", type}; // types pointing at each other: none gives a size
}

_cold cluster::ContextCap cluster::context_cap(const cluster::Config& config, const cluster::SessionSpec& spec)
{
    // the most precise wins: set on the session > category / tag > project > model > type > the window of the model
    if (const std::optional<std::string> own = cluster::Config::contextWindow(spec.context); own && *own != "auto") return {*own, "this session"};
    const std::optional<cluster::ContextCap> label = override_(config.compactByLabel, "category / tag", [&spec](const std::string& name) {
        const std::string wanted = cluster::lower(name);
        if (cluster::lower(spec.category) == wanted) return true;
        return std::any_of(spec.tags.begin(), spec.tags.end(), [&wanted](const std::string& tag) {return cluster::lower(tag) == wanted;});
    });
    if (label) return *label;
    if (const std::optional<cluster::ContextCap> project = override_(config.compactByProject, "project",
        [&spec](const std::string& name) {return project_matches_(name, spec.cwd);})) return *project;
    if (const std::optional<cluster::ContextCap> model = override_(config.compactByModel, "model",
        [&spec](const std::string& name) {return model_matches_(name, spec);})) return *model;
    return cluster::context_type_cap(config, cluster::context_type(spec));
}

_cold std::int64_t cluster::context_tokens(const std::string& size)
{
    const std::optional<std::string> window = cluster::Config::contextWindow(size);
    if (!window || *window == "auto") return 0;
    if (*window == "1M") return 1000000;
    return std::stoll(*window) * 1000;
}

_cold std::string cluster::context_measured(const std::string& type)
{
    struct Turn {std::int64_t time; std::string type; std::int64_t context; bool compacted;};
    static std::mutex mutex;
    static std::vector<Turn> turns;
    static std::filesystem::path read;
    static std::filesystem::file_time_type written{};
    static std::uintmax_t length = 0;

    const std::lock_guard<std::mutex> lock(mutex);
    const std::filesystem::path file = cluster::data_dir() / "usage.jsonl";
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) return "";
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);
    const std::int64_t since = cluster::now() - 7 * 86400;
    if (read != file || written != time || length != size) { // the ledger changed: the turns of the last 7 days again
        turns.clear();
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line)) {
            const cluster::Json json = cluster::json_parse(line, nullptr, false);
            if (!json.is_object() || json.value("time", std::int64_t{0}) < since || !json.contains("type")) continue;
            std::int64_t context = 0;
            const cluster::Json parts = json.value("ctx", cluster::Json::object());
            if (parts.is_object())
                for (const auto &[name, tokens]: parts.items())
                    if (tokens.is_number_integer()) context += tokens.get<std::int64_t>();
            turns.push_back({json.value("time", std::int64_t{0}), json.value("type", std::string()), context, json.value("compacted", std::int64_t{0}) > 0});
        }
        read = file;
        written = time;
        length = size;
    }
    std::int64_t total = 0;
    std::int64_t counted = 0;
    std::int64_t compactions = 0;
    for (const Turn& turn: turns) {
        if (turn.type != type || turn.time < since) continue;
        if (turn.context > 0) {
            total += turn.context;
            ++counted;
        }
        compactions += turn.compacted ? 1 : 0;
    }
    if (counted == 0 && compactions == 0) return "";
    return "last 7 days: " + (counted > 0 ? "average context " + cluster::human_tokens(total / counted) + ", " : std::string())
        + std::to_string(compactions) + (compactions == 1 ? " compaction" : " compactions");
}
