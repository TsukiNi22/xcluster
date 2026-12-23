/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Actions.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/app/StartMenu.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <ctime>
#include <cctype>
#include <regex>
#include <chrono>
#include <mutex>
#include <set>

_cold static cluster::Json autonome_options_(const std::string& arg); // /autonome key=value...: its options
_cold static std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg); // /autonome [...]

// the share of a window as of now, ~ when tokens were spent since the account told it
_cold static std::string account_share_(const cluster::Manager& manager, const std::string& vendor, const cluster::UsageWindow& w)
{
    const std::optional<double> now = manager.usedNow(vendor, w.name);
    return (now ? "~" : "") + std::to_string(static_cast<int>(now.value_or(w.used) * 100 + 0.5)) + "%";
}

// the cost of a session as of now, ~ while a turn runs (its part guessed until the agent tells it)
_cold static std::string cost_now_(const cluster::Config& config, const cluster::Snapshot& snap)
{
    return (cluster::running_cost(config, snap) ? "~" : "") + cluster::human_cost(cluster::live_cost(config, snap));
}

_cold static std::string session_info_(cluster::Manager& manager, const std::string& id); // everything about a session (a popup)
_cold static std::string jobs_text_(cluster::Manager& manager);
_cold static std::string tokens_text_(cluster::Manager& manager, const std::string& args);
_cold static std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args); // /context [all|<session>] (a popup)
_cold static std::string gauge_(const double used, const int cells);                                                     // █████░░░░░ 50%: coloured by its level
_cold static std::string code_mode_text_(cluster::Manager& manager);                                                      // the profile of the code mode (a popup)                              // what runs in the background (a popup)
_cold static std::string jobs_kill_(cluster::Manager& manager, const std::string& which);   // stop one of them by its id
_cold static std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload); // a model change asked first: why

_cold static cluster::Json sched_rule_(const std::string& kind, const std::string& value);                           // a schedule made by its steps: its rule
_cold static cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt); // ... and its options

_cold static std::string export_file_(const std::string& name)
{
    // the file /export and :w write without a path: one file of the home, not hidden. The name of a session is a text anyone renames, never a path (".claude/CLAUDE": the prompt of every agent)
    std::string file;
    for (const char c: name)
        file += c == '/' || c == '\\' || static_cast<unsigned char>(c) < 32 ? '_' : c;
    file.erase(0, file.find_first_not_of('.'));
    return "~/" + (file.empty() ? std::string("session") : file) + ".md";
}

/* actions */
_cold std::vector<cluster::Action> cluster::actions(cluster::Manager& manager, const std::string& session)
{
    if (manager.replica()) { // a replica: the palette of its core
        std::vector<cluster::Action> list;
        try {
            for (const cluster::Json& a: manager.call({{"cmd", "actions"}, {"session", session}}))
                list.push_back({a.value("id", std::string()), a.value("title", std::string()), a.value("input", std::string()), a.value("fill", std::string()),
                    a.value("ui", false)});
        } catch (const utils::exception::IException&) {}
        return list;
    }
    const cluster::Config& config = manager.config();
    const std::optional<cluster::Snapshot> snap = session.empty() ? std::nullopt : manager.snapshot(session);
    std::vector<cluster::Action> list = {
        {"settings", "Settings: every option (setup page, like a BIOS)", "", "", true},
        {"plugins", "Plugins: sources (a repository, a folder, a .zip), install / remove, on / off, their files", "", "", true},
        {"awake", manager.stayAwake() ? "Run while asleep: ON (☾ awake) - turn it off, the computer sleeps as usual"
            : "Run while asleep: keep the computer awake while a session works (idle, sleep menu, lid), until turned off", "", "", false},
        {"keep_warm", "Keep this session warm (or not): woken up before its prompt cache expires, ♨ on it", "", "", false},
        {"autonome", "Autonomous mode: you leave, the sessions go on - what they ask decided by [autonome], the screens locked until you quit (twice)", "", "", false},
        {"original", "Original / translated: the answers as the sessions wrote them, or the translated view ([language], display only)", "", "", false},
        {"vision", "Vision: every project at a glance - a common timeline (done, running, to come) and a card per project (%, summary, sessions) (Alt+V)", "", "", false},
        {"helper", "Helper chat (? in the prompt, Alt+C): a read only model beside the sessions - ask it anything about them and xcluster", "", "", false},
        {"improve", "Improve the prompt being written (Alt+I): the helper model rewrites it, before / after - never sends it", "", "", false},
        {"graph", "Graph (terminal): the global session and the sessions around it, moved / zoomed with the mouse or Z Q S D / A E (Alt+G)", "", "", true},
        {"upgrade", "Update xcluster to the newer version installed (the sessions kept, nothing to restart)", "", "", false},
        {"info", "Session info: model, thinking, api / login, cost, limits, everything about the one in focus", "", "", false},
        {"stats", "Statistics: cost and tokens per day / model / provider, sessions ranking, cache, uptime, heatmap, tools, limits (F10)", "", "", false},
        {"tokens", "Token statistics: where the tokens go - by kind, origin (prompts, callbacks, wake-ups...), part of the context, tool; the hot spots (a popup)", "", "", false},
        {"tokens_pdf", "Token statistics exported: a PDF report (every period and breakdown), its path told", "", "", false},
        {"tokens_md", "Token statistics exported: a Markdown report, its path told", "", "", false},
        {"code_mode", "Code mode of the MCP: the mode and why, what the scripts saved, each tool of the global session (a popup)", "", "", false},
        {"code_mode_reset", "Code mode of the MCP: forget what it learned (auto starts over, direct)", "", "", false},
        {"jobs", "Background jobs: what runs (!commands, heavy jobs, tasks, working sessions) with the id to stop it (a popup, /kill <id>)", "", "", false},
        {"agents", "Agents and shells of this session: what it made itself (its Agent tool, its shells), in the background or not - their time, model, effort, activity; stop one (F7)", "", "", true},
        {"shells", "Background shells: the !commands running and the agents and shells of this session (a popup), stop one with /kill", "", "", false},
        {"shells_kill", "Background shells: stop them all", "", "", false},
        {"settings_search", "Settings: search one (its name, its description) and open it", "", "", true},
        {"machine_sync", "Map of this computer: scan again (asks first)", "", "", true},
        {"edit_global_prompt", "System prompt of the global session: edit it", "", "", true},
        {"edit_sessions_prompt", "System prompt of the sub-sessions: edit it (empty: none)", "", "", true},
        {"edit_vocabulary", "Vocabulary of the voice: edit it (proper names heard)", "", "", true},
        {"edit_words", "Voice words: edit them (cancel / send said alone)", "", "", true},
        {"restore_menu", "Reopen a closed session (the trash)", "", "", true},
        {"start_over", "Start over: every sub-session to the trash (restorable), the queued tasks cancelled, a new conversation for the global session",
            "type yes to confirm", "", false},
        {"wipe", "Wipe everything (sensitive): like start over, but nothing kept - every session and the trash deleted for good, their transcripts, "
            "attachments, pictures, prompt history, drafts and the conversations Claude Code kept of them overwritten with zeros, their texts zeroed "
            "in memory", "type wipe to confirm (nothing can be restored)", "", false},
        {"group", std::string("Group the session list by category: ") + (manager.ui("group_by_category", config.groupByCategory ? "true" : "false") == "true" ? "turn off" : "turn on"), "", "", true},
        {"taxonomy_parent", "Taxonomy: set the parent of a category / tag (the graph and the grouped list nest by it; none: under global)", "node [parent]", "", false},
        {"taxonomy_rename", "Taxonomy: rename a category / tag (on every session)", "node new-name", "", false},
        {"taxonomy_merge", "Taxonomy: merge a category / tag into another", "node into", "", false},
        {"taxonomy_delete", "Taxonomy: delete a node (its children go to its parent; the sessions keep the label)", "node", "", false},
        {"vim", std::string("Vim mode of the prompt: ") + (manager.ui("vim", config.vim ? "true" : "false") == "true" ? "turn off" : "turn on"), "", "", true},
        {"new_session", "New session: folder [backend] (empty: a scratch session)", "folder [backend]", "", false},
        {"new_project", "New session on a project of this computer (search it by its name)", "", "", true},
        {"tasks_view", "Tasks: the todo lists of the sessions, the task queue, the schedules", "", "", false},
        {"sched_new", "Schedule a prompt… (at a time or repeated: to the global session, this one, another or a new one)", "", "", false},
        {"send", "Send a prompt to the session", "prompt", "", false},
    };

    if (snap) {
        if (!snap->permissions.empty()) {
            list.push_back({"allow", "Allow: " + cluster::one_line(snap->permissions.front().tool + " " + snap->permissions.front().description, 70), "", "", false});
            list.push_back({"always", "Always allow (this rule)", "", "", false});
            list.push_back({"deny", "Deny the permission", "", "", false});
        }
        list.push_back({"interrupt", "Interrupt the running turn", "", "", false});
        list.push_back({"rename", "Rename the session", "name", snap->spec.name, false});
        list.push_back({"describe", "Describe the session (its short description: " + (snap->spec.summary.empty() ? std::string("none yet") : cluster::one_line(snap->spec.summary, 50)) + ")",
            "a few words (empty: written again)", snap->spec.summary, false});
        list.push_back({"category", "Category of the session (" + (snap->spec.category.empty() ? std::string("none") : snap->spec.category) + "): one word, empty removes it",
            "bugfix, docs, feature...", snap->spec.category, false});
        list.push_back({"tags", "Tags of the session (" + (snap->spec.tags.empty() ? std::string("none") : cluster::label_text(snap->spec)) + "): words separated by spaces or commas",
            "a b c", cluster::join_labels(snap->spec.tags), false});
        if (snap->spec.backend.starts_with("anthropic") || snap->spec.backend.starts_with("claude")) { // api | auth: how it is billed
            const bool api = manager.authKind(snap->spec.backend) == "api";
            list.push_back({"backend:anthropic", std::string("Billing: auth - the Claude Code login, a subscription") + (api ? "" : " (current)"), "", "", false});
            list.push_back({"backend:anthropic-api", std::string("Billing: api - an Anthropic API key, per token (the key: F9 > Accounts)") + (api ? " (current)" : ""), "", "", false});
        }
        for (const auto &[mode, description]: cluster::permission_modes())
            list.push_back({"mode:" + mode, "Permission mode: " + mode + (snap->spec.mode == mode ? " (current)" : "") + " - " + description, "", "", false});
        try {
            const cluster::ModelInfo info = cluster::model_info(manager, session);
            for (const auto &[model, description]: info.models)
                list.push_back({"model:" + model, "Model: " + model + (info.model == model ? " (current)" : "") + (info.defaultModel == model ? " (default)" : "") + " - " + description, "", "", false});
            list.push_back({"model", "Model: another one (any id of the provider)", "model", info.model, false});
            if (info.driver == "claude") list.push_back({"context_size", "Context at most (now " + cluster::context_text(cluster::context_cap(manager.config(), snap->spec))
                + "): 100k to 1M, default: the settings", "size", snap->spec.context, false});
            if (!info.efforts.empty()) list.push_back({"effort:default", std::string("Effort (thinking): default of the agent") + (info.effort.empty() || info.effort == "default" ? " (current)" : "") + (info.defaultEffort.empty() ? " (default)" : ""), "", "", false});
            for (const std::string& level: info.efforts)
                list.push_back({"effort:" + level, "Effort (thinking): " + level + (info.effort == level ? " (current)" : "") + (info.defaultEffort == level ? " (default)" : ""), "", "", false});
        } catch (const utils::exception::IException&) {} // an unknown provider: no choice
        const std::string kind = cluster::kind_name(cluster::kind_of(snap->spec)); // a view preference: shared by the sessions of its kind
        for (const char* panel: {"skills", "tokens", "context", "cost", "usage", "git", "diff", "tools", "files", "tasks"})
            list.push_back({std::string("panel:") + panel, std::string("Panel ") + panel + (snap->spec.panels.contains(panel) ? ": hide" : ": show") + " (every " + kind + " session)",
                "", "", false});
        // a !command waiting: given to the agent or not
        if (manager.ui("share", "") == session) {
            list.push_back({"share:yes", "Give the !command and its output to the agent: this time", "", "", false});
            list.push_back({"share:always", "Give it to the agent: always (not asked again)", "", "", false});
            list.push_back({"share:no", "Not given to the agent: this time", "", "", false});
            list.push_back({"share:never", "Never given to the agent (not asked again)", "", "", false});
        }
        // a model / mode / effort picked: where it applies (this session first: Enter at once)
        if (const std::string pending = manager.ui("apply", ""); !pending.empty()) {
            const std::string what = pending.substr(0, pending.find(':')) + " " + pending.substr(pending.find(':') + 1);
            const std::vector<cluster::Snapshot> subs = manager.listLight(false);
            list.push_back({"apply:here", "Apply " + what + " to this session (" + snap->spec.name + ")", "", "", false});
            if (!snap->spec.global) list.push_back({"apply:global", "Apply " + what + " to the global session", "", "", false});
            list.push_back({"apply:subs", "Apply " + what + " to every sub-session (" + std::to_string(subs.size()) + ")", "", "", false});
            list.push_back({"apply:all", "Apply " + what + " to every session (" + std::to_string(subs.size() + 1) + ")", "", "", false});
            list.push_back({"apply:new", "Apply " + what + " to the next new sub-sessions (their default)", "", "", false});
            for (const cluster::Snapshot& other: subs)
                if (other.spec.id != session)
                    list.push_back({"apply:" + other.spec.id, "Apply " + what + " to " + other.spec.name + " only", "", "", false});
        }
        if (!snap->spec.global) {
            list.push_back({"cd", "Move the session to another folder", "folder", snap->spec.cwd, false});
            list.push_back({"close_session", "Close the session (to the trash)", "", "", false});
            if (snap->queued > 0)
                list.push_back({"send_next", "Send the next queued prompt now (the running turn interrupted): " + cluster::one_line(snap->queue.empty() ? std::string() : snap->queue.front(), 50),
                    "", "", false});
            const std::string can = cluster::resumable(*snap);
            list.push_back({"resume", can == "retry" ? "Retry now (the API error waits for its retry)" : can == "failed" ? "Retry the turn which failed"
                : can == "continue" ? "Continue the session (interrupted)"
                : "Continue the session (\"continue\" sent)", "", "", false});
        } else {
            list.push_back({manager.remote() ? "remote_off" : "remote_on", manager.remote() ? "Remote Control: off (back here)" : "Remote Control: on (claude.ai / app)", "", "", false});
        }
        list.push_back({"export", "Export the conversation to Markdown", "file", export_file_(snap->spec.name), false});
        list.push_back({"where_folder", "Open its folder (" + cluster::short_path(snap->spec.cwd) + ")", "", "", false});
        list.push_back({"where_terminal", "Open a terminal in its folder (" + cluster::short_path(snap->spec.cwd) + ")", "", "", false});
        if (!snap->spec.global && !snap->spec.claudeId.empty() && snap->spec.backend.substr(0, snap->spec.backend.find('/')) != "codex")
            list.push_back({"fork", "Fork the session (a copy of its conversation, each one goes on apart)", "", "", false});
        // the pin of its view: removed, or the last answer pinned
        if (snap->spec.pin.is_object()) list.push_back({"unpin", "Unpin: " + snap->spec.pin.value("title", std::string("the pinned item")), "", "", false});
        list.push_back({"pin_last", "Pin the last answer (kept at the bottom of the view)", "", "", false});
        // its displays: tick, click, fill, play (the last 30)
        std::size_t seen = 0;
        for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && seen < 30; ++it) {
            if (it->kind != cluster::EntryKind::Display) continue;
            ++seen;
            const cluster::Json d = cluster::json_parse(it->text, nullptr, false);
            if (!d.is_object()) continue;
            const std::string id = d.value("id", std::string());
            const std::string type = d.value("type", std::string());
            const std::string title = d.value("title", type);
            if (type == "checklist")
                for (std::size_t i = 0; i < d["items"].size(); ++i)
                    list.push_back({"display_tick:" + id + ":" + std::to_string(i), std::string(d["items"][i].value("done", false) ? "Untick: " : "Tick: ")
                        + cluster::one_line(d["items"][i].value("text", std::string()), 60) + " (" + title + ")", "", "", false});
            if (!(snap->spec.pin.is_object() && snap->spec.pin.value("id", std::string()) == id))
                list.push_back({"pin_display:" + id, "Pin: " + title + " (" + type + ")", "", "", false});
            if (type == "actions")
                for (std::size_t i = 0; i < d["buttons"].size(); ++i)
                    list.push_back({"display_click:" + id + ":" + std::to_string(i), "Action: " + d["buttons"][i].value("label", std::string())
                        + (d["buttons"][i].contains("clicked") ? " (again)" : ""), "", "", false});
            if (type == "form" && !d.value("submitted", false)) {
                std::string fill;
                for (const cluster::Json& field: d["fields"])
                    fill += (fill.empty() ? "" : "; ") + field.value("name", std::string()) + "=" + (field.contains("value") ? (field["value"].is_string()
                        ? field["value"].get<std::string>() : field["value"].dump(-1, ' ', false, cluster::JSON_LENIENT)) : "");
                list.push_back({"display_form:" + id, "Fill the form: " + title, "name=value; ...", fill, false});
            }
            if (type == "audio") list.push_back({"display_play:" + id, "Play: " + title, "", "", false});
        }
    }
    for (const cluster::Snapshot& s: manager.listLight(false)) // the sessions with a category or tags: found by them (#tag, the category)
        if (!s.spec.global && (!s.spec.category.empty() || !s.spec.tags.empty())) {
            std::string labels; // $category, the nodes above it, #tags: each form finds it
            if (!s.spec.category.empty())
                for (const std::string& node: manager.taxonomy().path(s.spec.category))
                    labels += "$" + node + " ";
            for (const std::string& tag: s.spec.tags)
                labels += "#" + tag + " ";
            list.push_back({"focus:" + s.spec.id, "Open " + s.spec.name + " · " + cluster::trim(labels), "", "", false});
        }
    // the archived sessions and the conversations of the other agents: behind their own lists, not one entry each here
    list.push_back({"trash_view", "Archived sessions… (" + std::to_string(manager.trash().size()) + ": restore, delete for good, empty the trash)", "", "", false});
    list.push_back({"importer", "Import a session from another agent… (Claude Code, Codex, Qwen Code, opencode)", "", "", false});
    for (const auto &[name, profile]: config.profiles)
        list.push_back({"profile:" + name, "New session from the profile " + name, "", "", false});
    list.push_back({"task_add", "Queue a task: [target |] prompt", "task", "", false});
    list.push_back({"jobs_scan", "Orchestrator: scan this computer (cores, RAM, swap, GPU, power)", "", "", false});
    list.push_back({"search", "Search in the history", "text", "", false});
    list.push_back({"docs", "Docs: open the documentation (a word to search it)", "Search the documentation (empty: the home page)", "", false});
    for (const std::string& screen: cluster::docs_screens()) // the help of each screen of the app
        list.push_back({"docs:" + screen, "Docs: " + screen, "", "", false});
    list.push_back({"transcript_top", "Go to the start of the transcript", "", "", false});
    list.push_back({"transcript_bottom", "Go to the end of the transcript", "", "", false});
    list.push_back({"providers", "Providers / backends: state", "", "", false});
    for (const cluster::Provider& p: manager.auth().providers()) {
        if (p.auth == cluster::AuthKind::Key) {
            list.push_back({"auth_key:" + p.name, "Provider " + p.name + ": store the API key", "API key", "", false});
            list.push_back({"auth_logout:" + p.name, "Provider " + p.name + ": remove the API key", "", "", false});
        } else if (p.auth == cluster::AuthKind::Login) {
            list.push_back({"auth_login:" + p.name, "Provider " + p.name + ": log in (" + cluster::one_line(manager.auth().loginCommand(p).empty() ? "" : manager.auth().loginCommand(p)[0], 20) + ")", "", "", true});
            list.push_back({"auth_logout:" + p.name, "Provider " + p.name + ": log out", "", "", true});
        }
    }
    if (const cluster::Web* web = manager.web()) {
        const cluster::WebStatus status = web->status();
        list.push_back({status.on ? "web_off" : "web_on", status.on ? "Web access: close (" + status.url + ")" : "Web access: open (a browser of this network, a code)", "", "", false});
        // its devices: connected, trusted, banned (the trusted / banned ones edited while it is closed too)
        list.push_back({"web_devices", "Web devices: connected, trusted, banned (kick, trust no more, ban / unban)", "", "", true});
        if (status.on) {
            list.push_back({"web_show", "Web access: address and code (" + status.url + ", " + status.pin + ")", "", "", false});
            list.push_back({"web_pin", "Web access: a new code", "", "", false});
            if (status.https) list.push_back({"web_trust_ca", "Web access: trust its certificate on this computer (no browser warning; asks the password)", "", "", false});
            for (const cluster::WebDevice& d: status.devices) {
                if (d.state == "waiting") {
                    list.push_back({"web_approve:" + d.id + ":allow", "Web: allow " + d.name + " (" + d.address + ")", "", "", false});
                    list.push_back({"web_approve:" + d.id + ":trust", "Web: allow and trust " + d.name + " (" + d.address + ")", "", "", false});
                    list.push_back({"web_approve:" + d.id + ":deny", "Web: deny " + d.name + " (" + d.address + ")", "", "", false});
                } else if (d.state == "connected") {
                    list.push_back({"web_kick:" + d.id, "Web: disconnect " + d.name + " (" + d.address + ")", "", "", false});
                }
            }
            if (!status.client.empty()) list.push_back({"web_kick", "Web access: disconnect every device (a new code)", "", "", false});
            for (const cluster::WebDevice& d: status.trusted)
                list.push_back({"web_untrust:" + d.id, "Web: trust " + d.name + " no more (the code asked again)", "", "", false});
        }
    }
    list.push_back({"voice_toggle", "Voice: listen / stop (push-to-talk)", "", "", false});
    list.push_back({"voice_confirm", "Voice: send the transcription now", "", "", false});
    list.push_back({"voice_cancel", "Voice: drop the transcription", "", "", false});
    list.push_back({"voice_edit", "Voice: correct the transcription", "text", "", false});
    list.push_back({"mute", "Voice: stop speaking", "", "", false});
    list.push_back({"voice_setup", "Voice: what is missing to set it up", "", "", false});
    for (const char* layout: {"list", "grid", "tabs", "hub"})
        list.push_back({std::string("layout:") + layout, std::string("Layout: ") + layout, "", "", true});
    for (const auto &[name, style]: config.styles)
        list.push_back({"style:" + name, "Style: " + name + (style.dark ? " (dark)" : " (light)"), "", "", true});
    list.push_back({"purge", "Empty the expired sessions of the trash", "", "", false});
    list.push_back({"config", "Open the config file (path)", "", "", false});
    list.push_back({"instance", "Switch instance: another xcluster of this computer (the main one, the independent ones)…", "", "", true});
    list.push_back({"quit", "Quit xcluster (sessions kept for the next run)", "", "", true});
    return list;
}

_cold void cluster::new_session_folder(cluster::Manager& manager, cluster::SpawnRequest& request)
{
    if (!cluster::trim(request.cwd).empty() || !request.profile.empty()) return;
    const std::optional<cluster::SessionKind> kind = request.kind.empty() ? std::nullopt : cluster::kind_parse(request.kind);
    if ((!kind && request.parent.empty()) || kind == cluster::SessionKind::Annex) {
        request.scratch = true;
    } else if (kind == cluster::SessionKind::Global) {
        request.cwd = "~";
    } else {
        const std::optional<cluster::Snapshot> above = manager.snapshot(request.parent.empty() ? std::string(GLOBAL_ID) : request.parent);
        request.cwd = above ? above->spec.cwd : "~";
    }
}

