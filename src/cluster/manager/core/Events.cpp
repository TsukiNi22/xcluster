/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Events.cpp

File Description:
##  Manager of the sessions: events of the sessions, plugins, the machine
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap
#include "cluster/tools/Plugins.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/Templates.hpp"
#include "cluster/app/Name.hpp"

#include "cluster/manager/core/ManagerShared.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/manager/Method.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Shared.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/prctl.h>
#include <filesystem>
#include <sys/wait.h>
#include <algorithm>
#include <malloc.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <thread>
#include <chrono>
#include <regex>
#include <cmath>

_cold static std::string plain_(const std::string& markdown)
{
    // an answer in one line for a notice: its Markdown marks out (fences, table rules and pipes, headings, bold, code)
    std::string out;
    for (const std::string& line: cluster::split(markdown, '\n')) {
        std::string t = cluster::trim(line);
        if (t.starts_with("```") || (t.starts_with("|") && t.find_first_not_of("|-: ") == std::string::npos)) continue;
        t = std::regex_replace(t, std::regex(R"(^#+\s*|\*\*|__|`)"), "");
        t = std::regex_replace(t, std::regex(R"(\s*\|\s*)"), " ");
        if (!cluster::trim(t).empty()) out += (out.empty() ? "" : " ") + cluster::trim(t);
    }
    return out;
}

