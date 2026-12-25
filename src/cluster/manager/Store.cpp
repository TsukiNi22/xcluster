/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Store.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/session/Display.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/session/Tree.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>

/* tools */
_cold static const char* kind_name_(const cluster::EntryKind kind)
{
    switch (kind) {
        case cluster::EntryKind::User: return "user";
        case cluster::EntryKind::Assistant: return "assistant";
        case cluster::EntryKind::Thinking: return "thinking";
        case cluster::EntryKind::Tool: return "tool";
        case cluster::EntryKind::ToolResult: return "result";
        case cluster::EntryKind::System: return "system";
        case cluster::EntryKind::Error: return "error";
        case cluster::EntryKind::Display: return "display";
    }
    return "?";
}

/* history */
_cold std::vector<cluster::Hit> cluster::Manager::search(const std::string& text, const std::size_t max) const
{
    // Every log (sessions alive and in the trash), newest first
    std::map<std::string, std::string> names;
    for (const cluster::Snapshot& snap: this->listLight(false))
        names[snap.spec.id] = snap.spec.name;
    for (const cluster::SessionSpec& spec: this->trash())
        names[spec.id] = spec.name + " (trash)";
    const std::string trimmed = cluster::trim(text);
    if (trimmed.starts_with("$") && cluster::category_word(trimmed, 0) == trimmed.size()) {
        // "$bugfix": the sessions of that category or of one below it; none: searched as a text
        const std::set<std::string> scope = this->taxonomy().scope(cluster::lower(trimmed.substr(1)), true);
        std::vector<cluster::Hit> found;
        const std::function<void(const cluster::SessionSpec&)> byCategory = [&](const cluster::SessionSpec& spec) {
            if (spec.category.empty() || !scope.contains(spec.category)) return;
            found.push_back({spec.id, names[spec.id], spec.deleted > 0 ? spec.deleted : spec.created, "[category] " + spec.category});
        };
        for (const cluster::Snapshot& snap: this->listLight(false))
            byCategory(snap.spec);
        for (const cluster::SessionSpec& spec: this->trash())
            byCategory(spec);
        if (!found.empty()) {
            std::sort(found.begin(), found.end(), [](const cluster::Hit& a, const cluster::Hit& b) {return a.time > b.time;});
            if (found.size() > max) found.resize(max);
            return found;
        }
    }
    const bool labelsOnly = trimmed.starts_with("#");   // "#bugfix": the sessions with that category or tag
    const std::string wanted = cluster::lower(labelsOnly ? trimmed.substr(1) : text);
    std::vector<cluster::Hit> hits;
    std::error_code error;

    // the category and the tags of the sessions (alive and in the trash)
    const std::function<void(const cluster::SessionSpec&, const std::string&)> byLabel = [&](const cluster::SessionSpec& spec, const std::string& name) {
        std::string tags;
        bool found = !spec.category.empty() && (labelsOnly ? spec.category == wanted : spec.category.find(wanted) != std::string::npos);
        for (const std::string& tag: spec.tags) {
            tags += (tags.empty() ? "" : " ") + std::string("#") + tag;
            if (labelsOnly ? tag == wanted : tag.find(wanted) != std::string::npos) found = true;
        }
        if (found && !wanted.empty()) hits.push_back({spec.id, name, spec.deleted > 0 ? spec.deleted : spec.created, "[label] " + (spec.category.empty() ? std::string() : spec.category + " ") + tags});
    };
    for (const cluster::Snapshot& snap: this->listLight(false))
        byLabel(snap.spec, names[snap.spec.id]);
    for (const cluster::SessionSpec& spec: this->trash())
        byLabel(spec, names[spec.id]);
    if (labelsOnly) {
        std::sort(hits.begin(), hits.end(), [](const cluster::Hit& a, const cluster::Hit& b) {return a.time > b.time;});
        if (hits.size() > max) hits.resize(max);
        return hits;
    }

    // the logs of the sessions, then the conversations archived by /clear ("<id>-<time>.jsonl")
    std::vector<std::filesystem::path> files;
    for (const char* folder: {"logs", "logs/archive"})
        for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(cluster::data_dir() / folder, error))
            if (file.is_regular_file(error)) files.push_back(file.path());
    for (const std::filesystem::path& path: files) {
        const std::string stem = path.stem().string();
        const bool archived = path.parent_path().filename() == "archive";
        const std::string id = archived ? stem.substr(0, stem.find('-')) : stem;
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            if (cluster::lower(line).find(wanted) == std::string::npos) continue;
            try {
                const cluster::Json json = cluster::json_parse(line);
                std::string body = json.value("text", std::string());
                if (json.value("kind", 0) == static_cast<int>(cluster::EntryKind::Display)) body = cluster::display_text(cluster::json_parse(body, nullptr, false));
                if (cluster::lower(body).find(wanted) == std::string::npos) continue;
                const std::string name = names.contains(id) ? names[id] : id + " (deleted)";
                hits.push_back({id, archived ? name + " (archive)" : name, json.value("time", std::int64_t{0}), cluster::one_line(body, 200)});
            } catch (const cluster::Json::exception&) {}
        }
    }
    std::sort(hits.begin(), hits.end(), [](const cluster::Hit& a, const cluster::Hit& b) {return a.time > b.time;});
    if (hits.size() > max) hits.resize(max);
    return hits;
}