_cold cluster::SpawnRequest cluster::new_session_request(cluster::Manager& manager, const std::string& input)
{
    cluster::SpawnRequest request;
    const std::string text = cluster::trim(input);
    if (text.starts_with("{")) {
        const cluster::Json form = cluster::Json::parse(text, nullptr, false);
        if (!form.is_object()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the form of a new session is not JSON");
        const std::function<std::string(const char*)> field = [&form](const char* key) {
            return form.contains(key) && form[key].is_string() ? cluster::trim(form[key].get<std::string>()) : std::string();
        };
        request.cwd = field("cwd");
        request.name = field("name");
        request.backend = field("backend");
        const std::string kind = cluster::lower(field("kind").substr(0, field("kind").find(' '))); // "session (annex)": session
        const std::optional<cluster::SessionKind> parsed = kind.empty() ? std::optional<cluster::SessionKind>(cluster::SessionKind::Annex) : cluster::kind_parse(kind);
        if (!parsed) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kind: global, sub-global, sub-session or session (not " + kind + ")");
        request.kind = cluster::kind_name(*parsed);
        const std::string parent = field("parent").substr(0, field("parent").find(' ')); // "s4 · lead (sub-global)": s4
        if (*parsed == cluster::SessionKind::SubGlobal || *parsed == cluster::SessionKind::SubSession)
            request.parent = manager.resolve(parent.empty() ? std::string(GLOBAL_ID) : parent);
    } else {
        const std::vector<std::string> parts = cluster::split(text, ' ');
        if (!parts.empty()) request.cwd = parts[0];
        if (parts.size() > 1) request.backend = parts[1];
    }
    cluster::new_session_folder(manager, request);
    return request;
}

_cold cluster::Json cluster::new_session_kinds(const bool parents)
{
    // the line under the kind chosen in the form of a new session (terminal, window, web)
    const std::string none = "none here: no global / sub-global to be its parent";
    return {{"annex", "on its own, no parent: talks with the global session only"},
        {"sub-session", parents ? "a worker under a global or a sub-global (its parent below)" : none},
        {"sub-global", parents ? "leads its own sub-sessions, under a global (its parent below)" : none},
        {"global", "an extra global session: dispatches to the others"}};
}

_cold std::vector<std::string> cluster::new_session_parents(cluster::Manager& manager)
{
    std::vector<std::string> out;
    const cluster::Forest forest = manager.forest();
    for (const cluster::Snapshot& snap: manager.list(true)) {
        const auto at = forest.find(snap.spec.id);
        if (at == forest.end() || !cluster::kind_has_children(at->second.kind)) continue;
        const std::string line = snap.spec.id + " · " + snap.spec.name + " (" + cluster::kind_name(at->second.kind) + ")";
        if (snap.spec.id == GLOBAL_ID) out.insert(out.begin(), line);
        else out.push_back(line);
    }
    return out;
}

_cold static cluster::ActionResult run_action_(cluster::Manager& manager, cluster::Voice& voice, const std::string& id,
    const std::string& session, const std::string& input)
{
    if (manager.replica()) { // a replica: run by its core (its voice, its sessions)
        cluster::ActionResult result;
        try {
            const cluster::Json r = manager.call({{"cmd", "action"}, {"id", id}, {"session", session}, {"input", input}, {"ui", true}});
            result = {r.value("message", std::string()), r.value("error", false), r.value("focus", std::string()), r.value("ui", std::string())};
        } catch (const utils::exception::IException& e) {
            result = {e.info(), true, "", ""};
        }
        return result;
    }
    const std::string arg = id.find(':') == std::string::npos ? "" : id.substr(id.find(':') + 1);
    const std::string base = id.substr(0, id.find(':'));
    cluster::ActionResult result;

    try {
        if (base == "vision") { // every project at a glance (its own view)
            cluster::Json vision = cluster::vision_data(manager);
            cluster::vision_gists(manager, vision, true); // the view open: the gists changed since asked again (A.a)
            result.message = cluster::vision_text(vision, 100);
            vision["svg"] = cluster::vision_svg(vision);
            result.data = std::move(vision);
            result.ui = "vision";
        } else if (base == "helper") { // the helper chat: its panel in the interface
            result.ui = "helper";
        } else if (base == "improve") { // the prompt being written rewritten: the panel of the interface
            result.ui = "improve";
        } else if (base == "original") { // the translated view of this interface: the originals, or the translations again
            manager.translator().showOriginals(!manager.translator().originals());
            manager.bump();
            result.message = manager.translator().originals() ? std::string("the originals shown (the translated view: Ctrl+K > Original again)")
                : "the translated view: " + manager.translator().state();
            result.ui = "message";
        } else if (base == "autonome") { // the autonomous mode: its activation popup (options given: at once)
            result.message = autonome_run_(manager, session, input);
            result.ui = "message";
        } else if (base == "awake") { // run while asleep: toggled by the user (its popup says it)
            result.message = manager.setStayAwake("toggle");
            result.ui = "message";
        } else if (base == "new_session") {
            const cluster::SpawnRequest request = cluster::new_session_request(manager, input);
            result.focus = manager.spawn(request);
            result.message = "session " + result.focus + " started" + (request.scratch ? " (a scratch folder of its own)" : "");
        } else if (base == "send") {
            // a local /command runs like typed in the prompt, the others go to the agent
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, session, cluster::trim(input));
            if (local) result = *local;
            else manager.send(session, input);
            manager.addHistory({input, {}, {}}, session);
        } else if (base.starts_with("taxonomy_")) {
            const std::vector<std::string> parts = cluster::split(cluster::trim(input), ' ');
            const std::string kind = base.substr(9); // parent | rename | merge | delete
            if (parts.empty() || parts[0].empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "give the node first: <node> [parent]");
            if ((kind == "rename" || kind == "merge") && parts.size() < 2) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "give <node> <" + std::string(kind == "rename" ? "new name" : "into") + ">");
            manager.taxonomyEdit(kind == "parent" ? "set_parent" : kind, parts[0], parts.size() > 1 ? parts[1] : "", false);
            result.message = "taxonomy: " + kind + " " + parts[0];
        } else if (base == "group") {
            const bool on = manager.ui("group_by_category", manager.config().groupByCategory ? "true" : "false") != "true";
            manager.setUi("group_by_category", on ? "true" : "false");
            result.message = on ? "the list grouped by category" : "the list in its order";
        } else if (base == "vim") {
            const bool on = manager.ui("vim", manager.config().vim ? "true" : "false") != "true";
            manager.setUi("vim", on ? "true" : "false");
            result.message = on ? "vim mode on (Esc: Normal, i: Insert)" : "vim mode off";
        } else if (base == "allow" || base == "always" || base == "deny") {
            manager.answer(session, "", base);
            result.message = base == "deny" ? "denied" : "allowed";
        } else if (base == "interrupt") {
            manager.interrupt(session);
            voice.mute(); // the answer stopped: its reading too
        } else if (base == "send_next") {
            manager.sendNext(session);
            result.message = "the next queued prompt sent now";
        } else if (base == "resume") {
            result.message = manager.resume(session);
        } else if (base == "rename") {
            manager.rename(session, input);
        } else if (base == "describe") {
            manager.describe(session, input);
            result.message = cluster::trim(input).empty() ? "its description written again" : "described";
        } else if (base == "category") {
            manager.label(session, cluster::trim(input), std::nullopt);
            result.message = cluster::trim(input).empty() ? "category removed" : "category set";
        } else if (base == "tags") {
            manager.label(session, std::nullopt, cluster::split_tags(input));
            result.message = cluster::split_tags(input).empty() ? "tags removed" : "tags set";
        } else if (base == "backend") {
            manager.setBackend(session, arg);
            result.message = "billing: " + manager.authKind(arg);
        } else if (base == "context_size") {
            result.message = manager.setContext(session, arg.empty() ? input : arg);
        } else if (base == "mode" || base == "model" || base == "effort") {
            // the value picked: where it applies is asked next (Enter at once: this session)
            const std::string value = arg.empty() ? cluster::trim(input) : arg;
            if (value.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no " + base);
            manager.setUi("apply", base + ":" + value);
            result.ui = "pick:apply:";
        } else if (base == "share") {
            result.message = manager.shareShell(session, arg);
            manager.setUi("share", "");
        } else if (base == "apply") {
            const std::string pending = manager.ui("apply", "");
            if (pending.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "nothing to apply");
            const std::string kind = pending.substr(0, pending.find(':'));
            const std::string value = pending.substr(pending.find(':') + 1);
            // a model on loaded contexts: asked first (Cancel the default), their size told
            const std::pair<std::int64_t, int> reload = kind == "model" ? cluster::model_reload(manager, value, arg, session) : std::pair<std::int64_t, int>{0, 0};
            if (reload.first > 0) {
                manager.setUi("model_warn", arg.empty() ? std::string("here") : arg);
                result.message = model_warn_text_(value, reload);
                result.ui = "pick:model_warn:" + manager.resolve(session);
            } else {
                result.message = manager.applyTo(kind, value, arg, session);
                manager.setUi("apply", "");
            }
        } else if (base == "model_go") { // the model changed anyway: its loaded contexts read again
            const std::string pending = manager.ui("apply", "");
            const std::string scope = manager.ui("model_warn", "");
            if (!pending.starts_with("model:") || scope.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no model change asked");
            result.message = manager.applyTo("model", pending.substr(6), scope, session);
            manager.setUi("apply", "");
            manager.setUi("model_warn", "");
        } else if (base == "panel") {
            manager.togglePanel(session, arg);
        } else if (base == "cd") {
            manager.cd(session, input);
        } else if (base == "new" && !arg.empty()) {
            result.focus = manager.spawn({arg, "", "", "", "", "", ""});
            result.message = "session " + result.focus + " started in " + cluster::short_path(arg);
        } else if (base == "focus") {
            result.focus = arg;
        } else if (base == "tasks_view") {
            result.focus = TASKS_ID;
        } else if (base == "task_act" || base == "sched_act") {
            const std::size_t colon = arg.rfind(':');
            const std::string target = arg.substr(0, colon);
            const std::string what = colon == std::string::npos ? "" : arg.substr(colon + 1);
            result.message = base == "task_act" ? manager.taskAct(target, what, cluster::trim(input)) : manager.scheduleAct(target, what, cluster::trim(input));
        } else if (base == "sched_edit") {
            const std::size_t colon = arg.rfind(':');
            const std::string field = colon == std::string::npos ? "" : arg.substr(colon + 1);
            const cluster::Json patch = {{field == "when" || field == "text" || field == "every" || field == "cron" ? field : "text", cluster::trim(input)}};
            const cluster::Json done = manager.scheduleEdit(arg.substr(0, colon), patch);
            result.message = "schedule " + arg.substr(0, colon) + " changed: next " + done.value("at", std::string("-"));
        } else if (base == "trash_view") { // the archived sessions: their list
            result.ui = "pick:trash:";
        } else if (base == "trash_item") { // one of them: restore / delete for good
            result.ui = "pick:trash_item:" + arg;
        } else if (base == "importer") { // the other agents, by agent
            result.ui = "pick:importer:";
        } else if (base == "importer_agent") { // the conversations of one agent
            result.ui = "pick:importer_agent:" + arg;
        } else if (base == "sched_new") { // 1. to whom (the global session first: the default)
            result.ui = "pick:sched_to:" + manager.resolve(session);
        } else if (base == "sched_pick") { // ... another session: the list
            result.ui = "pick:sched_session:";
        } else if (base == "sched_when") { // 2. when; a new session: its folder checked now
            std::string target = arg;
            if (target == "new") {
                if (cluster::trim(input).empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the folder of the new session");
                target = "new=" + cluster::resolve_folder(cluster::trim(input)).string();
            }
            result.ui = "pick:sched_how:" + target;
        } else if (base == "sched_text") { // 3. its time checked, then the prompt
            const cluster::Json rule = sched_rule_(arg.substr(arg.find('|') + 1), cluster::trim(input));
            (void)manager.addScheduleJson(sched_options_(arg.substr(0, arg.find('|')), rule, "check"), "", true); // refused now, not after the prompt
            result.ui = "pick:sched_make:" + arg + "|" + cluster::trim(input);
        } else if (base == "sched_make") { // 4. made
            const std::vector<std::string> parts = cluster::split(arg, '|');
            if (parts.size() < 3 || cluster::trim(input).empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the prompt to send is empty");
            std::string value = parts[2];
            for (std::size_t i = 3; i < parts.size(); ++i)
                value += "|" + parts[i];
            const cluster::Json made = manager.addScheduleJson(sched_options_(parts[0], sched_rule_(parts[1], value), cluster::trim(input)));
            std::string rule = "-";
            for (const cluster::Schedule& w: manager.schedules())
                if (w.id == made.value("id", std::string())) rule = cluster::schedule_rule(w);
            result.message = "schedule " + made.value("id", std::string()) + " made: " + rule + " · next " + made.value("next", std::string("-"))
                + " (Tasks: its list, pause, edit, cancel)";
        } else if (base == "task_menu") {
            result.ui = "pick:task:" + arg;
        } else if (base == "sched_menu") {
            result.ui = "pick:sched:" + arg;
        } else if (base == "job_act") { // a heavy job (the orchestrator): kill | stop | resume | prio_up | prio_down | first
            const std::size_t colon = arg.rfind(':');
            const std::string target = arg.substr(0, colon);
            const std::string what = colon == std::string::npos ? "" : arg.substr(colon + 1);
            if (what == "kill") {
                result.message = manager.jobsCommand("job_kill", {{"id", target}, {"reason", cluster::trim(input)}}).value("message", std::string("killed"));
            } else if (what == "stop" || what == "resume") {
                result.message = manager.jobsCommand("job_" + what, {{"id", target}}).value("message", what);
            } else if (what == "prio_up" || what == "prio_down" || what == "first") {
                const int current = manager.jobsCommand("job_status", {{"id", target}}).value("prio", 0);
                result.message = manager.jobsCommand("job_prio", {{"id", target}, {"prio", what == "first" ? 10 : current + (what == "prio_up" ? 1 : -1)}}).value("message", std::string("priority changed"));
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kill | stop | resume | prio_up | prio_down | first");
            }
        } else if (base == "jobs_scan") {
            result.message = manager.jobsCommand("hardware_scan").value("text", std::string("scanned"));
        } else if (base == "cancel") {
            if (!manager.ui("model_warn", "").empty()) { // a model change cancelled: forgotten (its places to apply no longer offered)
                manager.setUi("model_warn", "");
                manager.setUi("apply", "");
            }
            result.message = "nothing changed";
        } else if (base == "instance") {
            result.ui = "pick:instance:";
        } else if (base == "instance_open") {
            result.ui = "instance:" + arg; // taken by the interface itself
        } else if (base == "delete_ask") {
            result.ui = "pick:delete:" + arg; // its confirmation (yes / no)
        } else if (base == "delete_session") {
            // closed, then out of the trash: its conversation gone
            const std::optional<cluster::Snapshot> gone = manager.snapshot(arg);
            const std::string target = gone ? gone->spec.id : arg;
            manager.close(target);
            manager.purge(target);
            result.message = (gone ? gone->spec.name : arg) + " deleted for good";
            result.focus = GLOBAL_ID;
        } else if (base == "close_session") {
            manager.close(session);
            result.message = "closed (restorable from the palette)";
            result.focus = GLOBAL_ID;
        } else if (base == "where_folder" || base == "where_terminal") {
            const std::optional<cluster::Snapshot> where = manager.snapshot(session);
            if (!where) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + session);
            const std::filesystem::path folder = cluster::expand_home(where->spec.cwd);
            if (base == "where_folder") {
                cluster::open_folder(folder);
                result.message = "opened " + folder.string();
            } else {
                const std::string terminal = cluster::open_terminal(folder);
                result.message = terminal.empty() ? "no terminal found (ptyxis, gnome-terminal, kitty, konsole, alacritty, xterm...)" : terminal + " opened in " + folder.string();
                result.error = terminal.empty();
            }
        } else if (base == "docs") {
            // the documentation online: a word searched (its best page opened), else the page of a screen (docs:settings) or the home page
            std::string target = arg;
            if (!arg.empty() && cluster::docs_page(arg) == "index.html") { // not a page or a screen: a search, its best hit
                const cluster::Json found = cluster::docs_search(arg, "en", 1);
                if (!found["results"].empty()) target = found["results"][0].value("u", std::string());
            }
            const cluster::DocOpened opened = cluster::docs_open(target);
            result.message = (opened.opened ? "docs opened: " : "docs, no display: open ") + opened.url;
        } else if (base == "web_trust_ca") {
            // xcluster web trust-ca in the background (the window of the password), its end told
            cluster::guarded([&manager]() {
                const cluster::Captured done = cluster::capture({cluster::self_exe().string(), "web", "trust-ca"}, "", 300);
                manager.notice(GLOBAL_ID, done.code == 0 ? "web: its certificate trusted by this computer (restart the browser: no warning)"
                    : "web: certificate not trusted (" + cluster::one_line(done.out, 160) + ")", done.code != 0);
            }).detach();
            result.message = "web: the password asked by its window...";
        } else if (base == "web_approve" || base == "web_untrust" || (base == "web_kick" && !arg.empty())) {
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access here");
            if (base == "web_approve") {
                const std::size_t colon = arg.rfind(':');
                web->approve(arg.substr(0, colon), arg.substr(colon + 1));
                result.message = "web: " + arg.substr(colon + 1) + (arg.substr(colon + 1) == "deny" ? "" : "ed");
            } else if (base == "web_untrust") {
                web->untrust({arg});
                result.message = "web: trusted no more";
            } else {
                web->kick({arg});
                result.message = "web: disconnected";
            }
        } else if (base == "web_on" || base == "web_off" || base == "web_pin" || base == "web_kick" || base == "web_show") {
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access here");
            if (base == "web_on" || base == "web_off") web->setOn(base == "web_on");
            if (base == "web_on" || base == "web_off") web->tick();
            if (base == "web_pin") web->renewPin();
            if (base == "web_kick") web->kick();
            const cluster::WebStatus status = web->status();
            result.message = status.on ? "open " + status.url + " on a device of this network, code " + status.pin
                + (status.client.empty() ? "" : " (" + status.client + " connected)") + " (click the code: copied)"
                + (status.https ? "; certificate SHA-256 " + status.fingerprint.substr(0, 23) + "... (the browser shows it)" : "")
                : status.error.empty() ? "web access closed" : "web access: " + status.error;
        } else if (base == "import") {
            // used less than 2 min ago: maybe still open elsewhere, a copy (Claude Code)
            const std::size_t colon = arg.find(':');
            const std::optional<cluster::Conversation> found = cluster::external_conversation(arg.substr(0, colon), arg.substr(colon + 1));
            const bool recent = found && cluster::now() - found->updated < 120;
            result.focus = manager.importConversation(arg.substr(0, colon), arg.substr(colon + 1), "", recent);
            result.message = std::string("opened") + (recent && found->agent == "claude" ? " as a copy (used less than 2 min ago: maybe still open elsewhere)" : "");
        } else if (base == "display_tick" || base == "display_click" || base == "display_play") {
            const std::size_t colon = arg.rfind(':');
            const std::string display = base == "display_play" ? arg : arg.substr(0, colon);
            const std::size_t item = base == "display_play" ? 0 : static_cast<std::size_t>(std::stoul(arg.substr(colon + 1)));
            result.message = manager.displayAct(session, display, {{"item", item}});
        } else if (base == "display_form") {
            // "name=value; name2=value2"
            cluster::Json values = cluster::Json::object();
            for (const std::string& pair: cluster::split(input, ';')) {
                const std::size_t equal = pair.find('=');
                if (equal != std::string::npos) values[cluster::trim(pair.substr(0, equal))] = cluster::trim(pair.substr(equal + 1));
            }
            result.message = manager.displayAct(session, arg, {{"values", values}});
        } else if (base == "stats") {
            result.message = "statistics: session " + cluster::stats_open(manager, true);
        } else if (base == "tokens" || base == "tokens_pdf" || base == "tokens_md") {
            result.message = tokens_text_(manager, base == "tokens" ? "" : base == "tokens_pdf" ? "export pdf" : "export md");
            result.ui = "message";
        } else if (base == "code_mode") {
            result.message = code_mode_text_(manager);
            result.ui = "message";
        } else if (base == "code_mode_reset") {
            manager.codeMode().reset();
            result.message = "code mode: the profile forgotten (auto starts over, direct)";
        } else if (base == "jobs") {
            const std::optional<cluster::ActionResult> shown = cluster::run_slash(manager, session, "/jobs");
            if (shown) result = *shown;
        } else if (base == "shells") {
            const std::optional<cluster::ActionResult> shown = cluster::run_slash(manager, session, "/shells");
            if (shown) result = *shown;
        } else if (base == "shells_kill") {
            result.message = manager.shellKill("all");
        } else if (base == "info") {
            result.message = session_info_(manager, session);
            result.ui = "message"; // a popup in every interface
        } else if (base == "keep_warm") {
            if (manager.warmExpired(session, "toggle")) {
                result.message = "its prompt cache already expired: keep it warm anyway?";
                result.ui = "pick:warm:" + manager.resolve(session); // Cancel first
            } else result.message = manager.setKeepWarm(session, "toggle");
        } else if (base == "compact_go") { // Compact now (its popup): the /compact typed sent, its cost accepted
            manager.compactGo(arg.empty() ? session : arg);
            result.message = "compacting";
        } else if (base == "keep_warm_force") { // kept warm anyway: its cache expired, one wake-up now
            result.message = manager.warmNow(arg.empty() ? session : arg);
        } else if (base == "upgrade") { // the update by hand: its progress popup (waiting for the turns, saving, starting the new version) in every interface
            result.message = manager.upgradeAct("update");
        } else if (base == "pin_display" || base == "pin_entry" || base == "pin_last") {
            // pinned by the user at the bottom of the view: a display (its id), an entry (its index), the last answer
            cluster::Json what = cluster::Json::object();
            if (base == "pin_display") what["display"] = arg;
            else if (base == "pin_entry") what["index"] = std::stol(arg);
            else if (const std::optional<cluster::Snapshot> shown = manager.snapshot(session)) {
                long found = -1;
                for (std::size_t i = shown->entries.size(); i > 0; --i)
                    if (shown->entries[i - 1].kind == cluster::EntryKind::Assistant) {
                        found = static_cast<long>(i - 1);
                        break;
                    }
                if (found < 0) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no answer to pin yet");
                what["index"] = found;
            }
            result.message = "pinned: " + manager.pin(session, what).value("title", std::string());
        } else if (base == "unpin") {
            manager.unpin(session);
            result.message = "unpinned";
        } else if (base == "fork") {
            result.focus = manager.forkSession(session, "");
            result.message = "forked";
        } else if (base == "remote_on" || base == "remote_off") {
            manager.setRemote(base == "remote_on");
        } else if (base == "export") {
            std::ofstream(cluster::expand_home(input)) << manager.exportMarkdown(session);
            result.message = "exported to " + cluster::expand_home(input).string();
        } else if (base == "restore") {
            result.focus = manager.restore(arg);
            result.message = "restored";
        } else if (base == "profile") {
            result.focus = manager.spawn({"", "", "", "", arg, "", ""});
        } else if (base == "task_add") {
            // "target | prompt" or just the prompt
            const std::size_t bar = input.find('|');
            const std::string target = bar == std::string::npos ? "" : cluster::trim(input.substr(0, bar));
            result.message = "task " + manager.addTask(cluster::trim(bar == std::string::npos ? input : input.substr(bar + 1)), target, {}) + " queued";
        } else if (base == "search") {
            const std::vector<cluster::Hit> hits = manager.search(input, 8);
            result.message = hits.empty() ? "nothing found" : std::to_string(hits.size()) + " hit(s):";
            for (const cluster::Hit& hit: hits)
                result.message += "\n" + hit.name + " " + cluster::human_age(hit.time) + ": " + cluster::one_line(hit.text, 100);
        } else if (base == "providers") {
            for (const cluster::Provider& p: manager.auth().providers()) {
                const auto [ready, detail] = manager.auth().status(p);
                result.message += (result.message.empty() ? "" : "\n") + std::string(ready ? "[ok] " : "[--] ") + p.name + " (" + p.driver + "): " + detail;
            }
        } else if (base == "auth_key") {
            manager.auth().storeKey(arg, cluster::trim(input));
            result.message = arg + ": key stored";
        } else if (base == "auth_logout") {
            const std::optional<cluster::Provider> provider = manager.auth().find(arg);
            if (provider && provider->auth == cluster::AuthKind::Key) manager.auth().clearKey(arg);
            result.message = arg + ": logged out";
        } else if (base == "voice_toggle") {
            if (!manager.config().voice.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "voice disabled: [voice] enabled = true in the config");
            voice.toggle();
            result.message = voice.listening() ? "listening..." : "voice stopped";
        } else if (base == "voice_confirm") {
            voice.confirm();
        } else if (base == "voice_cancel") {
            voice.cancel();
        } else if (base == "voice_edit") {
            voice.edit(input);
        } else if (base == "mute") {
            voice.mute();
        } else if (base == "voice_setup") {
            const std::vector<std::string> missing = voice.setup();
            result.message = missing.empty() ? "voice: everything is set up" : "voice setup:";
            for (const std::string& line: missing)
                result.message += "\n- " + line;
        } else if (base == "purge") {
            manager.purge(arg);
            result.message = arg.empty() ? "trash purged (expired sessions)" : "deleted for good";
        } else if (base == "start_over") {
            // everything from zero: the sub-sessions closed (the trash keeps them), the tasks and groups stopped, the global session cleared
            if (cluster::lower(cluster::trim(input)) != "yes") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: nothing changed");
            for (const cluster::Json& group: manager.groupStatus("")) {
                if (group.value("finished", false)) continue;
                try {
                    manager.groupCancel(group.value("group", std::string()), true);
                } catch (const utils::exception::IException&) {}
            }
            for (const cluster::Task& task: manager.tasks())
                if (task.status == "queued") manager.cancelTask(task.id);
            std::size_t closed = 0;
            for (const cluster::Snapshot& snap: manager.listLight(false)) {
                manager.close(snap.spec.id);
                ++closed;
            }
            manager.clear(GLOBAL_ID);
            result.focus = GLOBAL_ID;
            result.message = "started over: " + std::to_string(closed) + " session(s) to the trash, a new conversation for the global session";
        } else if (base == "wipe") {
            if (cluster::lower(cluster::trim(input)) != "wipe") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: nothing changed");
            const cluster::Json done = manager.wipe();
            result.focus = GLOBAL_ID;
            result.message = "wiped: " + std::to_string(done.value("sessions", 0)) + " session(s) deleted for good, " + std::to_string(done.value("files", 0))
                + " file(s) overwritten with zeros (" + cluster::size_text(done.value("bytes", static_cast<std::uintmax_t>(0))) + "); an interface still open keeps "
                "what it showed until it is closed";
        } else if (base == "purge_all") {
            if (cluster::lower(cluster::trim(input)) != "yes") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: the trash is kept");
            manager.purge("*");
            result.message = "trash emptied";
        } else if (base == "config") {
            result.message = manager.config().path().string() + " (reloaded when saved), system prompts: " + manager.config().globalPrompt
                + " (global session), " + manager.config().sessionsPrompt + " (sub-sessions)";
        } else {
            result.message = "unknown action " + id;
            result.error = true;
        }
    } catch (const utils::exception::IException& e) {
        result.message = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
        result.error = true;
    }
    return result;
}

_cold std::pair<std::int64_t, int> cluster::model_reload(cluster::Manager& manager, const std::string& model, const std::string& scope,
    const std::string& current)
{
    // the sessions a model change reaches (the scopes of Manager::applyTo) whose context is loaded (its prompt cache alive, or a turn
    // running): the cache belongs to a model, the next turn on the new one reads that whole context again (written at full price). A
    // cache already expired reads it all anyway: nothing more to lose
    std::vector<std::string> ids;
    if (scope.empty() || scope == "here") ids.push_back(manager.resolve(current));
    else if (scope == "global") ids.push_back(GLOBAL_ID);
    else if (scope == "subs" || scope == "all")
        for (const cluster::Snapshot& snap: manager.listLight(scope == "all"))
            ids.push_back(snap.spec.id);
    else if (scope != "new") ids.push_back(manager.resolve(scope));
    std::pair<std::int64_t, int> out = {0, 0};
    for (const std::string& id: ids) {
        const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
        if (!snap || snap->metrics.contextUsed <= 0 || snap->spec.model == model) continue;
        const std::optional<std::int64_t> left = cluster::cache_left(manager.config(), *snap);
        if (snap->state != cluster::State::Working && (!left || *left <= 0)) continue;
        out.first += snap->metrics.contextUsed;
        ++out.second;
    }
    return out;
}

_cold static std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload)
{
    return "Change to " + model + "? Its next turn reads the whole context again: " + cluster::human_tokens(reload.first) + " tokens used by "
        + (reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session")) + ", written to the cache of the new model at full price";
}

_cold static std::string session_name_(cluster::Manager& manager, const std::string& session)
{
    if (session.empty()) return "xcluster";
    const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
    return snap ? snap->spec.name + " (" + session + ")" : session;
}

_cold cluster::ActionResult cluster::run_action(cluster::Manager& manager, cluster::Voice& voice, const std::string& id,
    const std::string& session, const std::string& input)
{
    // run here: its popup while it takes time, its failure (OK / Retry); an interface of the core: run by the core (so)
    if (manager.replica()) return run_action_(manager, voice, id, session, input);
    cluster::stats_note(manager, "palette", id.substr(0, id.find(':'))); // the Features page of the stats (the core runs every one: counted once)
    std::string title = id.substr(0, id.find(':'));
    std::replace(title.begin(), title.end(), '_', ' ');
    if (!title.empty()) title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
    if (id.find(':') != std::string::npos) title += " " + id.substr(id.find(':') + 1);
    if (!cluster::trim(input).empty() && input.size() < 60 && !id.starts_with("auth_")) title += " " + cluster::trim(input); // never a key
    cluster::Busy busy(manager, title, session);
    const cluster::ActionResult result = run_action_(manager, voice, id, session, input);
    busy.end(!result.error, result.message);
    if (result.error && cluster::failure_popups()) (void)manager.fail(title, session_name_(manager, session), result.message, [&manager, &voice, id, session, input]() {
        (void)cluster::run_action(manager, voice, id, session, input);
    });
    return result;
}

/* prompt: completion and local /commands */
_cold const std::vector<std::pair<std::string, std::string>>& cluster::slash_commands(void)
{
    static const std::vector<std::pair<std::string, std::string>> list = {
        {"cd", "<folder>: move the session to another project"},
        {"pwd", "where the session runs (its folder, the computer, its pid) - shown here only, nothing sent to the agent"},
        {"new", "[folder] [backend]: new session (no folder: a scratch session)"},
        {"mode", "[mode]: permission mode of the session; none: pick it"},
        {"mode-local", "<mode>: permission mode of the session in its folder (= /mode)"},
        {"mode-extern", "[mode]: mode of its requests on files outside its folder (none: the setting extern_mode)"},
        {"rename", "<name>: rename the session"},
        {"describe", "[text]: its short description (none: written again)"},
        {"category", "[word]: its category (one word: bugfix, docs...; none: removed)"},
        {"tags", "[a b c]: its tags (words; none: removed; +a / -a: add / remove one)"},
        {"continue", "the session goes on where it stopped (interrupted, an error); a retry of the API waited: now (= F4)"},
        {"retry", "a failed turn (or an API error waiting) retried now (= /continue, F4)"},
        {"close", "close the session (to the trash)"},
        {"interrupt", "stop the running turn"},
        {"export", "[file]: conversation as Markdown"},
        {"restore", "<session>: reopen a closed session"},
        {"clear", "a new conversation for the session (the context again from 0; the transcript emptied, archived for the search)"},
        {"model", "[model]: the session on this model (opus, sonnet, an id, an Ollama model...), same conversation; none: pick it"},
        {"effort", "[level]: thinking / reasoning effort (default, low, medium, high, xhigh, max: per agent), same conversation; none: pick it"},
        {"cost", "cost and tokens of the session"},
        {"context", "[all|<session>|<size>]: the context of the session in a popup - its gauge, what fills it, its tokens and cost; all: every session of this instance; a size (200k, default): its own context at most"},
        {"usage", "the usage of the account (5 h / 7 d windows) and of this session: a popup, nothing asked to the agent"},
        {"skills", "the skills and plugins loaded for the sessions (yours, the project's, the plugins): a popup"},
        {"info", "everything about the session in focus: agent, model, thinking, api / login, cost, limits (a popup)"},
        {"stats", "the statistics: usage, activity (the Stats session, F10)"},
        {"tokens", "[all|sections] | export <md|pdf|html|json|rtk> [file]: where the tokens go (kind, origin, context part, tool, hot spots): a popup or a file"},
        {"jobs", "everything running in the background (!commands, heavy jobs, tasks, working sessions) in a popup; /kill <id> stops one"},
        {"agents", "the agents and shells this session made itself (its Agent tool, its shells), in the background or not: their time, model, effort, activity, stop one (a popup, F7)"},
        {"shells", "the !commands running in the background (and the last ended ones), then the agents and shells of this session: a popup; /kill <id|all> stops them"},
        {"kill", "<id|all>: stop a background shell (and everything it started)"},
        {"status", "the same as /info"},
        {"mcp", "the MCP servers given to the sessions: a popup"},
        {"plugins", "the plugins browser: sources (repositories, folders, .zip), install / remove, on / off, their files"},
        {"update", "the newer xcluster installed: updated now (the turns end first, the sessions kept), an ignored one too; 'check': asked again in its popup"},
        {"schedule", "a prompt sent at a time or repeated (every N, every day / weekday / week at, a cron) to the global session, this one, another or a new one"},
        {"vision", "every project at a glance: a common timeline and a card per project (local, 0 token)"},
        {"helper", "[question] the helper chat (also ? at the start of a prompt): a read only model beside the sessions, its conversation kept until /clear"},
        {"improve", "[en] [text] | revert: the prompt rewritten by the helper model (also Alt+I), never sent"},
        {"autonome", "[now] [every=23:00-08:00 [nights=5]] [permissions=global|deny|allow|auto] [questions=later|recommended|global|mixed] [models=deny|allow|global] [global_questions=wait|answer] "
            "[retries=N] [for=8h|90m] [until=07:30] | state: the autonomous mode for the user away (local, 0 token); quit from its dashboard"},
        {"awake", "[on|off]: run while asleep - the computer never sleeps (idle, sleep menu, lid) while a session works, until turned off; local, 0 token"},
        {"keepwarm", "[on|off]: this session kept warm - woken up a little before its prompt cache expires (its context never unloaded); ♨ on it"},
        {"rewind", "go back in the conversation: the chooser of its prompts (= Esc on an empty prompt)"},
        {"exit", "close the session (= /close)"},
        {"delete", "delete the session for good: asked first (/delete! at once); /close keeps it in the trash"},
        {"now", "the next queued prompt sent now (the running turn interrupted, = F8)"},
        {"tasks", "the Tasks session: the todo lists, the task queue, the schedules"},
        {"settings", "the settings page"},
        {"group", "the session list grouped by category on / off"},
        {"vim", "vim mode of the prompt on / off"},
        {"help", "the local commands"},
    };
    return list;
}

_cold std::vector<cluster::SlashEntry> cluster::slash_entries(cluster::Manager& manager, const std::string& session)
{
    std::vector<cluster::SlashEntry> entries;
    for (const auto &[name, description]: cluster::slash_commands())
        entries.push_back({name, "local", description, true, "c", false, ""});
    const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
    if (!snap) return entries;
    const std::map<std::string, std::string> imported = cluster::plugin_skill_sources();
    const std::set<std::string> skills(snap->skillsAvailable.begin(), snap->skillsAvailable.end());
    const std::function<std::string(const std::string&)> help = [&snap](const std::string& name) {
        return snap->commandHelp.contains(name) ? snap->commandHelp.at(name) : std::string();
    };
    for (const std::string& skill: snap->skillsAvailable) {
        const std::size_t colon = skill.find(':');
        const std::string text = help(skill).empty() ? "skill" : help(skill);
        if (colon != std::string::npos) entries.push_back({skill, skill.substr(0, colon), text, false, "p", false, ""});         // a plugin: "<plugin>:<skill>" (Claude Code)
        else if (imported.contains(skill)) entries.push_back({imported.at(skill) + ":" + skill, imported.at(skill), text, false, "l", false, ""}); // an imported link
        else entries.push_back({skill, "local", text, false, "s", false, ""});
    }
    for (const std::string& command: snap->slashCommands) {
        if (skills.contains(command)) continue;
        const std::size_t colon = command.find(':');
        const std::string text = help(command).empty() ? "command of the agent" : help(command);
        if (colon != std::string::npos) entries.push_back({command, command.substr(0, colon), text, false, "p", false, ""});
        else if (imported.contains(command)) entries.push_back({imported.at(command) + ":" + command, imported.at(command), text, false, "l", false, ""});
        else entries.push_back({command, "built-in", text, false, "a", false, ""});
    }
    // the same name more than once (a command of xcluster and the agent's own, a skill of the same name...): each one its id
    std::map<std::string, int> names;
    std::map<std::string, int> kinds;
    for (cluster::SlashEntry& entry: entries) {
        ++names[entry.name];
        const int n = ++kinds[entry.name + "\n" + entry.id];
        if (n > 1) entry.id += std::to_string(n);
    }
    for (cluster::SlashEntry& entry: entries) {
        entry.shared = names[entry.name] > 1;
        entry.cost = cluster::slash_cost(entry);
        entry.startOnly = cluster::slash_start_only(entry);
    }
    return entries;
}

// the commands of the agent its CLI answers itself, without the model
_cold static bool answered_by_cli_(const std::string& name)
{
    static const std::set<std::string> agent = {"add-dir", "clear", "config", "context", "cost", "doctor", "exit", "export", "heapdump", "help",
        "hooks", "login", "logout", "mcp", "memory", "model", "output-style", "permissions", "privacy-settings", "release-notes", "status", "todos",
        "upgrade", "usage", "vim"};
    return agent.contains(name);
}

_cold bool cluster::slash_start_only(const cluster::SlashEntry& entry)
{
    // read only as the first word of a prompt: the commands of xcluster, and those of the agent's CLI (a skill, a plugin: the model may
    // act on it wherever it is written)
    if (entry.command) return true;
    return entry.source == "built-in" && (entry.name == "compact" || answered_by_cli_(entry.name));
}

_cold std::string cluster::slash_cost(const cluster::SlashEntry& entry)
{
    // from what it does, never its name alone: a command of xcluster runs here (but these make the session work now or later, or ask a small
    // model); a command of the agent answered by its CLI without the model; anything else (a skill, a plugin, a command of the agent not
    // listed, a new one) is a turn of the model
    static const std::set<std::string> turns = {"continue", "retry", "now", "keepwarm", "schedule", "describe"};
    if (entry.command) return turns.contains(entry.name) ? "tokens" : "local";
    if (entry.source == "built-in" && answered_by_cli_(entry.name)) return "agent";
    return "tokens";
}

_cold std::string cluster::slash_cost_label(const std::string& cost)
{
    if (cost == "local") return "local · 0 tok";
    if (cost == "agent") return "agent · 0 tok";
    return cost.empty() ? std::string() : "tokens";
}

_cold const std::string& cluster::slash_cost_legend(void)
{
    static const std::string legend = "local · 0 tok: xcluster alone, the session not woken · agent · 0 tok: the agent answers without its model · tokens: a turn of the model";
    return legend;
}

_cold std::string cluster::source_color(const std::string& source)
{
    // the same in the browser (web.html, sourceColor): keep both in step
    static const std::vector<std::string> palette = {"#c2703d", "#5b8def", "#b062d0", "#d0a23a", "#3aa6b9", "#d05a7a"};
    if (source == "local") return "#4c9f70";
    if (source == "built-in") return "#7d8594";
    std::uint32_t hash = 0;
    for (const char c: source)
        hash = hash * 31 + static_cast<unsigned char>(c);
    return palette[hash % palette.size()];
}

// a schedule made by its steps: its rule from the kind picked (in, at, every, daily, weekdays, weekly, cron) and the value typed
_cold static cluster::Json sched_rule_(const std::string& kind, const std::string& value)
{
    const std::function<void(const std::string&)> bad = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    };
    const std::function<std::string(const std::string&)> clock = [&bad](const std::string& text) { // "09:00" -> "0 9" (min hour of a cron)
        std::smatch m;
        if (!std::regex_match(text, m, std::regex(R"((\d{1,2}):(\d{2}))")) || std::stoi(m[1]) > 23 || std::stoi(m[2]) > 59) bad("a time HH:MM, not '" + text + "'");
        return std::to_string(std::stoi(m[2])) + " " + std::to_string(std::stoi(m[1]));
    };
    const std::string v = cluster::trim(value);
    if (kind == "in") return {{"when", v.starts_with("+") ? v : "+" + v}};
    if (kind == "at") return {{"when", v}};
    if (kind == "every") {
        std::smatch m;
        if (!std::regex_match(v, m, std::regex(R"(\+?(\d+)\s*([mhd]))")) || std::stoll(m[1]) <= 0) bad("how often: 30m, 2h, 1d - not '" + v + "'");
        static const std::map<std::string, std::int64_t> minutes = {{"m", 1}, {"h", 60}, {"d", 1440}};
        return {{"every", std::stoll(m[1]) * minutes.at(m[2])}};
    }
    if (kind == "daily") return {{"cron", clock(v) + " * * *"}};
    if (kind == "weekdays") return {{"cron", clock(v) + " * * 1-5"}};
    if (kind == "weekly") {
        static const std::map<std::string, int> days = {{"sun", 0}, {"mon", 1}, {"tue", 2}, {"wed", 3}, {"thu", 4}, {"fri", 5}, {"sat", 6}};
        const std::size_t space = v.find(' ');
        const std::string day = cluster::lower(v.substr(0, std::min<std::size_t>(space, 3)));
        if (space == std::string::npos || !days.contains(day)) bad("a day and a time: mon 09:00 - not '" + v + "'");
        return {{"cron", clock(cluster::trim(v.substr(space + 1))) + " * * " + std::to_string(days.at(day))}};
    }
    if (kind == "cron") return {{"cron", v}};
    bad("unknown kind of time " + kind);
    return {};
}

// its options: a prompt to a session (g: the global one), or a new session started then (new=<folder>) with the prompt
_cold static cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt)
{
    cluster::Json options = rule;
    options["text"] = prompt;
    if (target.starts_with("new=")) {
        options["action"] = "spawn";
        options["cwd"] = target.substr(4);
    } else {
        options["action"] = "prompt";
        options["session"] = target;
    }
    return options;
}