/* events */
_cold void cluster::Manager::event_(const cluster::Event& event)
{
    std::string name = event.session;
    try {
        name = this->get_(event.session)->spec().name;
    } catch (const utils::exception::IException&) {}

    if (this->_closing && event.kind == cluster::Event::Kind::Exited) return;
    switch (event.kind) {
        case cluster::Event::Kind::Init:
            // xcluster ready: its global session started (the first time of this run), and how long it took
            if (event.session == GLOBAL_ID && !this->_readyTold.exchange(true)) {
                const std::string took = std::to_string(cluster::now() - this->_startedAt) + " s";
                this->notice_(GLOBAL_ID, "xcluster ready (" + took + ")");
                cluster::guarded([this, took]() {
                    (void)this->notify({"ready", "xcluster is ready", "its global session started (" + took + ")", cluster::Face::Happy, false, "service-login"}, "ready");
                }).detach();
            }
            break;
        case cluster::Event::Kind::Prompt:
            this->addHistory({event.text, {}, {}}, event.session);
            this->notice_(event.session, name + ": prompt from claude.ai");
            break;
        case cluster::Event::Kind::Permission:
            if (event.text.starts_with("AskUserQuestion: ")) { // a question of the agent: its popup in the interfaces
                this->notice_(event.session, name + " asks: " + event.text.substr(17));
                {
                    // its options as buttons (one question, one choice), else open it
                    cluster::Notification n{event.session, name + " · question", event.text.substr(17), cluster::Face::Attentive, true, "message-new-instant"};
                    const std::optional<cluster::Snapshot> asked = this->snapshot(event.session);
                    if (asked && !asked->permissions.empty()) {
                        const cluster::Json& input = asked->permissions.back().input;
                        const cluster::Json questions = input.is_object() && input.contains("questions") ? input["questions"] : cluster::Json::array();
                        n.requestId = asked->permissions.back().requestId;
                        // its options as buttons: a question of the shape expected only (as an agent wrote it: any shape, its notification still told)
                        if (questions.is_array() && questions.size() == 1 && questions[0].is_object() && questions[0].contains("options") && questions[0]["options"].is_array()
                            && !(questions[0].contains("multiSelect") && questions[0]["multiSelect"] != false))
                            for (std::size_t i = 0; i < questions[0]["options"].size() && i < 3; ++i) {
                                const cluster::Json& option = questions[0]["options"][i];
                                if (option.is_object() && option.contains("label") && option["label"].is_string()) n.actions.emplace_back("opt" + std::to_string(i), cluster::one_line(option["label"].get<std::string>(), 24));
                            }
                    }
                    if (event.session != GLOBAL_ID && this->snapshot(GLOBAL_ID)) n.actions.emplace_back("global", "Global answers");
                    n.actions.emplace_back("open", "Open");
                    (void)this->notify(n, "question");
                }
                const std::optional<cluster::Snapshot> snap = this->snapshot(event.session);
                const std::string receiver = this->config().globalAnswers && event.session != GLOBAL_ID && !this->autonomeDeciding_() && snap && !snap->permissions.empty()
                    ? this->answerer_(*snap) : std::string();
                if (!receiver.empty()) {
                    // the session above may choose the answer (the user may answer it first: its popup)
                    const cluster::Permission& p = snap->permissions.back();
                    {
                        std::lock_guard<std::mutex> lock(this->_mutex);
                        this->giveAnswer_(receiver, event.session, p.requestId);
                    }
                    try {
                        this->send(receiver, "[question from " + name + " (" + event.session + ")] " + p.input.value("questions", cluster::Json::array()).dump(-1, ' ', false, cluster::JSON_LENIENT)
                            + "\nAnswer it with session_allow {session: \"" + event.session + "\", request_id: \"" + p.requestId + "\", answers: {question: label}} "
                            "when you know what the user wants; else leave it to the user (its popup is shown to them).", false, {}, "mcp");
                    } catch (const utils::exception::IException&) {}
                }
                if (snap && !snap->permissions.empty())
                    this->blocked_(event.session, name, snap->permissions.back().requestId, "a question to the user", receiver);
                break;
            }
            {
                // bypassPermissions: what it still asks (the safety check of Claude Code too) allowed at once, a line in its transcript; never a popup
                const std::optional<cluster::Snapshot> asked = this->snapshot(event.session);
                if (asked && !asked->permissions.empty()) {
                    bool done = true;
                    for (const cluster::Permission& p: asked->permissions)
                        try {
                            if (p.tool == "AskUserQuestion" || this->permissionMode_(*asked, p) != "bypassPermissions") {
                                done = false;
                                continue;
                            }
                            this->get_(event.session)->answer(p.requestId, "allow");
                            this->get_(event.session)->mark("bypass mode: " + std::string(p.safety ? "the safety check of Claude Code" : "a permission")
                                + " answered allow at once (" + p.tool + ")");
                        } catch (const utils::exception::IException&) {}
                    if (done) break;
                }
            }
            this->notice_(event.session, name + " waits for a permission: " + event.text);
            {
                // allowed / denied from the notification; the safety check of Claude Code: its own face
                const std::optional<cluster::Snapshot> asked = this->snapshot(event.session);
                const bool safety = asked && !asked->permissions.empty() && asked->permissions.back().safety;
                cluster::Notification n{event.session, name + (safety ? " · safety check" : " · permission"), event.text, safety ? cluster::Face::Waiting : cluster::Face::Attentive,
                    true, safety ? "dialog-warning" : "message-new-instant"};
                if (asked && !asked->permissions.empty()) n.requestId = asked->permissions.back().requestId;
                n.actions = safety ? std::vector<std::pair<std::string, std::string>>{{"allow", "Run it anyway"}, {"deny", "Leave it"}, {"open", "Open"}}
                    : std::vector<std::pair<std::string, std::string>>{{"allow", "Allow"}, {"deny", "Deny"}, {"open", "Open"}};
                (void)this->notify(n, safety ? "error" : "permission");
            }
            if (event.session != GLOBAL_ID) { // who started it is told whatever its report rule; the one asked to decide once, by one of the two
                const std::optional<cluster::Snapshot> asked = this->snapshot(event.session);
                if (asked && !asked->permissions.empty()) {
                    const std::string mode = this->permissionMode_(*asked, asked->permissions.back());
                    const bool decided = this->config().bypassToGlobal && (mode == "auto" || mode == "dontAsk");
                    this->blocked_(event.session, name, asked->permissions.back().requestId, event.text, decided ? this->answerer_(*asked) : std::string());
                }
            }
            // the autonomous mode: told by its own tick (its rule, never a question to the user), never a second message from here
            if (event.session != GLOBAL_ID && this->config().bypassToGlobal && !this->autonomeDeciding_()) {
                // a sub-session in a mode that never asks the user (bypassPermissions, auto, dontAsk): what it still asks - the safety check of
                // Claude Code too - decided by the session above it (the global session, or its sub-global; the user can still answer it)
                const std::optional<cluster::Snapshot> snap = this->snapshot(event.session);
                const std::string mode = snap && !snap->permissions.empty() ? this->permissionMode_(*snap, snap->permissions.back()) : std::string();
                const std::string receiver = snap && (mode == "auto" || mode == "dontAsk") && !snap->permissions.empty() ? this->answerer_(*snap) : std::string();
                if (!receiver.empty()) {
                    // each request told once, the ones still pending in one message (never the same again, never one already answered)
                    std::vector<cluster::Permission> fresh;
                    {
                        std::lock_guard<std::mutex> lock(this->_mutex);
                        for (const cluster::Permission& p: snap->permissions)
                            if (p.tool != "AskUserQuestion" && this->permissionMode_(*snap, p) == mode && this->_permToGlobal.insert(event.session + "/" + p.requestId).second) fresh.push_back(p);
                        for (const cluster::Permission& p: fresh)
                            this->giveAnswer_(receiver, event.session, p.requestId);
                        if (this->_permToGlobal.size() > 2000) this->_permToGlobal.clear();
                    }
                    std::string list;
                    for (const cluster::Permission& p: fresh)
                        list += "\n- " + std::string(p.safety ? "stopped by the safety check of Claude Code: " : "") + p.tool + ": " + cluster::one_line(p.description, 400)
                            + (p.reason.empty() ? "" : " (why it asks: " + cluster::one_line(p.reason, 300) + ")") + " - request_id \"" + p.requestId + "\"" + cluster::manager_detail::asked_of_(p.input);
                    if (!fresh.empty())
                        try {
                            this->send(receiver, "[permission request" + std::string(fresh.size() > 1 ? "s" : "") + " from " + name + " (" + event.session + ")]" + list
                                + "\nIts mode is " + mode + " (it never asks the user): you decide each with session_allow {session: \"" + event.session
                                + "\", request_id, behavior: allow | deny} (allow on a safety check: it runs anyway). Ask the user first (AskUserQuestion) when it may "
                                "destroy data or you are unsure. A request already answered is gone: never answer it again.", false, {}, "mcp");
                        } catch (const utils::exception::IException&) {}
                }
            }
            break;
        case cluster::Event::Kind::Tool:
            this->statsRecord("tool", {{"tool", event.text}, {"session", event.session}});
            break;
        case cluster::Event::Kind::Nudge: // the Features page: a turn without a list, xcluster's tools called one by one
            this->statsRecord("bypass", {{"name", event.text == "list" ? "no_list" : "code_direct"}, {"session", event.session}});
            break;
        case cluster::Event::Kind::TurnDone:
            this->recordUsage_(event.session);
            if (event.error && (event.text.find("authentication_error") != std::string::npos || event.text.find("API Error: 401") != std::string::npos
                    || event.text.find("Please run /login") != std::string::npos))
                cluster::shared_fact_drop("auth-"); // refused: the login asked again by every instance
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                if (this->_toolLift.erase(event.session) > 0) this->_toolsAt = 0; // the tools its prompt named: hidden again at once (toolsTick_)
            }
            this->asking().turnOver(event.session); // told something (Alt+R) and answered in its conversation: the popup says so
            this->askTurnOver(event.session);
            if (event.session == GLOBAL_ID) this->_codeMode.close(); // its MCP calls of the turn: one batch of the profile
            if (event.warm) {
                // a keep-warm wake-up over (its "ok"): nothing to tell - no notification (desktop, app, page), sound, face, notice,
                // reply to the global session nor failure popup; a failed one only noted
                if (event.error && !event.interrupted) this->notice_(event.session, name + ": keep-warm wake-up failed: " + cluster::one_line(event.text, 120), true);
                break;
            }
            if (event.error) {
                std::string lowered = event.text;
                std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
                const bool hit = lowered.find("limit") != std::string::npos || lowered.find("budget") != std::string::npos;
                this->statsRecord(hit ? "limit" : "error", {{"session", event.session}, {"what", cluster::one_line(event.text, 160)}});
            }
            this->limitsWarn();
            if (event.session != GLOBAL_ID) this->turnCounted_(event.session, event.error || event.interrupted);
            if (event.session != GLOBAL_ID && !event.error && !event.interrupted && this->config().policy.crossReview == "auto") this->reviewAuto_(event.session);
            if (event.session == GLOBAL_ID && this->_restartAfterTurn.exchange(false)) {
                // it changed its own system prompt: started again on it, the same conversation, once its turn is over
                cluster::guarded([this]() {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                    try {
                        this->restartGlobal();
                        this->notice_(GLOBAL_ID, "global session started again on its new system prompt");
                    } catch (const utils::exception::IException& e) {
                        this->notice_(GLOBAL_ID, std::string("global session not started again: ") + e.info(), true);
                    }
                }).detach();
            }
            if (event.interrupted) {
                // stopped on purpose (Ctrl+C, a prompt sent over it...): no answer to speak or notify, not an error
                this->notice_(event.session, name + ": interrupted");
                if (event.session != GLOBAL_ID) this->replyEnd_(event, name);
            } else if (event.session == GLOBAL_ID) {
                if (this->onGlobalAnswer && !event.error) this->onGlobalAnswer(event.text);
                (void)this->notify({GLOBAL_ID, event.error ? "global session · error" : "global session", event.text, event.error ? cluster::Face::Waiting : cluster::Face::Happy,
                    event.error, event.error ? "dialog-warning" : "message", {{"open", "Open"}}}, event.error ? "error" : "global");
            } else {
                this->replyEnd_(event, name); // asked by the global session: its answer goes back to it
                this->notice_(event.session, name + (event.error ? " failed: " : " done: ") + cluster::one_line(plain_(event.text), 120), event.error);
                // a limit reached (the usage of the account, the budget): it sleeps until its reset; another error: o_o
                std::string lower = event.text;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
                const bool limit = event.error && (lower.find("limit") != std::string::npos || lower.find("budget") != std::string::npos);
                std::string took;
                if (const std::optional<cluster::Snapshot> done = this->snapshot(event.session); done && !event.error)
                    took = " (" + cluster::human_tokens(done->metrics.last.total()) + " tokens)";
                (void)this->notify({event.session, name + (limit ? " · limit reached" : event.error ? " · error" : " · finished") + took, event.text,
                    limit ? cluster::Face::Idle : event.error ? cluster::Face::Waiting : cluster::Face::Grin, event.error && !limit,
                    limit ? "message" : event.error ? "dialog-warning" : "complete", {{"open", "Open"}}}, limit ? "limit" : event.error ? "error" : "done");
            }
            if (event.error && !event.interrupted) {
                // its turn failed (not a limit: it waits for its reset): its popup, Retry = continue it
                const std::string lower = cluster::lower(event.text);
                if (lower.find("limit") == std::string::npos && lower.find("budget") == std::string::npos) {
                    const std::string sid = event.session;
                    (void)this->fail("the turn of " + name + " (its last prompt)", name + " (" + sid + ")", event.text, [this, sid]() {(void)this->resume(sid);});
                }
            }
            this->taskDone_(event.session, event.error, event.interrupted, event.text);
            break;
        case cluster::Event::Kind::Exited: {
            // the global session must stay: its process ended by itself (not a stop) -> started again on its conversation
            const std::int64_t now = cluster::now();
            if (event.session == GLOBAL_ID && now - this->_globalRestart > 60) {
                this->_globalRestart = now;
                this->notice_(GLOBAL_ID, "global session: its process ended (" + event.text + "), started again");
                cluster::guarded([this]() {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                    try {
                        this->get_(GLOBAL_ID)->restart();
                    } catch (const utils::exception::IException& e) {
                        this->notice_(GLOBAL_ID, std::string("global session not started again: ") + e.info(), true);
                    }
                    ++this->_version;
                }).detach();
                break;
            }
            this->notice_(event.session, name + ": " + event.text, true);
            if (event.session != GLOBAL_ID) {
                this->replyEnd_(event, name, true);
                this->taskDone_(event.session, true, false, "its agent stopped: " + event.text); // its task ended (failed), never left running untold
            }
            {
                const std::string sid = event.session;
                (void)this->fail(name + " running (its agent)", name + " (" + sid + ")", event.text, [this, sid]() {(void)this->resume(sid);});
            }
            (void)this->notify({event.session, name + " · stopped", event.text, cluster::Face::Waiting, true, "dialog-error", {{"open", "Open"}}}, "error");
            break;
        }
    }
    ++this->_version;
}

