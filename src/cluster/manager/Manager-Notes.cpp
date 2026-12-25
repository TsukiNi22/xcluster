/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file Manager-Notes.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Context.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/base/Tools.hpp"
#include <fstream>
#include <sstream>

/* the changes of settings told to the sessions they concern (readme/settings.md: Overview) */
namespace {

constexpr std::size_t NOTE_LOG = 50;    // the notes kept for the Overview page
constexpr std::int64_t BY_MS = 5000;    // a change made by the tool of a session: the next diff within this time is its own

_cold std::string file_text_(const std::string& path)
{
    // a system prompt file: its text (a change of it is a change of what the agent is told)
    std::ifstream in(cluster::expand_home(path));
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

_cold std::map<std::string, std::pair<std::string, std::string>> values_(const cluster::Config& config, const bool filesOnly)
{
    // section.key -> {its value, its label "Page > Label"}: the settings that change what an agent does, as the settings page shows them
    // (filesOnly: the system prompt files alone, read every few seconds)
    std::map<std::string, std::pair<std::string, std::string>> out;
    const std::vector<cluster::SettingsPage> pages = filesOnly ? std::vector<cluster::SettingsPage>() : cluster::settings_pages(config);
    for (const cluster::Behaviour& b: cluster::behaviour_settings()) {
        if (b.key == "file.global_prompt") {
            out[b.key] = {std::to_string(std::hash<std::string>{}(file_text_(config.globalPrompt))), "Global session > its system prompt file (" + cluster::short_path(config.globalPrompt) + ")"};
            continue;
        }
        if (b.key == "file.sessions_prompt") {
            out[b.key] = {std::to_string(std::hash<std::string>{}(file_text_(config.sessionsPrompt))), "Sessions > their system prompt file (" + cluster::short_path(config.sessionsPrompt) + ")"};
            continue;
        }
        if (b.key == "mcp.code_routing") { // the route of each custom server: its source, the global one, a profile's mode: (a file: read every 5 s too)
            out[b.key] = {cluster::code_routes_text(config), "Code mode > the route of the servers"};
            continue;
        }
        const std::size_t dot = b.key.find('.');
        for (const cluster::SettingsPage& page: pages) {
            if (page.section == "overview" || out.contains(b.key)) continue;
            for (const cluster::Setting& s: page.settings)
                if (s.section == b.key.substr(0, dot) && s.key == b.key.substr(dot + 1) && s.kind != cluster::SettingKind::Action) {
                    out[b.key] = {s.value(config), page.title + " > " + s.label};
                    break;
                }
        }
    }
    return out;
}

} // namespace

_cold void cluster::Manager::changedBy(const std::string& session)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_changedBy = {session, cluster::now_ms()};
}