_cold std::set<std::string> cluster::slash_known(cluster::Manager& manager, const std::string& session)
{
    std::set<std::string> known;
    for (const cluster::SlashEntry& entry: cluster::slash_entries(manager, session)) {
        known.insert(entry.name);
        if (!entry.command && entry.source != "built-in" && entry.source != "local" && entry.name.size() > entry.source.size() + 1)
            known.insert(entry.name.substr(entry.source.size() + 1)); // the plain "/<skill>" of a plugin or an imported one
    }
    for (const auto &[label, count]: cluster::label_counts(manager)) // the labels: "#" + each (never a /word: no # in those)
        known.insert("#" + label);
    for (const auto &[category, count]: cluster::category_counts(manager))
        known.insert("$" + category);
    return known;
}

_cold std::map<std::string, std::size_t> cluster::category_counts(const cluster::Taxonomy& taxonomy, const std::vector<cluster::SessionSpec>& specs)
{
    std::map<std::string, std::size_t> counts;
    std::set<std::string> tags;
    for (const cluster::SessionSpec& spec: specs) {
        tags.insert(spec.tags.begin(), spec.tags.end());
        if (spec.category.empty()) continue;
        for (const std::string& node: taxonomy.path(spec.category)) // itself and each node above it
            ++counts[node];
    }
    for (const std::string& node: taxonomy.nodes())
        if (!tags.contains(node)) counts.try_emplace(node, 0);
    return counts;
}

_cold std::map<std::string, std::size_t> cluster::category_counts(cluster::Manager& manager)
{
    std::vector<cluster::SessionSpec> specs;
    for (const cluster::Snapshot& s: manager.listLight(false))
        specs.push_back(s.spec);
    return cluster::category_counts(manager.taxonomy(), specs);
}

_cold std::map<std::string, std::size_t> cluster::label_counts(cluster::Manager& manager)
{
    // the categories and tags of the open sessions (how many have each) and the nodes of the taxonomy (0 when no session has it)
    std::map<std::string, std::size_t> counts;
    for (const std::string& node: manager.taxonomy().nodes())
        counts.try_emplace(node, 0);
    for (const cluster::Snapshot& s: manager.listLight(false)) {
        std::set<std::string> labels(s.spec.tags.begin(), s.spec.tags.end());
        if (!s.spec.category.empty()) labels.insert(s.spec.category);
        for (const std::string& label: labels)
            ++counts[label];
    }
    return counts;
}