_cold void cluster::Manager::notice_(const std::string& session, const std::string& text, const bool error)
{
    cluster::Notice notice{cluster::now(), session, cluster::display_named(text), error};
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_notices.push_back(notice);
        if (this->_notices.size() > 200) this->_notices.pop_front();
    }
    ++this->_version;
    this->progressNotice_(notice); // an operation running: under it
    if (this->onNotice) this->onNotice(notice);
}

/* lifecycle */
_cold void cluster::Manager::pluginsRefresh(const std::string& source)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "plugins_refresh"}, {"source", source}});
        return;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_pluginPull.insert(source.empty() ? std::string("*") : source); // the next tick: pulled, listed again, the ticks applied
}

_cold cluster::Json cluster::Manager::pluginsJson(void)
{
    // every source: its settings (auto sync, paused), its dates (last sync, last commit), its counts (offered / installed / on), its items
    if (this->_replica) return this->call({{"cmd", "plugins"}});
    const cluster::Config& c = this->config();
    const std::function<bool(const std::map<std::string, bool>&, const std::string&)> on = [](const std::map<std::string, bool>& table, const std::string& key) {
        const auto it = table.find(key);
        return it != table.end() && it->second;
    };
    cluster::Json sources = cluster::Json::array();
    for (const cluster::PluginRepo& repo: cluster::plugins_index()) {
        if (std::find(c.pluginRepos.begin(), c.pluginRepos.end(), repo.url) == c.pluginRepos.end()) continue; // dropped since
        int installed = 0;
        int enabled = 0;
        int skills = 0;
        cluster::Json items = cluster::Json::array();
        for (const cluster::PluginItem& i: repo.items) {
            installed += i.installed ? 1 : 0;
            enabled += i.installed && i.enabled ? 1 : 0;
            skills += i.kind == "skill" ? 1 : 0;
            items.push_back({{"id", i.id}, {"name", i.name}, {"kind", i.kind}, {"description", i.description}, {"path", i.path}, {"installed", i.installed},
                {"enabled", i.enabled}, {"wanted", on(c.pluginSelect, i.id) || on(c.pluginSelect, repo.slug + ":*")}, {"off", on(c.pluginOff, i.id)}});
        }
        sources.push_back({{"url", repo.url}, {"slug", repo.slug}, {"kind", repo.kind}, {"dir", repo.dir}, {"marketplace", repo.marketplace}, {"error", repo.error},
            {"synced", repo.synced}, {"commit", repo.commit}, {"commit_time", repo.commitTime}, {"auto", cluster::plugin_auto(c.pluginAuto, repo.slug)},
            {"paused", on(c.pluginPaused, repo.slug)}, {"all", on(c.pluginSelect, repo.slug + ":*")}, {"offered", repo.items.size()}, {"skills", skills},
            {"plugins", static_cast<int>(repo.items.size()) - skills}, {"installed", installed}, {"enabled", enabled}, {"items", items}});
    }
    // a source given but not listed yet (being cloned)
    for (const std::string& url: c.pluginRepos)
        if (std::none_of(sources.begin(), sources.end(), [&url](const cluster::Json& s) {return s.value("url", std::string()) == url;}))
            sources.push_back({{"url", url}, {"slug", cluster::plugin_slug(url)}, {"kind", cluster::plugin_kind(url)}, {"pending", true}, {"items", cluster::Json::array()},
                {"auto", cluster::plugin_auto(c.pluginAuto, cluster::plugin_slug(url))}, {"paused", on(c.pluginPaused, cluster::plugin_slug(url))}, {"offered", 0},
                {"installed", 0}, {"enabled", 0}});
    return {{"sources", sources}, {"sync_hours", c.pluginSyncHours}, {"busy", this->_pluginsBusy.load()}, {"now", cluster::now()}};
}