_cold std::string cluster::Manager::exportMarkdown(const std::string& id) const
{
    std::optional<cluster::Snapshot> snap = this->snapshot(id);
    std::string name = id;
    std::string cwd;
    if (snap) {
        name = snap->spec.name;
        cwd = snap->spec.cwd;
    } else {
        for (const cluster::SessionSpec& spec: this->trash())
            if (spec.id == id) {
                name = spec.name;
                cwd = spec.cwd;
            }
    }
    // an id, nothing else in its path (../ out of the logs: any .jsonl of this computer)
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no history for '" + id + "'");
    std::ifstream in(cluster::data_dir() / "logs" / (id + ".jsonl"));
    if (!in) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no history for '" + id + "'");
    std::ostringstream md;
    md << "# " << name << "\n\n> xcluster session `" << id << "`" << (cwd.empty() ? "" : " in `" + cluster::short_path(cwd) + "`") << "\n";

    std::string line;
    while (std::getline(in, line)) {
        cluster::Json json;
        try {
            json = cluster::json_parse(line);
        } catch (const cluster::Json::exception&) {
            continue;
        }
        const cluster::EntryKind kind = static_cast<cluster::EntryKind>(json.value("kind", 0));
        const std::string text = json.value("text", std::string());
        const std::string time = cluster::clock_time(json.value("time", std::int64_t{0}));
        if (json.value("origin", std::string()) == "warm") continue; // a keep-warm wake-up and its answer: not part of the conversation read
        switch (kind) {
            case cluster::EntryKind::User: md << "\n## User (" << time << ")\n\n" << text << "\n"; break;
            case cluster::EntryKind::Assistant: md << "\n## Assistant (" << time << ")\n\n" << text << "\n"; break;
            case cluster::EntryKind::Tool: md << "\n- `" << json.value("tool", std::string()) << "` " << text << "\n"; break;
            case cluster::EntryKind::Error: md << "\n> [!WARNING]\n> " << cluster::one_line(text, 400) << "\n"; break;
            case cluster::EntryKind::System: md << "\n*" << text << "*\n"; break;
            case cluster::EntryKind::Display: md << "\n" << cluster::display_text(cluster::json_parse(text, nullptr, false)) << "\n"; break;
            default: break;
        }
    }
    return md.str();
}

/* prompts: history and stash */
_cold void cluster::Manager::addHistory(const cluster::Draft& draft, const std::string& session)
{
    this->_userAt = cluster::now(); // the user is here (the idle trigger of the autonomous mode)
    // the [voice] mark is for the global session only: not in the history
    const std::string text = draft.text.starts_with("[voice] ") ? draft.text.substr(8) : draft.text;
    if (cluster::trim(text).empty()) return;
    std::error_code error;
    std::filesystem::create_directories(cluster::data_dir(), error);
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::ofstream(cluster::data_dir() / "history.jsonl", std::ios::app) << cluster::Json{{"time", cluster::now()}, {"session", session}, {"text", text},
        {"images", draft.images}, {"pastes", draft.pastes}}.dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
    if (this->config().historyLimit > 0 && this->_historyWrites++ % 25 == 0) // its oldest prompts dropped (checked every 25: not rewritten each time)
        (void)cluster::keep_newest(cluster::data_dir() / "history.jsonl", static_cast<std::size_t>(this->config().historyLimit), 0);
}