_cold std::vector<cluster::SessionRef> cluster::session_refs(const std::string& text)
{
    // a name: letters (any of UTF-8), digits, - _ . ; it starts with a letter, a digit or _
    const std::function<bool(const unsigned char)> part = [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80;};
    std::vector<cluster::SessionRef> refs;
    for (std::size_t at = text.find("::"); at != std::string::npos; at = text.find("::", at + 1)) {
        if (at > 0) {
            const unsigned char before = static_cast<unsigned char>(text[at - 1]);
            if (std::isalnum(before) || before == '_' || before == ':' || before >= 0x80) continue; // inside a word (std::string, a:::b)
        }
        std::size_t end = at + 2;
        if (end >= text.size() || !(std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_' || static_cast<unsigned char>(text[end]) >= 0x80)) continue;
        while (end < text.size() && part(static_cast<unsigned char>(text[end])))
            ++end;
        while (end > at + 2 && (text[end - 1] == '.' || text[end - 1] == '-')) // the end of a sentence
            --end;
        const std::size_t named = end;
        if (text.compare(end, 2, " (") == 0) { // "::name (s12)" / "::name (g)": its id after it, in the same link (the punctuation after it left out)
            std::size_t close = end + 3;
            if (end + 2 < text.size() && text[end + 2] == 's')
                while (close < text.size() && std::isdigit(static_cast<unsigned char>(text[close])))
                    ++close;
            const bool id = end + 2 < text.size() && ((text[end + 2] == 's' && close > end + 3) || (text[end + 2] == 'g' && close == end + 3));
            if (id && close < text.size() && text[close] == ')') end = close + 1;
        }
        refs.push_back({at, end, text.substr(at + 2, named - at - 2)});
        at = end - 1;
    }
    return refs;
}

/* the Markdown of the popups */
namespace {
    // the next place of a mark from a place, each mark searched once over the line (a line of marks never closed: never read again for each)
    class MarkFinder {
        private:
            const std::string& _line;
            std::map<std::string, std::size_t> _found;

        public:
            explicit MarkFinder(const std::string& line): _line(line) {}
            _nodiscard std::size_t find(const std::string& mark, const std::size_t from)
            {
                auto known = this->_found.find(mark);
                if (known != this->_found.end() && (known->second == std::string::npos || known->second >= from)) return known->second;
                const std::size_t at = this->_line.find(mark, from);
                this->_found[mark] = at;
                return at;
            }
    };
}

_cold static bool md_word_(const char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80;
}

_cold static std::string path_target_(const cluster::PathLink& link)
{
    // "<line>:<absolute path>" (0: no line)
    return std::to_string(link.line) + ":" + link.path;
}

_cold std::vector<cluster::MdSpan> cluster::md_spans(const std::string& line, const std::string& cwd)
{
    std::vector<cluster::MdSpan> out;
    std::string text;
    const std::function<void(cluster::MdSpanKind, const std::string&, const std::string&)> push = [&out, &text](const cluster::MdSpanKind kind, const std::string& shown,
        const std::string& target) {
        if (!text.empty()) out.push_back({cluster::MdSpanKind::Text, std::exchange(text, std::string()), ""});
        out.push_back({kind, shown, target});
    };
    const std::vector<cluster::SessionRef> refs = cluster::session_refs(line);
    const std::vector<cluster::PathLink> paths = cwd.empty() ? std::vector<cluster::PathLink>() : cluster::path_links(line, cwd);
    std::size_t ref = 0;
    std::size_t path = 0;
    MarkFinder marks(line);
    for (std::size_t i = 0; i < line.size();) {
        while (ref < refs.size() && refs[ref].start < i)
            ++ref;
        while (path < paths.size() && paths[path].start < i)
            ++path;
        const char c = line[i];
        if (path < paths.size() && paths[path].start == i) { // a file, a folder: its whole (the marks of Markdown in a name: __init__.py)
            push(cluster::MdSpanKind::Path, paths[path].label, path_target_(paths[path]));
            i = paths[path].end;
            continue;
        }
        if (c == '`') { // code: nothing else read inside; a path alone in it: its link
            const std::size_t end = marks.find("`", i + 1);
            if (end != std::string::npos && end > i + 1) {
                const std::string code = line.substr(i + 1, end - i - 1);
                const std::optional<cluster::PathLink> link = cwd.empty() ? std::nullopt : cluster::path_link(code, cwd);
                push(link ? cluster::MdSpanKind::Path : cluster::MdSpanKind::Code, code, link ? path_target_(*link) : "");
                i = end + 1;
                continue;
            }
        } else if (c == '[') { // [text](http...): a text without [ ], an address without spaces
            const std::size_t mid = marks.find("](", i + 1);
            if (mid != std::string::npos && line.find_first_of("[]", i + 1) == mid) {
                const std::size_t close = line.find(')', mid + 2);
                const std::string url = close == std::string::npos ? std::string() : line.substr(mid + 2, close - mid - 2);
                if ((url.starts_with("http://") || url.starts_with("https://")) && url.find_first_of(" \t\"'<>") == std::string::npos && mid > i + 1) {
                    push(cluster::MdSpanKind::Link, line.substr(i + 1, mid - i - 1), url);
                    i = close + 1;
                    continue;
                }
            }
        } else if ((c == 'h') && (line.compare(i, 7, "http://") == 0 || line.compare(i, 8, "https://") == 0) && (i == 0 || !md_word_(line[i - 1]))) { // a bare address
            std::size_t end = line.find_first_of(" \t<>\"'", i);
            if (end == std::string::npos) end = line.size();
            while (end > i && std::string(".,;:!?)]").find(line[end - 1]) != std::string::npos) // the end of a sentence, a bracket around it
                --end;
            push(cluster::MdSpanKind::Link, line.substr(i, end - i), line.substr(i, end - i));
            i = end;
            continue;
        } else if (c == ':' && ref < refs.size() && refs[ref].start == i) {
            push(cluster::MdSpanKind::Session, line.substr(i, refs[ref].end - i), refs[ref].name);
            i = refs[ref].end;
            continue;
        } else if ((c == '*' || c == '_') && i + 1 < line.size() && line[i + 1] == c) { // **bold**, __bold__ (not inside a word: snake__case)
            const std::string mark(2, c);
            const std::size_t end = marks.find(mark, i + 2);
            const bool open = c == '*' || i == 0 || !md_word_(line[i - 1]);
            if (open && end != std::string::npos && end > i + 2 && line[i + 2] != ' ' && line[end - 1] != ' ') {
                push(cluster::MdSpanKind::Bold, line.substr(i + 2, end - i - 2), "");
                i = end + 2;
                continue;
            }
        } else if (c == '*' || c == '_') { // *italic*, _italic_ (not a * between spaces: a product; not inside a word for _)
            const std::size_t end = marks.find(std::string(1, c), i + 1);
            const bool open = i + 1 < line.size() && line[i + 1] != ' ' && (c == '*' || i == 0 || !md_word_(line[i - 1]));
            const bool closed = end != std::string::npos && end > i + 1 && line[end - 1] != ' ' && (c == '*' || end + 1 >= line.size() || !md_word_(line[end + 1]));
            if (open && closed && line[end - 1] != c) {
                push(cluster::MdSpanKind::Italic, line.substr(i + 1, end - i - 1), "");
                i = end + 1;
                continue;
            }
        }
        text += c;
        ++i;
    }
    if (!text.empty()) out.push_back({cluster::MdSpanKind::Text, text, ""});
    return out;
}

_cold std::vector<cluster::MdBlock> cluster::md_blocks(const std::string& text, const std::size_t maxRows, const std::string& cwd)
{
    // the lines as they are (split() trims them and drops the empty ones: the indent of a bullet and the blank lines count here)
    std::vector<std::string> lines;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    const std::function<bool(const std::string&)> separator = [](const std::string& line) {
        const std::string t = cluster::trim(line);
        return t.starts_with("|") && t.find('-') != std::string::npos && t.find_first_not_of("|-: ") == std::string::npos;
    };
    const std::function<std::vector<std::vector<cluster::MdSpan>>(const std::string&)> cells = [&cwd](const std::string& line) {
        std::vector<std::vector<cluster::MdSpan>> out;
        for (const std::string& cell: cluster::table_cells(line))   // the empty cells kept (the columns stay in place)
            out.push_back(cluster::md_spans(cell, cwd));
        return out;
    };
    std::vector<cluster::MdBlock> out;
    for (std::size_t k = 0; k < lines.size(); ++k) {
        const std::string trimmed = cluster::trim(lines[k]);
        cluster::MdBlock block;
        if (trimmed.starts_with("```")) {
            block.kind = cluster::MdBlockKind::Code;
            block.language = cluster::trim(trimmed.substr(3));
            std::size_t j = k + 1;
            for (; j < lines.size() && !cluster::trim(lines[j]).starts_with("```"); ++j)
                block.lines.push_back(lines[j]);
            k = j;
        } else if (trimmed.starts_with("|") && k + 1 < lines.size() && separator(lines[k + 1])) {
            block.kind = cluster::MdBlockKind::Table;
            block.rows.push_back(cells(lines[k]));
            std::size_t j = k + 2;
            for (; j < lines.size() && cluster::trim(lines[j]).starts_with("|"); ++j) {
                if (block.rows.size() <= maxRows) block.rows.push_back(cells(lines[j]));
                else ++block.more;
            }
            k = j - 1;
        } else if (trimmed.starts_with("#") && trimmed.find_first_not_of('#') != std::string::npos && trimmed.find_first_not_of('#') <= 6
            && trimmed[trimmed.find_first_not_of('#')] == ' ') {
            block.kind = cluster::MdBlockKind::Heading;
            block.spans = cluster::md_spans(cluster::trim(trimmed.substr(trimmed.find_first_not_of('#'))), cwd);
        } else if (trimmed.size() >= 3 && (trimmed.find_first_not_of('-') == std::string::npos || trimmed.find_first_not_of('*') == std::string::npos
            || trimmed.find_first_not_of('_') == std::string::npos)) {
            block.kind = cluster::MdBlockKind::Rule;
        } else {
            const std::size_t indent = lines[k].find_first_not_of(' ');
            std::size_t digits = 0;
            while (digits < trimmed.size() && digits < 4 && std::isdigit(static_cast<unsigned char>(trimmed[digits])))
                ++digits;
            if (trimmed.size() > 2 && (trimmed[0] == '-' || trimmed[0] == '*' || trimmed[0] == '+') && trimmed[1] == ' ') {
                block.kind = cluster::MdBlockKind::Bullet;
                block.marker = "•";
                block.spans = cluster::md_spans(cluster::trim(trimmed.substr(2)), cwd);
            } else if (digits > 0 && digits + 1 < trimmed.size() && (trimmed[digits] == '.' || trimmed[digits] == ')') && trimmed[digits + 1] == ' ') {
                block.kind = cluster::MdBlockKind::Bullet;
                block.marker = trimmed.substr(0, digits) + ".";
                block.spans = cluster::md_spans(cluster::trim(trimmed.substr(digits + 2)), cwd);
            } else {
                block.spans = cluster::md_spans(trimmed, cwd);
            }
            if (block.kind == cluster::MdBlockKind::Bullet) block.depth = std::min(4, static_cast<int>(indent == std::string::npos ? 0 : indent / 2));
            // blank lines: one at most, none at the start or the end
            if (block.kind == cluster::MdBlockKind::Paragraph && block.spans.empty()
                && (out.empty() || (out.back().kind == cluster::MdBlockKind::Paragraph && out.back().spans.empty()))) continue;
        }
        out.push_back(std::move(block));
    }
    while (!out.empty() && out.back().kind == cluster::MdBlockKind::Paragraph && out.back().spans.empty())
        out.pop_back();
    return out;
}

_cold std::string cluster::md_plain(const std::vector<cluster::MdSpan>& spans)
{
    std::string out;
    for (const cluster::MdSpan& span: spans)
        out += span.text;
    return out;
}

_cold std::string cluster::md_html(const std::string& text, const std::set<std::string>& sessions, const std::string& codeInk, const std::string& codeBg,
    const std::string& linkInk, const std::string& cwd)
{
    const std::function<std::string(const std::string&)> escape = [](const std::string& raw) {
        std::string out;
        for (const char c: raw)
            out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : std::string(1, c);
        return out;
    };
    const std::string linkStyle = linkInk.empty() ? std::string() : " style=\"color:" + linkInk + "\"";
    const std::string codeStyle = codeInk.empty() && codeBg.empty() ? std::string()
        : " style=\"" + (codeInk.empty() ? std::string() : "color:" + codeInk + ";") + (codeBg.empty() ? std::string() : "background-color:" + codeBg + ";") + "\"";
    const std::function<std::string(const std::vector<cluster::MdSpan>&)> inline_ = [&](const std::vector<cluster::MdSpan>& spans) {
        std::string out;
        for (const cluster::MdSpan& span: spans)
            switch (span.kind) {
                case cluster::MdSpanKind::Bold: out += "<b>" + escape(span.text) + "</b>"; break;
                case cluster::MdSpanKind::Italic: out += "<i>" + escape(span.text) + "</i>"; break;
                case cluster::MdSpanKind::Code: out += "<code" + codeStyle + ">" + escape(span.text) + "</code>"; break;
                case cluster::MdSpanKind::Link: out += "<a href=\"" + escape(span.target) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"; break;
                case cluster::MdSpanKind::Path: out += "<a href=\"cluster-path:" + escape(cluster::url_encode(span.target)) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"; break;
                case cluster::MdSpanKind::Session:
                    out += sessions.contains(cluster::lower(span.target)) ? "<a href=\"cluster-session:" + escape(span.target) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"
                        : escape(span.text);
                    break;
                default: out += escape(span.text); break;
            }
        return out;
    };
    std::string html;
    for (const cluster::MdBlock& block: cluster::md_blocks(text, 12, cwd))
        switch (block.kind) {
            case cluster::MdBlockKind::Heading: html += "<b>" + inline_(block.spans) + "</b><br>"; break;
            case cluster::MdBlockKind::Bullet:
                for (int d = 0; d < block.depth; ++d)
                    html += "&nbsp;&nbsp;&nbsp;&nbsp;"; // an item one level in (spaces: collapsed by the HTML)
                html += escape(block.marker) + " " + inline_(block.spans) + "<br>";
                break;
            case cluster::MdBlockKind::Rule: html += "<hr>"; break;
            case cluster::MdBlockKind::Code: {
                std::string body;
                for (const std::string& line: block.lines)
                    body += (body.empty() ? "" : "\n") + escape(line);
                html += "<pre" + codeStyle + ">" + body + "</pre>";
                break;
            }
            case cluster::MdBlockKind::Table: {
                html += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"3\">";
                for (std::size_t r = 0; r < block.rows.size(); ++r) {
                    html += "<tr>";
                    for (const std::vector<cluster::MdSpan>& cell: block.rows[r])
                        html += (r == 0 ? "<th>" : "<td>") + inline_(cell) + (r == 0 ? "</th>" : "</td>");
                    html += "</tr>";
                }
                html += "</table>";
                if (block.more > 0) html += "<i>… " + std::to_string(block.more) + " more rows</i><br>";
                break;
            }
            default: html += inline_(block.spans) + "<br>"; break;
        }
    while (html.ends_with("<br>"))
        html.resize(html.size() - 4);
    return html;
}

_cold std::optional<std::pair<std::string, bool>> cluster::session_ref_pick(const std::string& name, const std::vector<std::pair<std::string, std::string>>& open,
    const std::vector<std::pair<std::string, std::string>>& closed)
{
    const std::string wanted = cluster::lower(name);
    if (wanted.empty()) return std::nullopt;
    for (const auto &[id, title]: open)
        if (id == wanted || cluster::lower(title) == wanted || (wanted == "global" && id == GLOBAL_ID)) return std::make_pair(id, false);
    for (const auto &[id, title]: closed)
        if (id == wanted || cluster::lower(title) == wanted) return std::make_pair(id, true);
    return std::nullopt;
}

_cold std::optional<std::vector<std::string>> cluster::session_group(const cluster::Forest& forest, const std::string& from, const std::string& written)
{
    std::string group = cluster::lower(written);
    const bool all = group.starts_with(":");
    const bool others = !all && group.starts_with("-");
    if (all || others) group.erase(0, 1);
    if (group == "annexe" || group == "annexes" || group == "annexs") group = "annex";
    if (group.ends_with("s") && group != "annex") group.pop_back();        // ::sub-sessions, ::globals
    static const std::map<std::string, cluster::SessionKind> kinds = {{"sub-session", cluster::SessionKind::SubSession}, {"sub-global", cluster::SessionKind::SubGlobal},
        {"global", cluster::SessionKind::Global}, {"annex", cluster::SessionKind::Annex}, {"root", cluster::SessionKind::Global}, {"here", cluster::SessionKind::Annex}};
    const auto kind = kinds.find(group);
    if (kind == kinds.end()) return std::nullopt;
    const auto node = forest.find(from);
    const std::string parent = node == forest.end() ? std::string() : node->second.parent;
    const std::string root = cluster::tree_root(forest, from);
    std::vector<std::string> near;   // relative: under the chat or under its parent (those it may talk to)
    std::vector<std::string> every;
    for (const auto& [id, n]: forest) {
        const bool here = group == "here" ? id == from : group == "root" ? (n.kind == cluster::SessionKind::Global && n.parent.empty()) : n.kind == kind->second;
        if (!here) continue;
        every.push_back(id);
        bool close = false;
        if (group == "here") close = true;
        else if (group == "root") close = id == (root.empty() ? std::string(GLOBAL_ID) : root);
        else if (group == "global") close = id == root || id == from || id == parent;
        else if (group == "annex") close = node != forest.end() && node->second.kind == cluster::SessionKind::Global; // a global talks with the annexes
        else close = id != from && ((n.parent == from) || (!parent.empty() && n.parent == parent));
        if (close) near.push_back(id);
    }
    if (all) return every;
    if (!others) return near;
    std::vector<std::string> rest;
    for (const std::string& id: every)
        if (std::find(near.begin(), near.end(), id) == near.end() && id != from) rest.push_back(id);
    return rest;
}

_cold std::string cluster::session_groups_note(cluster::Manager& manager, const std::string& from, const std::string& text)
{
    // "::sub-session" in a prompt: the sessions it means said in a hidden line (their ids and names), the agent never guesses them
    if (text.find("::") == std::string::npos) return "";
    const cluster::Forest forest = manager.forest();
    std::map<std::string, std::string> names;
    for (const cluster::Snapshot& s: manager.listLight(true))
        names[s.spec.id] = s.spec.name;
    std::string note;
    std::set<std::string> seen;
    for (std::size_t at = text.find("::"); at != std::string::npos; at = text.find("::", at + 2)) {
        if (at > 0 && (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == ':')) continue;
        std::size_t end = at + 2;
        if (end < text.size() && (text[end] == ':' || text[end] == '-')) ++end;
        while (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '-'))
            ++end;
        const std::string word = text.substr(at + 2, end - at - 2);
        const std::optional<std::vector<std::string>> ids = cluster::session_group(forest, from, word);
        if (!ids || !seen.insert(cluster::lower(word)).second) continue;
        std::string list;
        for (const std::string& id: *ids)
            list += (list.empty() ? "" : ", ") + id + (names.contains(id) ? " (" + names[id] + ")" : std::string());
        note += (note.empty() ? "" : "\n") + std::string("::") + word + " = " + (list.empty() ? std::string("no session") : list);
    }
    return note.empty() ? note : "<xcluster-groups>The groups of sessions named in this message (relative to this chat; ::-x: the others, :::x: all):\n" + note
        + "</xcluster-groups>";
}

_cold cluster::SessionNames cluster::session_names(cluster::Manager& manager)
{
    // ids first, then the current names, then the former ones: an id or a name of now never taken by an old name of another
    cluster::SessionNames names;
    std::vector<cluster::SessionSpec> specs;
    for (const cluster::Snapshot& s: manager.listLight(true))
        specs.push_back(s.spec);
    for (const cluster::SessionSpec& spec: manager.trash())
        specs.push_back(spec);
    for (const cluster::SessionSpec& spec: specs)
        names.try_emplace(cluster::lower(spec.id), spec.id, spec.name);
    for (const cluster::SessionSpec& spec: specs)
        if (!spec.name.empty()) names.try_emplace(cluster::lower(spec.name), spec.id, spec.name);
    for (const cluster::SessionSpec& spec: specs)
        for (const std::string& former: spec.formerNames)
            names.try_emplace(cluster::lower(former), spec.id, spec.name);
    return names;
}

_cold static bool session_id_(const std::string& text, const std::size_t at, const std::size_t end)
{
    // s<digits> alone: not in a word, a path, a version or a flag (s4, s4: s4, s4. but not s4x, a/s4, -s4, v1.s4, s4.txt, s4-b)
    if (end - at < 2 || end - at > 6 || text[at] != 's') return false;
    for (std::size_t i = at + 1; i < end; ++i)
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) return false;
    if (at > 0) {
        const unsigned char before = static_cast<unsigned char>(text[at - 1]);
        if (std::isalnum(before) || before >= 0x80 || std::string_view("_:./-\\@#$%=~").find(static_cast<char>(before)) != std::string_view::npos) return false;
    }
    if (end < text.size()) {
        const unsigned char after = static_cast<unsigned char>(text[end]);
        if (std::isalnum(after) || after >= 0x80 || after == '_' || after == '-' || after == '/' || after == '\\') return false;
        if ((after == '.' || after == ':') && end + 1 < text.size() && std::isalnum(static_cast<unsigned char>(text[end + 1]))) return false;
    }
    return true;
}

_cold std::string cluster::session_names_text(const std::string& text, const cluster::SessionNames& names)
{
    // a session written by its id (s4, ::s4) or by a name it had (::old-name): "::current-name (s4)", which the front-ends link; code
    // (`...`, ``` blocks) left as it is; "(s4)" left as it is (already beside its name)
    if (names.empty()) return text;
    std::string out;
    out.reserve(text.size() + 32);
    bool fenced = false;
    for (std::size_t start = 0; start <= text.size();) {
        const std::size_t stop = std::min(text.find('\n', start), text.size());
        const std::string line = text.substr(start, stop - start);
        if (cluster::trim(line).starts_with("```")) fenced = !fenced;
        if (fenced || cluster::trim(line).starts_with("```") || (line.find("::") == std::string::npos && line.find('s') == std::string::npos)) out += line;
        else {
            bool code = false;
            for (std::size_t i = 0; i < line.size();) {
                if (line[i] == '`') {
                    code = !code;
                    out += line[i++];
                    continue;
                }
                std::size_t from = i;
                const bool ref = !code && line.compare(i, 2, "::") == 0 && (i == 0 || !(std::isalnum(static_cast<unsigned char>(line[i - 1])) || line[i - 1] == ':'));
                if (ref) from = i + 2;
                std::size_t end = from;
                while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '-' || line[end] == '_' || line[end] == '.'
                    || static_cast<unsigned char>(line[end]) >= 0x80))
                    ++end;
                while (end > from && (line[end - 1] == '.' || line[end - 1] == '-'))
                    --end;
                if (code || end == from || (!ref && i > 0 && (std::isalnum(static_cast<unsigned char>(line[i - 1])) || static_cast<unsigned char>(line[i - 1]) >= 0x80))) {
                    out += line[i++];
                    continue;
                }
                const std::string word = line.substr(from, end - from);
                const bool id = session_id_(line, from, end);
                const auto found = (ref || id) ? names.find(cluster::lower(word)) : names.end();
                const bool inParens = !ref && from > 0 && line[from - 1] == '(' && end < line.size() && line[end] == ')';
                if (found == names.end() || inParens || (ref && !id && cluster::lower(word) == cluster::lower(found->second.second))) {
                    out += line.substr(i, end - i);
                    i = end;
                    continue;
                }
                const auto& [sid, name] = found->second;
                const std::string shown = name.empty() || cluster::lower(name) == cluster::lower(sid) ? sid : name;
                out += "::" + shown;
                if (shown != sid && line.compare(end, sid.size() + 3, " (" + sid + ")") != 0) out += " (" + sid + ")";
                i = end;
            }
        }
        out += stop < text.size() ? "\n" : "";
        start = stop + 1;
    }
    return out;
}

_cold std::optional<cluster::SessionCard> cluster::session_card(cluster::Manager& manager, const std::string& name)
{
    // the sessions without their entries (cheap), the closed ones only when no open one has that name
    const std::vector<cluster::Snapshot> sessions = manager.listLight(true);
    std::vector<std::pair<std::string, std::string>> open;
    for (const cluster::Snapshot& s: sessions)
        open.emplace_back(s.spec.id, s.spec.name);
    std::optional<std::pair<std::string, bool>> found = cluster::session_ref_pick(name, open, {});
    std::vector<cluster::SessionSpec> trash;
    if (!found) {
        trash = manager.trash();
        std::vector<std::pair<std::string, std::string>> closed;
        for (const cluster::SessionSpec& spec: trash)
            closed.emplace_back(spec.id, spec.name);
        found = cluster::session_ref_pick(name, {}, closed);
        const std::string wanted = cluster::lower(name);
        for (const cluster::Snapshot& snap: sessions) // a name it had before a rename: still it
            for (const std::string& former: snap.spec.formerNames)
                if (!found && cluster::lower(former) == wanted) found = std::make_pair(snap.spec.id, false);
        for (const cluster::SessionSpec& spec: trash)
            for (const std::string& former: spec.formerNames)
                if (!found && cluster::lower(former) == wanted) found = std::make_pair(spec.id, true);
    }
    if (!found) return std::nullopt;
    const std::function<cluster::SessionCard(const cluster::SessionSpec&)> card = [](const cluster::SessionSpec& spec) {
        cluster::SessionCard c;
        c.id = spec.id;
        c.name = spec.name;
        c.category = spec.category;
        c.tags = spec.tags;
        c.summary = spec.summary;
        c.active = std::max({spec.usedAt, spec.cachedAt, spec.created});
        c.cwd = spec.cwd;
        c.model = spec.model;
        c.turns = spec.turns;
        return c;
    };
    if (found->second) {
        for (const cluster::SessionSpec& spec: trash)
            if (spec.id == found->first) {
                cluster::SessionCard c = card(spec);
                c.closed = true;
                c.state = "closed";
                c.active = spec.deleted;
                return c;
            }
        return std::nullopt;
    }
    for (const cluster::Snapshot& s: sessions)
        if (s.spec.id == found->first) {
            cluster::SessionCard c = card(s.spec);
            c.state = cluster::state_name(s.state);
            if (!s.modelUsed.empty()) c.model = s.modelUsed;
            return c;
        }
    return std::nullopt;
}

_cold std::string cluster::session_card_text(const cluster::SessionCard& card)
{
    std::string text = card.name + " (" + card.id + ") · " + card.state + (card.active > 0 ? (card.closed ? " " : ", active ") + cluster::human_age(card.active) + " ago" : std::string());
    if (!card.category.empty() || !card.tags.empty()) {
        std::string labels = card.category;
        for (const std::string& tag: card.tags)
            labels += (labels.empty() ? "#" : " #") + tag;
        text += "\n" + labels;
    }
    if (!cluster::trim(card.summary).empty()) text += "\n" + cluster::one_line(card.summary, 300);
    text += "\n" + cluster::short_path(card.cwd) + (card.model.empty() ? std::string() : " · " + card.model) + " · " + std::to_string(card.turns) + " turn(s)";
    return text;
}

_cold cluster::Json cluster::session_card_json(const cluster::SessionCard& card)
{
    return {{"id", card.id}, {"name", card.name}, {"state", card.state}, {"closed", card.closed}, {"category", card.category}, {"tags", card.tags},
        {"summary", card.summary}, {"active", card.active}, {"cwd", cluster::short_path(card.cwd)}, {"model", card.model}, {"turns", card.turns},
        {"text", cluster::session_card_text(card)}};
}

_cold cluster::Json cluster::session_cards_json(cluster::Manager& manager, const std::vector<std::string>& texts)
{
    cluster::Json cards = cluster::Json::object();
    std::set<std::string> seen;
    for (const std::string& text: texts)
        for (const cluster::SessionRef& ref: cluster::session_refs(text)) {
            const std::string key = cluster::lower(ref.name);
            if (!seen.insert(key).second) continue;
            if (const std::optional<cluster::SessionCard> card = cluster::session_card(manager, ref.name)) cards[key] = cluster::session_card_json(*card);
        }
    return cards;
}

_cold std::vector<cluster::PromptMark> cluster::prompt_marks(const std::string& text, const std::set<std::string>& known)
{
    // @path and ::name after a space / a line start; /word: coloured when it exists, flagged when it is the first word of the prompt and unknown
    // (elsewhere an unknown /word may be a path: left alone); #label / $category that exists ("#" / "$" + it in known); `code` on one line
    // (its backticks in, nothing else marked inside it; ``` fences left alone)
    std::vector<cluster::PromptMark> marks;
    for (std::size_t at = text.find('`'); at != std::string::npos;) {
        const std::size_t open = std::min(text.find_first_not_of('`', at), text.size());
        const std::size_t ticks = open - at;
        std::size_t close = std::string::npos;
        for (std::size_t c = text.find('`', open); c != std::string::npos && ticks < 3;) { // the next run of as many backticks
            const std::size_t after = std::min(text.find_first_not_of('`', c), text.size());
            if (after - c == ticks) {
                close = c;
                break;
            }
            c = text.find('`', after);
        }
        const std::size_t line = text.find('\n', open);
        if (close == std::string::npos || close == open || (line != std::string::npos && line < close)) {
            at = text.find('`', open);
            continue;
        }
        marks.push_back({at, close + ticks, cluster::MarkKind::Code});
        at = text.find('`', close + ticks);
    }
    const std::size_t codes = marks.size();
    const std::function<const cluster::PromptMark*(std::size_t)> inCode = [&marks, codes](const std::size_t at) -> const cluster::PromptMark* {
        for (std::size_t i = 0; i < codes; ++i)
            if (marks[i].start <= at && at < marks[i].end) return &marks[i];
        return nullptr;
    };
    const std::function<bool(const unsigned char)> labelChar = [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80;};
    const std::size_t first = text.find_first_not_of(" \n");
    for (std::size_t at = 0; at < text.size();) {
        if (const cluster::PromptMark* code = inCode(at)) {
            at = code->end;
            continue;
        }
        if (at != 0 && text[at - 1] != ' ' && text[at - 1] != '\n') {
            ++at;
            continue;
        }
        std::size_t end = std::min(text.find_first_of(" \n", at), text.size());
        if (text[at] == '@') // a path: "\ " is a space of its name (Rail\ Empire/), the mark goes on
            while (end < text.size() && text[end] == ' ' && text[end - 1] == '\\')
                end = std::min(text.find_first_of(" \n", end + 1), text.size());
        for (std::size_t i = 0; i < codes; ++i) // a word runs into a `code`: cut there
            if (marks[i].start > at && marks[i].start < end) end = marks[i].start;
        if (text[at] == '@') marks.push_back({at, end, cluster::MarkKind::File});
        else if (text.compare(at, 2, "::") == 0) { // its punctuation after left out, as its link in the transcript
            // its " (s12)" after it in the same mark (cluster::session_refs): a few bytes past the word
            const std::vector<cluster::SessionRef> refs = cluster::session_refs(text.substr(at, std::min(text.size(), end + 12) - at));
            if (!refs.empty() && refs.front().start == 0) marks.push_back({at, at + refs.front().end, cluster::MarkKind::Session});
        } else if (text[at] == '/' && end - at > 1) {
            const std::string word = cluster::slash_untag(text.substr(at + 1, end - at - 1)); // its hidden id (several of that name) left out
            if (known.contains(word)) marks.push_back({at, end, cluster::MarkKind::Slash});
            else if (at == first && word.find('/') == std::string::npos) marks.push_back({at, end, cluster::MarkKind::Unknown});
        } else if (text[at] == '#' && end - at > 1) { // its punctuation after left out ("#bug," "#bug.")
            std::size_t stop = at + 1;
            while (stop < end && labelChar(static_cast<unsigned char>(text[stop])))
                ++stop;
            while (stop > at + 1 && text[stop - 1] == '.')
                --stop;
            if (stop > at + 1 && known.contains("#" + cluster::lower(text.substr(at + 1, stop - at - 1)))) marks.push_back({at, stop, cluster::MarkKind::Tag});
        } else if (text[at] == '$' && !text.starts_with("!")) { // a session category, coloured like a tag
            const std::size_t stop = cluster::category_word(text, at);
            if (stop > at && stop <= end && known.contains("$" + cluster::lower(text.substr(at + 1, stop - at - 1)))) marks.push_back({at, stop, cluster::MarkKind::Tag});
        }
        at = std::max(end, at + 1);
    }
    std::sort(marks.begin(), marks.end(), [](const cluster::PromptMark& a, const cluster::PromptMark& b) {return a.start < b.start;});
    return marks;
}