_cold void cluster::Manager::pluginsSet(const cluster::Json& changes)
{
    // the ticks of several items / sources written in one go (a bulk action of the plugins page), the sources list too: applied by the core
    if (this->_replica) {
        (void)this->call({{"cmd", "plugins_set"}, {"changes", changes}});
        return;
    }
    std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>> writes;
    const std::function<void(const std::string&, const std::string&, const cluster::SettingKind, const std::string&)> put = [&writes](const std::string& section,
        const std::string& key, const cluster::SettingKind kind, const std::string& value) {
        cluster::Setting setting;
        setting.section = section;
        setting.key = key;
        setting.kind = kind;
        writes[{section, key}] = {setting, value};
    };
    static const std::set<std::string> tables = {"select", "off", "auto", "paused"};
    for (const cluster::Json& change: changes.value("items", cluster::Json::array())) {
        const std::string table = change.value("table", std::string());
        const std::string key = change.value("key", std::string());
        if (!tables.contains(table) || key.empty() || key.find('"') != std::string::npos || key.find('\n') != std::string::npos)
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "plugins_set: a change of an unknown table or key");
        put("plugins." + table, "\"" + key + "\"", cluster::SettingKind::Bool, change.value("value", false) ? "true" : "false");
    }
    if (changes.contains("repos") && changes["repos"].is_array()) {
        std::string list;
        for (const cluster::Json& r: changes["repos"])
            if (r.is_string() && !cluster::trim(r.get<std::string>()).empty() && r.get<std::string>().find(',') == std::string::npos)
                list += (list.empty() ? "" : ",") + cluster::trim(r.get<std::string>());
        put("plugins", "repos", cluster::SettingKind::List, list);
    }
    if (changes.contains("sync_hours")) put("plugins", "sync_hours", cluster::SettingKind::Int, std::to_string(std::max(0, changes.value("sync_hours", 24))));
    if (writes.empty()) return;
    cluster::settings_write(this->config(), writes);
    (void)this->config().reload();
    ++this->_version;
}