_cold void cluster::Manager::notesTick_(void)
{
    // each second: a new version of the settings (the page, the file, a tool) compared with the last one; each session it concerns told
    // (a note with its next prompt or at a step of its turn: Session::setNote), never the session whose tool made the change; the notes taken
    // logged; every 10 s the sessions behind a change taken at the start only started again when idle and cold (or asked: Restart)
    if (this->_replica) return;
    const cluster::Config& config = this->config();
    const std::int64_t now = cluster::now_ms();
    std::vector<cluster::Snapshot> sessions = this->listLight(true);
    std::vector<std::pair<std::string, std::string>> changed; // section.key, its label
    std::map<std::string, std::pair<std::string, std::string>> was; // section.key -> before, after
    static std::int64_t filesAt = 0; // the system prompt files: read again every 5 s (an edit of them is no new version of the settings)
    if (&config != this->_notedConfig || now - filesAt >= 5000) {
        filesAt = now;
        const std::map<std::string, std::pair<std::string, std::string>> values = values_(config, &config == this->_notedConfig);
        std::lock_guard<std::mutex> lock(this->_mutex);
        const bool first = this->_notedConfig == nullptr;
        this->_notedConfig = &config;
        for (const auto &[key, value]: values) {
            const auto before = this->_behaviour.find(key);
            if (!first && before != this->_behaviour.end() && before->second != value.first) {
                changed.emplace_back(key, value.second);
                was[key] = {before->second, value.first};
            }
            this->_behaviour[key] = value.first;
        }
    }
    std::string by;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!changed.empty() && now - this->_changedBy.second < BY_MS) by = this->_changedBy.first;
        if (!changed.empty()) this->_changedBy = {};
    }
    // what each session is told: merged with what it was not told yet (its first value kept: back to it, nothing to tell)
    std::map<std::string, std::string> notes; // session -> the note (empty: none left)
    std::map<std::string, std::string> lines;
    if (!changed.empty()) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const cluster::Snapshot& s: sessions) {
            const bool global = s.spec.id == GLOBAL_ID;
            if (s.spec.id == by) continue;
            bool touched = false;
            for (const auto &[key, label]: changed) {
                const cluster::Behaviour* b = cluster::setting_behaviour(key);
                if (b == nullptr || (b->audience != "all" && (b->audience == "global") != global)) continue; // not for this one
                cluster::Json& item = this->_notes[s.spec.id][key];
                if (!item.contains("before")) item["before"] = was[key].first;
                item["after"] = was[key].second;
                item["label"] = label;
                item["restart"] = b->restart;
                if (item.value("before", std::string()) == item.value("after", std::string()) && !key.starts_with("file.")) this->_notes[s.spec.id].erase(key);
                if (b->restart) this->_stale[s.spec.id][key] = now;
                touched = true;
            }
            if (!touched) continue;
            std::string text;
            std::string line;
            std::set<std::string> parts;
            for (const auto &[key, item]: this->_notes[s.spec.id]) {
                const bool file = key.starts_with("file.");
                const std::string after = item.value("after", std::string());
                text += "- " + item.value("label", std::string()) + (file ? ": changed (read it again now)" : ": " + (item.value("before", std::string()).empty() ? std::string("(none)")
                    : item.value("before", std::string())) + " -> " + (after.empty() ? std::string("(none)") : after));
                // --resume keeps the system prompt of the conversation (measured: ChangeCost.hpp), the tools are read at a start
                if (item.value("restart", false)) text += key.ends_with("prompt") ? " (your system prompt itself: written again after a compaction or /clear, a restart keeps it)"
                    : " (taken by your agent at its next start: its tools are read when it starts)";
                text += "\n";
                const std::size_t gt = item.value("label", std::string()).rfind("> ");
                line += (line.empty() ? "" : "; ") + item.value("label", std::string()).substr(gt == std::string::npos ? 0 : gt + 2) + (file ? std::string(" changed") : " → " + after);
                const std::string part = key == "agent.question_options" || key == "agent.question_count" || key == "agent.question_categories" ? "agent.questions"
                    : key == "agent.work_method_text" ? "agent.work_method" : key;
                if (!parts.insert(part).second) continue;
                if (const std::string written = this->promptPart_(part, global); !written.empty()) text += written + "\n";
            }
            notes[s.spec.id] = text.empty() ? std::string() : "<xcluster-settings-change>\nThe user changed settings of xcluster that concern you. They hold from now on, "
                "over what your system prompt says of them (a note of xcluster, not a message of the user: do not answer it, go on with your work).\n" + text
                + "</xcluster-settings-change>";
            lines[s.spec.id] = line.empty() ? std::string() : "⚙ told: " + line;
        }
    }
    for (const auto &[id, text]: notes) {
        try {
            this->get_(id)->setNote(text, lines[id], config.changeNotes);
        } catch (const std::exception& e) {
            cluster::debug("notes", id + ": not told (" + std::string(e.what()) + ")");
        }
    }
    // the notes taken (with a prompt, at a step): logged, out of what is waiting
    std::vector<std::string> waiting;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const auto &[id, items]: this->_notes)
            if (!items.empty()) waiting.push_back(id);
    }
    for (const std::string& id: waiting) {
        std::shared_ptr<cluster::Session> session;
        try {
            session = this->get_(id);
        } catch (const std::exception&) { // closed: nothing to tell any more
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_notes.erase(id);
            continue;
        }
        if (session->notePending()) continue;
        std::lock_guard<std::mutex> lock(this->_mutex);
        std::string text;
        std::string line;
        for (const auto &[key, item]: this->_notes[id]) {
            text += item.value("label", std::string()) + ": " + item.value("before", std::string()) + " -> " + item.value("after", std::string()) + "\n";
            line += (line.empty() ? "" : "; ") + item.value("label", std::string());
        }
        this->_noteLog.push_back({{"at", cluster::now()}, {"when", cluster::clock_time(cluster::now())}, {"session", id}, {"name", session->spec().name},
            {"text", cluster::trim(text)}, {"line", line}});
        while (this->_noteLog.size() > NOTE_LOG)
            this->_noteLog.pop_front();
        this->_notes.erase(id);
    }
    // the sessions behind a change taken at the start only: started again when idle with a cold cache (free), or idle once asked (Restart)
    static std::int64_t checked = 0;
    const bool restartNow = now - checked >= 10000;
    if (restartNow) checked = now;
    std::vector<std::string> restart;
    std::map<std::string, std::int64_t> made; // when the agent of each one was made: a change older than it is in it
    std::map<std::string, std::int64_t> sizes; // a compaction size it waits for: over what it holds now
    for (const cluster::Snapshot& s: sessions) {
        try {
            const std::shared_ptr<cluster::Session> session = this->get_(s.spec.id);
            made[s.spec.id] = session->madeAt();
            const std::int64_t size = this->waitingSize_(*session, s);
            if (size > 0 && !s.stopped && this->changeCost_(s, size, false).tokens > 0) sizes[s.spec.id] = size;
        } catch (const std::exception&) {}
    }
    cluster::Json rows = cluster::Json::array();
    std::vector<std::pair<std::string, std::string>> waiting_told; // session -> the size it now waits for, told once
    std::int64_t tokens = 0;
    int behind = 0;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const cluster::Snapshot& s: sessions) {
            auto stale = this->_stale.find(s.spec.id);
            if (stale != this->_stale.end()) {
                const std::int64_t at = made.contains(s.spec.id) ? made.at(s.spec.id) : 0;
                std::erase_if(stale->second, [at](const std::pair<const std::string, std::int64_t>& k) {return k.second < at;});
                if (stale->second.empty()) {
                    this->_stale.erase(stale);
                    stale = this->_stale.end();
                    this->_restartIdle.erase(s.spec.id);
                }
            }
            const bool idle = s.state == cluster::State::Idle && s.asked() == 0 && s.queued == 0 && !cluster::background_busy(s);
            const bool cold = s.spec.cachedAt <= 0 || cluster::now() - s.spec.cachedAt > cluster::cache_ttl(config, s);
            std::string state = "up to date";
            std::string detail = "every setting it is concerned by is told and loaded";
            if (this->_notes.contains(s.spec.id) && !this->_notes.at(s.spec.id).empty()) {
                state = "a note waits (its next prompt or step)";
                detail = "";
                for (const auto &[key, item]: this->_notes.at(s.spec.id))
                    detail += (detail.empty() ? "" : "; ") + item.value("label", std::string());
            }
            const std::int64_t size = sizes.contains(s.spec.id) && !this->forced_(s.spec.id, cluster::context_cap(config, s.spec).size) ? sizes.at(s.spec.id) : 0;
            if (size == 0) this->_contextWaiting.erase(s.spec.id);
            else if (const std::string text = cluster::context_cap(config, s.spec).size; this->_contextWaiting[s.spec.id] != text) {
                this->_contextWaiting[s.spec.id] = text;
                waiting_told.emplace_back(s.spec.id, "context at most " + text + " waits: ~" + cluster::human_tokens(s.held())
                    + " tokens held, compacted if applied now (/autocompact " + text + " or /update session)");
            }
            if (stale != this->_stale.end() || size > 0) {
                ++behind;
                std::string keys = size > 0 ? "its compaction size" : "";
                bool tools = false;
                if (stale != this->_stale.end())
                    for (const auto &[key, when]: stale->second) {
                        keys += (keys.empty() ? "" : ", ") + key;
                        tools = tools || !key.ends_with("prompt"); // a system prompt: kept by --resume, its restart is free
                    }
                const cluster::ChangeCost cost = cluster::change_cost(s.held(), !cold, size, tools);
                tokens += cost.tokens;
                state = "behind until it is free (" + keys + ")";
                detail = s.stopped || s.state == cluster::State::Stopped ? std::string("stopped: it takes them when it starts again")
                    : cost.tokens > 0 ? std::string(cost.why) + " (~" + cluster::human_tokens(cost.tokens) + "): once free, or Restart" : std::string(idle ? "started again in a moment" : "once idle");
                if (stale != this->_stale.end() && restartNow && idle && s.state != cluster::State::Stopped && !this->_restarting.contains(s.spec.id)
                    && (cost.tokens == 0 || this->_restartIdle.contains(s.spec.id))) {
                    restart.push_back(s.spec.id);
                    this->_restarting.insert(s.spec.id);
                }
            }
            rows.push_back({{"id", s.spec.id}, {"name", s.spec.name}, {"state", state}, {"detail", detail}});
        }
    }
    for (const std::string& id: restart) { // out of the tick (an agent stopped takes a moment), the same conversation
        cluster::guarded([this, id]() {
            try {
                const std::shared_ptr<cluster::Session> session = this->get_(id);
                session->hold(true); // a prompt come since the tick: kept for the new agent; a turn started meanwhile: never dropped (the next tick)
                if (session->busy()) {
                    session->hold(false);
                    std::lock_guard<std::mutex> lock(this->_mutex);
                    this->_restarting.erase(id);
                    return;
                }
                (void)this->replace_(id, [](cluster::SessionSpec&) {}, true);
                this->notice_(id, "started again: a change of settings it takes at its start (same conversation)");
            } catch (const utils::exception::IException& e) {
                this->notice_(id, std::string("not started again for a change of settings: ") + e.info(), true);
            }
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_restarting.erase(id);
        }).detach();
    }
    for (const auto &[id, text]: waiting_told) // in its transcript, no token
        this->notice_(id, text);
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Json log = cluster::Json::array();
    for (const cluster::Json& n: this->_noteLog)
        log.push_back(n);
    cluster::overview_status_set({{"sessions", rows}, {"notes", log}, {"behind", behind == 0 ? std::string() : "applied to "
        + std::to_string(sessions.size() - static_cast<std::size_t>(behind)) + ", waiting in " + std::to_string(behind) + " (~" + cluster::human_tokens(tokens) + " tokens now)"},
        {"behind_count", behind}, {"behind_tokens", tokens}});
}