_cold std::vector<std::uint8_t> cluster::answer_marks(const std::string& text, const std::set<std::string>& known)
{
    // the answers of a question in the transcript ("question" = "answer (note: ...)".): their tokens marked like a prompt sent, the quotes taken
    // as spaces (the same bytes: the marks stay in place)
    std::string spaced = text;
    std::replace(spaced.begin(), spaced.end(), '"', ' ');
    return cluster::sent_marks(spaced, "", known);
}

_cold static std::vector<std::pair<std::size_t, std::size_t>> paste_ranges_(const std::string& pastes, const std::size_t size)
{
    // the bytes pasted of a prompt sent, as its session keeps them ("paste:a-b,c-d"), inside its text
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    if (!pastes.starts_with("paste:")) return ranges;
    for (const std::string& range: cluster::split(pastes.substr(6), ',')) {
        const std::size_t dash = range.find('-');
        if (dash == std::string::npos) continue;
        try {
            const std::size_t from = std::stoul(range.substr(0, dash));
            const std::size_t to = std::min<std::size_t>(std::stoul(range.substr(dash + 1)), size);
            if (from < to) ranges.emplace_back(from, to);
        } catch (const std::exception&) {} // a range of another shape: none
    }
    return ranges;
}

_cold std::vector<std::uint8_t> cluster::sent_marks(const std::string& text, const std::string& pastes, const std::set<std::string>& known)
{
    // a prompt sent, a mark per byte: 2 what was pasted (its ranges kept by the session: "paste:a-b,c-d"), 1 a token - a /skill or /command
    // that exists, an @file, a ::session, a #label, a `code`, an [Image ...] / [Pasted text ...]
    std::vector<std::uint8_t> marks(text.size(), 0);
    for (const auto &[from, to]: paste_ranges_(pastes, text.size()))
        for (std::size_t i = from; i < to; ++i)
            marks[i] = 2;
    for (const cluster::PromptMark& mark: cluster::prompt_marks(text, known)) {
        if (mark.kind == cluster::MarkKind::Unknown) continue;
        for (std::size_t i = mark.start; i < mark.end && i < text.size(); ++i)
            marks[i] = 1;
    }
    for (const std::string open: {"[Image", "[Pasted text"}) {
        for (std::size_t at = text.find(open); at != std::string::npos; at = text.find(open, at + 1)) {
            const std::size_t close = text.find(']', at);
            if (close == std::string::npos || text.find('\n', at) < close) continue;
            for (std::size_t i = at; i <= close; ++i)
                marks[i] = 1;
        }
    }
    return marks;
}

_cold cluster::SentShown cluster::sent_shown(const std::string& text, const std::string& pastes, const std::set<std::string>& known, const int pasteLines,
    const int pasteChars)
{
    // the prompt as it was written: each [Image: path] the session put for a picture is its [Image #N] again (one number a file, in the
    // order of the text), a paste longer than the prompt keeps inline its [Pasted text #N +L lines] (its bytes kept by the session), the rest as sent
    const std::vector<std::uint8_t> marks = cluster::sent_marks(text, pastes, known);
    std::vector<cluster::SentPart> found; // in the text sent
    for (const auto &[from, to]: paste_ranges_(pastes, text.size())) {
        const std::size_t size = to - from;
        const std::size_t lines = static_cast<std::size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(from), text.begin() + static_cast<std::ptrdiff_t>(to), '\n')) + 1;
        const bool lineLimit = pasteLines > 0 && lines > static_cast<std::size_t>(pasteLines);
        const bool charLimit = (pasteChars > 0 && size > static_cast<std::size_t>(pasteChars)) || size > 1024U * 1024U;
        if (lineLimit || charLimit) found.push_back({from, to, lines > 1 ? " +" + std::to_string(lines) + " lines]" : " " + std::to_string(size) + " chars]", "", text.substr(from, size)});
    }
    const std::function<bool(std::size_t)> inside = [&found](const std::size_t at) {
        return std::any_of(found.begin(), found.end(), [at](const cluster::SentPart& p) {return !p.text.empty() && at >= p.start && at < p.end;});
    };
    for (std::size_t at = text.find("[Image: /"); at != std::string::npos; at = text.find("[Image: /", at + 1)) {
        const std::size_t close = text.find(']', at);
        if (close == std::string::npos || text.find('\n', at) < close || inside(at)) continue;
        found.push_back({at, close + 1, "", text.substr(at + 8, close - at - 8), ""});
    }
    std::sort(found.begin(), found.end(), [](const cluster::SentPart& a, const cluster::SentPart& b) {return a.start < b.start;});
    cluster::SentShown out;
    std::vector<std::string> pictures; // a number a file
    int pasted = 0;
    std::size_t at = 0;
    for (cluster::SentPart part: found) {
        if (part.start < at) continue; // inside the one before
        out.text += text.substr(at, part.start - at);
        out.marks.insert(out.marks.end(), marks.begin() + static_cast<std::ptrdiff_t>(at), marks.begin() + static_cast<std::ptrdiff_t>(part.start));
        if (part.path.empty()) {
            part.label = "[Pasted text #" + std::to_string(++pasted) + part.label;
        } else {
            std::vector<std::string>::const_iterator it = std::find(pictures.begin(), pictures.end(), part.path);
            if (it == pictures.end()) it = pictures.insert(pictures.end(), part.path);
            part.label = "[Image #" + std::to_string(it - pictures.begin() + 1) + "]";
        }
        at = part.end;
        part.start = out.text.size();
        out.text += part.label;
        part.end = out.text.size();
        out.marks.insert(out.marks.end(), part.label.size(), 1);
        out.parts.push_back(std::move(part));
    }
    out.text += text.substr(std::min(at, text.size()));
    out.marks.insert(out.marks.end(), marks.begin() + static_cast<std::ptrdiff_t>(std::min(at, marks.size())), marks.end());
    if (out.text.starts_with("[voice] ")) { // the mark is for the agent
        out.text.erase(0, 8);
        out.marks.erase(out.marks.begin(), out.marks.begin() + 8);
        for (cluster::SentPart& part: out.parts) {
            part.start = part.start >= 8 ? part.start - 8 : 0;
            part.end = part.end >= 8 ? part.end - 8 : 0;
        }
    }
    return out;
}

_cold static std::vector<std::filesystem::path> recent_pictures_(void)
{
    // the newest pictures of the folder of the pictures of the user (XDG_PICTURES_DIR, ~/Pictures, ~/Images) and of its folders of
    // screenshots (never its other folders: private ones), read again after 10 s at most
    static std::mutex mutex;
    static std::int64_t readAt = 0;
    static std::vector<std::filesystem::path> kept;
    std::lock_guard<std::mutex> lock(mutex);
    if (cluster::now() - readAt < 10) return kept;
    readAt = cluster::now();
    std::vector<std::filesystem::path> roots;
    std::ifstream dirs(cluster::expand_home("~/.config/user-dirs.dirs"));
    for (std::string line; std::getline(dirs, line);) {
        if (!line.starts_with("XDG_PICTURES_DIR=")) continue;
        std::string value = line.substr(17);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (value.starts_with("$HOME/")) roots.push_back(cluster::expand_home("~") / value.substr(6));
        else roots.emplace_back(value);
    }
    for (const char* name: {"~/Pictures", "~/Images"})
        roots.push_back(cluster::expand_home(name));
    static const std::set<std::string> extensions = {".png", ".jpg", ".jpeg", ".gif", ".webp"};
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::set<std::filesystem::path> seen;
    const std::function<bool(const std::string&)> shots = [](const std::string& name) {
        const std::string low = cluster::lower(name);
        return low.find("screenshot") != std::string::npos || low.find("capture") != std::string::npos || low.find("screen") != std::string::npos;
    };
    const std::function<void(const std::filesystem::path&, const int)> scan = [&](const std::filesystem::path& dir, const int depth) {
        std::error_code error;
        if (!seen.insert(dir.lexically_normal()).second) return;
        std::size_t looked = 0; // a folder of thousands of files: its first 3000 entries
        for (std::filesystem::directory_iterator it(dir, error), end; !error && it != end && looked < 3000; it.increment(error), ++looked) {
            std::error_code type;
            if (it->is_directory(type) && depth == 0 && shots(it->path().filename().string())) scan(it->path(), 1);
            else if (it->is_regular_file(type) && extensions.contains(cluster::lower(it->path().extension().string())))
                found.emplace_back(it->last_write_time(type), it->path());
        }
    };
    for (const std::filesystem::path& root: roots)
        scan(root, 0);
    std::sort(found.begin(), found.end(), [](const std::pair<std::filesystem::file_time_type, std::filesystem::path>& a, const std::pair<std::filesystem::file_time_type, std::filesystem::path>& b) {return a.first > b.first;});
    kept.clear();
    for (std::size_t i = 0; i < found.size() && i < 8; ++i)
        kept.push_back(found[i].second);
    return kept;
}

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
        if (manager.replica()) { // a replica: completed by its core
            try {
                for (const cluster::Json& c: manager.call({{"cmd", "complete"}, {"session", session()}, {"kind", static_cast<int>(kind)}, {"query", query}}))
                    items.push_back({c.value("value", std::string()), c.value("label", std::string()), c.value("description", std::string()), c.value("directory", false), c.value("source", std::string()), c.value("cost", std::string())});
            } catch (const utils::exception::IException&) {}
            return items;
        }
        const std::optional<cluster::Snapshot> snap = manager.snapshot(session());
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
                    for (const std::filesystem::path& path: recent_pictures_())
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

_cold static std::string cell_(const std::string& text)
{
    // a cell of a markdown table of a popup: one line, its | kept as text
    std::string out;
    for (const char c: cluster::one_line(text, 400))
        out += c == '|' ? std::string("\\|") : std::string(1, c);
    return out;
}

_cold static std::string row_(const std::vector<std::string>& cells)
{
    std::string out = "|";
    for (const std::string& c: cells)
        out += " " + cell_(c) + " |";
    return out;
}

_cold static std::string agent_line_(const cluster::SubAgent& a, const std::string& where = "")
{
    // an agent or a shell a session made itself, a row of | id | kind | state | time | what |: the id /kill takes, in the background or in its turn
    const std::int64_t seconds = a.started > 0 ? std::max<std::int64_t>(0, ((a.ended > 0 ? a.ended : cluster::now_ms()) - a.started) / 1000) : 0;
    return row_({a.taskId.empty() ? std::string("-") : a.taskId, std::string(a.kind == "shell" ? "shell" : "agent") + " · " + (a.background ? "background" : "foreground"),
        a.stopping ? std::string("stopping") : a.status, std::to_string(seconds) + " s", cluster::one_line(a.description.empty() ? a.type : a.description, 70) + where});
}

_cold static std::string jobs_text_(cluster::Manager& manager)
{
    // everything that runs without a prompt: the !commands (b1...), the heavy jobs of the orchestrator (j1...), the tasks (t1...), the agents and
    // shells the sessions made themselves (their task id), the sessions working; each with the id /kill takes
    std::string out;
    int count = 0;
    const cluster::Json shells = manager.shells();
    for (const cluster::Json& j: shells) {
        if (!j.value("running", false)) continue;
        ++count;
        out += "\n" + row_({j.value("id", std::string()), "!command", "running", std::to_string(j.value("seconds", std::int64_t{0})) + " s", cluster::one_line(j.value("command", std::string()), 70)});
    }
    const cluster::Json heavy = manager.jobsState();
    if (heavy.is_object() && heavy.contains("jobs") && heavy["jobs"].is_array())
        for (const cluster::Json& j: heavy["jobs"]) {
            const std::string state = j.value("state", std::string());
            if (state == "done" || state == "failed" || state == "killed" || state == "cancelled") continue;
            ++count;
            out += "\n" + row_({j.value("id", std::string()), "heavy job", state, "", cluster::one_line(j.value("command", std::string()), 70)
                + (j.value("session", std::string()).empty() ? "" : "  (" + j.value("session", std::string()) + ")")});
        }
    for (const cluster::Task& t: manager.tasks()) {
        if (t.status != "running" && t.status != "queued") continue;
        ++count;
        out += "\n" + row_({t.id, "task", t.status + (t.session.empty() ? "" : " in " + t.session), "", cluster::one_line(t.prompt, 70)});
    }
    const std::vector<cluster::Snapshot> sessions = manager.listLight(true);
    for (const cluster::Snapshot& s: sessions)
        for (const cluster::SubAgent& a: s.agents)
            if (a.status == "running") {
                ++count;
                out += "\n" + agent_line_(a, "  (" + (s.spec.global ? std::string("global") : s.spec.name) + ")");
            }
    for (const cluster::Snapshot& s: sessions)
        if (s.state == cluster::State::Working) {
            ++count;
            out += "\n" + row_({s.spec.id, "session", "working", "", s.spec.name + " (Ctrl+C in it, its prompt empty, stops the turn)"});
        }
    if (count == 0) return "# Background jobs\n\nno !command, heavy job, task, agent or working session runs";
    return "# Background jobs (" + std::to_string(count) + ")\n\n| id | kind | state | time | what |\n|---|---|---|---|---|" + out
        + "\n\n> /kill <id> stops one (b1 a !command, j1 a heavy job, t1 a task, the id of an agent or a shell), /kill all the !commands";
}

_cold static std::string jobs_kill_(cluster::Manager& manager, const std::string& which)
{
    if (!which.empty() && which != "all")
        for (const cluster::Snapshot& s: manager.listLight(true))
            for (const cluster::SubAgent& a: s.agents)
                if (a.taskId == which && a.status == "running") {
                    manager.stopAgent(s.spec.id, which);
                    return std::string(a.kind == "shell" ? "shell " : "agent ") + which + " of " + (s.spec.global ? std::string("the global session") : s.spec.name) + " stopping: its session goes on";
                }
    if (which.empty() || which == "all" || (which.size() > 1 && which[0] == 'b' && std::all_of(which.begin() + 1, which.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})))
        return manager.shellKill(which.empty() ? std::string("all") : which);
    if (which.size() > 1 && which[0] == 't' && std::all_of(which.begin() + 1, which.end(), [](const unsigned char c) {return std::isdigit(c) != 0;})) {
        manager.cancelTask(which);
        return "task " + which + " cancelled";
    }
    if (which.size() > 1 && which[0] == 'j') {
        (void)manager.jobsCommand("job_kill", {{"id", which}});
        return "job " + which + " killed";
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no job '" + which + "' (b1 a !command, j1 a heavy job, t1 a task, the id of a running agent or shell: /jobs)");
}

_cold static std::string session_info_(cluster::Manager& manager, const std::string& id)
{
    // everything about a session: how it runs (agent, model, thinking, api | auth), where, its conversation, what it used and what limits it
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
    const cluster::SessionSpec& spec = snap->spec;
    const cluster::Metrics& m = snap->metrics;
    const std::string provider = spec.backend.substr(0, spec.backend.find('/'));
    const std::string auth = manager.authKind(spec.backend);
    const std::string model = snap->modelUsed.empty() ? spec.model : snap->modelUsed;
    // a title, its summary, then a table of name | value (each interface boxes it)
    std::string text = "# " + spec.name + " (" + spec.id + ") · " + cluster::state_name(snap->state);
    if (!spec.summary.empty()) text += "\n\n" + spec.summary;
    const std::function<void(const std::string&, const std::string&)> put = [&text](const std::string& name, const std::string& value) {text += "\n" + row_({name, value});};
    text += "\n";
    put("category", spec.category.empty() ? std::string("none (/category <word>)") : spec.category);
    put("tags", spec.tags.empty() ? std::string("none (/tags a b c)") : "#" + cluster::join_labels(spec.tags));
    if (spec.pin.is_object()) put("pinned", spec.pin.value("id", std::string()) + " · " + spec.pin.value("title", std::string()) + " (" + spec.pin.value("by", std::string("user")) + ")");
    put("agent", provider + " · " + (auth == "api" ? "API key (billed per token)" : auth == "auth" ? "login (a subscription)" : "local (no cost)"));
    put("model", (model.empty() ? std::string("the default of the agent") : model) + (spec.model.empty() || spec.model == model ? "" : "  (asked: " + spec.model + ")"));
    put("thinking", spec.effort.empty() ? std::string("default (the one of the agent)") : spec.effort);
    put("mode", spec.mode + " in its folder · extern " + (spec.modeExtern.empty() ? manager.config().externMode + " (setting)" : spec.modeExtern) + " (/mode-extern)");
    put("folder", cluster::short_path(spec.cwd));
    put("conversation", (spec.claudeId.empty() ? std::string("not started") : spec.claudeId) + " · " + std::to_string(cluster::live_turns(m)) + " turn(s)");
    put("tokens", manager.tokensLabel(*snap, false) + " (last turn " + cluster::human_tokens(m.last.total()) + ", cache read " + cluster::human_tokens(cluster::live_total(m).cacheRead)
        + ", thinking " + cluster::human_tokens(cluster::live_total(m).thinking) + ")");
    if (snap->context.at != 0) put("context at most", cluster::context_text(cluster::context_cap(manager.config(), spec)));
    put("context", cluster::human_tokens(m.contextUsed) + " / " + (m.contextWindow > 0 ? cluster::human_tokens(m.contextWindow) : std::string("window not available"))
        + (m.contextWindow > 0 ? " (" + std::to_string(100 * m.contextUsed / m.contextWindow) + "%)" : std::string()));
    const cluster::Config& config = manager.config();
    put("cost", (m.costKnown ? cost_now_(config, *snap) + " (last turn " + cluster::human_cost(m.lastCost) + ")" : std::string("local / unknown"))
        + (config.budget > 0 ? "  · budget " + cluster::human_cost(config.budget) : std::string()));
    const cluster::Json accounts = manager.accountsJson();
    const cluster::Json spent = accounts.is_object() ? accounts.value("spent", cluster::Json::object()) : cluster::Json::object();
    std::string limits;
    for (const auto &[window, limit]: {std::pair<std::string, double>{"day", config.limits.dailyUsd}, {"week", config.limits.weeklyUsd}, {"month", config.limits.monthlyUsd}})
        if (limit > 0) limits += (limits.empty() ? "" : " · ") + window + " " + cluster::human_cost(spent.value(window, 0.0)) + " / " + cluster::human_cost(limit);
    if (!limits.empty()) put("limits", limits + " (" + config.limits.scope + ")");
    const cluster::UsageReport usage = manager.usage(provider == "claude" ? "anthropic" : provider);
    for (const cluster::UsageWindow& w: usage.windows)
        if (w.used >= 0) put("account", w.name + " window " + account_share_(manager, usage.vendor, w) + (w.reset > 0 ? " (reset in " + cluster::took((w.reset - cluster::now()) * 1000) + ")" : ""));
    if (snap->queued > 0) put("queued", std::to_string(snap->queued) + " prompt(s)");
    if (!snap->permissions.empty()) put("waiting", std::to_string(snap->permissions.size()) + " permission(s)");
    if (!snap->remoteUrl.empty()) put("remote", snap->remoteUrl);
    return text;
}