_cold void cluster::Manager::skillsSync_(void)
{
    // the skills of xcluster's folder linked for the agents of [plugins] skill_links: at the first tick, then when one of them changes
    const cluster::Config& config = this->config();
    std::pair<std::string, std::vector<std::string>> now = {cluster::skills_home(config).string(), config.pluginSkillLinks};
    if (this->_skillsApplied == now) return;
    this->_skillsApplied = now;
    try {
        if (const std::string done = cluster::skills_link(config); !done.empty())
            this->notice_("", "skills: " + done, done.find("a name taken") != std::string::npos);
    } catch (const std::exception& e) {
        this->notice_("", std::string("skills: ") + e.what(), true);
    }
}

_cold void cluster::Manager::pluginsSync_(void)
{
    // the repositories changed (or the first tick): cloned / pulled and listed, then the ticks applied; the ticks only: applied
    // a source asked (pulled now), the auto ones every sync_hours (and at the start of the core), a new one cloned
    const cluster::Config& config = this->config();
    const std::int64_t now = cluster::now();
    const int hours = config.pluginSyncHours;
    const bool due = hours > 0 && this->_pluginSyncAt > 0 && now - this->_pluginSyncAt >= static_cast<std::int64_t>(hours) * 3600;
    bool asked = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        asked = !this->_pluginPull.empty();
    }
    const bool repos = !this->_pluginsSeen || config.pluginRepos != this->_pluginRepos || asked || due;
    const bool select = config.pluginSelect != this->_pluginSelect || config.pluginOff != this->_pluginOff || config.pluginPaused != this->_pluginPaused;
    if (!repos && !select) return;
    if (this->_pluginsBusy.exchange(true)) return; // the next tick again
    const bool first = !this->_pluginsSeen;
    this->_pluginsSeen = true;
    this->_pluginRepos = config.pluginRepos;
    this->_pluginSelect = config.pluginSelect;
    this->_pluginOff = config.pluginOff;
    this->_pluginPaused = config.pluginPaused;
    std::set<std::string> pull;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        pull.swap(this->_pluginPull);
    }
    if (first || due) { // the ones synced by themselves
        for (const std::string& url: config.pluginRepos)
            if (cluster::plugin_auto(config.pluginAuto, cluster::plugin_slug(url))) pull.insert(cluster::plugin_slug(url));
        this->_pluginSyncAt = now;
    }
    const cluster::PluginSetup setup{config.pluginRepos, config.pluginSelect, config.pluginOff, config.pluginPaused, config.command("claude")};
    if (first && setup.repos.empty() && setup.select.empty()) {
        this->_pluginsBusy = false;
        return;
    }
    cluster::guarded([this, setup, repos, pull]() {
        try {
            if (repos) {
                std::size_t count = 0;
                std::string errors;
                for (const cluster::PluginRepo& repo: cluster::plugins_scan(setup, pull)) {
                    count += repo.items.size();
                    if (!repo.error.empty()) errors += " " + repo.slug + ": " + repo.error + ";";
                }
                this->notice_("", "plugins: " + std::to_string(setup.repos.size()) + " repositor" + (setup.repos.size() == 1 ? "y" : "ies") + ", "
                    + std::to_string(count) + " plugin(s) / skill(s) offered (settings > Plugins)" + errors, !errors.empty());
            }
            const std::string done = cluster::plugins_apply(setup);
            if (!done.empty()) this->notice_("", "plugins: " + done + " (for the sessions started from now)", done.find("failed:") != std::string::npos);
        } catch (const std::exception& e) {
            this->notice_("", std::string("plugins: ") + e.what(), true);
        }
        ++this->_version;
        this->_pluginsBusy = false;
    }).detach();
}