_cold std::vector<std::string> cluster::Manager::history(const std::size_t max, const std::string& session) const
{
    std::vector<std::string> texts;
    for (const cluster::Draft& draft: this->drafts(max, session))
        texts.push_back(draft.text);
    return texts;
}

_cold std::vector<cluster::Draft> cluster::Manager::drafts(const std::size_t max, const std::string& session) const
{
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        std::ifstream in(cluster::data_dir() / "history.jsonl");
        std::string line;
        while (std::getline(in, line))
            lines.push_back(line);
    }
    std::vector<cluster::Draft> list;
    for (auto it = lines.rbegin(); it != lines.rend() && list.size() < max; ++it) {
        const cluster::Json json = cluster::json_parse(*it, nullptr, false);
        if (json.is_discarded() || (!session.empty() && json.value("session", std::string()) != session)) continue;
        const cluster::Draft draft{json.value("text", std::string()), json.value("images", std::vector<std::string>()), json.value("pastes", std::vector<std::string>())};
        if (!draft.text.empty() && std::none_of(list.begin(), list.end(), [&](const cluster::Draft& d) {return d.text == draft.text;})) list.push_back(draft);
    }
    return list;
}

_cold cluster::StashAdd cluster::Manager::stashPush(const cluster::Draft& draft, const std::string& session, const bool force) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::stash_add(draft, session, this->config().stashMax, this->config().stashFull == "drop_oldest", force);
}

_cold std::optional<cluster::Draft> cluster::Manager::stashPop(const std::string& session)
{
    // tied to its session like the history: the newest prompt stashed from this session, else the newest of all
    const std::vector<cluster::StashEntry> list = cluster::stash_read();
    if (list.empty()) return std::nullopt;
    std::size_t at = list.size() - 1;
    for (std::size_t i = list.size(); !session.empty() && i-- > 0;)
        if (list[i].session == session) {
            at = i;
            break;
        }
    const std::optional<cluster::StashEntry> entry = cluster::stash_remove(at);
    return entry ? std::optional<cluster::Draft>(entry->draft) : std::nullopt;
}

_cold static std::mutex& drafts_mutex_(void)
{
    static std::mutex mutex;
    return mutex;
}

_cold void cluster::Manager::draftSave(const std::string& key, const cluster::Draft& draft) const
{
    // one draft per interface (the terminal, the window...): what is typed in its prompt, saved a moment after each change and at
    // the quit, given back at the next start; an empty prompt (sent, cleared) removes it
    std::lock_guard<std::mutex> lock(drafts_mutex_());
    const std::filesystem::path file = cluster::data_dir() / "drafts.json";
    cluster::Json all = cluster::read_json(file).value_or(cluster::Json::object());
    if (!all.is_object()) all = cluster::Json::object();
    if (cluster::trim(draft.text).empty()) {
        if (!all.contains(key)) return;
        all.erase(key);
    } else {
        all[key] = {{"text", draft.text}, {"images", draft.images}, {"pastes", draft.pastes}, {"time", cluster::now()}};
    }
    try {
        cluster::write_json(file, all);
    } catch (const utils::exception::IException&) {} // saved again at the next change
}

_cold std::optional<cluster::Draft> cluster::Manager::draftLoad(const std::string& key) const
{
    std::lock_guard<std::mutex> lock(drafts_mutex_());
    const std::optional<cluster::Json> all = cluster::read_json(cluster::data_dir() / "drafts.json");
    if (!all || !all->is_object() || !all->contains(key) || !(*all)[key].is_object()) return std::nullopt;
    const cluster::Json& d = (*all)[key];
    cluster::Draft draft{d.value("text", std::string()), d.value("images", std::vector<std::string>()), d.value("pastes", std::vector<std::string>())};
    if (cluster::trim(draft.text).empty()) return std::nullopt;
    return draft;
}

_cold std::size_t cluster::Manager::stashSize(void) const // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::stash_read().size();
}