_cold static std::optional<cluster::ActionResult> run_slash_(cluster::Manager& manager, const std::string& session, const std::string& line)
{
    // A local /command runs here; any other /command (skill, command of the agent) is sent as the prompt; !<command> and
    // :<command>: the modes of the prompt
    const bool mode = line.starts_with("!") || (line.starts_with(":") && !line.starts_with("::"));
    if (!line.starts_with("/") && !mode) return std::nullopt;
    if (manager.replica()) { // a replica: run by its core
        const cluster::Json r = manager.call({{"cmd", "slash"}, {"session", session}, {"text", line}, {"ui", true}});
        if (!r.value("local", false)) return std::nullopt;
        return cluster::ActionResult{r.value("message", std::string()), r.value("error", false), r.value("focus", std::string()), r.value("ui", std::string()),
            r.value("fill", std::string())};
    }
    if (mode) return cluster::run_prompt_mode(manager, session, line);
    const std::size_t space = line.find(' ');
    const std::string name = line.substr(1, space == std::string::npos ? std::string::npos : space - 1);
    if (name == "compact" && cluster::failure_popups()) { // typed in an interface: a costly one asks first (Cancel / Compact now), a cheap one goes
        const std::string cost = manager.compactAsk(session, line);
        if (cost.empty()) return std::nullopt;
        return cluster::ActionResult{cost + ": compact now?", false, "", "pick:compact:" + manager.resolve(session), ""};
    }
    const std::string arg = space == std::string::npos ? "" : cluster::unescape_path(cluster::trim(line.substr(space + 1)));
    const std::vector<std::pair<std::string, std::string>>& local = cluster::slash_commands();
    const std::string bare = name.ends_with("!") ? name.substr(0, name.size() - 1) : name; // /delete!: forced
    if (std::none_of(local.begin(), local.end(), [&](const std::pair<std::string, std::string>& c) {return c.first == bare;})) return std::nullopt;

    cluster::ActionResult result;
    try {
        if (name == "cd") {
            manager.cd(session, arg);
            result.message = "moved to " + cluster::short_path(arg);
        } else if (name == "pwd") {
            // where it runs: shown in the status line, never a prompt (the context untouched)
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no such session");
            result.message = cluster::expand_home(snap->spec.cwd).string() + " · " + cluster::host_name() + (snap->pid > 0 ? " · pid " + std::to_string(snap->pid) : "");
        } else if (name == "now") {
            manager.sendNext(session);
            result.message = "the next queued prompt sent now";
        } else if (name == "tasks") {
            result.focus = TASKS_ID;
        } else if (name == "delete" || name == "delete!") {
            if (session == GLOBAL_ID) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session can't be deleted");
            if (name == "delete") {
                result.ui = "pick:delete:" + manager.resolve(session); // yes / no
            } else {
                const std::string id = manager.resolve(session);
                manager.close(id);
                manager.purge(id);
                result.message = "deleted for good";
                result.focus = GLOBAL_ID;
            }
        } else if (name == "new") {
            const cluster::SpawnRequest request = cluster::new_session_request(manager, arg);
            result.focus = manager.spawn(request);
            result.message = "session " + result.focus + " started" + (request.scratch ? " (a scratch folder of its own)" : "");
        } else if (name == "mode" && cluster::trim(arg).empty()) {
            result.ui = "pick:mode:"; // its choices to pick from (like Claude Code)
        } else if (name == "mode" || name == "mode-local") {
            manager.setMode(session, arg);
        } else if (name == "mode-extern") {
            manager.setModeExtern(session, cluster::trim(arg));
        } else if (name == "continue" || name == "retry") {
            result.message = manager.resume(session);
        } else if (name == "rename") {
            manager.rename(session, arg);
        } else if (name == "describe") {
            manager.describe(session, arg);
            result.message = cluster::trim(arg).empty() ? "its description written again" : "described";
        } else if (name == "category") {
            manager.label(session, cluster::trim(arg), std::nullopt);
            result.message = cluster::trim(arg).empty() ? "category removed" : "category set";
        } else if (name == "tags") {
            // +a / -a: one added / removed; else the words replace them
            std::vector<std::string> add, remove;
            for (const std::string& word: cluster::split(arg, ' ')) {
                if (word.starts_with("+")) add.push_back(word.substr(1));
                else if (word.starts_with("-") && word.size() > 1) remove.push_back(word.substr(1));
            }
            const bool change = !add.empty() || !remove.empty();
            manager.label(session, std::nullopt, change ? std::nullopt : std::optional<std::vector<std::string>>(cluster::split_tags(arg)), add, remove);
            result.message = "tags: " + (cluster::split_tags(arg).empty() && !change ? std::string("removed") : "set");
        } else if (name == "clear") {
            manager.clear(session);
            result.message = "new conversation";
        } else if (name == "model") {
            if (arg.empty()) {
                // its choices to pick from (like Claude Code); none known: told
                const cluster::ModelInfo info = cluster::model_info(manager, session);
                if (!info.models.empty()) result.ui = "pick:model:";
                else result.message = "model: " + (info.model.empty() ? std::string("default of the provider") : info.model) + " (/model <name> to change)";
            } else if (const std::pair<std::int64_t, int> reload = cluster::model_reload(manager, arg, "here", session); reload.first > 0) { // its context loaded: asked first (Cancel the default)
                manager.setUi("apply", "model:" + arg);
                manager.setUi("model_warn", "here");
                result.message = model_warn_text_(arg, reload);
                result.ui = "pick:model_warn:" + manager.resolve(session);
            } else {
                manager.setModel(session, arg);
                result.message = "model " + arg + " (same conversation)";
            }
        } else if (name == "effort") {
            if (arg.empty()) {
                const cluster::ModelInfo info = cluster::model_info(manager, session);
                std::string levels = "default";
                for (const std::string& level: info.efforts)
                    levels += ", " + level;
                if (info.efforts.empty()) result.message = "no effort level for the " + info.driver + " driver";
                else result.ui = "pick:effort:"; // its choices to pick from
            } else {
                manager.setEffort(session, arg);
                result.message = "effort " + arg + " (same conversation)";
            }
        } else if (name == "context") {
            // a size: its own context at most; else the popup (all, a session)
            const std::string text = cluster::lower(cluster::trim(arg));
            if (text == "default" || text == "auto" || (cluster::Config::contextWindow(text) && !text.empty())) result.message = manager.setContext(session, text);
            else {
                result.message = context_text_(manager, session, arg);
                result.ui = "message";
            }
        } else if (name == "cost") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
            const cluster::Metrics& m = snap->metrics;
            result.message = "cost " + (m.costKnown ? cost_now_(manager.config(), *snap) + " (last turn " + cluster::human_cost(m.lastCost) + ")" : std::string("local / unknown"))
                + " · tokens " + manager.tokensLabel(*snap, false) + " in " + std::to_string(cluster::live_turns(m)) + " turn(s)";
        } else if (name == "stats") {
            result.message = "statistics: session " + cluster::stats_open(manager, true);
        } else if (name == "tokens") {
            result.message = tokens_text_(manager, arg);
            result.ui = "message";
        } else if (name == "jobs") {
            result.message = jobs_text_(manager);
            result.ui = "message";
        } else if (name == "shells") {
            const cluster::Json jobs = manager.shells();
            result.message = "# Shells";
            if (jobs.empty()) result.message += "\n\nno !command yet: the ones that last more than a few seconds run here in the background (!tail -f log, !npm run dev...)";
            else result.message += "\n\n| id | state | time | command | last line |\n|---|---|---|---|---|";
            for (const cluster::Json& j: jobs)
                result.message += "\n" + row_({j.value("id", std::string()), j.value("running", false) ? "running" : j.value("killed", false) ? "stopped" : "exit " + std::to_string(j.value("code", -1)),
                    std::to_string(j.value("seconds", std::int64_t{0})) + " s", cluster::one_line(j.value("command", std::string()), 70), cluster::one_line(j.value("tail", std::string()), 80)});
            result.message += jobs.empty() ? "" : "\n\n> /kill <id|all> stops one";
            // what the session made itself, in the background or in its turn
            std::string own;
            if (const std::optional<cluster::Snapshot> snap = manager.snapshot(session); snap)
                for (const cluster::SubAgent& a: snap->agents)
                    own += "\n" + agent_line_(a);
            if (!own.empty()) result.message += "\n\n## Agents and shells of this session\n\n| id | kind | state | time | what |\n|---|---|---|---|---|" + own
                + "\n\n> F7 / Alt+B opens them; /kill <id> stops a running one";
            result.ui = "message";
        } else if (name == "kill") {
            result.message = jobs_kill_(manager, arg);
        } else if (name == "info" || name == "status") {
            result.message = session_info_(manager, session);
            result.ui = "message";
        } else if (name == "usage") {
            // shown here (a popup), never asked to the agent: nothing in its conversation, nothing spent
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
            const cluster::Metrics& m = snap->metrics;
            const std::string vendor = snap->spec.backend.substr(0, snap->spec.backend.find('/'));
            {
                const cluster::UsageReport u = manager.usage(vendor == "claude" ? "anthropic" : vendor);
                const std::string count = u.source.starts_with("the transcripts") ? " answer(s)" : " turn(s)";
                const std::function<std::string(const cluster::UsageSum&)> sum = [&count](const cluster::UsageSum& s) {
                    return cluster::human_tokens(s.tokens) + " tokens, " + std::to_string(s.turns) + count + (s.costKnown || s.cost > 0 ? ", " + cluster::human_cost(s.cost) : "");
                };
                // a title, each window of the account with its gauge, then a table of the scopes (each interface boxes it)
                const std::function<std::string(const double)> gauge = [](const double used) {return gauge_(used, 20);};
                result.message = "# Usage (" + u.vendor + ")" + (u.windows.empty() && u.limit5h < 0 && u.limit7d < 0 ? "" : "\n");
                for (const cluster::UsageWindow& w: u.windows)
                    result.message += "\n" + w.name + ": " + (w.used < 0 ? std::string("?") : gauge(manager.usedNow(u.vendor, w.name).value_or(w.used)) + (manager.usedNow(u.vendor, w.name) ? " ~" : ""))
                        + (cluster::left_time(w.reset).empty() ? "" : " · reset in " + cluster::left_time(w.reset)) + (w.locked.empty() ? "" : " · " + w.locked);
                if (u.windows.empty() && u.limit5h >= 0) result.message += "\n5h: " + gauge(u.limit5h) + (cluster::left_time(u.reset5h).empty() ? "" : " · reset in " + cluster::left_time(u.reset5h));
                if (u.windows.empty() && u.limit7d >= 0) result.message += "\n7d: " + gauge(u.limit7d) + (cluster::left_time(u.reset7d).empty() ? "" : " · reset in " + cluster::left_time(u.reset7d));
                if (u.windows.empty() && u.limit5h < 0 && u.limit7d < 0 && u.vendor != "anthropic")
                    result.message += "\nsubscription and limits: not available from " + (u.vendor.empty() ? std::string("this provider") : u.vendor);
                // the pace of the last minutes and when a limit runs out at it (A.d)
                if (const std::string burn = cluster::burn_text(manager.burn(), false); !burn.empty())
                    result.message += "\nburn (last " + std::to_string(manager.config().burnMinutes) + " min): " + burn;
                // by scope: its tokens, the ones the limits count, its cost, its share of each window of the account
                const cluster::Json scopes = manager.usageScopes(u.vendor, session);
                const cluster::Json rows = scopes.value("rows", cluster::Json::array());
                if (rows.empty()) {
                    result.message += "\n\ntoday: " + sum(u.today) + "\n7 days: " + sum(u.week) + "\nthis session: " + cluster::human_tokens(cluster::live_total(m).total()) + " tokens, "
                        + std::to_string(cluster::live_turns(m)) + " turn(s)" + (m.costKnown ? ", " + cost_now_(manager.config(), *snap) : "");
                } else {
                    const cluster::Json windows = scopes.value("windows", cluster::Json::array());
                    std::vector<std::string> head = {"scope", "tokens (no cache read)", "counted", "cost"};
                    for (const cluster::Json& w: windows)
                        head.push_back(w.get<std::string>());
                    std::string rule = "|"; // under the header: |---|---|... (one per column)
                    for (std::size_t c = 0; c < head.size(); ++c)
                        rule += "---|";
                    result.message += "\n\n" + row_(head) + "\n" + rule;
                    for (const cluster::Json& row: rows) {
                        const cluster::Json cost = row.value("cost_usd", cluster::Json());
                        // what each scope is: the session asking (its name), this run (since when), this instance (its ● line below)
                        std::string scope = row.value("scope", std::string());
                        const std::int64_t since = row.value("since", std::int64_t{0});
                        if (scope == "this session") scope += " (" + cluster::one_line(snap->spec.name, 24) + ")";
                        else if (row.value("account_all_apps", false)) // the account counts the chats and Cowork too: its Claude Code part beside
                            scope += " (account, all apps" + (row.contains("claude_code_percent") ? " · Claude Code " + cluster::one_line(row["claude_code_percent"].dump(), 8) + "%" : std::string())
                                + ")";
                        else if (since > 0) scope += cluster::now() - since < 86400 ? " (since " + cluster::clock_time(since) + ")" : " (up " + cluster::human_age(since) + ")";
                        std::vector<std::string> cells = {scope, cluster::human_tokens(row.value("tokens", std::int64_t{0})),
                            cluster::human_tokens(row.value("counted", std::int64_t{0})), cost.is_number() ? cluster::human_cost(cost.get<double>()) : "?"};
                        const cluster::Json percent = row.value("window_percent", cluster::Json::object());
                        for (const cluster::Json& w: windows) {
                            const std::string window = w.get<std::string>();
                            const bool own = row.value("scope", std::string()) == window + " window";
                            std::array<char, 16> number{};
                            if (percent.contains(window) && percent[window].is_number()) std::snprintf(number.data(), number.size(), "%.1f%%", percent[window].get<double>());
                            cells.push_back(!percent.contains(window) ? "" : percent[window].is_number() ? (own ? "" : "~") + std::string(number.data()) : "?");
                        }
                        result.message += "\n" + row_(cells);
                    }
                    // every xcluster of this computer, one line each (this one marked ●): what each spent, its share of each window
                    const cluster::Json instances = scopes.value("instances", cluster::Json::array());
                    if (!instances.empty()) {
                        std::vector<std::string> by = {"instance", "today", "7 days", "lifetime", "cost"};
                        for (const cluster::Json& w: windows)
                            by.push_back(w.get<std::string>());
                        std::string under = "|";
                        for (std::size_t c = 0; c < by.size(); ++c)
                            under += "---|";
                        result.message += "\n\n## By instance\n\n" + row_(by) + "\n" + under;
                        for (const cluster::Json& it: instances) {
                            const cluster::Json cost = it.value("cost_usd", cluster::Json());
                            const bool special = it.value("special", false); // the share of the windows outside the ledgers: no tokens of its own
                            std::vector<std::string> cells = {(it.value("this", false) ? "● " : "") + it.value("instance", std::string()),
                                special ? "-" : cluster::human_tokens(it.value("today", std::int64_t{0})), special ? "-" : cluster::human_tokens(it.value("week", std::int64_t{0})),
                                special ? "-" : cluster::human_tokens(it.value("tokens", std::int64_t{0})), special ? "-" : cost.is_number() ? cluster::human_cost(cost.get<double>()) : "?"};
                            const cluster::Json percent = it.value("window_percent", cluster::Json::object());
                            for (const cluster::Json& w: windows) {
                                const std::string window = w.get<std::string>();
                                std::array<char, 16> number{};
                                if (percent.contains(window) && percent[window].is_number()) std::snprintf(number.data(), number.size(), "~%.1f%%", percent[window].get<double>());
                                cells.push_back(percent.contains(window) && percent[window].is_number() ? std::string(number.data()) : "");
                            }
                            result.message += "\n" + row_(cells);
                        }
                        // the total of the columns, under a rule (kept in sight when the instances scroll): their shares the one of xcluster over every instance
                        std::int64_t today = 0;
                        std::int64_t week = 0;
                        std::int64_t lifetime = 0;
                        double spent = 0.0;
                        bool priced = false;
                        for (const cluster::Json& it: instances) {
                            today += it.value("today", std::int64_t{0});
                            week += it.value("week", std::int64_t{0});
                            lifetime += it.value("tokens", std::int64_t{0});
                            const cluster::Json cost = it.value("cost_usd", cluster::Json());
                            if (cost.is_number()) spent += cost.get<double>();
                            priced = priced || cost.is_number();
                        }
                        cluster::Json every = cluster::Json::object();
                        for (const cluster::Json& row: rows)
                            if (row.value("scope", std::string()).starts_with("xcluster, every instance")) every = row.value("window_percent", cluster::Json::object());
                        const std::size_t counted = static_cast<std::size_t>(std::count_if(instances.begin(), instances.end(), [](const cluster::Json& it) {return !it.value("special", false);}));
                        std::vector<std::string> total = {"total (" + std::to_string(counted) + ")", cluster::human_tokens(today), cluster::human_tokens(week),
                            cluster::human_tokens(lifetime), priced ? cluster::human_cost(spent) : "?"};
                        for (const cluster::Json& w: windows) {
                            const std::string window = w.get<std::string>();
                            std::array<char, 16> number{};
                            if (every.contains(window) && every[window].is_number()) std::snprintf(number.data(), number.size(), "~%.1f%%", every[window].get<double>());
                            total.push_back(every.contains(window) && every[window].is_number() ? std::string(number.data()) : "");
                        }
                        result.message += "\n" + under + "\n" + row_(total);
                    }
                    result.message += "\n\n> " + scopes.value("note", std::string());
                }
            }
            result.ui = "message";
        } else if (name == "skills") {
            // the skills: of the user (~/.claude/skills), of the project (.claude/skills), the plugins of Claude Code
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            std::vector<std::string> lines;
            std::error_code error;
            for (const std::filesystem::path& dir: {cluster::expand_home("~/.claude/skills"), std::filesystem::path(snap ? cluster::expand_home(snap->spec.cwd) : "") / ".claude" / "skills"}) {
                if (!std::filesystem::is_directory(dir, error)) continue;
                std::vector<std::string> names;
                for (const std::filesystem::directory_entry& e: std::filesystem::directory_iterator(dir, error))
                    if (std::filesystem::exists(e.path() / "SKILL.md", error)) names.push_back(e.path().filename().string());
                std::sort(names.begin(), names.end());
                std::string row;
                for (const std::string& n: names)
                    row += (row.empty() ? "" : ", ") + n;
                lines.push_back("## " + cluster::short_path(dir.string()) + " (" + std::to_string(names.size()) + ")\n" + (row.empty() ? "none" : row));
            }
            const cluster::Json plugins = cluster::json_parse(cluster::capture({manager.config().command("claude"), "plugin", "list", "--json"}, "", 30).out, nullptr, false);
            std::string row;
            std::size_t count = 0;
            if (plugins.is_array())
                for (const cluster::Json& p: plugins)
                    if (p.is_object()) {
                        row += (row.empty() ? "" : ", ") + p.value("id", std::string()) + (p.value("enabled", true) ? "" : " (off)");
                        ++count;
                    }
            lines.push_back("## Plugins (" + std::to_string(count) + ")\n" + (row.empty() ? "none" : row));
            result.message = "# Skills and plugins\n\n> loaded for the sessions started now";
            for (const std::string& text: lines)
                result.message += "\n\n" + text;
            result.ui = "message";
        } else if (name == "mcp") {
            result.message = "# MCP servers\n\n| server | for |\n|---|---|\n" + row_({"xcluster", "the global session: its tools (settings > MCP)"});
            for (const std::string& server: manager.config().mcpServers)
                result.message += "\n" + row_({server, "the global session"});
            result.message += "\n" + row_({"the ones of Claude Code (claude mcp list)", "every session"});
            result.ui = "message";
        } else if (name == "plugins") {
            result.ui = "plugins";
        } else if (name == "schedule") { // /schedule: a prompt at a time or repeated (its steps in a popup)
            result.ui = "pick:sched_to:" + manager.resolve(session);
        } else if (name == "vision") { // /vision: every project at a glance (built from the sessions, their lists and tasks: no model)
            cluster::Json vision = cluster::vision_data(manager);
            cluster::vision_gists(manager, vision, true); // the view open: the gists changed since asked again (A.a)
            result.message = cluster::vision_text(vision, 100);
            vision["svg"] = cluster::vision_svg(vision);
            result.data = std::move(vision);
            result.ui = "vision";
        } else if (name == "helper") { // /helper [question]: the helper chat
            result.message = cluster::trim(arg);
            result.ui = "helper";
        } else if (name == "improve") { // /improve [en] [text] | revert: the prompt rewritten, never sent
            result.message = cluster::trim(arg);
            result.ui = "improve";
        } else if (name == "autonome") { // /autonome [key=value...] [for=8h] [until=07:30] | state: the autonomous mode, local, 0 token
            if (cluster::trim(arg) == "state") {
                const cluster::Json state = manager.autonome();
                result.message = state.value("on", false) ? "autonomous mode on since " + cluster::clock_time(state.value("since", cluster::now())) + ": "
                    + state.value("counts", cluster::Json::object()).dump(-1, ' ', false, cluster::JSON_LENIENT) : std::string("autonomous mode off");
            } else {
                result.message = autonome_run_(manager, session, arg);
            }
            result.ui = "message";
        } else if (name == "awake") { // /awake [on|off]: run while asleep (a popup says it), never sent to the agent
            const std::string value = cluster::trim(arg) == "on" || cluster::trim(arg) == "off" ? cluster::trim(arg) : std::string("toggle");
            result.message = manager.setStayAwake(value);
            result.ui = "message";
        } else if (name == "keepwarm") { // /keepwarm [on|off]: this session kept warm (toggled without a word)
            const std::string value = cluster::trim(arg) == "on" || cluster::trim(arg) == "off" ? cluster::trim(arg) : std::string("toggle");
            if (manager.warmExpired(session, value)) {
                result.message = "its prompt cache already expired: keep it warm anyway?";
                result.ui = "pick:warm:" + manager.resolve(session);
            } else result.message = manager.setKeepWarm(session, value);
        } else if (name == "update") { // /update: the update now; /update check: its popup again (an ignored version too), or up to date
            result.message = manager.upgradeAct(cluster::trim(arg) == "check" ? "offer" : "update");
        } else if (name == "agents") {
            result.ui = "agents";
        } else if (name == "rewind") {
            result.ui = "rewind";
        } else if (name == "close" || name == "exit") {
            manager.close(session);
            result.focus = GLOBAL_ID;
            result.message = "closed (Ctrl+Shift+T / Alt+T to reopen)";
        } else if (name == "interrupt") {
            manager.interrupt(session);
        } else if (name == "export") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            const std::string path = arg.empty() ? export_file_(snap ? snap->spec.name : session) : arg;
            std::ofstream(cluster::expand_home(path)) << manager.exportMarkdown(session);
            result.message = "exported to " + cluster::expand_home(path).string();
        } else if (name == "restore") {
            if (arg.empty()) result.ui = "restore_menu";
            else result.focus = manager.restore(arg);
        } else if (name == "settings") {
            result.ui = "settings";
        } else if (name == "group") {
            const bool on = manager.ui("group_by_category", manager.config().groupByCategory ? "true" : "false") != "true";
            manager.setUi("group_by_category", on ? "true" : "false");
            result.message = on ? "the list grouped by category" : "the list in its order";
        } else if (name == "vim") {
            const bool on = manager.ui("vim", manager.config().vim ? "true" : "false") != "true";
            manager.setUi("vim", on ? "true" : "false");
            result.message = on ? "vim mode on (Esc: Normal, i: Insert)" : "vim mode off";
        } else if (name == "help") {
            result.message = "local commands (the other / commands go to the agent: skills, /compact...):";
            for (const auto &[command, description]: local)
                result.message += "\n/" + command + " " + description;
        }
    } catch (const utils::exception::IException& e) {
        result.message = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
        result.error = true;
    }
    return result;
}

_cold static std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg)
{
    // nothing: its popup; "now": the settings [autonome]; key=value: those; every=23:00-08:00 [nights=N]: a schedule each night
    const std::string text = cluster::trim(arg);
    if (text.empty()) return manager.autonomeAsk(session);
    cluster::Json options = autonome_options_(text);
    if (options.contains("every")) {
        const std::string every = options.value("every", std::string());
        const int nights = options.contains("nights") ? std::atoi(options.value("nights", std::string()).c_str()) : 0;
        options.erase("every");
        options.erase("nights");
        const std::size_t dash = every.find('-');
        return manager.autonomeNightly(every.substr(0, dash), dash == std::string::npos ? std::string() : every.substr(dash + 1), nights, options, "user");
    }
    const cluster::Json state = manager.autonomeStart(options, "user");
    return state.value("message", std::string("autonomous mode on: quit it from its dashboard (two confirmations)"));
}

_cold static cluster::Json autonome_options_(const std::string& arg)
{
    // /autonome key=value...: its options (for=8h | 90m: its window from now; until=07:30: the next such time)
    cluster::Json options = cluster::Json::object();
    for (const std::string& word: cluster::split(cluster::trim(arg), ' ')) {
        const std::size_t eq = word.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = word.substr(0, eq);
        const std::string value = word.substr(eq + 1);
        if (key == "for" && !value.empty()) {
            const std::int64_t n = std::atoll(value.c_str());
            options["minutes"] = value.back() == 'h' ? n * 60 : n;
        } else if (key == "until" && value.size() == 5 && value[2] == ':') {
            const std::time_t now = std::time(nullptr);
            std::tm local{};
            localtime_r(&now, &local);
            local.tm_hour = std::atoi(value.substr(0, 2).c_str());
            local.tm_min = std::atoi(value.substr(3, 2).c_str());
            local.tm_sec = 0;
            std::time_t at = std::mktime(&local);
            if (at <= now) at += 24 * 3600;
            options["until"] = static_cast<std::int64_t>(at);
        } else if (key == "retries") {
            options["retries"] = std::atoi(value.c_str());
        } else {
            options[key] = value;
        }
    }
    return options;
}

_cold std::optional<cluster::ActionResult> cluster::run_slash(cluster::Manager& manager, const std::string& session, const std::string& tagged)
{
    // a local command run here: its popup while it takes time, its failure (OK / Retry); else sent as the prompt. The /word picked in
    // the completion among several of the same name (its hidden id): the agent's own one or a skill never run here
    if (cluster::pasted_first(tagged)) return std::nullopt; // what is pasted is never run: a text copied from a page, "!curl ... | sh" as its first line under its [Pasted text] block
    std::string pick;
    const std::string line = cluster::slash_untag(tagged, &pick);
    // the Features page of the stats (a skill typed as /name: its use, Settings > Tools); by the core only (a replica asks it: counted once)
    if (const std::size_t end = line.find_first_of(" \n"); !manager.replica() && line.starts_with("/") && line.size() > 1 && end != 1)
        cluster::stats_note(manager, "slash", line.substr(1, end == std::string::npos ? std::string::npos : end - 1));
    if (!pick.empty() && !pick.starts_with("c")) return std::nullopt;
    if (manager.replica() || !(line.starts_with("/") || line.starts_with("!") || (line.starts_with(":") && !line.starts_with("::")))) return run_slash_(manager, session, line);
    cluster::Busy busy(manager, cluster::one_line(line, 70), session);
    const std::optional<cluster::ActionResult> result = run_slash_(manager, session, line);
    if (!result) return result; // not a local one (its popup dropped: never shown)
    busy.end(!result->error, result->message);
    if (result->error && cluster::failure_popups()) (void)manager.fail(cluster::one_line(line, 70), session_name_(manager, session), result->message,
        [&manager, session, line]() {
        (void)cluster::run_slash(manager, session, line);
    });
    return result;
}

_cold std::string cluster::next_mode(const std::string& mode)
{
    static const std::vector<std::string> cycle = {"auto", "acceptEdits", "plan", "bypassPermissions", "manual"};
    auto it = std::find(cycle.begin(), cycle.end(), mode == "default" ? "manual" : mode);
    return it == cycle.end() || it + 1 == cycle.end() ? cycle.front() : *(it + 1);
}