_cold cluster::Json cluster::Manager::restartBehind(const bool apply, const std::string& only, const bool ask)
{
    // Overview > Restart, /update: every session behind started again, the idle ones now (by the next tick), the others once idle
    if (this->_replica) return this->call({{"cmd", "restart_behind"}, {"apply", apply}, {"session", only}, {"ask", ask}});
    int now = 0;
    int later = 0;
    std::int64_t tokens = 0;
    std::vector<std::string> behind;
    std::vector<std::pair<std::string, std::string>> resized; // <session, size>
    const std::string wanted = only.empty() ? std::string() : this->resolve(only);
    for (const cluster::Snapshot& s: this->listLight(true)) {
        const std::string& id = s.spec.id;
        if (!wanted.empty() && id != wanted) continue;
        std::int64_t size = 0;
        try {
            size = this->waitingSize_(*this->get_(id), s);
        } catch (const std::exception&) {}
        if (s.stopped || this->changeCost_(s, size, false).tokens == 0) size = 0; // free: applied by itself
        bool stale = false;
        bool tools = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (const auto keys = this->_stale.find(id); keys != this->_stale.end())
                for (const auto &[key, when]: keys->second) {
                    stale = true;
                    tools = tools || !key.ends_with("prompt");
                }
        }
        if (!stale && size == 0) continue;
        tokens += this->changeCost_(s, size, tools).tokens;
        (s.state == cluster::State::Idle ? now : later) += 1;
        if (stale) behind.push_back(id);
        if (size > 0) resized.emplace_back(id, cluster::context_cap(this->config(), s.spec).size);
    }
    const std::string cost = "~" + cluster::human_tokens(tokens) + " tokens read again at their next turn";
    std::string message = now + later == 0 ? std::string(only.empty() && !ask ? "no session is behind" : "up to date")
        : (apply ? std::string("started again: ") : std::string("would start again: ")) + std::to_string(now) + " now, " + std::to_string(later) + " once idle; " + cost;
    const std::int64_t most = this->config().updateAskTokens;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (apply && ask && tokens > most && cluster::now_ms() - this->_updateAsked > 120000) {
        this->_updateAsked = cluster::now_ms();
        message = cost + " (" + std::to_string(now + later) + " session(s), over " + cluster::human_tokens(most) + "): /update sessions again within 2 min to apply";
    } else if (apply) {
        this->_updateAsked = 0;
        this->_restartIdle.insert(behind.begin(), behind.end());
        for (const auto &[id, size]: resized) {
            this->_contextForced[id] = size;
            this->_contextTried.erase(id);
        }
    }
    return {{"sessions", now + later}, {"now", now}, {"later", later}, {"tokens", tokens}, {"message", message}};
}