_cold void cluster::Manager::adoptProvider_(cluster::SessionSpec& spec) const
{
    // [agent] provider is the one of every session: a session of the last run moves to it (its model too, the models differ
    // between providers); the ones of another driver keep theirs (their conversation can only be resumed by their own driver)
    try {
        const std::string provider = this->config().provider;
        const cluster::Backend wanted = this->_auth.resolve(provider);
        const cluster::Backend current = this->_auth.resolve(spec.backend);
        if (wanted.provider.name == current.provider.name || wanted.provider.driver != current.provider.driver) return;
        spec.backend = provider;
        spec.model = wanted.model;
    } catch (const utils::exception::IException&) {} // an unknown provider: left as it was, told when it starts
}

_cold void cluster::Manager::scanMachine(void)
{
    if (this->_replica) {
        (void)this->call({{"cmd", "machine_scan"}});
        return;
    }
    // the home folder takes a few seconds: in the background, a notice when written
    this->setUi("machine", "yes");
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_scan && this->_scanEnd == 0) return; // one at a time
        const std::uint64_t id = this->_scan ? this->_scan->id + 1 : 1;
        this->_scan = cluster::MachineProgress{};
        this->_scan->id = id;
        this->_scanEnd = 0;
    }
    cluster::guarded([this]() {
        const std::function<void(const cluster::MachineProgress&)> report = [this](const cluster::MachineProgress& progress) {
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                const std::uint64_t id = this->_scan ? this->_scan->id : 1;
                this->_scan = progress;
                this->_scan->id = id;
                if (progress.done) this->_scanEnd = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            }
            ++this->_version;
        };
        try {
            const std::size_t repos = cluster::machine_scan(this->config(), report);
            this->notice_(GLOBAL_ID, "map of this computer written: " + std::to_string(repos) + " repositories (" + cluster::short_path(cluster::machine_file().string()) + ")");
            (void)this->notify({"map", "the map of this computer is written", std::to_string(repos) + " repositories: the global session knows them",
                cluster::Face::Happy, false, "complete"}, "ready");
        } catch (const std::exception& e) {
            this->notice_(GLOBAL_ID, std::string("map of this computer: ") + e.what(), true);
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_scan) this->_scan->done = true;
            this->_scanEnd = 1;
        }
        ++this->_version;
    }).detach();
}