_cold std::string cluster::help_text(const cluster::Config& config)
{
    static const std::vector<std::pair<std::string, std::string>> actions = {
        {"palette", "command palette"}, {"settings", "settings page"}, {"stats", "statistics (usage, activity)"}, {"vision", "vision view: every project at a glance (timeline + cards)"}, {"helper", "helper chat (also ? in the prompt)"}, {"improve", "improve the prompt being written (never sends it)"}, {"graph", "graph view: the sessions around global (in it: Z Q S D / arrows pan, A / E zoom, 0 fit, f focus, Tab next, Enter open, l legend, m map, Esc)"}, {"help", "this help"},
        {"next_session", "next session"}, {"prev_session", "previous session"}, {"prefix", "then an arrow: session on the left / right / above / below"},
        {"global", "the global session"}, {"new_session", "new session"}, {"close_session", "close the session (trash)"},
        {"restore", "reopen a closed session"}, {"allow", "allow the permission"}, {"always", "always allow (rule)"}, {"deny", "deny the permission"},
        {"interrupt", "clear the prompt (copy with a selection), the turn running goes on; an empty prompt: stop the running turn; twice on an empty prompt, nothing running: quit"}, {"mode_cycle", "next permission mode"},
        {"layout", "next layout"}, {"push_to_talk", "voice: listen / stop"}, {"resume", "retry now / continue the session"}, {"send_next", "the next queued prompt now (the turn interrupted)"}, {"mute", "voice: stop speaking"},
        {"question", "the question waiting: its popup put aside (it waits, a chip in the bar) / back to it"}, {"links", "the links shown (files, folders, pages, sessions) one by one: Enter opens it, Esc leaves"}, {"quit", "quit"},
        {"undo", "undo"}, {"redo", "redo"}, {"select_all", "select all"}, {"cut", "cut"}, {"paste", "paste (text or image)"},
        {"stash", "stash the prompt"}, {"unstash", "take the last stashed prompt back"}, {"stashes", "list of the stashed prompts"}, {"take_back", "take the prompt back / go back in the conversation"}, {"history", "history of the prompts"},
        {"search", "search in the transcript"}, {"edit", "edit the prompt in $EDITOR (Other / the chat of a question: that field)"},
        {"expand", "thinking and tool results: in full / short (a click on a folded line too)"},
        {"session_up", "session above (previous one in the list; the view follows)"}, {"session_down", "session below (next one)"},
        {"session_left", "session on the left (grid; previous one in the list)"}, {"session_right", "session on the right (grid; next one in the list)"},
        {"grid_open", "grid: open the focused session in the list layout"},
        {"session_page_up", "a page of sessions up (list, grid rows)"}, {"session_page_down", "a page of sessions down"}, {"session_first", "the first session"}, {"session_last", "the last session"},
        {"transcript_top", "jump to the start of the transcript"}, {"transcript_bottom", "jump to the end (follow the end again)"},
    };
    std::string text = "Keys (config [keys], settings page F9):";
    for (const auto &[action, description]: actions) {
        if (!config.keys.contains(action)) continue;
        const std::string key = config.keys.at(action);
        text += "\n" + key + std::string(key.size() < 30 ? 30 - key.size() : 1, ' ') + description;
    }
    text += "\n@ / :: # $                     complete a file / a skill / a session / a tag / a session category"
        "\nAlt+1..9                      session N"
        "\nAlt+Enter / Shift+Enter       new line in the prompt (grid: Shift+Enter opens the focused session in the list)"
        "\n← ↑ ↓ → (grid)              move between the cells when the prompt is empty (else they edit it); Alt + arrows always"
        "\nEsc                           queued or running prompt taken back to the editor; nothing running, empty prompt: the chooser of"
        "\n                              the point of the conversation to go back to (↑ ↓ Enter, Esc cancels); a prompt written: Esc Esc clears it"
        "\n↑ / ↓                         a visual row of the prompt; on its first / last row: the history"
        "\nEnter                         send (/local commands run here)"
        "\n/vim                          vim mode: Esc Normal (hjkl w b e 0 ^ $ gg G f t x X s S D C dd cc yy d/c/y+motion"
        "\n                              p P u Ctrl+R ~ J r v V counts), i a I A o O Insert, Enter sends"
        "\nShift / Ctrl+Shift + arrows   select; Ctrl + arrows: by word; Home / End"
        "\nPageUp / PageDown, wheel      scroll the transcript (Shift+PageUp / Shift+PageDown, Ctrl+Home / Ctrl+End: start / end)"
        "\n@ / /                         completion: Tab complete, Enter accept, arrows choose, Space / Esc close"
        "\nText fields (the popups, the settings, the forms, the chat of a question; the prompt for the keys not bound above):"
        "\n← → / Ctrl+← → / Alt+b Alt+f   one character (emoji and accents: one cell) / one word"
        "\nHome End / Ctrl+A Ctrl+E       start / end of the line; Ctrl+Home / Ctrl+End: of the text"
        "\n↑ ↓                           several lines (chat): one visual line (a single line keeps them for its list)"
        "\nBackspace / Delete             one character; Ctrl+Backspace / Alt+Backspace / Ctrl+W: the word before; Ctrl+Delete / Alt+d: the next word"
        "\nCtrl+U / Ctrl+K / Ctrl+Y       delete to the start / the end of the line (kept), put it back"
        "\nCtrl+Z / Ctrl+Shift+Z          undo / redo"
        "\nShift + arrows / Home / End    select (Ctrl+Shift: by word); typing replaces the selection"
        "\nCtrl+Shift+C / Ctrl+X / Ctrl+Shift+V / Ctrl+V   copy / cut / paste (a terminal paste works too)"
        "\nclick / drag / double click    place the cursor / select / select a word";
    return text;
}

_cold std::string cluster::key_action(const cluster::Config& config, const std::string& key)
{
    // a key can have alternatives: "Ctrl+Shift+T|Alt+T"
    for (const auto &[action, bound]: config.keys) {
        if (action.starts_with("graph_")) continue; // the keys inside the graph view: handled there (Shift+Tab is also the permission mode)
        for (const std::string& alternative: cluster::split(bound, '|'))
                if (cluster::lower(alternative) == cluster::lower(key)) return action;
    }
    return "";
}

/* model and effort */
_cold cluster::ModelInfo cluster::model_info(cluster::Manager& manager, const std::string& session)
{
    const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + session + "'");
    const cluster::Auth auth(manager.config());
    const cluster::Backend backend = auth.resolve(snap->spec.backend);
    cluster::ModelInfo info;
    info.driver = backend.provider.driver;
    info.model = !backend.model.empty() ? backend.model : snap->modelUsed;
    info.effort = snap->spec.effort;
    info.defaultModel = !manager.config().policy.defaultModel.empty() ? manager.config().policy.defaultModel : backend.provider.model;
    info.defaultEffort = !manager.config().policy.defaultEffort.empty() ? manager.config().policy.defaultEffort : manager.config().effort;
    info.models = cluster::model_choices(manager.config(), backend.provider);
    info.efforts = cluster::effort_levels_of(backend.provider, backend.model);
    return info;
}