_cold static cluster::Json usage_json_(const cluster::Usage& u)
{
    return {{"input", u.input}, {"cache_write", u.cacheCreation}, {"cache_write_1h", u.cacheCreation1h}, {"cache_read", u.cacheRead}, {"output", u.output}, {"thinking", u.thinking}};
}

_cold static cluster::Json context_json_(const cluster::Snapshot& snap)
{
    // its context: used / window, and once claude told it, the auto-compact threshold and what fills it by part (as /context)
    cluster::Json json = {{"used", snap.metrics.contextUsed}, {"window", snap.metrics.contextWindow}};
    if (snap.metrics.estimated) json["estimated"] = true; // guessed while its turn streams (with tokens.current): the real ones once the API tells them
    if (snap.context.at == 0) return json;
    json["auto_compact_at"] = snap.context.threshold > 0 ? cluster::Json(snap.context.threshold) : cluster::Json();
    json["parts"] = cluster::Json::object();
    for (const cluster::ContextPart& part: snap.context.parts)
        if (part.tokens > 0) json["parts"][part.id] = {{"name", part.name}, {"tokens", part.tokens}, {"kind", part.kind}};
    json["messages"] = snap.context.messages;
    json["told_at"] = snap.context.at;
    return json;
}

// the turn running: its cost guessed from its tokens so far and its parts (input / output / cache write / cache read), live (A.b: the web
// page, like the Cost panel of the terminal and the window); null when no turn runs or its price is not known
_cold static cluster::Json turn_cost_json_(const cluster::Config& config, const cluster::Snapshot& snap)
{
    const cluster::Metrics& m = snap.metrics;
    const std::string model = snap.modelUsed.empty() ? snap.spec.model : snap.modelUsed;
    const std::optional<double> turn = cluster::running_cost(config, snap);
    if (!turn) return nullptr;
    cluster::Json parts = cluster::Json::array();
    for (const auto &[name, cost]: cluster::turn_parts(config, m, model))
        parts.push_back({{"name", name}, {"usd", cost}});
    return {{"usd", *turn}, {"parts", parts}};
}