std::optional<std::pair<cluster::MachineProgress, std::int64_t>> cluster::Manager::machineProgress(void) const
{
    if (this->_replica) {
        const cluster::Json machine = this->replicaState("machine");
        if (!machine.is_object()) return std::nullopt;
        return std::pair<cluster::MachineProgress, std::int64_t>{machine["progress"].get<cluster::MachineProgress>(), machine.value("end", std::int64_t{0})};
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_scan) return std::nullopt;
    return std::make_pair(*this->_scan, this->_scanEnd);
}

int cluster::Manager::machineAsk(void) const
{
    if (this->_replica) return this->replicaState("machine_ask").is_number() ? this->replicaState("machine_ask").get<int>() : 0;
    const int days = cluster::machine_days_old();
    if (days < 0) return this->ui("machine", "") != "no" ? 1 : 0;
    const int every = this->config().machineDays;
    if (every <= 0 || days < every) return 0;
    std::int64_t later = 0;
    try {
        later = std::stoll(this->ui("machine_later", "0"));
    } catch (const std::exception&) {} // a value of another shape in state.json: never answered
    return cluster::now() - later > static_cast<std::int64_t>(every) * 86400 ? 2 : 0;
}

_cold void cluster::Manager::mcpCheck_(void)
{
    // the MCP server of the global session (xcluster mcp, run by its claude) polls every 3 s once started; seen, then silent while its agent runs:
    // it ended (a crash, killed) and Claude Code never starts it again - its tools gone for hours. The session started again on the same conversation
    // (at the end of its turn), once per 10 min at most; a gap of the core (suspend) gives it time to poll again
    const std::int64_t now = cluster::now_ms();
    if (now - std::exchange(this->_mcpTick, now) > 10000 && this->_mcpBeat.load() > 0) this->_mcpBeat = now;
    const std::int64_t beat = this->_mcpBeat.load();
    if (beat <= 0) return;
    const char* env = std::getenv("XCLUSTER_MCP_LOST_SECONDS"); // the tests: sooner
    const std::int64_t lost = static_cast<std::int64_t>(env != nullptr && std::atoi(env) > 0 ? std::atoi(env) : 90) * 1000;
    if (now - beat < lost || now - this->_mcpRestarted < 600000) return;
    const std::optional<cluster::Snapshot> global = this->snapshot(GLOBAL_ID);
    this->_mcpBeat = 0; // only again once a new server polled
    if (!global || global->pid <= 0) return; // no agent: its next one starts its own server
    this->_mcpRestarted = now;
    try {
        const std::string done = this->agentChange_(GLOBAL_ID, "its xcluster tools back", [](cluster::SessionSpec&) {});
        this->notice_(GLOBAL_ID, "the xcluster tools of the global session were lost (its MCP server stopped): started again, same conversation" + done, true);
    } catch (const utils::exception::IException& e) {
        cluster::debug("core", "mcp lost: " + std::string(e.info()));
    }
}