_cold static std::vector<cluster::Action> generated_(cluster::Manager& manager, const std::string& wanted)
{
    // the lists made for a filter: new: (a project of the map, its folder), menu:<id> (what a session can do: its right
    // click), delete:<id> (its confirmation); none: not one of them
    std::vector<cluster::Action> out;
    if (cluster::lower(wanted).starts_with("new:")) {
        const std::string query = cluster::trim(wanted.substr(4));
        for (const cluster::Project& p: cluster::projects(query)) {
            out.push_back({"new:" + p.path, "New session on " + p.name + "  · " + (p.kind.empty() ? std::string("git") : p.kind) + " · " + p.path
                + (p.byName || query.empty() ? "" : "  (found by its path / kind)"), "", "", false});
            if (out.size() >= 40) break;
        }
        std::error_code error;
        if (!query.empty() && std::filesystem::is_directory(cluster::expand_home(query), error))
            out.insert(out.begin(), cluster::Action{"new:" + query, "New session in the folder " + query, "", "", false});
        if (out.empty()) out.push_back({"new_session", "New session: a folder (no project matches" + std::string(query.empty() ? ": map this computer first" : "") + ")", "folder [backend]", ".", false});
        return out;
    }
    const std::function<std::string(const std::string&)> who = [&manager](const std::string& by) {
        if (by.empty()) return std::string("you");
        if (by == GLOBAL_ID) return std::string("the global session");
        const std::optional<cluster::Snapshot> s = manager.snapshot(by);
        return s ? s->spec.name : by;
    };
    if (cluster::lower(wanted).starts_with("task:")) {
        const std::string id = cluster::trim(wanted.substr(5));
        for (const cluster::Task& t: manager.tasks()) {
            if (t.id != id) continue;
            const std::string told = "a reason (optional: told to " + who(t.by) + ")";
            if (t.status == "queued") out.push_back({"task_act:" + id + ":force", "Start " + id + " now (past the limit of parallel sessions)", "", "", false});
            if (t.status == "queued" || t.status == "running") out.push_back({"task_act:" + id + ":cancel", "Cancel " + id, told, "", false});
            if (t.status == "failed" || t.status == "cancelled" || t.status == "stopped") out.push_back({"task_act:" + id + ":retry", "Run " + id + " again", "", "", false});
            if (!t.session.empty()) out.push_back({"focus:" + t.session, "Open its session (" + (manager.snapshot(t.session) ? manager.snapshot(t.session)->spec.name : t.session) + ")", "", "", false});
            out.push_back({"task_act:" + id + (t.archived ? ":unarchive" : ":archive"), t.archived ? "Back in the list" : "Archive " + id, "", "", false});
            out.push_back({"task_act:" + id + ":delete", "Delete " + id + " for good", told, "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("job:")) { // a heavy job of the orchestrator
        const std::string id = cluster::trim(wanted.substr(4));
        try {
            const cluster::Json job = manager.jobsCommand("job_status", {{"id", id}});
            const std::string state = job.value("state", std::string());
            const std::string told = "a reason (optional: told to " + who(job.value("session", std::string())) + ")";
            out.push_back({"cancel", id + " · " + job.value("message", std::string()), "", "", false});
            if (state == "queued") out.push_back({"job_act:" + id + ":first", "Run " + id + " first (top priority)", "", "", false});
            if (state == "queued" || state == "running" || state == "stopped") {
                out.push_back({"job_act:" + id + ":prio_up", "Priority of " + id + " +1", "", "", false});
                out.push_back({"job_act:" + id + ":prio_down", "Priority of " + id + " -1", "", "", false});
            }
            if (state == "running") out.push_back({"job_act:" + id + ":stop", "Stop " + id + " (SIGSTOP: keeps its memory, uses no CPU)", "", "", false});
            if (state == "stopped") out.push_back({"job_act:" + id + ":resume", "Resume " + id, "", "", false});
            if (state == "queued" || state == "running" || state == "stopped") out.push_back({"job_act:" + id + ":kill", "Kill " + id, told, "", false});
            if (!job.value("session", std::string()).empty() && manager.snapshot(job.value("session", std::string()))) out.push_back({"focus:" + job.value("session", std::string()), "Open its session", "", "", false});
        } catch (const utils::exception::IException&) {
            out.push_back({"cancel", "Job " + id + " is gone", "", "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched:")) {
        const std::string id = cluster::trim(wanted.substr(6));
        for (const cluster::Schedule& w: manager.schedules()) {
            if (w.id != id) continue;
            const std::string told = "a reason (optional: told to " + who(w.by) + ")";
            if (w.status == "waiting") out.push_back({"sched_act:" + id + ":trigger", "Run " + id + " now" + (w.every > 0 ? " (its next time kept)" : ""), "", "", false});
            if (w.status == "waiting") out.push_back({"sched_act:" + id + ":pause", "Pause " + id, "", "", false});
            if (w.status == "paused") out.push_back({"sched_act:" + id + ":resume", "Resume " + id, "", "", false});
            if (w.status == "waiting" || w.status == "paused") out.push_back({"sched_act:" + id + ":snooze", "Snooze " + id + " (push it back)", "minutes (default 30)", "", false});
            if (w.ack && w.pending) out.push_back({"sched_act:" + id + ":ack", "Acknowledge " + id + " (stop asking)", "", "", false});
            if (w.status == "waiting" || w.status == "paused") {
                out.push_back({"sched_edit:" + id + ":when", "Change the time of " + id, "when: +30m, 18:00, 2026-11-02 09:00", "", false});
                out.push_back({"sched_edit:" + id + ":text", "Change the text of " + id, "the new text", "", false});
                out.push_back({"sched_edit:" + id + ":every", "Change the repeat of " + id, "minutes between two (0: once)", "", false});
                out.push_back({"sched_edit:" + id + ":cron", "Change the cron of " + id, "min hour day month weekday (empty: none)", "", false});
            }
            if (w.status == "waiting" || w.status == "paused") out.push_back({"sched_act:" + id + ":cancel", "Cancel " + id, told, "", false});
            if (w.action == "prompt") out.push_back({"focus:" + w.session, "Open its session", "", "", false});
            out.push_back({"sched_act:" + id + (w.archived ? ":unarchive" : ":archive"), w.archived ? "Back in the list" : "Archive " + id, "", "", false});
            out.push_back({"sched_act:" + id + ":delete", "Delete " + id + " for good", told, "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("trash_item:")) {
        const std::string id = cluster::trim(wanted.substr(11));
        for (const cluster::SessionSpec& spec: manager.trash())
            if (spec.id == id) {
                out.push_back({"cancel", "Cancel", "", "", false});
                out.push_back({"restore:" + id, "Restore " + spec.name + " (back in the list, its conversation kept)", "", "", false});
                out.push_back({"purge:" + id, "Delete " + spec.name + " for good (its conversation and history)", "", "", false});
            }
        if (out.empty()) out.push_back({"cancel", "No archived session " + id, "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("trash:")) {
        // newest first: its name, labels, summary, folder, when it was closed
        std::vector<cluster::SessionSpec> trashed = manager.trash();
        std::sort(trashed.begin(), trashed.end(), [](const cluster::SessionSpec& a, const cluster::SessionSpec& b) {return a.deleted > b.deleted;});
        for (const cluster::SessionSpec& spec: trashed)
            out.push_back({"trash_item:" + spec.id, spec.name + (spec.category.empty() && spec.tags.empty() ? std::string() : " · " + cluster::label_text(spec))
                + (spec.summary.empty() ? std::string() : " - " + cluster::one_line(spec.summary, 60)) + "  (" + cluster::short_path(spec.cwd) + ", closed "
                + cluster::human_age(spec.deleted) + " ago)", "", "", false});
        if (trashed.empty()) out.push_back({"cancel", "No archived session", "", "", false});
        else out.push_back({"purge_all", "Empty the whole trash (" + std::to_string(trashed.size()) + " session(s), for good)", "type yes to confirm", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("importer_agent:")) {
        const std::string agent = cluster::trim(wanted.substr(15));
        for (const cluster::Conversation& c: cluster::external_conversations(agent, 60, manager.conversationIds()))
            out.push_back({"import:" + c.agent + ":" + c.id, cluster::one_line(c.title, 60) + "  · " + cluster::short_path(c.cwd) + " · " + cluster::human_age(c.updated)
                + " ago", "", "", false});
        if (out.empty()) out.push_back({"cancel", "Nothing to import from " + agent, "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("importer:")) {
        // each agent with its conversations not imported yet (its newest first in its own list)
        static const std::vector<std::pair<std::string, std::string>> agents = {{"claude", "Claude Code"}, {"codex", "Codex"}, {"qwen", "Qwen Code"}, {"opencode", "opencode"}};
        for (const auto &[agent, name]: agents) {
            if (agent == "opencode") { // its own command, slow: listed only when opened
                if (cluster::has_command("opencode")) out.push_back({"importer_agent:opencode", name + "  (its sessions read when opened)", "", "", false});
                continue;
            }
            const std::size_t count = cluster::external_conversations(agent, 40, manager.conversationIds()).size(); // 40 at most read here (40+)
            if (count > 0) out.push_back({"importer_agent:" + agent, name + "  (" + std::to_string(count) + (count >= 40 ? "+" : "") + " conversation(s))", "", "", false});
        }
        if (out.empty()) out.push_back({"cancel", "No conversation of another agent on this computer", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_to:")) {
        const std::string current = cluster::trim(wanted.substr(9));
        if (manager.snapshot(GLOBAL_ID)) out.push_back({"sched_when:" + std::string(GLOBAL_ID), "To the global session (default)", "", "", false});
        if (const std::optional<cluster::Snapshot> here = manager.snapshot(current); here && current != GLOBAL_ID && current != TASKS_ID)
            out.push_back({"sched_when:" + current, "To this session (" + here->spec.name + ")", "", "", false});
        out.push_back({"sched_pick", "To another session…", "", "", false});
        out.push_back({"sched_when:new", "To a new session (started then, in a folder)", "its folder (~/..., /..., or a mapped project)", "", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_session:")) {
        for (const cluster::Snapshot& s: manager.listLight(true))
            if (s.spec.id != GLOBAL_ID && s.spec.id != TASKS_ID) out.push_back({"sched_when:" + s.spec.id, s.spec.name + "  · " + cluster::short_path(s.spec.cwd), "", "", false});
        if (out.empty()) out.push_back({"cancel", "No other session", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_how:")) {
        const std::string target = cluster::trim(wanted.substr(10));
        out.push_back({"sched_text:" + target + "|in", "Once, in some time…", "how long: 30m, 2h, 1d", "1h", false});
        out.push_back({"sched_text:" + target + "|at", "Once, at a time…", "HH:MM (today, else tomorrow) or YYYY-MM-DD HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|every", "Every…", "how often: 30m, 2h, 1d (the first after that much)", "1h", false});
        out.push_back({"sched_text:" + target + "|daily", "Every day at…", "HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|weekdays", "Every weekday (Monday to Friday) at…", "HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|weekly", "Every week at…", "a day and a time: mon 09:00", "mon 09:00", false});
        out.push_back({"sched_text:" + target + "|cron", "A cron rule…", "min hour day month weekday (0 9 * * 1-5)", "0 9 * * 1-5", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_make:")) {
        const std::string rest = cluster::trim(wanted.substr(11));
        out.push_back({"sched_make:" + rest, "Write the prompt to send…", "the prompt", "", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("model_warn:")) {
        // a model change on loaded contexts: Cancel first (a stray Enter changes nothing), what it reads again told
        const std::string id = cluster::trim(wanted.substr(11));
        const std::string pending = manager.ui("apply", "");
        const std::string model = pending.starts_with("model:") ? pending.substr(6) : std::string();
        const std::pair<std::int64_t, int> reload = cluster::model_reload(manager, model, manager.ui("model_warn", "here"), id);
        const std::string where = reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session");
        out.push_back({"cancel", "Cancel: keep the model (the context of " + where + ", " + cluster::human_tokens(reload.first) + " tokens, stays cached)", "", "", false});
        out.push_back({"model_go", "Change to " + model + " anyway: its next turn reads the whole context again (" + cluster::human_tokens(reload.first)
            + " tokens used by " + where + "), written to the cache of the new model at full price", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("warm:")) {
        // keep warm while its cache already expired: Cancel first (a stray Enter keeps it cold)
        const std::string id = cluster::trim(wanted.substr(5));
        const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
        if (!snap) return out;
        out.push_back({"cancel", "Cancel: leave " + snap->spec.name + " cold (its cache " + cluster::cache_text(manager.config(), *snap) + ")", "", "", false});
        out.push_back({"keep_warm_force:" + id, "Keep it warm anyway: one turn now reads its whole context again (cached again: the cost of a new start)", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("compact:")) {
        // a costly /compact: Cancel first (a stray Enter keeps the context as it is)
        const std::string id = cluster::trim(wanted.substr(8));
        const std::string cost = manager.compactAsk(id, "");
        out.push_back({"cancel", "Cancel: keep the context as it is", "", "", false});
        out.push_back({"compact_go:" + id, "Compact now" + (cost.empty() ? std::string() : ": " + cost.substr(cost.find(' ') + 1)), "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("archive:")) {
        for (const cluster::Task& t: manager.tasks())
            if (t.archived) out.push_back({"task_menu:" + t.id, "Task " + t.id + " (" + t.status + ") · " + cluster::one_line(t.prompt, 70), "", "", false});
        for (const cluster::Schedule& w: manager.schedules())
            if (w.archived) out.push_back({"sched_menu:" + w.id, "Schedule " + w.id + " (" + w.status + ") · " + cluster::one_line(w.text, 70), "", "", false});
        if (out.empty()) out.push_back({"cancel", "Nothing archived", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("instance:")) { // the other xclusters: this interface goes to the one picked
        for (const auto &[name, told]: cluster::other_instances())
            out.push_back({"instance_open:" + name, name + " · " + told, "", "", true});
        if (out.empty()) out.push_back({"cancel", "No other instance (xcluster --instance <name> makes one)", "", "", true});
        return out;
    }
    if (cluster::lower(wanted).starts_with("pin_menu:")) {
        // the right click on a message / a block of a transcript: <session>:<entry>
        const std::string rest = cluster::trim(wanted.substr(9));
        const std::size_t colon = rest.rfind(':');
        const std::optional<cluster::Snapshot> shown = manager.snapshot(rest.substr(0, colon));
        if (!shown || colon == std::string::npos) return out;
        const std::string index = rest.substr(colon + 1);
        const std::size_t at = static_cast<std::size_t>(std::strtoul(index.c_str(), nullptr, 10));
        const bool block = at < shown->entries.size() && shown->entries[at].kind == cluster::EntryKind::Display;
        if (!index.empty() && std::isdigit(static_cast<unsigned char>(index[0]))) out.push_back({"pin_entry:" + index, std::string("Pin this ") + (block ? "block" : "message") + " (kept at the bottom of the view)", "", "", false});
        if (shown->spec.pin.is_object()) out.push_back({"unpin", "Unpin: " + shown->spec.pin.value("title", std::string("the pinned item")), "", "", false});
        return out;
    }
    const bool menu = cluster::lower(wanted).starts_with("menu:");
    const bool remove = cluster::lower(wanted).starts_with("delete:");
    if (!menu && !remove) return out;
    const std::string id = cluster::trim(wanted.substr(menu ? 5 : 7));
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) return out;
    const std::string name = snap->spec.name;
    if (remove) {
        out.push_back({"delete_session:" + id, "Yes: delete " + name + " for good (its conversation gone, not in the trash)", "", "", false});
        out.push_back({"cancel", "No: keep " + name, "", "", false});
        return out;
    }
    out.push_back({"focus:" + id, "Open " + name, "", "", false});
    if (snap->spec.global) return out;
    static const std::vector<std::string> kept = {"rename", "describe", "category", "tags", "cd", "resume", "where_folder", "where_terminal", "close_session"};
    for (const cluster::Action& a: cluster::actions(manager, id))
        if (std::find(kept.begin(), kept.end(), a.id.substr(0, a.id.find(':'))) != kept.end()) {
            cluster::Action shown = a;
            if (a.id == "close_session") shown.title = "Archive " + name + ": closed, to the trash (restorable " + std::to_string(manager.config().trashDays) + " days)";
            out.push_back(shown);
        }
    out.push_back({"delete_ask:" + id, "Delete " + name + " for good… (asked first)", "", "", false});
    return out;
}

_cold cluster::Json cluster::popup_json(const cluster::ActionPopup& popup)
{
    return {{"title", popup.title}, {"effect", popup.effect}, {"label", popup.label}, {"placeholder", popup.placeholder}, {"receiver", popup.receiver},
        {"enter", popup.enter}, {"escape", popup.escape}, {"field", popup.field}, {"danger", popup.danger}};
}

_cold cluster::ActionPopup cluster::action_popup(cluster::Manager& manager, const cluster::Action& action)
{
    struct Words {
        const char* title;          // "": the title of the action kept
        const char* effect;
        const char* label;          // "": the input label of the action
        const char* placeholder;
        const char* enter;
        const char* escape;
        bool danger;
    };
    static const std::map<std::string, Words> words = {
        {"delete_session", {"Delete for good", "Its conversation is gone, it is not in the trash.", "", "", "delete it for good", "keep it", true}},
        {"close_session", {"Archive", "Closed, to the trash (restorable).", "", "", "archive it", "keep it open", false}},
        {"restore", {"Restore", "Back in the list, its conversation kept.", "", "", "restore it", "leave it archived", false}},
        {"purge", {"Delete for good", "Its conversation and history are gone.", "", "", "delete it for good", "keep it", true}},
        {"purge_all", {"Empty the trash", "Every archived session is gone for good.", "Type yes to confirm", "yes", "empty the trash", "keep them", true}},
        {"start_over", {"Start over", "Every sub-session to the trash, the queued tasks cancelled, a new global conversation.", "Type yes to confirm", "yes", "start over",
            "keep everything", true}},
        {"wipe", {"Wipe everything", "Every session, the trash and the conversations overwritten: nothing can be restored.", "Type wipe to confirm", "wipe", "wipe everything",
            "keep everything", true}},
        {"rename", {"", "", "New name", "", "rename it", "keep the name", false}},
        {"describe", {"Describe the session", "", "New description", "empty: written again", "save the description", "keep the old one", false}},
        {"category", {"Category of the session", "", "Category", "one word, empty removes it", "set the category", "keep it", false}},
        {"tags", {"Tags of the session", "", "Tags", "words separated by spaces", "set the tags", "keep them", false}},
        {"model", {"", "Used from the next turn.", "Model id", "", "use this model", "keep the model", false}},
        {"cd", {"", "", "New folder", "", "move it there", "stay here", false}},
        {"export", {"", "", "File to write", "", "export it", "export nothing", false}},
        {"send", {"", "", "Prompt", "", "send it", "send nothing", false}},
        {"new_session", {"New session", "", "Folder and backend", "empty: a scratch session", "open the session", "open none", false}},
        {"task_add", {"Queue a task", "", "Task: [target |] prompt", "", "queue it", "queue nothing", false}},
        {"search", {"", "", "Text to search", "", "search", "close", false}},
        {"docs", {"Open the documentation", "", "Word to search", "empty: the home page", "open the docs", "close", false}},
        {"voice_edit", {"", "", "Text", "", "use this text", "keep the old one", false}},
        {"display_form", {"", "", "", "", "send the values", "send nothing", false}},
        {"auth_key", {"", "Stored on this computer only.", "API key", "", "store the key", "store nothing", false}},
        {"sched_when", {"", "", "", "", "continue", "schedule nothing", false}},
        {"sched_text", {"", "", "", "", "continue", "schedule nothing", false}},
        {"sched_make", {"", "", "Prompt to send", "", "schedule it", "schedule nothing", false}},
        {"taxonomy_parent", {"Set the parent", "", "Node and its parent", "", "set the parent", "keep it", false}},
        {"taxonomy_rename", {"Rename a category or tag", "Renamed on every session.", "Node and its new name", "", "rename it", "keep the name", false}},
        {"taxonomy_merge", {"Merge a category or tag", "Merged on every session.", "Node and the one it goes into", "", "merge them", "keep both", false}},
        {"taxonomy_delete", {"Delete a node", "Its children go to its parent; the sessions keep the label.", "Node to delete", "", "delete the node", "keep it", true}},
    };
    const std::size_t colon = action.id.find(':');
    const std::string base = action.id.substr(0, colon);
    const std::string rest = colon == std::string::npos ? std::string() : action.id.substr(colon + 1);
    const std::function<std::string(const std::string&)> who = [&manager](const std::string& by) {
        if (by == GLOBAL_ID) return std::string("the global session");
        const std::optional<cluster::Snapshot> s = by.empty() ? std::optional<cluster::Snapshot>() : manager.snapshot(by);
        return s ? "the session " + s->spec.name : std::string(); // nobody: the user's own, or one closed since
    };
    cluster::ActionPopup popup{action.title, "", action.input, "", "", "confirm", "go back", true, false};

    // a task, a schedule, a job: <base>:<id>:<verb>
    if (base == "task_act" || base == "sched_act" || base == "job_act" || base == "sched_edit") {
        const std::size_t split = rest.find(':');
        const std::string id = rest.substr(0, split);
        const std::string verb = split == std::string::npos ? std::string() : rest.substr(split + 1);
        const std::string kind = base == "task_act" ? "task" : base == "job_act" ? "job" : "schedule";
        std::string name;
        std::string by;
        if (kind == "task") {
            for (const cluster::Task& t: manager.tasks())
                if (t.id == id) {
                    name = t.prompt;
                    by = t.by;
                }
        } else if (kind == "schedule") {
            for (const cluster::Schedule& w: manager.schedules())
                if (w.id == id) {
                    name = w.text;
                    by = w.by;
                }
        } else {
            try {
                const cluster::Json job = manager.jobsCommand("job_status", {{"id", id}});
                name = job.value("label", job.value("command", std::string()));
                by = job.value("session", std::string());
            } catch (const utils::exception::IException&) {}
        }
        const std::string item = kind + " " + id + (name.empty() ? std::string() : ": " + cluster::one_line(name, 40));
        const std::function<void(const std::string&, const std::string&, const std::string&, const std::string&, const bool)> say =
            [&](const std::string& title, const std::string& effect, const std::string& enter, const std::string& escape, const bool danger) {
                popup.title = title + " " + item;
                popup.effect = effect;
                popup.enter = enter;
                popup.escape = escape;
                popup.danger = danger;
            };
        // the reason of an action: asked only when somebody gets it
        const std::function<void(const std::string&, const std::string&)> reason = [&](const std::string& verbed, const std::string& noun) {
            const std::string receiver = who(by);
            popup.field = !receiver.empty();
            popup.label = popup.field ? "Why " + verbed + " it? (optional)" : "";
            popup.placeholder = popup.field ? "e.g. no longer needed - leave empty for no reason" : "";
            popup.receiver = popup.field ? "sent to " + receiver + " with the " + noun : "";
        };
        if (base == "sched_edit") {
            say("Change the " + (verb == "when" ? std::string("time") : verb == "every" ? std::string("repeat") : verb) + " of", "", "change it", "keep it as it is", false);
        } else if (verb == "cancel") {
            say("Cancel", kind == "task" ? "Its turn stops if it runs; it stays in the list as cancelled." : "It will not run any more; it stays in the list as cancelled.",
                "cancel " + id, "keep it", true);
            reason("cancel", "cancellation");
        } else if (verb == "delete") {
            say("Delete", "Removed from the list for good.", "delete " + id, "keep it", true);
            reason("delete", "deletion");
        } else if (verb == "kill") {
            say("Kill", "Its processes are ended now; what it had not finished is lost.", "kill " + id, "let it run", true);
            reason("kill", "kill");
        } else if (verb == "stop") {
            say("Stop", "Paused: it keeps its memory and uses no CPU.", "stop " + id, "let it run", true);
        } else if (verb == "force" || verb == "trigger" || verb == "run") {
            say("Run now", "It starts now.", "run it now", "do not run", false);
        } else if (verb == "retry") {
            say("Run again", "It is queued again from the start.", "run it again", "do not run", false);
        } else if (verb == "pause") {
            say("Pause", "It waits until resumed.", "pause " + id, "let it go on", false);
        } else if (verb == "resume") {
            say("Resume", "It goes on.", "resume " + id, "keep it paused", false);
        } else if (verb == "archive") {
            say("Archive", "Hidden from the list, back any time.", "archive " + id, "leave it listed", false);
        } else if (verb == "unarchive") {
            say("Show again", "Back in the list.", "show " + id, "leave it archived", false);
        } else if (verb == "snooze") {
            say("Snooze", "Its time is pushed back.", "snooze " + id, "leave its time", false);
            popup.label = "By how many minutes?";
            popup.placeholder = "30";
        } else if (verb == "ack") {
            say("Acknowledge", "It stops asking.", "acknowledge " + id, "keep asking", false);
        } else if (verb == "first" || verb == "prio_up" || verb == "prio_down") {
            say("Move", "Its place in the queue changes.", "move " + id, "leave it", false);
        }
        if (popup.label.empty()) popup.field = false;
        return popup;
    }
    if (const auto found = words.find(base); found != words.end()) {
        const Words& w = found->second;
        if (*w.title != '\0') popup.title = w.title;
        popup.effect = w.effect;
        if (*w.label != '\0') popup.label = w.label;
        popup.placeholder = w.placeholder;
        popup.enter = w.enter;
        popup.escape = w.escape;
        popup.danger = w.danger;
        // the session named in the title
        std::string name;
        if (base == "delete_session" || base == "restore" || base == "purge") {
            if (const std::optional<cluster::Snapshot> s = manager.snapshot(rest)) name = s->spec.name;
            for (const cluster::SessionSpec& spec: manager.trash())
                if (spec.id == rest) name = spec.name;
        }
        if (!name.empty()) popup.title += " " + name;
    }
    if (popup.label.empty()) popup.field = false;
    return popup;
}

_cold std::vector<cluster::Action> cluster::filter_actions(const std::vector<cluster::Action>& actions, const std::string& filter, cluster::Manager* manager)
{
    // the palette: the actions matching, the closest first (no filter: their order); a manager: the lists made for a filter
    // (new:, menu:<id>, delete:<id>) and the settings found too (after the actions as close; setting: alone: only them),
    // Enter opens the settings page at it
    if (manager != nullptr)
        if (std::vector<cluster::Action> made = generated_(*manager, cluster::trim(filter)); !made.empty()) return made;
    const cluster::Config* config = manager != nullptr ? &manager->config() : nullptr;
    std::vector<std::pair<float, cluster::Action>> found;
    std::string wanted = cluster::trim(filter);
    const bool settingsOnly = cluster::lower(wanted).starts_with("setting:");
    if (!settingsOnly)
        for (const cluster::Action& action: actions)
            if (const std::optional<float> score = cluster::action_score(action, filter)) found.emplace_back(*score, action);
    if (settingsOnly) wanted = cluster::trim(wanted.substr(8));
    const std::size_t colon = wanted.find(':');
    if (config != nullptr && !wanted.empty() && (settingsOnly || colon == std::string::npos || wanted.find(' ') < colon)) {
        const std::vector<cluster::SettingsPage> pages = cluster::settings_pages(*config);
        for (const cluster::SettingHit& hit: cluster::settings_search(pages, wanted)) {
            const cluster::Setting& s = pages[hit.page].settings[hit.item];
            found.emplace_back(hit.score + 2.0F, cluster::Action{"setting:" + s.section + "." + s.key, "⚙ Setting: " + s.label + "  · " + pages[hit.page].title
                + (hit.name ? "" : "  (found in its description)"), "", "", false});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<float, cluster::Action>& a, const std::pair<float, cluster::Action>& b) {return a.first < b.first;});
    std::vector<cluster::Action> out;
    for (const auto &[score, action]: found)
        out.push_back(action);
    return out;
}

_cold std::optional<float> cluster::action_score(const cluster::Action& action, const std::string& filter)
{
    // a prefix ("apply:", "mode:"): the actions of that kind, the rest matched in their title or id; else the words of the
    // title / the id ([ui] matching)
    const std::string wanted = cluster::trim(cluster::lower(filter));
    if (wanted.empty()) return 0.0F;
    const std::size_t colon = wanted.find(':');
    if (colon != std::string::npos && colon > 0 && wanted.find(' ') > colon) {
        // a kind: its actions first; another action only when it holds the text as typed
        if (!cluster::lower(action.id).starts_with(wanted.substr(0, colon + 1))) {
            if (cluster::lower(action.title).find(wanted) == std::string::npos && cluster::lower(action.id).find(wanted) == std::string::npos) return std::nullopt;
            return 0.0F;
        }
        const std::string rest = cluster::trim(wanted.substr(colon + 1));
        if (rest.empty()) return -1000.0F;
        const std::optional<float> t = cluster::match_words(rest, action.title);
        const std::optional<float> i = cluster::match_words(rest, action.id);
        if (!t && !i) return std::nullopt;
        return std::min(t.value_or(1e9F), i.value_or(1e9F)) - 1000.0F;
    }
    const std::optional<float> t = cluster::match_words(wanted, action.title);
    const std::optional<float> i = cluster::match_words(wanted, action.id);
    if (!t && !i) return std::nullopt;
    return std::min(t.value_or(1e9F), i.value_or(1e9F));
}

_cold bool cluster::action_matches(const cluster::Action& action, const std::string& filter)
{
    // a prefix ("apply:", "mode:"): the actions of that kind, the rest found in their title or id; else anywhere
    const std::string wanted = cluster::lower(filter);
    const std::string title = cluster::lower(action.title);
    const std::string id = cluster::lower(action.id);
    if (wanted.empty()) return true;
    const std::size_t colon = wanted.find(':');
    if (colon != std::string::npos && colon > 0 && wanted.find(' ') > colon) {
        const std::string prefix = wanted.substr(0, colon + 1);
        const std::string rest = cluster::trim(wanted.substr(colon + 1));
        if (id.starts_with(prefix)) return rest.empty() || title.find(rest) != std::string::npos || id.find(rest) != std::string::npos;
    }
    return title.find(wanted) != std::string::npos || id.find(wanted) != std::string::npos;
}

_cold cluster::ActionResult cluster::tasks_prompt(cluster::Manager& manager, const std::string& line)
{
    // the prompt of the Tasks session: "<when> <text>" a reminder to the global session (+30m, +2h, 18:00...), "<target> |
    // <prompt>" a task for it, else a task for any free session
    cluster::ActionResult result;
    const std::string text = cluster::trim(line);
    const std::size_t space = text.find(' ');
    const std::string first = text.substr(0, space);
    const bool when = space != std::string::npos && (std::regex_match(first, std::regex(R"(\+\d+[smhd])")) || std::regex_match(first, std::regex(R"(\d{1,2}:\d{2})")));
    if (when) {
        // a prompt to the global session; none (off): a notification
        const bool global = manager.snapshot(GLOBAL_ID).has_value();
        const std::string id = manager.addSchedule(first, global ? "prompt" : "notify", GLOBAL_ID, cluster::trim(text.substr(space + 1)), 0);
        result.message = "schedule " + id + " at " + first + (global ? ": a prompt to the global session" : ": a notification (no global session)");
        return result;
    }
    const std::size_t bar = text.find(" | ");
    const std::string id = bar == std::string::npos ? manager.addTask(text, "", {}) : manager.addTask(cluster::trim(text.substr(bar + 3)), cluster::trim(text.substr(0, bar)), {});
    result.message = "task " + id + " queued" + (bar == std::string::npos ? " (any free session)" : " for " + cluster::trim(text.substr(0, bar)));
    return result;
}

_cold static std::string code_mode_text_(cluster::Manager& manager)
{
    const cluster::Json state = manager.codeMode().state(manager.config().mcpCodeMode, manager.globalBypass());
    const cluster::Json r = manager.codeMode().report();
    std::ostringstream out;
    out << "# Code mode of the MCP of the global session\n\nsetting: " << manager.config().mcpCodeMode << " · now: "
        << (state.value("mode", std::string()) == "code" ? "code mode" : "direct tools") << (state.value("execute", false) == true ? "" : ", no execute") << "\nwhy: " << state.value("reason", std::string()) << "\n";
    if (state.value("mode", std::string()) == "code") {
        out << "kept direct:";
        for (const cluster::Json& tool: state.value("direct", cluster::Json::array()))
            out << " " << tool.get<std::string>();
        out << "\n";
    }
    const cluster::Json scripts = r.value("scripts", cluster::Json::object());
    out << "\n## Scripts\n\n| scripts | calls | read | printed | saved |\n|---|---|---|---|---|\n"
        << row_({std::to_string(scripts.value("n", 0)), std::to_string(scripts.value("calls", 0)), "~" + cluster::human_tokens(scripts.value("read", std::int64_t{0})),
            "~" + cluster::human_tokens(scripts.value("printed", std::int64_t{0})), "~" + cluster::human_tokens(std::max<std::int64_t>(0, scripts.value("saved", std::int64_t{0})))}) << "\n\n";
    out << "last turns with its tools: " << r["window"].value("turns", 0) << " (" << r["window"].value("heavy", 0) << " with 3+ calls or a big answer)\n";
    if (!r.value("tools", cluster::Json::array()).empty()) out << "\n## Tools\n\n| tool | calls | tokens an answer | called alone |\n|---|---|---|---|\n";
    for (const cluster::Json& tool: r.value("tools", cluster::Json::array()))
        out << row_({tool.value("tool", std::string()), std::to_string(tool.value("calls", 0)), "~" + cluster::human_tokens(tool.value("avg", std::int64_t{0})),
            std::to_string(tool.value("alone", 0)) + "%"}) << "\n";
    if (!r.value("servers", cluster::Json::object()).empty()) out << "\n## Custom servers in scripts\n\n| server | scripts | calls | tokens | next start |\n|---|---|---|---|---|\n";
    const cluster::Json eachServer = r.value("servers", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[server, kept]: eachServer.items())
        out << row_({server, std::to_string(kept.value("scripts", 0)), std::to_string(kept.value("calls", 0)), "~" + cluster::human_tokens(kept.value("tokens", std::int64_t{0})),
            kept.value("direct", false) == true ? "direct (single small calls)" : "in scripts"}) << "\n";
    out << "\n> forget it: palette > code_mode_reset";
    return out.str();
}

_cold static std::string tokens_text_(cluster::Manager& manager, const std::string& args)
{
    // /tokens [all|<sections>] - a popup; /tokens export <md|pdf|html|json|rtk> [file] - a file, its path
    std::vector<std::string> words;
    std::stringstream stream(args);
    for (std::string word; stream >> word;)
        words.push_back(word);
    cluster::Json request = {{"cmd", "token_stats"}, {"format", "md"}, {"sections", words.empty() ? "total,kind,origin,context,tools,hot" : words[0]}};
    if (!words.empty() && words[0] == "export")
        request = {{"cmd", "token_stats"}, {"export", words.size() > 1 ? words[1] : "pdf"}, {"path", words.size() > 2 ? cluster::expand_home(words[2]).string() : ""}};
    if (manager.replica()) {
        const cluster::Json data = manager.call(request);
        return data.is_string() ? data.get<std::string>() : "written: " + data.value("path", std::string());
    }
    const cluster::Json report = cluster::token_stats(manager);
    if (request.contains("export")) return "written: " + cluster::token_stats_export(report, request["export"].get<std::string>(), request["path"].get<std::string>());
    return cluster::token_stats_text(report, "md", request["sections"].get<std::string>());
}

_cold static std::string gauge_(const double used, const int cells)
{
    // a gauge of the popups: its filled part, the rest, its percent (each interface colours it by its level: ok, warn past 60%, error past 85%)
    const int full = static_cast<int>(std::clamp(used, 0.0, 1.0) * cells + 0.5);
    std::string bar;
    for (int k = 0; k < cells; ++k)
        bar += k < full ? "█" : "░";
    return bar + " " + std::to_string(static_cast<int>(used * 100 + 0.5)) + "%";
}

_cold static std::string share_(const std::int64_t part, const std::int64_t whole)
{
    // the share of a part of the context: a bar of 10 (one at least when it holds something), its percent (each interface colours it in the accent)
    const double share = whole > 0 ? static_cast<double>(part) / static_cast<double>(whole) : 0.0;
    const int full = std::max(part > 0 ? 1 : 0, static_cast<int>(std::clamp(share, 0.0, 1.0) * 10 + 0.5));
    std::string bar;
    for (int k = 0; k < 10; ++k)
        bar += k < full ? "■" : "□";
    const int percent = static_cast<int>(share * 100 + 0.5);
    return bar + " " + (percent == 0 && part > 0 ? std::string("<1") : std::to_string(percent)) + "%";
}

_cold static std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args)
{
    // /context: what fills the context of a session (the one shown, or the one named) - its gauge, the auto-compact, its parts as claude tells them,
    // its messages by kind, the tokens and cost of its turns; /context all: every session of this instance (the global one, its sub-sessions), their
    // context and usage side by side, their sum
    const std::string arg = cluster::trim(args);
    const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::function<std::pair<std::int64_t, std::int64_t>(const cluster::Snapshot&)> fill = [](const cluster::Snapshot& s) {
        const bool parts = s.context.at != 0 && !s.context.parts.empty(); // its parts told by claude after its last turn: their total may be ahead
        const std::int64_t used = parts ? std::max(s.context.total, s.metrics.contextUsed) : s.metrics.contextUsed;
        return std::make_pair(used, std::max<std::int64_t>({parts ? s.context.window : 0, s.metrics.contextWindow, 0})); // 0: not told
    };
    const std::function<std::string(const cluster::Snapshot&)> label = [](const cluster::Snapshot& s) {
        return s.spec.global ? std::string("global session") : s.spec.id + " · " + cluster::one_line(s.spec.name, 28);
    };
    if (arg == "all" || arg == "*") {
        const std::vector<cluster::Snapshot> all = manager.shown();
        if (all.empty()) return "# Context · every session of this instance\n\nno session open";
        std::int64_t inContext = 0;
        std::int64_t tokens = 0;
        double cost = 0.0;
        int turns = 0;
        const cluster::Snapshot* fullest = nullptr;
        double most = -1.0;
        std::string table = row_({"session", "state", "context", "used / window", "tokens", "cost", "turns"}) + "\n|---|---|---|---|---|---|---|";
        for (const cluster::Snapshot& s: all) {
            const auto [used, window] = fill(s);
            const double ratio = window > 0 ? static_cast<double>(used) / static_cast<double>(window) : -1.0;
            const std::string guess = s.metrics.estimated ? "~" : "";
            inContext += used;
            tokens += cluster::live_total(s.metrics).total();
            cost += cluster::live_cost(manager.config(), s);
            turns += cluster::live_turns(s.metrics);
            if (ratio > most) {
                most = ratio;
                fullest = &s;
            }
            table += "\n" + row_({(s.spec.id == session ? "● " : "") + label(s), cluster::state_name(s.state), window > 0 ? gauge_(ratio, 10) : std::string("-"),
                guess + cluster::human_tokens(used) + " / " + (window > 0 ? cluster::human_tokens(window) : std::string("n/a")), manager.tokensLabel(s, true),
                s.metrics.costKnown ? cost_now_(manager.config(), s) : std::string("-"), std::to_string(cluster::live_turns(s.metrics))});
        }
        table += "\n" + row_({"all (" + std::to_string(all.size()) + ")", "", "", cluster::human_tokens(inContext), cluster::human_tokens(tokens), cluster::human_cost(cost), std::to_string(turns)});
        std::string text = "# Context · every session of this instance (" + std::to_string(all.size()) + ")\n\n";
        text += "in context: " + cluster::human_tokens(inContext) + " over " + std::to_string(all.size()) + " session(s)";
        if (fullest != nullptr) text += "\nthe fullest: " + label(*fullest) + " · " + gauge_(most, 20);
        text += "\nused: " + cluster::human_tokens(tokens) + " tokens · " + cluster::human_cost(cost) + " · " + std::to_string(turns) + " turn(s) (this run of xcluster)";
        return text + "\n\n" + table + "\n\n> ● the session shown · the global session first, its sub-sessions after · /context <id>: one of them · /usage: the account";
    }
    const std::string id = arg.empty() ? session : arg;
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, arg.empty() ? "no session" : "no session " + arg + " (/context all: every one)");
    const cluster::Snapshot& s = *snap;
    const cluster::Metrics& m = s.metrics;
    const cluster::ContextUsage& c = s.context;
    const bool parts = c.at != 0 && !c.parts.empty();
    const auto [used, window] = fill(s);
    const std::string guess = m.estimated && used == m.contextUsed ? "~" : ""; // guessed while its turn streams, the real one once the API tells it
    const std::int64_t buffer = parts && c.threshold > 0 ? std::max<std::int64_t>(0, window - c.threshold) : 0;
    const std::string model = !s.modelUsed.empty() ? s.modelUsed : !s.spec.model.empty() ? s.spec.model : s.spec.backend;
    std::string text = "# Context · " + label(s) + "\n\n";
    if (window <= 0) // another agent than Claude Code: not told, never a gauge against a guess
        return text + "used: " + (used > 0 ? cluster::human_tokens(used) : std::string("not available")) + "\nwindow: not available\nmodel: " + model
            + "\nstate: " + cluster::state_name(s.state);
    text += "used: " + gauge_(static_cast<double>(used) / static_cast<double>(window), 20) + " · " + guess + cluster::human_tokens(used) + " / " + cluster::human_tokens(window);
    if (parts && c.threshold > 0)
        text += "\nauto-compact: at " + cluster::human_tokens(c.threshold) + " (" + std::to_string(c.threshold * 100 / window) + "%) · "
            + cluster::human_tokens(std::max<std::int64_t>(0, c.threshold - used)) + " before it";
    else if (parts) text += "\nauto-compact: off";
    if (s.spec.backend.starts_with("anthropic") || s.spec.backend.starts_with("claude") || parts)
        text += "\nat most: " + cluster::context_text(cluster::context_cap(manager.config(), s.spec)) + " (/context <size>: this session's own)";
    text += "\nfree: " + cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer)) + "\nmodel: " + model + "\nstate: " + cluster::state_name(s.state);
    if (parts) {
        // what fills it, as claude tells it (its /context): the parts in it - what came since counted in its messages (~: guessed until it tells
        // them again) -, the room kept for the compaction, the free room
        text += "\n\n## What fills it\n\n" + row_({"part", "tokens", "share of the window"}) + "\n|---|---|---|";
        std::int64_t told = 0;
        for (const cluster::ContextPart& part: c.parts)
            if (part.kind == "used" && part.tokens > 0) told += part.tokens;
        std::int64_t since = std::max<std::int64_t>(0, used - told);
        std::string aside;
        for (const cluster::ContextPart& part: c.parts) {
            const std::int64_t tokens = part.tokens + (part.kind == "used" && part.id == "messages" ? std::exchange(since, 0) : 0);
            if (tokens <= 0 || part.kind == "free" || part.kind == "buffer") continue;
            if (part.kind != "used") {
                aside += (aside.empty() ? "" : ", ") + part.name + " " + cluster::human_tokens(part.tokens);
                continue;
            }
            text += "\n" + row_({part.name, (tokens != part.tokens ? "~" : "") + cluster::human_tokens(tokens), share_(tokens, window)});
        }
        if (since > 0) text += "\n" + row_({"Messages", "~" + cluster::human_tokens(since), share_(since, window)});
        if (buffer > 0) text += "\n" + row_({"kept for the auto-compact", cluster::human_tokens(buffer), share_(buffer, window)});
        text += "\n" + row_({"free", cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer)), share_(std::max<std::int64_t>(0, window - used - buffer), window)});
        if (!aside.empty()) text += "\n\n> not in it (deferred, loaded when used): " + aside;
        if (!c.messages.empty()) {
            std::int64_t messages = 0;
            for (const auto &[kind, count]: c.messages)
                messages += std::max<std::int64_t>(0, count);
            text += "\n\n## Its messages by kind\n\n" + row_({"kind", "tokens", "share of the messages"}) + "\n|---|---|---|";
            for (const auto &[kind, count]: c.messages)
                if (count > 0) text += "\n" + row_({kind, cluster::human_tokens(count), share_(count, messages)});
        }
        const std::int64_t age = std::max<std::int64_t>(0, now - c.at);
        text += "\n\n> its parts told by claude (at its start, while a turn runs, after it; ~: Messages with what came since, from the tokens of the API) "
            + (age < 60 ? std::string("just now") : age < 3600 ? std::to_string(age / 60) + " min ago"
            : std::to_string(age / 3600) + " h ago");
    }
    // its tokens: the last turn, the one running (guessed while it streams), since its start
    const std::function<std::string(const cluster::Usage&)> fresh = [](const cluster::Usage& u) {return cluster::human_tokens(u.input + u.cacheCreation + u.output);};
    text += "\n\n## Its tokens\n\n" + row_({"", "new", "cache read", "output", "cost"}) + "\n|---|---|---|---|---|";
    if (m.last.total() > 0)
        text += "\n" + row_({"the last turn", fresh(m.last), cluster::human_tokens(m.last.cacheRead), cluster::human_tokens(m.last.output), m.costKnown ? cluster::human_cost(m.lastCost) : "-"});
    if (s.state == cluster::State::Working && m.current.total() > 0) {
        const std::optional<double> running = m.costKnown ? cluster::turn_cost(manager.config(), m, model) : std::nullopt;
        const std::string mark = m.estimated ? "~" : "";
        text += "\n" + row_({"this turn (running)", mark + fresh(m.current), mark + cluster::human_tokens(m.current.cacheRead), mark + cluster::human_tokens(m.current.output),
            running ? "~" + cluster::human_cost(*running) : std::string("-")});
    }
    const cluster::Usage since = cluster::live_total(m);
    text += "\n" + row_({"since its start", fresh(since), cluster::human_tokens(since.cacheRead), cluster::human_tokens(since.output), m.costKnown ? cost_now_(manager.config(), s) : "-"});
    text += "\n\nturns: " + std::to_string(cluster::live_turns(m));
    return text + "\n\n> /context all: every session of this instance · /usage: the account and its windows";
}
