/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Completion.cpp

File Description:
##  Actions of the front-ends: the completion of the prompt
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/actions/ActionsShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <ctime>
#include <regex>
#include <mutex>
#include <set>

_cold cluster::CompletionProvider cluster::completion_provider(cluster::Manager& manager, std::function<std::string(void)> session)
{
    return [&manager, session](const cluster::CompletionKind kind, const std::string& query) {
        std::vector<cluster::Candidate> items;
        std::vector<float> scores; // of items: the closest first ([ui] matching)
        const std::function<void(void)> ranked = [&items, &scores]() {
            std::vector<std::size_t> order(items.size());
            for (std::size_t i = 0; i < order.size(); ++i)
                order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&scores](const std::size_t a, const std::size_t b) {return scores[a] < scores[b];});
            std::vector<cluster::Candidate> sorted;
            for (const std::size_t i: order)
                sorted.push_back(items[i]);
            items = std::move(sorted);
        };
        if (kind == cluster::CompletionKind::Shell) return cluster::shell_commands(query); // this computer (a replica too)
        if (kind == cluster::CompletionKind::Ex) {
            for (const auto &[ex, description]: cluster::ex_commands())
                if (const std::optional<float> s = cluster::match_score(query, cluster::trim(ex))) {
                    items.push_back({ex, ":" + cluster::trim(ex), description, ex.ends_with("/") || ex.ends_with(" ")});
                    scores.push_back(*s);
                }
            ranked();
            return items;
        }
        if (kind == cluster::CompletionKind::Setting) {
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& s: page.settings) {
                    if (s.kind == cluster::SettingKind::Action) continue;
                    const std::optional<float> a = cluster::match_score(query, s.key);
                    const std::optional<float> b = cluster::match_score(query, s.section + "." + s.key);
                    if (!a && !b) continue;
                    items.push_back({s.section + "." + s.key + "=", s.section + "." + s.key, s.label + " (now: " + (s.value ? s.value(manager.config()) : std::string()) + ")", true});
                    scores.push_back(std::min(a.value_or(1e9F), b.value_or(1e9F)));
                }
            ranked();
            return items;
        }
        // a replica: what only its core knows (the models, the prompts sent) asked to it, the rest completed here from what the interface holds (same
        // computer): a key never waits for an answer of the core
        if (manager.replica() && (kind == cluster::CompletionKind::Model || kind == cluster::CompletionKind::Effort || kind == cluster::CompletionKind::Attachment)) {
            try {
                for (const cluster::Json& c: manager.call({{"cmd", "complete"}, {"session", session()}, {"kind", static_cast<int>(kind)}, {"query", query}}))
                    items.push_back({c.value("value", std::string()), c.value("label", std::string()), c.value("description", std::string()), c.value("directory", false), c.value("source", std::string()), c.value("cost", std::string())});
            } catch (const utils::exception::IException&) {}
            return items;
        }
        const std::optional<cluster::Snapshot> snap = cluster::light_session(manager, session());
        const std::string cwd = snap ? snap->spec.cwd : cluster::expand_home("~").string();
        const std::string wanted = cluster::lower(query);
        const std::function<void(const std::string&, const std::string&)> add = [&](const std::string& value, const std::string& description) {
            const std::optional<float> score = cluster::match_score(wanted, value);
            if (!score) return;
            if (std::any_of(items.begin(), items.end(), [&](const cluster::Candidate& c) {return c.value == value;})) return;
            items.push_back({value, value, description, false});
            scores.push_back(*score);
        };
        switch (kind) {
            case cluster::CompletionKind::File:
                if (snap && snap->spec.global && !query.starts_with("/") && !query.starts_with("~")) {
                    // the global session: from the folder xcluster was started in, as ~/... paths (valid for it too)
                    std::error_code error;
                    const std::string base = cluster::short_path(std::filesystem::current_path(error).string());
                    const std::string prefix = base == "~" ? "~/" : base + "/";
                    std::vector<cluster::Candidate> list = cluster::complete_paths(cluster::expand_home(prefix).string(), query, false);
                    for (cluster::Candidate& candidate: list)
                        candidate.value = cluster::escape_path(prefix) + candidate.value;
                    return list;
                }
                return cluster::complete_paths(cwd, query, false);
            case cluster::CompletionKind::Folder: {
                // a name (no path typed): the projects of the map first, then the folders
                std::vector<cluster::Candidate> list;
                if (!query.empty() && query.find('/') == std::string::npos && !query.starts_with("~") && !query.starts_with("."))
                    for (const cluster::Project& p: cluster::projects(query)) {
                        list.push_back({cluster::escape_path(p.path), p.name, "project · " + (p.kind.empty() ? std::string("git") : p.kind) + " · " + p.path, true});
                        if (list.size() >= 12) break;
                    }
                for (const cluster::Candidate& c: cluster::complete_paths(cwd, query, true))
                    list.push_back(c);
                return list;
            }
            case cluster::CompletionKind::Mode:
                for (const auto &[mode, description]: cluster::permission_modes())
                    add(mode, description);
                break;
            case cluster::CompletionKind::Model:
            case cluster::CompletionKind::Effort:
                try {
                    const cluster::ModelInfo info = cluster::model_info(manager, session());
                    if (kind == cluster::CompletionKind::Model) {
                        for (const auto &[model, description]: info.models)
                            add(model, description + (info.model == model ? " (current)" : ""));
                    } else if (!info.efforts.empty()) {
                        add("default", "the one of the agent");
                        for (const std::string& level: info.efforts)
                            add(level, info.effort == level ? "current" : "");
                    }
                } catch (const utils::exception::IException&) {}
                break;
            case cluster::CompletionKind::Session: {
                // the groups (relative to this chat) with the count of sessions they mean, then the sessions: open ones first (their state, their
                // folder), then the closed ones; a name with a space: its id
                {
                    const cluster::Forest forest = manager.forest();
                    const std::string from = session();
                    static const std::vector<std::pair<std::string, std::string>> groups = {{"here", "this chat"}, {"sub-session", "the sub-sessions under it or its parent"},
                        {"sub-global", "the sub-globals under it or its parent"}, {"global", "its global"}, {"root", "the root global"}, {"annex", "the annexes (from a global)"}};
                    for (const auto& [group, about]: groups)
                        for (const std::string& prefix: {std::string(), std::string("-"), std::string(":")}) {
                            const std::optional<std::vector<std::string>> ids = cluster::session_group(forest, from, prefix + group);
                            if (!ids || (!prefix.empty() && !wanted.starts_with(prefix))) continue;
                            add(prefix + group, std::to_string(ids->size()) + (ids->size() == 1 ? " session · " : " sessions · ") + (prefix == "-" ? "the others than " : prefix == ":"
                                ? "every one of " : "") + about);
                        }
                }
                const std::function<std::string(const cluster::SessionSpec&)> handle = [](const cluster::SessionSpec& spec) {
                    return spec.name.find_first_of(" \t") == std::string::npos && !spec.name.empty() ? spec.name : spec.id;
                };
                for (const cluster::Snapshot& s: manager.listLight(false))
                    if (!s.spec.global) add(handle(s.spec), std::string("open · ") + cluster::state_name(s.state) + " · " + cluster::short_path(s.spec.cwd)
                        + (s.spec.category.empty() && s.spec.tags.empty() ? std::string() : " · " + cluster::label_text(s.spec))
                        + (s.spec.summary.empty() ? std::string() : " · " + cluster::one_line(s.spec.summary, 60)));
                for (const cluster::SessionSpec& spec: manager.trash())
                    add(handle(spec), "closed " + cluster::human_age(spec.deleted) + " ago · " + cluster::short_path(spec.cwd));
                break;
            }
            case cluster::CompletionKind::Tag:
            case cluster::CompletionKind::Category:
                // # the tags of the sessions, $ their categories (a broader node: what is below it), the most used first when nothing is typed
                {
                    const bool category = kind == cluster::CompletionKind::Category;
                    std::map<std::string, std::size_t> counts;
                    if (category) counts = cluster::category_counts(manager);
                    else
                        for (const cluster::Snapshot& s: manager.listLight(false))
                            for (const std::string& tag: std::set<std::string>(s.spec.tags.begin(), s.spec.tags.end()))
                                ++counts[tag];
                    std::vector<std::pair<std::string, std::size_t>> labels(counts.begin(), counts.end());
                    std::stable_sort(labels.begin(), labels.end(), [](const std::pair<std::string, std::size_t>& a, const std::pair<std::string, std::size_t>& b) {return a.second > b.second;});
                    for (const auto &[label, count]: labels)
                        add(label, count == 0 ? std::string("category of the taxonomy") : std::to_string(count) + (count == 1 ? " session" : " sessions"));
                }
                break;
            case cluster::CompletionKind::Attachment: {
                // [I / [T typed by hand: the pictures (of the prompts sent, the newest of the pictures folder) and the texts pasted in the
                // prompts sent, the newest first; none chosen: the [ stays a text
                const std::function<bool(const std::string&)> names = [&wanted](const std::string& name) {return name.starts_with(wanted) || wanted.starts_with(name);};
                const std::function<std::int64_t(const std::filesystem::path&)> age = [](const std::filesystem::path& path) {
                    std::error_code error;
                    const std::filesystem::file_time_type time = std::filesystem::last_write_time(path, error);
                    return error ? cluster::now() : static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::file_clock::to_sys(time).time_since_epoch()).count());
                };
                const std::vector<cluster::Draft> sent = manager.drafts(200);
                if (names("image")) {
                    std::vector<std::filesystem::path> pictures;
                    for (const cluster::Draft& draft: sent)
                        for (const std::string& path: draft.images)
                            pictures.emplace_back(path);
                    for (const std::filesystem::path& path: cluster::actions_detail::recent_pictures_())
                        pictures.push_back(path);
                    std::sort(pictures.begin(), pictures.end(), [&age](const std::filesystem::path& a, const std::filesystem::path& b) {return age(a) > age(b);});
                    std::set<std::string> listed;
                    for (const std::filesystem::path& path: pictures) {
                        std::error_code error;
                        if (listed.size() >= 12 || !std::filesystem::is_regular_file(path, error) || !listed.insert(path.string()).second) continue;
                        items.push_back({cluster::ATTACH_IMAGE + path.string(), "[Image] " + path.filename().string(),
                            cluster::human_age(age(path)) + " ago · " + cluster::short_path(path.parent_path().string()), false, "picture"});
                        scores.push_back(static_cast<float>(items.size()));
                    }
                }
                if (names("text") || names("pasted text")) {
                    std::set<std::string> listed;
                    for (const cluster::Draft& draft: sent) {
                        for (const std::string& paste: draft.pastes) {
                            if (listed.size() >= 12 || cluster::trim(paste).empty() || !listed.insert(paste).second) continue;
                            const std::size_t lines = static_cast<std::size_t>(std::count(paste.begin(), paste.end(), '\n')) + 1;
                            items.push_back({cluster::ATTACH_TEXT + paste, "[Pasted text] " + cluster::one_line(paste, 60),
                                std::to_string(lines) + " line" + (lines > 1 ? "s" : "") + " · " + std::to_string(paste.size()) + " chars · pasted in a prompt sent", false, "pasted"});
                            scores.push_back(static_cast<float>(items.size()));
                        }
                    }
                }
                return items; // in their order (the newest first), never ranked by the letters typed
            }
            case cluster::CompletionKind::Trash:
                for (const cluster::SessionSpec& spec: manager.trash())
                    add(spec.name, "closed " + cluster::human_age(spec.deleted) + " ago, " + cluster::short_path(spec.cwd));
                break;
            case cluster::CompletionKind::Command:
            case cluster::CompletionKind::Skill:
                // several of the same name: each one listed, its id written after the name (hidden: the core knows which one)
                for (const cluster::SlashEntry& entry: cluster::slash_entries(manager, session())) {
                    const bool inert = kind == cluster::CompletionKind::Skill && entry.startOnly; // not the first word: it would do nothing
                    const std::optional<float> score = cluster::match_score(wanted, entry.name);
                    if (!score) continue;
                    const std::string value = entry.shared ? entry.name + cluster::slash_tag(entry.id) : entry.name;
                    if (std::any_of(items.begin(), items.end(), [&](const cluster::Candidate& c) {return c.value == value;})) continue;
                    items.push_back({value, entry.name, inert ? "start of prompt only · " + entry.description : entry.description, false, entry.source, entry.cost, inert});
                    scores.push_back(*score);
                }
                break;
            default: break;
        }
        if (!wanted.empty()) ranked(); // the closest first
        std::stable_partition(items.begin(), items.end(), [](const cluster::Candidate& c) {return !c.startOnly;}); // the greyed ones below all
        if (items.size() > 60) items.resize(60);
        return items;
    };
}