_cold cluster::Json cluster::Manager::toJson(const cluster::Snapshot& snap, const bool full) const
{
    const cluster::Metrics& m = snap.metrics;
    cluster::Json json = {
        {"id", snap.spec.id}, {"name", snap.spec.name}, {"cwd", snap.spec.cwd}, {"backend", snap.spec.backend},
        {"model", snap.modelUsed.empty() ? snap.spec.model : snap.modelUsed}, {"state", cluster::state_name(snap.state)}, {"background_busy", cluster::background_busy(snap)},
        {"warming", snap.warming}, // its turn is a keep-warm wake-up: the page / app tell nothing of it
        {"asleep", snap.asleep},   // its agent ended after a long idle: started again by the next prompt
        {"kind_style", cluster::kind_style_json(snap.spec)}, // its kind: icon, label, colour (lists, header, tabs)
        {"mode", snap.spec.mode}, {"effort", snap.spec.effort.empty() ? std::string("default") : snap.spec.effort}, {"auth", this->authKind(snap.spec.backend)},
        {"model_label", cluster::model_label(snap.spec.backend, snap.modelUsed)}, {"effort_label", cluster::effort_label(snap.spec.effort, this->config().effort, snap.spec.backend, snap.modelUsed)},
        {"queued", snap.queued}, {"queue_given", snap.queueGiven}, {"queue_from", snap.queueFrom}, {"summary", snap.spec.summary}, {"pinned", snap.spec.pin.is_object() ? cluster::Json{{"kind", snap.spec.pin.value("kind", std::string())}, {"id", snap.spec.pin.value("id", std::string())}, {"title", snap.spec.pin.value("title", std::string())}} : cluster::Json()}, {"panels", snap.spec.panels}, {"pin_folded", snap.spec.pinFolded}, {"category", snap.spec.category}, {"lead", snap.spec.lead}, {"role", snap.spec.role}, {"tags", snap.spec.tags}, {"labels_auto", snap.spec.labelsAuto}, {"resumable", cluster::resumable(snap)},
        {"kind", cluster::kind_name(cluster::kind_of(snap.spec))}, {"parent", snap.spec.parent}, // its place in the trees (Tree.hpp)
        {"warning", !snap.warning.empty() && cluster::now() - snap.warningAt < 60 ? snap.warning : std::string()},
        {"keep_warm", cluster::keep_warm_on(this->config(), snap)},
        {"cache_left", cluster::cache_left(this->config(), snap) ? cluster::Json(*cluster::cache_left(this->config(), snap)) : cluster::Json()},
        {"tokens", {{"last", m.last.total()}, {"current", m.current.total()}, {"total", cluster::live_total(m).total()},
            {"label", this->tokensLabel(snap, false)}, {"label_narrow", this->tokensLabel(snap, true)}, {"tooltip", this->tokensTooltip(snap)},
            {"detail", {{"last", usage_json_(m.last)}, {"current", usage_json_(m.current)}, {"total", usage_json_(cluster::live_total(m))}}}}},
        {"context", context_json_(snap)},
        {"context_at_most", snap.context.at != 0 ? cluster::Json(cluster::context_text(cluster::context_cap(this->config(), snap.spec))) : cluster::Json()}, // size, rule
        {"cost_usd", m.costKnown ? cluster::Json(cluster::live_cost(this->config(), snap)) : cluster::Json("local / unknown")},
        {"turn_cost", turn_cost_json_(this->config(), snap)},
    };
    if (snap.spec.halted) json["halted"] = true; // stopped by force by the user: its queue waits for their next prompt
    if (const cluster::TodoCount todo = cluster::todo_count(snap); todo.total > 0) json["todo"] = {{"done", todo.done}, {"total", todo.total}, {"stale", todo.stale}}; // its task list
    json["permissions"] = cluster::Json::array();
    for (const cluster::Permission& p: snap.permissions) {
        json["permissions"].push_back({{"request_id", p.requestId}, {"tool", p.tool}, {"description", cluster::one_line(p.description, 200)}});
        if (!p.reason.empty()) json["permissions"].back()["reason"] = cluster::one_line(p.reason, 300);
        if (p.safety) json["permissions"].back()["safety"] = true;
        if (p.hidden) json["permissions"].back()["later"] = true; // in the pending list: nothing waits for it
        // a question of the agent: its questions and options (answered with session_allow answers {question: label})
        if (p.tool == "AskUserQuestion" && p.input.contains("questions")) json["permissions"].back()["questions"] = p.input["questions"];
    }
    json["where"] = {{"folder", cluster::expand_home(snap.spec.cwd).string()}, {"host", cluster::host_name()}, {"pid", snap.pid},
        {"branch", cluster::git_branch(cluster::expand_home(snap.spec.cwd))}};
    if (!snap.lastError.empty()) json["error"] = snap.lastError;
    if (!snap.remoteUrl.empty()) json["remote"] = snap.remoteUrl;
    // its sub-agents: how many, how many running, since when (the oldest running one); the shells and monitors running counted apart
    std::int64_t total = 0, running = 0, shells = 0, monitors = 0;
    std::int64_t since = 0;
    for (const cluster::SubAgent& a: snap.agents) {
        const bool agent = a.kind != "shell" && a.group != "monitor";
        total += agent ? 1 : 0;
        if (a.status != "running") continue;
        if (!agent) {
            ++(a.group == "monitor" ? monitors : shells);
            continue;
        }
        ++running;
        since = since == 0 ? a.started : std::min(since, a.started);
    }
    json["agents"] = {{"total", total}, {"running", running}, {"since", since}, {"shells", shells}, {"monitors", monitors}};
    if (!full) return json;
    json["skills_loaded"] = snap.skillsLoaded;
    json["files_modified"] = snap.files;
    json["messages"] = cluster::Json::array();
    const std::size_t start = snap.entries.size() > 20 ? snap.entries.size() - 20 : 0;
    for (std::size_t i = start; i < snap.entries.size(); ++i) {
        const cluster::Entry& e = snap.entries[i];
        if (e.kind == cluster::EntryKind::Thinking || e.origin == "warm") continue; // a keep-warm wake-up: nothing to read
        json["messages"].push_back({{"kind", kind_name_(e.kind)}, {"text", cluster::one_line(e.text, e.kind == cluster::EntryKind::Assistant ? 2000 : 300)},
            {"tool", e.tool}, {"time", e.time}});
    }
    return json;
}
